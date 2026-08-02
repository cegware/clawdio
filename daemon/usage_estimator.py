"""
Fallback session/weekly usage-percentage estimator, derived from local
JSONL session transcripts (~/.claude/projects/**/*.jsonl).

Why this exists
----------------
`collector.ClaudeCollector.fetch_usage()` gets the *real* session (5h) and
weekly (7d) utilization percentages straight from Anthropic's rate-limit
response headers. Those percentages come from a proprietary, weighted
formula (varies by model, cache-hit mix, etc.) that we simply cannot
recompute from raw token counts alone.

When the Claude Code OAuth token is missing or expired, though, we can't
hit that endpoint at all -- but the local JSONL transcripts are always
available and contain real per-message token usage. So instead of
inventing an absolute "N tokens = 100%" formula (which would be silently
wrong for every user's actual plan/tier), we CALIBRATE against reality:

  1. Every time we get a real, successful API response, we record how many
     JSONL tokens were burned in the current session/weekly window
     alongside the utilization % the API reported for that same window.
     That gives us a ratio -- "X% utilization corresponds to Y tokens, for
     this user, right now" -- specific to their plan/tier/usage mix.
  2. When auth fails, we recompute the JSONL token count for the *current*
     window and scale it linearly against the last calibration ratio.

This is deliberately an ESTIMATE, not a recomputation of Anthropic's real
number. Callers must treat it as such -- the daemon flags it with
`"src": "jsonl_estimate"` on the state payload (as opposed to `"src":
"api"` for the real thing) so downstream consumers (GUI/firmware) can
label it appropriately (e.g. "~45% (estimate)").

Calibration is invalidated once the calibrated window rolls over (the
real reset time reported by the API, not our fixed 5h/7d sampling
window) since the token/percent ratio measured for one window doesn't
necessarily hold for the next (different mix of models, cache hits,
etc). When that happens -- or when no calibration exists yet at all
(fresh daemon start, never had a successful fetch) -- we deliberately do
NOT fabricate a number for that window. Returning nothing is safer than a
frozen/fake 0 or a wild extrapolation; the caller just keeps showing
whatever it last had.

Calibration state lives in memory only (one UsageEstimator instance per
daemon run), not persisted to disk. A daemon restart loses it -- that's an
accepted limitation: the estimate is simply unavailable again until the
next successful API fetch, same as a fresh install.
"""

import os
import json
import time
import logging
from datetime import datetime

# Fixed sampling windows used to sum local token usage -- these mirror
# Anthropic's real session (5h) / weekly (7d) windows, but note they are NOT
# the same thing as the real reset time (`sr`/`wr` from the API, in minutes
# from *now*): the fixed windows are just "how far back do we sum tokens",
# while the reset time is "when does the calibration go stale".
SESSION_WINDOW_SECONDS = 5 * 60 * 60       # 5h session window
WEEKLY_WINDOW_SECONDS = 7 * 24 * 60 * 60   # 7d weekly window

# Per-message usage fields that count toward "total tokens" for that
# message. This mirrors what shows up on a real assistant-type JSONL line's
# message.usage block. We deliberately sum all four -- cache reads/writes
# are real API cost/quota consumption too, not just input/output tokens.
USAGE_TOKEN_FIELDS = (
    "input_tokens",
    "output_tokens",
    "cache_creation_input_tokens",
    "cache_read_input_tokens",
)


def clamp(val, min_val, max_val):
    return max(min_val, min(max_val, val))


def _default_claude_dir():
    home = os.path.expanduser("~")
    return os.path.join(home, ".claude", "projects")


def _line_timestamp(obj, file_mtime):
    """
    Best-effort timestamp (unix seconds) for a single JSONL line.

    Real Claude Code session lines carry a top-level ISO-8601 "timestamp"
    field (e.g. "2026-07-31T23:02:54.100Z") on every message, including
    assistant turns with usage data -- verified by inspecting real session
    files on this machine. That's what we use, and it's expected to be
    present on effectively every line in practice.

    Fallback: if a line is ever missing it (unexpected/older format,
    truncated write, etc.) we fall back to the *file's* mtime as a crude
    proxy for "when was this line written". That's deliberately imprecise
    -- it treats the whole file as if it was written "now" -- but it only
    ever affects the rare line missing a timestamp, not the bulk of the
    sum, so it's a reasonable approximation rather than silently dropping
    that line's tokens (which would under-count) or guessing a fabricated
    time.
    """
    ts = obj.get("timestamp")
    if ts:
        try:
            if ts.endswith("Z"):
                ts = ts[:-1] + "+00:00"
            return datetime.fromisoformat(ts).timestamp()
        except (ValueError, TypeError):
            pass
    return file_mtime


def _message_tokens(obj):
    """
    Total token "cost" of a single JSONL line, or None if the line isn't an
    assistant message carrying a usage block.

    Most lines in a session transcript (user turns, tool results, queue
    operations, meta/system lines, etc.) have no `usage` field at all and
    are skipped. Only `type == "assistant"` messages carry real token
    accounting.
    """
    if obj.get("type") != "assistant":
        return None
    usage = (obj.get("message") or {}).get("usage")
    if not isinstance(usage, dict):
        return None
    total = 0
    for key in USAGE_TOKEN_FIELDS:
        v = usage.get(key)
        if isinstance(v, (int, float)):
            total += v
    return total


