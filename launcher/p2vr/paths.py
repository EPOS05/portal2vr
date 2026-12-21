# Portal 2 VR Launcher. Copyright (C) 2026 EPOS05
# SPDX-License-Identifier: GPL-3.0-only
"""Where things live on disk.

* app_dir()       - folder of the exe (or of the source checkout)
* resource_dir()  - bundled read-only resources (PyInstaller's temp dir when frozen)
* data_dir()      - writable folder (settings, logs, downloaded mod files)

The packaged launcher is portable: data_dir() is the `data` folder next to the exe, so deleting the launcher's folder
removes everything it ever wrote (apart from the mod inside the Portal 2 folder: use REMOVE VR MOD first).
If that folder isn't writable (Program Files, a read-only share...) it falls back to %APPDATA%. Running from source
(development) always uses the per-user folder.
"""
from __future__ import annotations

import os
import sys
from pathlib import Path

DATA_DIR_NAME = "Portal2VRLauncher"


def app_dir() -> Path:
    if getattr(sys, "frozen", False):
        return Path(sys.executable).resolve().parent
    return Path(__file__).resolve().parent.parent


def resource_dir() -> Path:
    meipass = getattr(sys, "_MEIPASS", None)
    return Path(meipass) if meipass else app_dir()


def _writable(folder: Path) -> bool:
    try:
        folder.mkdir(parents=True, exist_ok=True)
        probe = folder / ".write_test"
        probe.write_text("x")
        probe.unlink()
        return True
    except OSError:
        return False


def data_dir() -> Path:
    override = os.environ.get("P2VR_DATA_DIR")
    if override:
        base = Path(override)
    elif getattr(sys, "frozen", False) and _writable(app_dir() / "data"):
        base = app_dir() / "data"
    elif os.name == "nt":
        root = os.environ.get("APPDATA") or str(Path.home() / "AppData" / "Roaming")
        base = Path(root) / DATA_DIR_NAME
    else:
        root = os.environ.get("XDG_CONFIG_HOME") or str(Path.home() / ".config")
        base = Path(root) / DATA_DIR_NAME
    base.mkdir(parents=True, exist_ok=True)
    return base


def bundled_mod_dir() -> Path:
    """Mod files shipped next to the launcher."""
    # next to the exe, in the PyInstaller bundle, or - in the repository - the shared modfiles/ folder beside launcher/
    for candidate in (app_dir() / "modfiles", resource_dir() / "modfiles", app_dir().parent / "modfiles"):
        if candidate.is_dir():
            return candidate
    return app_dir() / "modfiles"


def downloaded_mod_dir() -> Path:
    """Mod files fetched by 'Update mod files' (always writable)."""
    return data_dir() / "modfiles"


def resource(*parts: str) -> Path:
    """Locate a bundled resource (icon, fonts...), checking app dir then bundle."""
    for root in (resource_dir(), app_dir(), app_dir().parent):
        p = root.joinpath(*parts)
        if p.exists():
            return p
    return resource_dir().joinpath(*parts)
