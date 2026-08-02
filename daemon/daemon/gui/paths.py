"""
Resource path resolution — the one thing every GUI file that loads a bundled
file (imgs/expr_*.png, gui/resources/dark.qss, gui/resources/icon.ico) must
go through instead of building a path off its own __file__.

Why this exists: __file__-relative paths work fine in dev mode (running from
real .py files on disk), but silently break once PyInstaller freezes the app
— frozen modules are loaded from an in-memory archive, not from disk, so
`__file__` no longer points at a real directory next to the resources. The
standard fix is to resolve bundled data from `sys._MEIPASS` instead when
frozen. installer/clawdio.spec's `datas` bundles the repo's `imgs/` and
`daemon/gui/resources/` folders into the frozen app's root as `imgs/` and
`gui/resources/` respectively — the functions below mirror that exact layout.
"""

import os
import sys


def _frozen_base():
    """Root of the frozen app's bundled data (PyInstaller's _MEIPASS in
    onedir/onefile mode), or None when running from source."""
    if getattr(sys, "frozen", False):
        return getattr(sys, "_MEIPASS", os.path.dirname(sys.executable))
    return None


def imgs_dir():
    base = _frozen_base()
    if base:
        return os.path.join(base, "imgs")
    # Dev mode: daemon/gui/paths.py -> daemon/gui -> daemon -> repo root -> imgs
    return os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", "imgs"))


def resources_dir():
    base = _frozen_base()
    if base:
        return os.path.join(base, "gui", "resources")
    return os.path.join(os.path.dirname(os.path.abspath(__file__)), "resources")


def icon_path():
    return os.path.join(resources_dir(), "icon.ico")


def qss_path():
    return os.path.join(resources_dir(), "dark.qss")
