"""
DaemonController — the ONLY module in daemon/gui/ that imports the flat
daemon-core modules (server, daemon.py, jsonl_watcher.py, expressions.py,
credentials.py). Every other GUI file (main_window.py, tray.py, ...) must
go through this controller instead of importing those modules directly —
that keeps the sys.path bootstrap (needed because those modules aren't a
real package) in exactly one place: app_gui.py, which is guaranteed to run
before this module is imported.

Mirrors daemon/cli.py's behavior 1:1:
  - Automatic mode      -> daemon_core.run_automatic() in a background
                            thread (mirrors cli.run_automatic_mode).
  - Gallery / "fixar"    -> server.update_state(expr["payload"]) once
                            (mirrors cli._send_expression / fix_single_expression).
  - Custom loop          -> a QTimer cycling through a picked sequence
                            (mirrors cli.configurable_loop, but event-loop
                            driven instead of a sleeping thread).
  - Unlock ("Destravar") -> server.update_state({"dbg_state": "auto"}) only.
                            It does NOT touch the automatic-loop thread,
                            exactly like cli._unlock().

Invariant enforced here (same as the CLI's menu structure, which only ever
lets one mode "drive" the shared state at a time): entering gallery mode,
custom mode, or starting a custom loop always stops the automatic-mode
thread first; starting automatic mode always stops the custom loop first.
"""

import threading
import socket

from PyQt6.QtCore import QObject, QTimer, pyqtSignal

import server
import daemon as daemon_core
from jsonl_watcher import JsonlWatcher
from expressions import EXPRESSIONS, get_expression
from credentials import get_claude_token

DISCOVERY_PORT = 52944


def local_ip():
    """Best-effort LAN IP for display purposes only (mirrors cli.py's _local_ip)."""
    try:
        s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        s.connect(("8.8.8.8", 80))
        ip = s.getsockname()[0]
        s.close()
        return ip
    except Exception:
        return "127.0.0.1"


