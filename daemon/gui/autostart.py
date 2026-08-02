"""
Windows autostart, no admin required: a single value under
HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run.

This is a reliability-critical path — it runs on machines we don't
control, at times (first launch, settings toggle) when we can't afford an
unhandled exception. Every public function here swallows FileNotFoundError
/ OSError (the registry key or value may simply not exist yet) and returns
a plain bool/None instead of raising.
"""

import os
import sys

try:
    import winreg
except ImportError:  # pragma: no cover - non-Windows dev machines
    winreg = None

RUN_KEY_PATH = r"Software\Microsoft\Windows\CurrentVersion\Run"
VALUE_NAME = "ClawdIO"


def _app_gui_path():
    """Absolute path to app_gui.py, regardless of cwd."""
    here = os.path.dirname(os.path.abspath(__file__))
    return os.path.join(here, "app_gui.py")


def _build_command():
    """The exact command line to store in the registry Run value."""
    if getattr(sys, "frozen", False):
        # PyInstaller build: sys.executable IS ClawdIO.exe.
        return f'"{sys.executable}" --minimized'

    # Dev mode best-effort fallback: launch with pythonw.exe (no console
    # window) against the absolute path of app_gui.py. Both paths are
    # quoted since this repo's own path contains spaces.
    python_dir = os.path.dirname(sys.executable)
    pythonw = os.path.join(python_dir, "pythonw.exe")
    if not os.path.isfile(pythonw):
        pythonw = sys.executable  # fall back to whatever interpreter we're on
    script = _app_gui_path()
    return f'"{pythonw}" "{script}" --minimized'


def enable():
    """Adds/updates the Run value. Returns True on success, False otherwise."""
    if winreg is None:
        return False
    try:
        command = _build_command()
        key = winreg.CreateKeyEx(winreg.HKEY_CURRENT_USER, RUN_KEY_PATH, 0, winreg.KEY_SET_VALUE)
        try:
            winreg.SetValueEx(key, VALUE_NAME, 0, winreg.REG_SZ, command)
        finally:
            winreg.CloseKey(key)
        return True
    except (FileNotFoundError, OSError):
        return False


def disable():
    """Removes the Run value if present. Returns True if it's gone afterwards
    (whether it existed or not), False only on an unexpected registry error."""
    if winreg is None:
        return False
    try:
        key = winreg.OpenKey(winreg.HKEY_CURRENT_USER, RUN_KEY_PATH, 0, winreg.KEY_SET_VALUE)
        try:
            try:
                winreg.DeleteValue(key, VALUE_NAME)
            except FileNotFoundError:
                pass  # already absent - fine
        finally:
            winreg.CloseKey(key)
        return True
    except FileNotFoundError:
        return True  # key itself doesn't exist -> value is "not set" -> success
    except OSError:
        return False


def is_enabled():
    """True if the Run value exists and looks like it points at this app."""
    if winreg is None:
        return False
    try:
        key = winreg.OpenKey(winreg.HKEY_CURRENT_USER, RUN_KEY_PATH, 0, winreg.KEY_READ)
        try:
            value, _kind = winreg.QueryValueEx(key, VALUE_NAME)
        finally:
            winreg.CloseKey(key)
        return "clawdio" in value.lower() or "app_gui.py" in value.lower()
    except (FileNotFoundError, OSError):
        return False
