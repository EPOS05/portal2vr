# Portal 2 VR Complete. Copyright (C) 2026 EPOS05
# SPDX-License-Identifier: GPL-3.0-only
"""Launcher settings: tolerant loading and atomic saving."""
from __future__ import annotations

import json
import logging
import shutil
import threading
from dataclasses import asdict, dataclass, fields
from pathlib import Path
from typing import Optional, Tuple

from . import paths
from .fsutil import atomic_write_text

log = logging.getLogger("p2vr.settings")

DEFAULT_LAUNCH_OPTIONS = (
    "-insecure -window -novid +mat_motion_blur_percent_of_screen_max 0 +mat_queue_mode 0 "
    "+mat_vsync 0 +mat_antialias 0 +mat_grain_scale_override 0 -width 1280 -height 720"
)

LAUNCH_MODES = ("exe", "steam")


@dataclass
class Settings:
    portal2_path: str = ""
    launch_options: str = DEFAULT_LAUNCH_OPTIONS
    launch_mode: str = "exe"            # "exe": start portal2.exe directly, "steam": via steam:// URL
    include_prereleases: bool = True    # the VR mod is still in preview, so default to yes
    check_updates_on_start: bool = True
    keep_vr_settings: bool = True       # uninstall keeps config.txt so a reinstall restores it

    # ---- persistence -------------------------------------------------------
    _lock = threading.RLock()

    @staticmethod
    def file_path() -> Path:
        return paths.data_dir() / "settings.json"

    @classmethod
    def load(cls) -> Tuple["Settings", Optional[str]]:
        """Return (settings, warning). Never raises; a corrupt file is backed up, not silently wiped."""
        path = cls.file_path()
        warning: Optional[str] = None
        data: dict = {}
        if path.exists():
            try:
                data = json.loads(path.read_text(encoding="utf-8"))
                if not isinstance(data, dict):
                    raise ValueError("settings root is not an object")
            except Exception as exc:  # corrupt file
                backup = path.with_suffix(".json.bad")
                try:
                    shutil.copy2(path, backup)
                except OSError:
                    pass
                warning = f"settings.json was unreadable ({exc}); defaults restored, old file kept as {backup.name}"
                data = {}

        known = {f.name for f in fields(cls)}
        clean = {k: v for k, v in data.items() if k in known}
        s = cls()
        for key, value in clean.items():
            default = getattr(s, key)
            if isinstance(default, bool) and not isinstance(value, bool):
                continue
            if isinstance(default, str) and not isinstance(value, str):
                continue
            setattr(s, key, value)
        if s.launch_mode not in LAUNCH_MODES:
            s.launch_mode = "exe"
        if not s.launch_options.strip():
            s.launch_options = DEFAULT_LAUNCH_OPTIONS
        return s, warning

    def save(self) -> None:
        with self._lock:
            try:
                atomic_write_text(self.file_path(), json.dumps(asdict(self), indent=4))
            except OSError as exc:
                log.error("Could not save settings: %s", exc)