def sum_tokens_multi(claude_dir, since_list):
    """
    Sum assistant-turn token usage across every .jsonl file under
    `claude_dir` (all sessions/projects -- not just whichever one
    JsonlWatcher happens to be tracking live), for each threshold timestamp
    in `since_list`, in a single directory walk / file pass.

    Returns a list of ints, one sum per entry in `since_list` (tokens with
    a line-timestamp >= that threshold). Doing session (5h) and weekly (7d)
    sums together in one pass -- rather than one walk per window -- avoids
    reading potentially days of JSONL data twice per call.

    Cheap enough to run on the API-fetch cadence (every `poll_interval`
    seconds -- minutes, by default) but NOT meant to run on a 1-second
    tick: it does a full directory walk and reads matching files line by
    line every call.
    """
    sums = [0] * len(since_list)
    if not since_list or not os.path.exists(claude_dir):
        return sums

    oldest_threshold = min(since_list)

    for root, _, files in os.walk(claude_dir):
        for fname in files:
            if not fname.endswith(".jsonl"):
                continue
            path = os.path.join(root, fname)
            try:
                file_mtime = os.path.getmtime(path)
            except OSError:
                continue

            # A file's mtime is always >= the timestamp of every line it
            # contains (you can't write a line into the past). So if the
            # file itself is older than our oldest threshold, every line in
            # it must be too -- skip reading it entirely.
            if file_mtime < oldest_threshold:
                continue

            try:
                with open(path, "r", encoding="utf-8") as f:
                    for line in f:
                        line = line.strip()
                        if not line:
                            continue
                        try:
                            obj = json.loads(line)
                        except json.JSONDecodeError:
                            continue
                        tokens = _message_tokens(obj)
                        if not tokens:
                            continue
                        ts = _line_timestamp(obj, file_mtime)
                        for i, since_ts in enumerate(since_list):
                            if ts >= since_ts:
                                sums[i] += tokens
            except OSError as e:
                logging.debug(f"UsageEstimator: couldn't read {path}: {e}")
                continue

    return sums


class UsageEstimator:
    """
    Holds in-memory calibration points and computes best-effort
    session/weekly usage-% estimates from them. One instance is expected to
    live for a single daemon run (see run_automatic() in daemon.py) --
    calibration is deliberately not persisted across restarts.
    """

    def __init__(self, claude_dir=None):
        self.claude_dir = claude_dir or _default_claude_dir()
        self._session_calibration = None  # dict, see calibrate()
        self._weekly_calibration = None

    def calibrate(self, data, now=None):
        """
        Record a calibration point from a real, successful (clean, non-
        erroring) API fetch.

        `data` is the dict returned by ClaudeCollector.fetch_usage() on
        success: {"s": int 0-100, "w": int 0-100, "sr": minutes-until-
        session-reset, "wr": minutes-until-weekly-reset}.
        """
        now = now if now is not None else time.time()

        session_tokens, weekly_tokens = sum_tokens_multi(
            self.claude_dir,
            [now - SESSION_WINDOW_SECONDS, now - WEEKLY_WINDOW_SECONDS],
        )

        self._session_calibration = {
            "pct": data.get("s", 0),
            "tokens": session_tokens,
            "calibrated_at": now,
            "window_end": now + max(0, data.get("sr", 0)) * 60,
        }
        self._weekly_calibration = {
            "pct": data.get("w", 0),
            "tokens": weekly_tokens,
            "calibrated_at": now,
            "window_end": now + max(0, data.get("wr", 0)) * 60,
        }

        logging.info(
            "UsageEstimator: calibrated session=%s%%/%dtok (valid %dmin), "
            "weekly=%s%%/%dtok (valid %dmin)"
            % (
                self._session_calibration["pct"], session_tokens, data.get("sr", 0),
                self._weekly_calibration["pct"], weekly_tokens, data.get("wr", 0),
            )
        )

    def estimate(self, now=None):
        """
        Best-effort {"s": int, "w": int} estimate from the last calibration
        point(s), scaled by current JSONL token counts.

        Returns a dict with whichever of "s"/"w" can actually be estimated
        right now -- it may contain 0, 1, or 2 keys. A window is only
        included if:
          - we have a calibration point for it, AND
          - the calibrated window hasn't rolled over yet (now < window_end,
            using the *real* reset time from the API, not our fixed 5h/7d
            sampling window), AND
          - the calibration's token denominator is > 0 (avoids a div-by-
            zero / meaningless ratio when zero tokens were seen at
            calibration time).

        We never fabricate a value for a window that fails these checks --
        an absent key means "no usable estimate", not "0%".
        """
        now = now if now is not None else time.time()

        need_session = (
            self._session_calibration is not None
            and now < self._session_calibration["window_end"]
            and self._session_calibration["tokens"] > 0
        )
        need_weekly = (
            self._weekly_calibration is not None
            and now < self._weekly_calibration["window_end"]
            and self._weekly_calibration["tokens"] > 0
        )

        result = {}
        if not need_session and not need_weekly:
            return result

        current_session_tokens, current_weekly_tokens = sum_tokens_multi(
            self.claude_dir,
            [now - SESSION_WINDOW_SECONDS, now - WEEKLY_WINDOW_SECONDS],
        )

        if need_session:
            cal = self._session_calibration
            result["s"] = int(clamp(round(cal["pct"] * current_session_tokens / cal["tokens"]), 0, 100))

        if need_weekly:
            cal = self._weekly_calibration
            result["w"] = int(clamp(round(cal["pct"] * current_weekly_tokens / cal["tokens"]), 0, 100))

        return result
