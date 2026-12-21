# Portal 2 VR Launcher. Copyright (C) 2026 EPOS05
# SPDX-License-Identifier: GPL-3.0-only
"""Find Steam and the Portal 2 install folder, so users don't have to browse for it."""
from __future__ import annotations

import logging
import os
from pathlib import Path
from typing import List, Optional

from .vdf import parse_vdf

log = logging.getLogger("p2vr.steam")

PORTAL2_APPID = "620"
STEAMVR_APPID = "250820"


def find_steam_root() -> Optional[Path]:
    candidates: List[Path] = []
    if os.name == "nt":
        try:
            import winreg  # type: ignore

            for hive, sub, val in (
                (winreg.HKEY_CURRENT_USER, r"Software\Valve\Steam", "SteamPath"),
                (winreg.HKEY_LOCAL_MACHINE, r"SOFTWARE\WOW6432Node\Valve\Steam", "InstallPath"),
                (winreg.HKEY_LOCAL_MACHINE, r"SOFTWARE\Valve\Steam", "InstallPath"),
            ):
                try:
                    with winreg.OpenKey(hive, sub) as key:
                        candidates.append(Path(winreg.QueryValueEx(key, val)[0]))
                except OSError:
                    continue
        except ImportError:
            pass
        for env in ("ProgramFiles(x86)", "ProgramFiles"):
            if os.environ.get(env):
                candidates.append(Path(os.environ[env]) / "Steam")
    else:  # handy for development / testing on Linux
        home = Path.home()
        candidates += [home / ".steam" / "steam", home / ".local" / "share" / "Steam"]
    for c in candidates:
        if (c / "steamapps").is_dir():
            return c
    return None


def library_folders(steam_root: Path) -> List[Path]:
    """All Steam library folders, including the main one. Handles old and new libraryfolders.vdf formats."""
    libs: List[Path] = [steam_root]
    vdf = steam_root / "steamapps" / "libraryfolders.vdf"
    if vdf.is_file():
        try:
            root = parse_vdf(vdf.read_text(encoding="utf-8", errors="replace"))
            folders = root.get("libraryfolders") or root.get("LibraryFolders") or {}
            if isinstance(folders, dict):
                for key, val in folders.items():
                    if isinstance(val, dict) and isinstance(val.get("path"), str):
                        libs.append(Path(val["path"]))          # new format
                    elif isinstance(val, str) and key.isdigit():
                        libs.append(Path(val))                  # old format: "1" "D:\\Games"
        except Exception as exc:
            log.warning("Could not parse %s: %s", vdf, exc)
    seen, unique = set(), []
    for p in libs:
        k = os.path.normcase(str(p))
        if k not in seen:
            seen.add(k)
            unique.append(p)
    return unique


def is_portal2_dir(path: os.PathLike | str) -> bool:
    p = Path(path)
    return p.is_dir() and (p / "portal2.exe").is_file() and (p / "portal2").is_dir()


def normalize_game_dir(path: os.PathLike | str) -> Optional[Path]:
    """Accept the Portal 2 root or one of its common sub-folders and return the root (or None)."""
    p = Path(path)
    for candidate in (p, p.parent, p.parent.parent):
        if is_portal2_dir(candidate):
            return candidate
    return None


def find_portal2() -> Optional[Path]:
    root = find_steam_root()
    if not root:
        return None
    for lib in library_folders(root):
        manifest = lib / "steamapps" / f"appmanifest_{PORTAL2_APPID}.acf"
        install_dir = "Portal 2"
        if manifest.is_file():
            try:
                state = parse_vdf(manifest.read_text(encoding="utf-8", errors="replace")).get("AppState", {})
                if isinstance(state, dict) and isinstance(state.get("installdir"), str):
                    install_dir = state["installdir"]
            except Exception:
                pass
        game = lib / "steamapps" / "common" / install_dir
        if is_portal2_dir(game):
            return game
    return None
