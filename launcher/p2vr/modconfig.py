# Portal 2 VR Complete. Copyright (C) 2026 EPOS05
# SPDX-License-Identifier: GPL-3.0-only
"""Read/write the mod's VR/config.txt without destroying comments, ordering or line endings.

The file is plain ``Key=value  # comment`` lines. We edit values in place, so anything
we don't know about (new options in a future mod version, user comments) survives.
"""
from __future__ import annotations

import re
from dataclasses import dataclass
from pathlib import Path
from typing import Dict, List, Optional, Tuple, Union

from .fsutil import atomic_write_text

_LINE = re.compile(
    r"^(?P<indent>[ \t]*)(?P<key>[A-Za-z0-9_]+)(?P<eq>[ \t]*=[ \t]*)"
    r"(?P<value>[^#\r\n]*?)(?P<pad>[ \t]*)(?P<comment>#[^\r\n]*)?(?P<nl>\r?\n)?$"
)


@dataclass(frozen=True)
class Option:
    key: str
    label: str
    kind: str                        # "float" | "int" | "bool" | "choice"
    default: Union[float, int, bool]
    group: str = "General"
    help: str = ""
    min: float = 0.0
    max: float = 1.0
    step: float = 0.1
    choices: Tuple[Tuple[int, str], ...] = ()
    advanced: bool = False
    vr_panel: bool = False           # show in the in-VR panel
    unit: str = ""
    vr_step: float = 0.0             # coarser step for laser-pointer use (0 = same as `step`)


OPTIONS: Tuple[Option, ...] = (
    Option("SnapTurning", "Snap turning", "bool", True, "Movement",
           "Turn in fixed steps instead of smoothly (more comfortable for many people).", vr_panel=True),
    Option("SnapTurnAngle", "Snap turn angle", "float", 45.0, "Movement",
           "Degrees per snap turn.", 15, 90, 5, vr_panel=True, unit="\u00b0"),
    Option("TurnSpeed", "Smooth turn speed", "float", 0.15, "Movement",
           "How fast the view rotates with smooth turning.", 0.02, 1.0, 0.01, vr_panel=True, vr_step=0.05),
    Option("LeftHanded", "Left-handed", "bool", False, "Movement",
           "Portal gun in the left hand.", vr_panel=True),
    Option("6DOF", "Room-scale (6DOF)", "bool", True, "Movement",
           "Track head position, not only rotation.", vr_panel=True),
    Option("HapticStrength", "Vibration", "float", 1.0, "Movement",
           "How strongly the controllers vibrate. 0 is off.", 0, 1, 0.1, vr_panel=True),
    Option("HeldObjectGap", "Held object distance", "float", 20.0, "Movement",
           "How far from your hand carried objects sit.", -12, 40, 2, vr_panel=True),
    Option("PhysicalCrouch", "Physical crouch", "bool", True, "Movement",
           "Duck in real life to duck in the game.", vr_panel=True),
    Option("FastSubmit", "Fast frames", "bool", True, "Visuals",
           "Higher frame rate. Turn off if the picture glitches.", vr_panel=True),
    Option("AimMode", "Aim indicator", "choice", 2, "Visuals",
           "How the portal gun shows where it points.",
           choices=((0, "None"), (1, "Crosshair (buggy)"), (2, "Laser beam")), vr_panel=True),
    Option("AntiAliasing", "Anti-aliasing (MSAA)", "choice", 0, "Visuals",
           "Higher = smoother edges but slower. Takes effect the next time the game starts.",
           choices=((0, "Off"), (2, "2x"), (4, "4x"), (8, "8x")), vr_panel=True),
    Option("IPDScale", "IPD scale", "float", 1.0, "Visuals",
           "Scales the distance between your eyes. 1.0 = your real IPD.", 0.5, 1.5, 0.05, vr_panel=True),
    Option("VRScale", "World scale", "float", 43.2, "Visuals",
           "Real-world units to Source units. Bigger = you feel smaller.", 20, 80, 0.5, vr_panel=True, vr_step=1.0),
    Option("RenderWindow", "Render desktop window", "bool", False, "Visuals",
           "Renders the game a third time for the desktop window. Costs performance.", vr_panel=True),
    Option("ViewmodelPosCustomOffsetX", "Gun offset X", "float", 0.0, "Portal gun offset",
           "Fine-tune where the portal gun sits in your hand.", -10, 10, 0.1, advanced=True),
    Option("ViewmodelPosCustomOffsetY", "Gun offset Y", "float", 0.0, "Portal gun offset", "", -10, 10, 0.1, advanced=True),
    Option("ViewmodelPosCustomOffsetZ", "Gun offset Z", "float", 0.0, "Portal gun offset", "", -10, 10, 0.1, advanced=True),
    Option("ViewmodelAngCustomOffsetX", "Gun angle X", "float", 0.0, "Portal gun offset",
           "Rotation offset in degrees.", -180, 180, 1, advanced=True),
    Option("ViewmodelAngCustomOffsetY", "Gun angle Y", "float", 0.0, "Portal gun offset", "", -180, 180, 1, advanced=True),
    Option("ViewmodelAngCustomOffsetZ", "Gun angle Z", "float", 0.0, "Portal gun offset", "", -180, 180, 1, advanced=True),
)
OPTION_BY_KEY: Dict[str, Option] = {o.key: o for o in OPTIONS}


