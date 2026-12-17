import time
import threading
import logging
from dotenv import load_dotenv
import os

from credentials import get_claude_token
from collector import ClaudeCollector
import server
import discovery
from jsonl_watcher import JsonlWatcher
from usage_estimator import UsageEstimator

# Setup logging
logging.basicConfig(
    level=logging.INFO,
    format='%(asctime)s [%(levelname)s] %(message)s',
    datefmt='%Y-%m-%d %H:%M:%S'
)

def bootstrap(port):
    """Starts the HTTP status server + UDP discovery responder. Safe to call once per process."""
    server_thread = threading.Thread(target=server.start_server, args=(port,), daemon=True)
    server_thread.start()
    discovery.start_discovery_server(http_port=port, discovery_port=52944)

def run_automatic(poll_interval, watcher, stop_event=None):
    """
    Real-usage loop: pushes local activity (from the JSONL watcher) every second
    and polls the real Anthropic API for token usage every `poll_interval` seconds.

    Blocks until KeyboardInterrupt when `stop_event` is None (CLI usage). When a
    `threading.Event` is passed (GUI usage), the loop returns as soon as it's set
    instead of relying on a KeyboardInterrupt that a background thread never gets.
    """
    last_api_fetch_time = 0
    last_valid_data = None
    rate_limit_backoff = 0
    # In-memory only, scoped to this run_automatic() invocation -- see
    # usage_estimator.py for why we don't persist calibration across
    # restarts. Calibrated on every clean API success, consulted whenever
    # auth is missing/expired so the UI has *something* better than a
    # frozen/blank gauge while still knowing to prompt for login.
    usage_estimator = UsageEstimator()

    def _apply_estimate(payload):
        """Merges a best-effort jsonl-derived estimate into `payload` in
        place, if (and only if) a usable calibration exists for at least
        one of session/weekly. Never fabricates a value -- see
        UsageEstimator.estimate()."""
        estimate = usage_estimator.estimate()
        if estimate:
            payload.update(estimate)
            payload["src"] = "jsonl_estimate"
            logging.info(f"Using JSONL-derived usage estimate (no valid API token): {estimate}")
        return payload

    def fetch_api_data():
        nonlocal last_api_fetch_time, last_valid_data, rate_limit_backoff
        token = get_claude_token()
        if not token:
            logging.error("No token found. Please run 'claude login'.")
            # Retry at the normal poll interval instead of every loop tick (1s).
            last_api_fetch_time = time.time()
            payload = {"ok": False, "st": False, "err": "no_token"}
            _apply_estimate(payload)
            server.update_state(payload)
            return False

        collector = ClaudeCollector(token)
        logging.info("Fetching usage from API...")
        data, wait_time = collector.fetch_usage()

        last_api_fetch_time = time.time()

        if data:
            # We got data! Even if there's an error, pass the token percentages down
            payload = data.copy()
            payload["ok"] = True
            payload["st"] = False
            payload["pi"] = poll_interval

            if data.get("error") == "rate_limit":
                rate_limit_backoff = max(wait_time if wait_time > 0 else 120, 60)
                logging.warning(f"API Rate limited. Backing off for {rate_limit_backoff}s")
                payload["err"] = "rate_limit"
                if "s" not in payload:
                    _apply_estimate(payload)
            elif data.get("error") == "token_expired":
                rate_limit_backoff = wait_time if wait_time > 0 else 60
                payload["ok"] = False
                payload["err"] = "token_expired"
                _apply_estimate(payload)
            else:
                rate_limit_backoff = 0
                payload["err"] = None  # Clear any stuck error!
                payload["src"] = "api"
                logging.info(f"API Updated: {data}")
                # Clean, successful, non-erroring fetch -- this is exactly
                # the "real" data point the estimator calibrates against.
                usage_estimator.calibrate(data)

            server.update_state(payload)
            last_valid_data = payload
            return True

        else:
            rate_limit_backoff = wait_time if wait_time > 0 else 60
            if last_valid_data:
                server.update_state({"st": True, "ok": True})
            else:
                server.update_state({"ok": False, "st": False, "err": "api_error"})
            return False

    # Try initial fetch
    fetch_api_data()

    last_logged_activity = None

    # Main loop updates local state frequently and polls API infrequently
    while stop_event is None or not stop_event.is_set():
        # 1. Update activity from local JSONL watcher
        current_activity = watcher.get_activity()
        current_detail = watcher.get_detail()

        if current_activity != last_logged_activity:
            if last_logged_activity is not None:
                logging.info(f"Local Activity Changed: {current_activity}")
            last_logged_activity = current_activity

        server.update_state({"act": current_activity, "det": current_detail})

        # 2. Check if it's time to poll the API again
        now = time.time()
        time_since_fetch = now - last_api_fetch_time

        # Use backoff if we were rate limited, otherwise normal interval
        effective_interval = rate_limit_backoff if rate_limit_backoff > 0 else poll_interval

        if time_since_fetch >= effective_interval:
            fetch_api_data()

        # Loop at high frequency (1s) to push local activity updates fast.
        # wait() on the stop_event doubles as an interruptible sleep, so a GUI
        # stop request lands within 1s instead of waiting out the full sleep.
        if stop_event is not None:
            stop_event.wait(1)
        else:
            time.sleep(1)

def main():
    load_dotenv()

    # Change default poll interval to 300s (5 min) to prevent 429
    poll_interval = int(os.environ.get("CLAWDIO_POLL_INTERVAL", "300"))
    port = int(os.environ.get("CLAWDIO_PORT", "52943"))

    logging.info("=== ClawdIO Daemon ===")
    logging.info(f"API Polling interval: {poll_interval}s")
    logging.info(f"Serving on port: {port}")

    bootstrap(port)

    # Start JSONL Watcher for real-time local activity detection
    watcher = JsonlWatcher()
    watcher.start()

    run_automatic(poll_interval, watcher)

if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        logging.info("Shutting down...")