class DaemonController(QObject):
    """Owns every background engine and is the single source of truth for
    "which mode is currently driving the shared state" in the GUI."""

    MODE_AUTOMATIC = "automatic"
    MODE_GALLERY = "gallery"
    MODE_CUSTOM = "custom"

    # Emitted on every ~1s poll of server.get_state().
    stateChanged = pyqtSignal(dict)
    # Emitted whenever the active mode changes (one of MODE_*).
    modeChanged = pyqtSignal(str)
    # Emitted right after an expression is explicitly sent (key, label).
    expressionSent = pyqtSignal(str, str)

    def __init__(self, port=52943, poll_interval=300, parent=None):
        super().__init__(parent)
        self.port = port
        self.poll_interval = poll_interval
        self.local_ip = local_ip()

        self._bootstrapped = False
        self.watcher = JsonlWatcher()

        self._auto_stop_event = None
        self._auto_thread = None

        self._custom_loop_timer = QTimer(self)
        self._custom_loop_timer.timeout.connect(self._advance_custom_loop)
        self._custom_loop_sequence = []
        self._custom_loop_index = 0

        self.current_mode = self.MODE_AUTOMATIC

        self._poll_timer = QTimer(self)
        self._poll_timer.setInterval(1000)
        self._poll_timer.timeout.connect(self._poll_state)

    # ------------------------------------------------------------------
    # Lifecycle
    # ------------------------------------------------------------------
    def start(self):
        """Boots the HTTP/UDP servers + JSONL watcher and starts polling.
        Safe to call only once per process (daemon_core.bootstrap's own rule)."""
        if self._bootstrapped:
            return
        daemon_core.bootstrap(self.port)
        self.watcher.start()
        self._poll_timer.start()
        self._bootstrapped = True

    def shutdown(self):
        """Cleanly stops every background engine. Call this before QApplication.quit()."""
        self.stop_automatic_mode()
        self.stop_custom_loop()
        self._poll_timer.stop()
        self.watcher.stop()

    # ------------------------------------------------------------------
    # Shared-state polling (feeds the dashboard / tray tooltip)
    # ------------------------------------------------------------------
    def _poll_state(self):
        try:
            state = server.get_state()
        except Exception:
            return
        self.stateChanged.emit(state)

    def get_state(self):
        """One-off synchronous read, e.g. for populating a page on tab-enter."""
        return server.get_state()

    # ------------------------------------------------------------------
    # Expression list (for the gallery / custom pages)
    # ------------------------------------------------------------------
    @staticmethod
    def expressions():
        return EXPRESSIONS

    # ------------------------------------------------------------------
    # Sending / unlocking a single expression
    # ------------------------------------------------------------------
    def send_expression(self, key):
        expr = get_expression(key)
        if not expr:
            return
        server.update_state(expr["payload"])
        self.expressionSent.emit(expr["key"], expr["label"])

    def unlock(self):
        """Hands control back to the firmware's own state machine (cli.py's _unlock)."""
        server.update_state({"dbg_state": "auto"})

    def set_language(self, code):
        """Pushes the GUI's language choice into the shared state so it rides
        along on the next /api/status response the ESP32 polls - the firmware
        reads this "lang" field to pick which of its own PT/EN string pairs to
        show on the physical display. Purely a relay: the GUI's own on-screen
        text is already handled by gui.i18n independently of this call."""
        if code not in ("pt", "en"):
            return
        server.update_state({"lang": code})

    def set_token_thresholds(self, warning_pct, low_pct, critical_pct):
        """Pushes the GUI's usage-% thresholds into the shared state, same
        relay pattern as set_language() - the firmware reads 'twp'/'tlp'/'tcp'
        to decide when to switch to LOW_TOKENS/SAD/ENDING and to color the
        gauge, instead of relying purely on its own config.h defaults."""
        server.update_state({
            "twp": int(warning_pct),
            "tlp": int(low_pct),
            "tcp": int(critical_pct),
        })

    # ------------------------------------------------------------------
    # Automatic mode
    # ------------------------------------------------------------------
    def is_automatic_running(self):
        return self._auto_thread is not None and self._auto_thread.is_alive()

    def start_automatic_mode(self):
        self.stop_custom_loop()
        self.unlock()
        if not self.is_automatic_running():
            self._auto_stop_event = threading.Event()
            self._auto_thread = threading.Thread(
                target=daemon_core.run_automatic,
                args=(self.poll_interval, self.watcher, self._auto_stop_event),
                daemon=True,
            )
            self._auto_thread.start()
        self.current_mode = self.MODE_AUTOMATIC
        self.modeChanged.emit(self.current_mode)

    def stop_automatic_mode(self):
        if self._auto_stop_event is not None:
            self._auto_stop_event.set()
        if self._auto_thread is not None and self._auto_thread.is_alive():
            self._auto_thread.join(timeout=3)
        self._auto_thread = None
        self._auto_stop_event = None

    def set_poll_interval(self, seconds):
        """Applied to the next automatic-mode fetch cycle; if automatic mode is
        currently running, restarts it so the new interval takes effect now."""
        self.poll_interval = int(seconds)
        if self.is_automatic_running():
            self.start_automatic_mode()

    # ------------------------------------------------------------------
    # Gallery / custom "pick one" pages — both just stop the other engines
    # and let the page itself call send_expression()/unlock() on demand.
    # ------------------------------------------------------------------
    def enter_gallery_mode(self):
        self.stop_automatic_mode()
        self.stop_custom_loop()
        self.current_mode = self.MODE_GALLERY
        self.modeChanged.emit(self.current_mode)

    def enter_custom_mode(self):
        self.stop_automatic_mode()
        self.stop_custom_loop()
        self.current_mode = self.MODE_CUSTOM
        self.modeChanged.emit(self.current_mode)

    # ------------------------------------------------------------------
    # Custom loop (QTimer-driven; mirrors cli.py's configurable_loop)
    # ------------------------------------------------------------------
    def start_custom_loop(self, keys, interval_seconds):
        sequence = [e for e in (get_expression(k) for k in keys) if e is not None]
        if not sequence:
            return False
        self.stop_automatic_mode()
        self._custom_loop_sequence = sequence
        self._custom_loop_index = 0
        self._custom_loop_timer.setInterval(max(1, int(interval_seconds * 1000)))
        self.send_expression(sequence[0]["key"])
        self._custom_loop_timer.start()
        self.current_mode = self.MODE_CUSTOM
        self.modeChanged.emit(self.current_mode)
        return True

    def _advance_custom_loop(self):
        if not self._custom_loop_sequence:
            return
        self._custom_loop_index = (self._custom_loop_index + 1) % len(self._custom_loop_sequence)
        expr = self._custom_loop_sequence[self._custom_loop_index]
        self.send_expression(expr["key"])

    def is_custom_loop_running(self):
        return self._custom_loop_timer.isActive()

    def stop_custom_loop(self):
        if self._custom_loop_timer.isActive():
            self._custom_loop_timer.stop()
        self._custom_loop_sequence = []
        self._custom_loop_index = 0

    # ------------------------------------------------------------------
    # Misc
    # ------------------------------------------------------------------
    def has_claude_token(self):
        return bool(get_claude_token())
