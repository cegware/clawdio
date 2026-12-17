"""
ClawdIO GUI entry point.

Unlike daemon/cli.py (which shows a menu and does nothing until you pick
an option), this app's whole point is zero-interaction startup: it boots
the daemon core, defaults straight to Automatic mode, and shows either
the main window or - when launched with --minimized (used by the Windows
autostart entry, see gui/autostart.py) - just the tray icon.
"""

import sys
import os

# Flat daemon-core modules (server.py, daemon.py, discovery.py,
# expressions.py, credentials.py, collector.py, jsonl_watcher.py) live one
# directory up and are not a real package. This makes them importable both
# in dev (`python daemon/gui/app_gui.py` from the repo root) and once
# PyInstaller freezes this into an exe. Every other daemon-core import in
# this GUI is centralized in gui/controller.py, which relies on this line
# having already run.
sys.path.insert(0, os.path.abspath(os.path.join(os.path.dirname(__file__), "..")))

from PyQt6.QtGui import QIcon
from PyQt6.QtWidgets import QApplication, QMessageBox

SINGLE_INSTANCE_KEY = "ClawdIOSingleInstanceGuard"


def _enforce_single_instance():
    """Returns the QSharedMemory segment (keep a reference alive for the
    whole process!) if we're the first instance, or None + shows a message
    box and the caller should exit if another instance is already running."""
    from PyQt6.QtCore import QSharedMemory

    from gui import i18n

    shared_mem = QSharedMemory(SINGLE_INSTANCE_KEY)
    # On macOS/Linux a System V segment outlives a killed process. Attaching
    # then detaching destroys it if nobody else holds it (stale), but leaves
    # it alone when a live instance is still attached.
    if sys.platform != "win32" and shared_mem.attach():
        shared_mem.detach()
    # attach() succeeding means a live instance already owns this segment.
    if shared_mem.attach():
        QApplication.instance() or QApplication(sys.argv)
        QMessageBox.warning(
            None,
            i18n.tr("app.already_running.title"),
            i18n.tr("app.already_running.text"),
        )
        return None
    if not shared_mem.create(1):
        # Could not create either (e.g. stale segment on some platforms) -
        # be conservative and treat it as "already running" rather than
        # risking two instances fighting over the same port.
        QApplication.instance() or QApplication(sys.argv)
        QMessageBox.warning(
            None,
            i18n.tr("app.already_running.title"),
            i18n.tr("app.already_running.text"),
        )
        return None
    return shared_mem


def _load_dark_stylesheet():
    from gui import paths

    try:
        with open(paths.qss_path(), "r", encoding="utf-8") as f:
            return f.read()
    except OSError:
        return ""


def _app_icon():
    from gui import paths

    ico_path = paths.icon_path()
    if os.path.isfile(ico_path):
        icon = QIcon(ico_path)
        if not icon.isNull():
            return icon
    png_path = os.path.join(paths.imgs_dir(), "expr_idle.png")
    if os.path.isfile(png_path):
        icon = QIcon(png_path)
        if not icon.isNull():
            return icon
    return QIcon()


def main():
    minimized = "--minimized" in sys.argv

    from gui import settings as gui_settings
    from gui import i18n

    # Set the language before anything user-visible (including the
    # "already running" dialog below) is built, so a returning user's
    # saved preference is honored from the very first message box.
    i18n.set_language(gui_settings.get_language())

    shared_mem = _enforce_single_instance()
    if shared_mem is None:
        sys.exit(0)

    app = QApplication(sys.argv)
    app.setApplicationName("ClawdIO")
    app.setOrganizationName("Anthrive")
    app.setQuitOnLastWindowClosed(False)  # keep running in the tray
    app.setWindowIcon(_app_icon())
    app.setStyleSheet(_load_dark_stylesheet())

    # Keep the shared-memory guard alive for the process lifetime.
    app._single_instance_guard = shared_mem  # noqa: SLF001 (deliberate, simplest lifetime anchor)

    from gui.controller import DaemonController
    from gui.main_window import MainWindow
    from gui.tray import TrayIcon

    # Note: the "Iniciar com o Windows" checkbox defaults to checked (see
    # gui/settings.py) but the actual registry entry is only ever written
    # in response to a genuine user click on that checkbox (SettingsPage
    # blocks signals while setting its initial state) - never silently on
    # first launch, since that would be a persistent system-config change
    # the user never explicitly asked for.
    port = gui_settings.get_port()
    poll_interval = gui_settings.get_poll_interval()

    controller = DaemonController(port=port, poll_interval=poll_interval)
    controller.start()
    # Relay the saved language preference to the daemon's shared state right
    # away, so the firmware gets the right "lang" on its very first poll
    # instead of only after the user next touches the Settings dropdown.
    controller.set_language(gui_settings.get_language())
    # Same idea, for the usage-% thresholds (Settings page): relay the saved
    # values right away instead of waiting for the user to touch the sliders.
    controller.set_token_thresholds(
        gui_settings.get_token_warning_pct(),
        gui_settings.get_token_low_pct(),
        gui_settings.get_token_critical_pct(),
    )

    main_window = MainWindow(controller)
    tray = TrayIcon(controller, main_window, app)
    main_window.tray = tray

    # The whole point of the GUI vs. the CLI: start in Automatic mode with
    # zero user interaction.
    controller.start_automatic_mode()

    if not minimized:
        main_window.show()

    sys.exit(app.exec())


if __name__ == "__main__":
    main()