def format_number(value: float) -> str:
    """43.2 -> '43.2', 1 -> '1.0' (matches the style of the shipped config.txt)."""
    return repr(round(float(value), 4))


def coerce(option: Option, value) -> Union[float, int, bool]:
    """Clamp / convert a UI value into something valid for `option`."""
    if option.kind == "bool":
        if isinstance(value, str):
            return value.strip().lower() in ("1", "true", "yes", "on")
        return bool(value)
    if option.kind == "choice":
        allowed = [c[0] for c in option.choices]
        try:
            iv = int(float(value))
        except (TypeError, ValueError):
            return option.default
        return iv if iv in allowed else option.default
    try:
        fv = float(value)
    except (TypeError, ValueError):
        return option.default
    fv = max(option.min, min(option.max, fv))
    if option.kind == "int":
        return int(round(fv))
    return round(fv, 4)


class ConfigFile:
    """In-memory, comment-preserving view of a config.txt."""

    def __init__(self, text: str = "") -> None:
        self.lines: List[str] = text.splitlines(keepends=True)
        self.newline = "\r\n" if "\r\n" in text else "\n"
        self._reindex()

    # -- io ---------------------------------------------------------------
    @classmethod
    def load(cls, path: Union[str, Path]) -> "ConfigFile":
        raw = Path(path).read_bytes().decode("utf-8-sig", errors="replace")
        return cls(raw)

    def text(self) -> str:
        return "".join(self.lines)

    def save(self, path: Union[str, Path]) -> None:
        atomic_write_text(path, self.text())

    # -- raw access -------------------------------------------------------
    def _reindex(self) -> None:
        self._index: Dict[str, int] = {}
        for i, line in enumerate(self.lines):
            m = _LINE.match(line)
            if m:
                self._index.setdefault(m.group("key"), i)

    def keys(self) -> List[str]:
        return list(self._index)

    def has(self, key: str) -> bool:
        return key in self._index

    def get_raw(self, key: str) -> Optional[str]:
        i = self._index.get(key)
        if i is None:
            return None
        return _LINE.match(self.lines[i]).group("value").strip()  # type: ignore[union-attr]

    def set_raw(self, key: str, value: str) -> None:
        i = self._index.get(key)
        if i is None:
            if self.lines and not self.lines[-1].endswith(("\n", "\r")):
                self.lines[-1] += self.newline
            self.lines.append(f"{key}={value}{self.newline}")
            self._reindex()
            return
        m = _LINE.match(self.lines[i])
        assert m is not None
        tail = f"{m.group('pad')}{m.group('comment')}" if m.group("comment") else ""
        self.lines[i] = f"{m.group('indent')}{key}{m.group('eq')}{value}{tail}{m.group('nl') or ''}"

    # -- typed access -----------------------------------------------------
    def get(self, option: Option):
        raw = self.get_raw(option.key)
        if raw is None or raw == "":
            return option.default
        if option.kind == "bool":
            return raw.strip().lower() in ("1", "true", "yes", "on")
        return coerce(option, raw)

    def set(self, option: Option, value) -> None:
        value = coerce(option, value)
        existing = (self.get_raw(option.key) or "").strip().lower()
        if option.kind == "bool":
            numeric_style = existing in ("0", "1")
            text = ("1" if value else "0") if numeric_style else ("true" if value else "false")
        elif option.kind == "float":
            text = format_number(value)
        else:
            text = str(int(value))
        self.set_raw(option.key, text)

    def values(self) -> Dict[str, Union[float, int, bool]]:
        return {o.key: self.get(o) for o in OPTIONS}

    # -- merging ----------------------------------------------------------
    def merge_missing(self, defaults: "ConfigFile") -> List[str]:
        """Append keys present in `defaults` but absent here. Existing user values are never touched."""
        added: List[str] = []
        for key in defaults.keys():
            if not self.has(key):
                line = defaults.lines[defaults._index[key]]
                if self.lines and not self.lines[-1].endswith(("\n", "\r")):
                    self.lines[-1] += self.newline
                if not line.endswith(("\n", "\r")):
                    line += self.newline
                self.lines.append(line)
                self._reindex()
                added.append(key)
        return added
