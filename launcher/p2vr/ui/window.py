# Portal 2 VR Complete. Copyright (C) 2026 EPOS05
# SPDX-License-Identifier: GPL-3.0-only
"""The launcher window, drawn the way Portal 2 draws its own menus.

Everything you see in the top part (header, title tab, option rows, grey buttons) is painted on one Tk canvas,
so it can have what plain Tk widgets can't: the faint grid, the shaded panel edges, the dark bar under the row you
point at, and the little arrows next to a value. Plain Tk; only the turn between screens (tiles.py) uses Pillow.

All logic lives in LauncherCore; this file only shows its state and forwards clicks.
"""
from __future__ import annotations

import ctypes
import math
import os
import time
import tkinter as tk
from dataclasses import dataclass, field
from pathlib import Path
from tkinter import filedialog, font as tkfont, messagebox
from typing import Callable, Dict, List, Optional, Tuple

from .. import GITHUB_URL, __version__, paths
from ..core import LauncherCore
from ..installer import ModState
from ..procs import open_folder, open_url
from ..settings import DEFAULT_LAUNCH_OPTIONS, Settings
from ..updater import LAUNCHER_TAG_PREFIX
from .textline import TextLine
from .tiles import TileWipe

try:
    from PIL import Image, ImageTk
    from . import raster
except ImportError:                 # no Pillow: Tk draws the text, and screens change without a turn
    raster = None

# ------------------------------------------------------------------ the game's look
BG = "#14181d"            # behind everything, like the dark scene behind the game's menus
PANEL = "#dedfe0"         # the light panel
GRID = "#d2d3d4"          # its faint grid
INK = "#222426"
INK_DIM = "#787c80"
BAR = "#3a3a3b"           # the dark bar under the hovered row
BAR_HOT = "#4a4b4c"
WHITE = "#fafafa"
TEXT = "#eef0f2"
MUTED = "#8b9197"
TEAL = "#2aa3c8"          # the blue of the figure in the Portal 2 logo
GREEN = "#2e9e62"
AMBER = "#d99a1c"
RED = "#d6453a"
GREY = "#9a9ea2"

POLL_MS = 250
MARQUEE_MS = 110       # speed of long values scrolling while pointed at


def _load_fonts() -> str:
    """The game's menu font look (Barlow Condensed, bundled, OFL). Falls back to the system font."""
    fallback = "Segoe UI" if os.name == "nt" else "DejaVu Sans"
    if os.name != "nt":
        return "Barlow Condensed"             # used if the user installed it; Tk falls back by itself otherwise
    try:
        gdi = ctypes.windll.gdi32                                    # type: ignore[attr-defined]
        added = 0
        for name in ("Regular", "Bold"):
            f = paths.resource("assets", "fonts", f"BarlowCondensed-{name}.ttf")
            if f.is_file():
                added += gdi.AddFontResourceExW(str(f), 0x10, 0)      # FR_PRIVATE: only for this process
        return "Barlow Condensed" if added else fallback
    except Exception:
        return fallback


FONT = _load_fonts()


def enable_dpi_awareness() -> None:
    """Without this Windows bitmap-scales the window on 125%+ displays, which looks blurry."""
    if os.name != "nt":
        return
    try:
        ctypes.windll.shcore.SetProcessDpiAwareness(1)          # type: ignore[attr-defined]
    except Exception:
        try:
            ctypes.windll.user32.SetProcessDPIAware()           # type: ignore[attr-defined]
        except Exception:
            pass


def mix(a: str, b: str, t: float) -> str:
    t = max(0.0, min(1.0, t))
    ca = [int(a[i:i + 2], 16) for i in (1, 3, 5)]
    cb = [int(b[i:i + 2], 16) for i in (1, 3, 5)]
    return "#%02x%02x%02x" % tuple(round(x + (y - x) * t) for x, y in zip(ca, cb))


# ------------------------------------------------------------------ the plate
def plate_ppm(w: int, h: int, tab_w: int, tab_h: int, depth: float, grid: int) -> bytes:
    """The dialog plate of the game's menus as a PPM picture: a title tab and body in one piece, light in the middle,
    shading softly towards its outline, with a faint grid. Rows that look alike are worked out once."""
    def keep(away: float, strength: float = 0.4) -> float:        # what an edge `away` pixels off leaves of the light
        s = 1.0 - away / depth
        return 1.0 - strength * s * s if s > 0 else 1.0

    def grey(v: int) -> bytes:
        return bytes((v, v + 1, v + 2))

    across = [keep(x + 0.5) * keep(w - x - 0.5) for x in range(w)]
    outside, rim = bytes.fromhex(BG[1:]), bytes.fromhex("767778")
    cache: Dict[Tuple[int, bool], bytes] = {}
    out = [b"P6 %d %d 255\n" % (w, h)]
    for y in range(h):
        line_y = y % grid == grid - 1
        near = y < max(tab_h + depth, depth) or y > h - depth - 1
        key = (y if near else -1, line_y)
        if key not in cache:
            py, down = y + 0.5, keep(h - y - 0.5)
            row = bytearray()
            for x in range(w):
                px = x + 0.5
                if y < tab_h and x >= tab_w:
                    row += outside
                    continue
                if x < 2 or x >= w - 2 or y >= h - 2 or (y < 2) or (y < tab_h and x >= tab_w - 2) \
                        or (tab_h <= y < tab_h + 2 and x >= tab_w):
                    row += rim
                    continue
                top = math.hypot(max(0.0, px - tab_w), py)                  # distances change smoothly, so the
                step = min(math.hypot(px - tab_w, max(0.0, py - tab_h)),    # shading has no seam at the tab
                           math.hypot(max(0.0, tab_w - px), py - tab_h))
                light = across[x] * down * keep(top) * keep(step, 0.18)
                v = max(132, round(8 + 211 * light)) - (11 if line_y or x % grid == grid - 1 else 0)
                row += grey(v)
            cache[key] = bytes(row)
        out.append(cache[key])
    return b"".join(out)


_PLATES: Dict[Tuple[int, int, int, int, int, int], bytes] = {}      # shared by every window and dialog


def info_icon_ppm(size: int, under: str = "#d9dadb") -> bytes:
    """The blue "i" badge of the game's question dialogs, with smooth edges (Tk draws ovals jagged)."""
    def rgb(c: str) -> Tuple[int, int, int]:
        return int(c[1:3], 16), int(c[3:5], 16), int(c[5:7], 16)

    plate, rim, disc, ink = rgb(under), rgb("#cfeaf5"), rgb("#86bfdc"), rgb("#14181d")

    def sample(x: float, y: float) -> Tuple[int, int, int]:          # x, y in 0..1
        r = math.hypot(x - 0.5, y - 0.5)
        if r > 0.5:
            return plate
        if math.hypot(x - 0.5, y - 0.25) <= 0.085 or (0.425 <= x <= 0.575 and 0.40 <= y <= 0.81):
            return ink
        return rim if r > 0.46 else disc

    out = bytearray(b"P6 %d %d 255\n" % (size, size))
    for y in range(size):
        for x in range(size):
            hits = [sample((x + i / 4 + 0.125) / size, (y + j / 4 + 0.125) / size) for i in range(4) for j in range(4)]
            out += bytes(sum(h[k] for h in hits) // len(hits) for k in range(3))
    return bytes(out)


# ------------------------------------------------------------------ the menu canvas
@dataclass
class MenuRow:
    label: str
    kind: str = "info"                 # info | toggle | play | entry | message
    value: str = ""
    dot: Optional[str] = None          # coloured square before the value (status)
    on: Optional[bool] = None          # toggle: current value, None = not available
    enabled: bool = True
    click: Optional[Callable[[], None]] = None
    buttons: List[Tuple[str, Callable[[], None], bool]] = field(default_factory=list)   # small grey buttons at the right
    sub: str = ""                      # entry: a line of help under the label
    widget: Optional[tk.Widget] = None  # entry: the widget placed in the row


@dataclass
class MenuButton:
    text: str
    command: Callable[[], None]
    enabled: bool = True
    primary: bool = False


class PictureCanvas(tk.Canvas):
    """A canvas that shows its text as pictures (see raster.text_picture)."""

    def __init__(self, parent: tk.Misc, **options) -> None:
        super().__init__(parent, **options)
        self.pictures: Dict[str, object] = {}       # Tk picture name -> what it was made from, for raster.py
        self._texts: Dict[tuple, tuple] = {}

    def create_text(self, x, y, text="", font=None, fill="black", anchor="center", width=0, tags=()):
        if raster is None or not text:
            return super().create_text(x, y, text=text, font=font, fill=fill, anchor=anchor, width=width, tags=tags)
        key = (text, str(font), fill, int(width))
        if key not in self._texts:
            img, wide, high = raster.text_picture(self, text, font, fill, int(width))
            photo = ImageTk.PhotoImage(img, master=self)
            self.pictures[str(photo)] = img
            self._texts[key] = (photo, wide, high)
        photo, wide, high = self._texts[key]
        left = x if "w" in anchor else x - wide if anchor.endswith("e") else x - wide // 2
        top = y if anchor.startswith("n") else y - high if anchor.startswith("s") else y - high // 2
        return self.create_image(left - raster.PAD, top - raster.PAD, image=photo, anchor="nw", tags=tags)


class TextBox(PictureCanvas):
    """The one-line text box. It draws its text the way everything else here does: a Tk Entry draws letters a little
    differently from the pictures the tile turn is made of, so its text shifted when a turn started or ended."""

    EDGE = 6        # from the border to the text
    BLINK_MS = 530

    def __init__(self, parent: tk.Misc, spec, text: str = "") -> None:
        super().__init__(parent, width=10, height=10, bg="#ffffff", highlightthickness=0, bd=0, cursor="xterm",
                         takefocus=1)
        self.spec = spec
        self.font = tkfont.Font(self, font=spec)
        self.line = TextLine(text)
        self._scroll = 0
        self._focused = self._caret = False
        self._blink: Optional[str] = None
        self.bind("<KeyPress>", self._key)
        for keys, action in (("a", self._all), ("c", self._copy), ("x", self._cut), ("v", self._paste)):
            self.bind(f"<Control-{keys}>", action)
            self.bind(f"<Control-{keys.upper()}>", action)          # with Caps Lock on
        self.bind("<ButtonPress-1>", lambda e: self._point(e.x, False))
        self.bind("<Shift-ButtonPress-1>", lambda e: self._point(e.x, True))
        self.bind("<B1-Motion>", lambda e: self._point(e.x, True))
        self.bind("<Double-Button-1>", self._word_at)
        self.bind("<FocusIn>", lambda e: self._focus_changed(True))
        self.bind("<FocusOut>", lambda e: self._focus_changed(False))
        self.bind("<Configure>", lambda e: self._redraw())
        self.bind("<Destroy>", lambda e: self._stop_blinking())

    def get(self) -> str:
        return self.line.text

    def set(self, text: str) -> None:
        self.line.set(text)
        self._redraw()

    def _wide(self, text: str) -> int:
        if raster is None:
            return self.font.measure(text)
        return int(round(raster.text_width(self, text, self.spec)))

    def _redraw(self) -> None:
        width, height = self.winfo_width(), self.winfo_height()
        self.delete("all")
        self._texts.clear()
        self.pictures.clear()
        if width < 2:
            return                          # not placed yet: <Configure> draws it
        room = width - 2 * self.EDGE
        caret = self._wide(self.line.text[:self.line.cursor])
        if not self._focused:
            self._scroll = 0                # at rest the text shows from its start
        else:
            self._scroll = max(min(self._scroll, caret), caret - room)
            self._scroll = max(0, min(self._scroll, self._wide(self.line.text) - room))
        left = self.EDGE - self._scroll
        tall = self.font.metrics("linespace")
        top = (height - tall) // 2
        a, b = self.line.selection()
        if self._focused and a != b:
            self.create_rectangle(left + self._wide(self.line.text[:a]), top, left + self._wide(self.line.text[:b]),
                                  top + tall, fill="#a9dcec", outline="")
        self.create_text(left, height // 2, text=self.line.text, font=self.spec, fill=INK, anchor="w")
        if self._focused:
            if self._caret:
                self.create_rectangle(left + caret, top + 2, left + caret + 2, top + tall - 2, fill=INK, outline="")
            self.create_rectangle(0, 0, width - 1, height - 1, outline=TEAL, width=1, fill="")

    # ------------------------------------------------------------ focus
    def _stop_blinking(self) -> None:
        if self._blink is not None:
            self.after_cancel(self._blink)
            self._blink = None

    def _focus_changed(self, on: bool) -> None:
        self._stop_blinking()
        self._focused = self._caret = on
        if on:
            self._blink = self.after(self.BLINK_MS, self._tick)
        self._redraw()

    def _tick(self) -> None:
        self._caret = not self._caret
        self._redraw()
        self._blink = self.after(self.BLINK_MS, self._tick)

    # ------------------------------------------------------------ keyboard and mouse
    def _changed(self) -> str:
        self._caret = True
        self._redraw()
        return "break"

    def _key(self, e: tk.Event) -> Optional[str]:
        if self.line.key(e.keysym, e.char, bool(e.state & 0x4), bool(e.state & 0x1)):
            return self._changed()
        return None

    def _at(self, x: int) -> int:
        target = x - self.EDGE + self._scroll
        return min(range(len(self.line.text) + 1), key=lambda i: abs(self._wide(self.line.text[:i]) - target))

    def _point(self, x: int, select: bool) -> str:
        i = self._at(x)                     # before focusing, which may scroll
        self.focus_set()
        self.line.move(i, select)
        return self._changed()

    def _word_at(self, e: tk.Event) -> str:
        i, text = self._at(e.x), self.line.text
        start = text.rfind(" ", 0, i) + 1
        end = text.find(" ", i)
        self.line.move(start)
        self.line.move(len(text) if end < 0 else end, True)
        return self._changed()

    def _copy(self, _event=None) -> str:
        if self.line.selected():
            self.clipboard_clear()
            self.clipboard_append(self.line.selected())
        return "break"

    def _cut(self, _event=None) -> str:
        if self.line.selected():
            self._copy()
            self.line.insert("")
        return self._changed()

    def _paste(self, _event=None) -> str:
        try:
            self.line.insert(self.clipboard_get())
        except tk.TclError:
            pass                            # nothing on the clipboard
        return self._changed()

    def _all(self, _event=None) -> str:
        self.line.select_all()
        return self._changed()


class Caption(PictureCanvas):
    """A few lines of left-aligned text on the background, in place of a Label."""

    def __init__(self, parent: tk.Misc, width: int, text: str, spec, fill: str, lines: int = 0) -> None:
        super().__init__(parent, width=width, height=1, bg=BG, highlightthickness=0, bd=0)
        self.wrap, self.spec, self.fill, self.lines = width, spec, fill, lines
        self.text: Optional[str] = None
        self.show(text)

    def show(self, text: str) -> None:
        if text == self.text:
            return
        self.text = text
        self.delete("all")
        item = self.create_text(0, 0, text=text, font=self.spec, fill=self.fill, anchor="nw", width=self.wrap)
        if self.lines:                              # a fixed height, so nothing below jumps around
            height = self.lines * tkfont.Font(self, font=self.spec).metrics("linespace") + 4
        else:
            box = self.bbox(item)
            height = box[3] - (raster.PAD if raster else 0) if box else 1
        self.configure(height=height)


class LogView(PictureCanvas):
    """The last few log lines. A right click copies the whole log."""

    ROWS = 5

    def __init__(self, parent: tk.Misc, width: int, spec) -> None:
        super().__init__(parent, width=width, height=1, bg=BG, highlightthickness=0, bd=0)
        self.wrap, self.spec = width, spec
        self.font = tkfont.Font(self, font=spec)
        self.line = self.font.metrics("linespace")
        self.configure(height=self.ROWS * self.line)
        self.plain = ""
        self.bind("<Button-3>", lambda e: self.copy())

    def copy(self) -> None:
        self.clipboard_clear()
        self.clipboard_append(self.plain)

    def show(self, lines: List[Tuple[str, str]]) -> None:
        """(text, colour), oldest first."""
        self.plain = "\n".join(text for text, _ in lines)
        rows: List[Tuple[str, str]] = []
        for text, colour in lines[-self.ROWS:]:
            part = ""
            for word in text.split(" "):
                longer = f"{part} {word}" if part else word
                if part and self.font.measure(longer) > self.wrap:
                    rows.append((part, colour))
                    part = word
                else:
                    part = longer
            rows.append((part, colour))
        self.delete("all")
        self._texts.clear()
        self.pictures.clear()
        for i, (text, colour) in enumerate(rows[-self.ROWS:]):
            self.create_text(0, i * self.line, text=text, font=self.spec, fill=colour, anchor="nw")


class GameMenu(PictureCanvas):
    """Header + title tab + option rows + grey buttons, all painted like Portal 2's own menu.

    Two rules keep it calm and clickable:
    * Every row and button is its own group of canvas items. Pointing at something or pressing it repaints only that
      group, never the whole canvas (a full repaint flickers on Windows and made the Advanced dialog's entry flash).
    * Hit keys only depend on positions ("row", 2) / ("btn", line, index), never on objects that are rebuilt on every
      status refresh. Otherwise a refresh landing between press and release made the click vanish.
    """

    def __init__(self, parent: tk.Misc, width: int, scale: float, title: str,
                 header: Optional[Callable[["GameMenu", int], int]] = None) -> None:
        super().__init__(parent, width=width, height=10, bg=BG, highlightthickness=0, bd=0)
        self.S = scale
        self.W = width
        self.title = title
        self.header = header
        self.header_state: object = None              # a change here repaints the header
        self.rows: List[MenuRow] = []
        self.button_rows: List[List[MenuButton]] = []
        self._hits: List[Tuple[Tuple, Tuple[int, int, int, int]]] = []
        self._geo: Dict[int, Tuple[int, int]] = {}                  # row index -> (top, height)
        self._bspec: Dict[Tuple, Tuple[int, int, int, int]] = {}    # button key -> (x, y, w, h)
        self._value_right: Dict[int, int] = {}
        self._x0 = self._x1 = self._pad = 0
        self._hot: Optional[Tuple] = None
        self._mq_row: Optional[int] = None      # row under the pointer (info rows too): long values scroll while pointed at
        self._mq_ticks = 0
        self._mq_job = None
        self._down: Optional[Tuple] = None
        self._struct: object = None
        self._plates: Dict[Tuple[int, int, int, int], tk.PhotoImage] = {}
        self._icon: Optional[tk.PhotoImage] = None
        self._rsig: List[object] = []
        self._bsig: Dict[Tuple, object] = {}
        self._height = 0
        self.plate_box: Tuple[int, int, int, int] = (0, 0, 0, 0)      # where the plate (with its tab) is
        self.dialog_box: Tuple[int, int, int, int] = (0, 0, 0, 0)     # the plate and the buttons under it

        px = self.px
        self.f_row = tkfont.Font(family=FONT, size=-px(25))
        self.f_bold = tkfont.Font(family=FONT, size=-px(25), weight="bold")
        self.f_title = tkfont.Font(family=FONT, size=-px(42), weight="bold")
        self.f_play = tkfont.Font(family=FONT, size=-px(34), weight="bold")
        self.f_btn = tkfont.Font(family=FONT, size=-px(21), weight="bold")
        self.f_small = tkfont.Font(family=FONT, size=-px(19))

        self.bind("<Motion>", self._motion)
        self.bind("<Leave>", lambda e: (self._set_hot(None), self._set_marquee_row(None)))
        self.bind("<ButtonPress-1>", self._press)
        self.bind("<ButtonRelease-1>", self._release)

    def px(self, v: float) -> int:
        return int(round(v * self.S))

    @staticmethod
    def _tag(key: Tuple) -> str:
        return "e_" + "_".join(str(k) for k in key)

    # ------------------------------------------------------------ state
    def set(self, rows: List[MenuRow], button_rows: List[List[MenuButton]]) -> None:
        self.rows, self.button_rows = rows, button_rows
        struct = (self.header_state, tuple((r.kind, id(r.widget) if r.widget else 0, tuple(b[0] for b in r.buttons)) for r in rows),
                  tuple(tuple((b.text, b.primary) for b in br) for br in button_rows))
        rsig = [(r.label, r.value, r.dot, r.on, r.enabled, r.sub, r.click is not None, tuple(b[2] for b in r.buttons))
                for r in rows]
        bsig = {("btn", li, k): b.enabled for li, br in enumerate(button_rows) for k, b in enumerate(br)}

        if struct != self._struct:
            self._struct, self._rsig, self._bsig = struct, rsig, bsig
            self._draw()
            return
        # same layout: repaint only what changed
        for i, sg in enumerate(rsig):
            if sg != self._rsig[i]:
                self._paint_row(i)
        for key, sg in bsig.items():
            if sg != self._bsig.get(key):
                self._paint_button(key)
        self._rsig, self._bsig = rsig, bsig

    def fit(self, text: str, fnt: tkfont.Font, max_w: int) -> str:
        """Shortens the middle of `text` with ... until it fits."""
        if fnt.measure(text) <= max_w or len(text) < 8:
            return text
        keep = len(text)
        while keep > 6 and fnt.measure(text[:keep // 3] + "..." + text[-(keep - keep // 3):]) > max_w:
            keep -= 1
        return text[:keep // 3] + "..." + text[-(keep - keep // 3):]

    # what a key does right now (looked up live, so a refresh never leaves a stale callback behind)
    def _cmd(self, key: Tuple) -> Optional[Callable[[], None]]:
        try:
            if key[0] == "row":
                r = self.rows[key[1]]
                return r.click if (r.click is not None and r.enabled and r.kind != "info") else None
            if key[0] == "rowbtn":
                _, cmd, en = self.rows[key[1]].buttons[key[2]]
                return cmd if en else None
            if key[0] == "btn":
                b = self.button_rows[key[1]][key[2]]
                return b.command if b.enabled else None
        except IndexError:
            pass
        return None

    # ------------------------------------------------------------ drawing
    def _panel(self, x0: int, y0: int, x1: int, y1: int, tab_w: int, tab_h: int) -> None:
        """The plate with its title tab. Each size is kept once made."""
        key = (x1 - x0, y1 - y0, tab_w, tab_h)
        if key not in self._plates:
            spec = key + (self.px(80), self.px(90))
            if spec not in _PLATES:
                _PLATES[spec] = plate_ppm(*spec)
            self._plates[key] = tk.PhotoImage(master=self, data=_PLATES[spec], format="PPM")
        self.pictures[str(self._plates[key])] = _PLATES[key + (self.px(80), self.px(90))]
        self.create_image(x0, y0, image=self._plates[key], anchor="nw")

    def _arrow(self, cx: int, cy: int, right: bool, color: str, tag: str) -> None:
        s = self.px(8)
        if right:
            self.create_polygon(cx - s // 2, cy - s, cx - s // 2, cy + s, cx + s, cy, fill=color, outline="", tags=tag)
        else:
            self.create_polygon(cx + s // 2, cy - s, cx + s // 2, cy + s, cx - s, cy, fill=color, outline="", tags=tag)

    def _paint_button(self, key: Tuple) -> None:
        """A small grey bordered button like BACK / USE DEFAULTS."""
        spec = self._bspec.get(key)
        if spec is None:
            return
        x, y, w, h = spec
        if key[0] == "rowbtn":
            text, _, enabled = self.rows[key[1]].buttons[key[2]]
            primary = False
        else:
            b = self.button_rows[key[1]][key[2]]
            text, enabled, primary = b.text, b.enabled, b.primary
        tag = self._tag(key)
        self.delete(tag)
        hot, down = self._hot == key and enabled, self._down == key and self._hot == key and enabled
        if not enabled:
            top, bot, ink = "#c9cbcd", "#b4b6b8", "#85898d"
        elif down:
            top, bot, ink = "#969a9c", "#b0b2b4", INK
        elif primary:
            top, bot, ink = ("#5fc3e0", "#2f9ec4", "#06222c") if hot else ("#4db6d6", "#2289ae", "#06222c")
        elif hot:
            top, bot, ink = "#f6f7f8", "#cecfd2", INK
        else:
            top, bot, ink = "#d6d8da", "#a8aaac", INK
        flat = mix(top, bot, 0.5)
        self.create_rectangle(x, y, x + w, y + h, fill=flat, outline="", tags=tag)
        depth = self.px(9)                                          # the same soft edge as the plate
        for i in range(depth):
            t = 1 - i / depth
            self.create_rectangle(x + i, y + i, x + w - i, y + h - i, outline=mix(flat, "#000000", 0.28 * t * t),
                                  fill="", tags=tag)
        self.create_rectangle(x, y, x + w, y + h, outline="#46484a", width=2, fill="", tags=tag)
        self.create_text(x + w // 2, y + h // 2, text=text, font=self.f_btn, fill=ink, tags=tag)

    def _paint_row(self, i: int) -> None:
        px = self.px
        r = self.rows[i]
        ry, h = self._geo[i]
        x0, x1, pad = self._x0, self._x1, self._pad
        key = ("row", i)
        tag = self._tag(key)
        self.delete(tag)
        cy = ry + h // 2
        right = x1 - pad - px(4)
        hot = self._cmd(key) is not None and self._hot == key

        if r.kind == "message":
            size = px(62)
            if self._icon is None:
                self._icon = tk.PhotoImage(master=self, data=info_icon_ppm(size), format="PPM")
                for iy in range(size):                  # see-through around the badge, so the plate's shading shows
                    for ix in range(size):
                        if math.hypot(ix + 0.5 - size / 2, iy + 0.5 - size / 2) > size / 2:
                            self._icon.transparency_set(ix, iy, True)
            self.create_image(x0 + pad, cy, image=self._icon, anchor="w", tags=tag)
            left = x0 + pad + size + px(24)
            self.create_text(left, cy, text=r.label, font=self.f_row, fill="#77797c", anchor="w",
                             width=x1 - pad - left, tags=tag)
            return

        if r.kind == "play":
            if not r.enabled:
                bg, fg = "#b9bbbd", "#7c8084"            # greyed out, like the small buttons
            else:
                bg, fg = (BAR_HOT if hot else BAR), WHITE
            inset = px(12)                                          # clear of the plate's shaded edge
            left, right = x0 + inset, x1 - inset
            self.create_rectangle(left, ry, right, ry + h, fill=bg, outline="", tags=tag)
            for d in range(px(12)):                                 # depth: the soft edge of the small buttons
                t = 1 - d / px(12)
                self.create_rectangle(left + d, ry + d, right - d - 1, ry + h - d - 1,
                                      outline=mix(bg, "#000000", (0.5 if r.enabled else 0.28) * t * t), fill="", tags=tag)
            self.create_rectangle(left, ry, right, ry + h, outline="#343638", width=2, fill="", tags=tag)
            self.create_rectangle(left + 2, ry + 2, left + px(7), ry + h - 1,
                                  fill=TEAL if r.enabled else "#939597", outline="", tags=tag)
            self.create_text(x0 + pad + px(8), cy, text=r.label, font=self.f_play, fill=fg, anchor="w", tags=tag)
            return

        if hot:
            self.create_rectangle(x0 + px(3), ry, x1 - px(3), ry + h, fill=BAR, outline="", tags=tag)
        ink = WHITE if hot else (INK if r.enabled else "#9a9ea2")

        if r.kind == "entry":
            self.create_text(x0 + pad, ry + px(18), text=r.label, font=self.f_row, fill=INK, anchor="w", tags=tag)
            room = (x1 - pad) - (x0 + pad + self.f_row.measure(r.label) + px(28))
            self.create_text(x1 - pad, ry + px(18), text=self.fit(r.sub, self.f_small, max(px(40), room)), font=self.f_small,
                             fill=INK_DIM, anchor="e", tags=tag)
            if r.widget is not None:
                self._paint_field(i)
            return

        value_right = self._value_right.get(i, right)
        label = self.fit(r.label, self.f_row, value_right - (x0 + pad) - px(16)) if r.buttons else r.label   # never run under the buttons
        self.create_text(x0 + pad, cy, text=label, font=self.f_row, fill=ink, anchor="w", tags=tag)

        if r.kind == "toggle":
            text = "-" if r.on is None else ("Enabled" if r.on else "Disabled")
            if hot:
                # like the game: the value moves into the middle of its cell with an arrow on each side
                centre = value_right - px(104)
                self.create_text(centre, cy, text=text, font=self.f_row, fill=WHITE, anchor="center", tags=tag)
                self._arrow(value_right - px(200), cy, False, WHITE, tag)
                self._arrow(value_right - px(8), cy, True, WHITE, tag)
            else:
                # idle: plain right aligned value, no arrows
                self.create_text(value_right, cy, text=text, font=self.f_row, fill=ink, anchor="e", tags=tag)
        else:
            room = max(px(60), value_right - (x0 + pad + self.f_row.measure(r.label) + px(36)) - px(20))
            if self._mq_row == i and self.f_row.measure(r.value) > room:
                text = self._marquee_window(r.value, room)
                self.create_text(value_right - room, cy, text=text, font=self.f_row, fill=ink, anchor="w", tags=tag)
                left = value_right - room
            else:
                text = self.fit(r.value, self.f_row, room)
                self.create_text(value_right, cy, text=text, font=self.f_row, fill=ink, anchor="e", tags=tag)
                left = value_right - self.f_row.measure(text)
            if r.dot:
                tx = left - px(20)
                d = px(11)
                self.create_rectangle(tx - d, cy - d // 2, tx, cy + d // 2 + 1, fill=r.dot, outline="", tags=tag)

        # the row's own small buttons sit on top of it
        for j in range(len(r.buttons)):
            self._paint_button(("rowbtn", i, j))

    # ------------------------------------------------------------ the text field
    def _field_box(self, i: int) -> Tuple[int, int, int, int]:
        ry = self._geo[i][0]
        return (self._x0 + self._pad, ry + self.px(38), self._x1 - self._pad, ry + self.px(78))

    def _paint_field(self, i: int) -> None:
        """The border of the text box, with the text box itself inside it."""
        x0, y0, x1, y1 = self._field_box(i)
        tag = self._tag(("row", i))
        self.create_rectangle(x0, y0, x1, y1, fill="#ffffff", outline="", tags=tag)
        self.create_rectangle(x0, y0, x1 - 1, y1 - 1, outline="#b9bbbd", width=1, fill="", tags=tag)
        inset = self.px(3)
        self.rows[i].widget.place(x=x0 + inset, y=y0 + inset, width=x1 - x0 - 2 * inset, height=y1 - y0 - 2 * inset)

    def _draw(self) -> None:
        """Lays everything out and paints it. Only needed when the set of rows / buttons changes."""
        px = self.px
        self.delete("all")
        self._texts.clear()
        self.pictures.clear()
        self._plates.clear()
        self._icon = None
        self._hits, self._geo, self._bspec, self._value_right = [], {}, {}, {}
        margin, pad = px(34), px(18)

        y = 0
        if self.header:
            y = self.header(self, margin)

        # title tab on top of the panel
        tab_h = px(68)
        tab_w = max(px(220), self.f_title.measure(self.title) + px(48))
        x0, x1 = margin, self.W - margin
        panel_y0 = y + tab_h
        self._x0, self._x1, self._pad = x0, x1, pad

        heights = [self._message_height(r.label, x1 - x0 - 2 * pad - px(86)) if r.kind == "message" else
                   px(96) if r.kind == "entry" else px(70) if r.kind == "play" else px(50) for r in self.rows]
        panel_y1 = panel_y0 + sum(heights) + px(20)

        self.plate_box = (x0, y, x1, panel_y1)
        self._panel(x0, y, x1, panel_y1, min(tab_w, x1 - x0), tab_h)
        self.create_text(x0 + px(20), y + tab_h // 2 + px(3), text=self.title, font=self.f_title, fill=INK, anchor="w")

        # geometry of rows and their buttons
        ry = panel_y0 + px(10)
        for i, r in enumerate(self.rows):
            h = heights[i]
            cy = ry + h // 2
            right = x1 - pad - px(4)
            self._geo[i] = (ry, h)
            if r.kind not in ("info", "message", "entry"):
                self._hits.append((("row", i), (x0, ry, x1, ry + h)))
            if r.kind not in ("entry", "play"):
                bx = right
                for j in range(len(r.buttons) - 1, -1, -1):
                    bw = self.f_btn.measure(r.buttons[j][0]) + px(40)
                    bx -= bw
                    self._bspec[("rowbtn", i, j)] = (bx, cy - px(17), bw, px(34))
                    self._hits.append((("rowbtn", i, j), (bx, cy - px(17), bx + bw, cy + px(17))))
                    bx -= px(8)
                self._value_right[i] = bx + px(8) - px(12) if r.buttons else right
            ry += h

        # grey buttons under the panel, like BACK / USE DEFAULTS
        by = panel_y1 + px(18)
        for li, line in enumerate(self.button_rows):
            bx = x0
            # tighter padding and gaps when many buttons share the line, so they stay side by side
            gap = px(10) if len(line) > 3 else px(14)
            spare = (x1 - x0) - sum(self.f_btn.measure(b.text) for b in line) - gap * (len(line) - 1)
            extra = max(px(14), min(px(40), spare // max(1, len(line))))
            for k, b in enumerate(line):
                bw = self.f_btn.measure(b.text) + extra
                if bx > x0 and bx + bw > x1:                 # a wider font than expected: wrap instead of clipping
                    bx = x0
                    by += px(38) + px(12)
                self._bspec[("btn", li, k)] = (bx, by, bw, px(38))
                self._hits.append((("btn", li, k), (bx, by, bx + bw, by + px(38))))
                bx += bw + gap
            by += px(38) + px(12)

        for i in range(len(self.rows)):
            self._paint_row(i)
        for key in [k for k in self._bspec if k[0] == "btn"]:
            self._paint_button(key)

        self.dialog_box = (x0, self.plate_box[1], x1, by)       # plate and buttons: what turns as one

        if by + px(2) != self._height:
            self._height = by + px(2)
            self.configure(height=self._height)

    def _message_height(self, text: str, width: int) -> int:
        probe = self.create_text(0, 0, text=text, font=self.f_row, width=width, anchor="nw")
        x0, y0, x1, y1 = self.bbox(probe)
        self.delete(probe)
        return max(self.px(200), y1 - y0 + self.px(90))        # roomy, like the game's dialogs

    # ------------------------------------------------------------ pointer
    def _at(self, x: int, y: int) -> Optional[Tuple]:
        for key, (x0, y0, x1, y1) in reversed(self._hits):      # buttons come after their row, so they win
            if x0 <= x < x1 and y0 <= y < y1 and self._cmd(key) is not None:
                return key
        return None

    def _repaint(self, key: Optional[Tuple]) -> None:
        if key is None:
            return
        if key[0] == "row":
            if key[1] in self._geo and key[1] < len(self.rows):
                self._paint_row(key[1])
        elif key in self._bspec:
            self._paint_button(key)

    def _set_hot(self, key: Optional[Tuple]) -> None:
        if key != self._hot:
            old, self._hot = self._hot, key
            self._repaint(old)
            self._repaint(key)
            self.configure(cursor="hand2" if key else "arrow")

    def _motion(self, e) -> None:
        self._set_hot(self._at(e.x, e.y))
        self._set_marquee_row(next((i for i, (ry, h) in self._geo.items() if ry <= e.y < ry + h), None))

    # ------------------------------------------------------------ scrolling long values
    def _value_room(self, i: int) -> int:
        """Width available for the value text of row i."""
        px = self.px
        r = self.rows[i]
        value_right = self._value_right.get(i, self._x1 - self._pad - px(4))
        return max(px(60), value_right - (self._x0 + self._pad + self.f_row.measure(r.label) + px(36)) - px(20))

    def _truncated(self, i: int) -> bool:
        r = self.rows[i]
        return r.kind not in ("toggle", "entry", "play", "message") and self.f_row.measure(r.value) > self._value_room(i)

    def _set_marquee_row(self, i: Optional[int]) -> None:
        if i == self._mq_row:
            return
        old, self._mq_row, self._mq_ticks = self._mq_row, i, 0
        if old is not None and old < len(self.rows):
            self._paint_row(old)
        if i is not None and i < len(self.rows) and self._truncated(i):
            self._paint_row(i)
            if self._mq_job is None:
                self._mq_job = self.after(MARQUEE_MS, self._mq_step)

    def _mq_step(self) -> None:
        self._mq_job = None
        i = self._mq_row
        if i is None or i >= len(self.rows) or not self._truncated(i):
            return
        self._mq_ticks += 1
        self._paint_row(i)
        self._mq_job = self.after(MARQUEE_MS, self._mq_step)

    def _marquee_window(self, text: str, room: int) -> str:
        """The part of `text` shown now: waits, slides left one character per tick, waits at the end, starts over."""
        offsets = 0
        while offsets < len(text) - 1 and self.f_row.measure(text[offsets:]) > room:
            offsets += 1
        pause = 10
        cycle = pause + offsets + pause
        step = self._mq_ticks % cycle
        off = 0 if step < pause else min(offsets, step - pause)
        s = text[off:]
        while len(s) > 1 and self.f_row.measure(s) > room:
            s = s[:-1]
        return s

    def _press(self, e) -> None:
        key = self._at(e.x, e.y)
        self._down = key
        self._set_hot(key)
        self._repaint(key)

    def _release(self, e) -> None:
        key, self._down = self._down, None
        hit = self._at(e.x, e.y)
        self._repaint(key)
        if key is not None and key == hit:
            cmd = self._cmd(key)
            if cmd:
                cmd()


# ------------------------------------------------------------------ main window
class LauncherWindow:
    def __init__(self, core: LauncherCore) -> None:
        enable_dpi_awareness()
        self.core = core
        self.root = tk.Tk()
        self.root.title("Portal 2 VR Complete")
        self.root.configure(bg=BG)
        self.root.resizable(False, False)
        self.scale = max(1.0, self.root.winfo_fpixels("1i") / 96.0)
        self._set_icon()
        self._log_seen = 0
        self.mod_text = ""
        self._busy_hint = ""
        self._bar_idle = -1
        self._mod_acts: List[Tuple[str, str]] = []
        self._versions: Tuple[Tuple[str, str, str, str], ...] = ()
        self._removable = False
        self.screen: Optional[tk.Frame] = None          # Advanced / Remove, shown over the status screen
        self._screen_open = False                       # also true while the tiles are still turning
        self.wipe = TileWipe(self.root, self.scale)
        self._build()
        self.root.bind("<Escape>", lambda e: self.back())
        self._center()
        self.root.protocol("WM_DELETE_WINDOW", self.close)

    def px(self, v: float) -> int:
        return int(round(v * self.scale))

    # ------------------------------------------------------------------ layout
    def _build(self) -> None:
        px = self.px
        root = self.root
        self.width = px(720)
        self.pad = px(34)

        self.menu = GameMenu(root, self.width, self.scale, "STATUS", header=self._draw_header)
        self.menu.pack(fill="x")

        inner = self.width - 2 * self.pad
        self.hint = Caption(root, inner, "", (FONT, -px(19)), TEXT, lines=2)
        self.hint.pack(padx=self.pad, pady=(px(4), 0), anchor="w")

        self.bar = tk.Canvas(root, height=px(4), bg=BG, highlightthickness=0)
        self.bar.pack(fill="x", padx=self.pad, pady=(px(8), 0))

        Caption(root, inner, "VR SETTINGS ARE IN THE GAME", (FONT, -px(18), "bold"), TEXT).pack(anchor="w", padx=self.pad, pady=(px(20), 0))
        Caption(root, inner, "Open the pause menu (or the main menu) in VR and choose VR settings.",
                (FONT, -px(17)), MUTED).pack(anchor="w", padx=self.pad, pady=(px(2), 0))

        self.log = LogView(root, inner, ("Consolas" if os.name == "nt" else "DejaVu Sans Mono", -px(12)))
        self.log.pack(anchor="w", padx=self.pad, pady=(px(14), px(22)))

        self.refresh()
        root.update_idletasks()

    def _draw_header(self, c: GameMenu, margin: int) -> int:
        """Icon + wordmark at the top left, like the logo above the game's menus."""
        px = self.px
        top = px(24)
        x = margin
        try:
            if not hasattr(self, "_logo"):
                # pre-scaled copies: Tk can only shrink by dropping pixels, which leaves jagged edges
                size = min((76, 95, 114, 133, 152), key=lambda n: abs(n - px(76)))
                self._logo = tk.PhotoImage(file=str(paths.resource("imgs", f"logo-{size}.png")))
                self._logo_file = str(paths.resource("imgs", f"logo-{size}.png"))
            c.pictures[str(self._logo)] = self._logo_file
            c.create_image(x, top, image=self._logo, anchor="nw")
            x += self._logo.width() + px(18)
        except Exception:
            pass
        # the two version boxes at the top right
        right = c.W - margin
        card_w, gap = px(140), px(12)
        cards_left = right - len(self._versions) * (card_w + gap) + gap
        size = 48                                   # a wider fallback font must not run into the boxes
        while True:
            big = tkfont.Font(family=FONT, size=-px(size), weight="bold")
            if size <= 30 or x + big.measure("PORTAL 2 VR") <= cards_left - px(12):
                break
            size -= 2
        c.create_text(x, top + px(26), text="PORTAL 2 VR", font=big, fill=TEXT, anchor="w")
        c.create_text(x + px(2), top + px(64), text="COMPLETE", font=tkfont.Font(family=FONT, size=-px(26), weight="bold"),
                      fill=TEAL, anchor="w")

        for i, (caption, value, note, color) in enumerate(self._versions):
            left = cards_left + i * (card_w + gap)
            c.create_rectangle(left, top, left + card_w, top + px(84), fill="#20262d",
                               outline=AMBER if color == AMBER else "#333b44")
            mid = left + card_w // 2
            c.create_text(mid, top + px(17), text=caption, font=(FONT, -px(15), "bold"), fill=MUTED)
            c.create_text(mid, top + px(44), text=value, font=(FONT, -px(30), "bold"), fill=TEXT)
            c.create_text(mid, top + px(70), text=note, font=(FONT, -px(15)), fill=color)
        return top + px(100)

    def _version_cards(self, st) -> Tuple[Tuple[str, str, str, str], ...]:
        """(caption, version, note, note colour) for the launcher and the mod."""
        core = self.core

        def plain(tag: str) -> str:
            return tag[len(LAUNCHER_TAG_PREFIX):].lstrip("vV") if tag.startswith(LAUNCHER_TAG_PREFIX) else tag.lstrip("vV")

        if core.launcher_update_available():
            note, color = f"{plain(core.latest_launcher.tag)} available", AMBER
        else:
            note, color = ("up to date" if core.latest_launcher else "running now"), MUTED
        launcher = ("LAUNCHER", __version__, note, color)

        version = st.installed_version or st.source_version
        if core.update_available():
            note, color = f"{plain(core.latest_release.tag)} available", AMBER
        else:
            note = {ModState.INSTALLED: "installed", ModState.DISABLED: "switched off",
                    ModState.NOT_INSTALLED: "not installed", ModState.NEEDS_UPDATE: "needs attention",
                    ModState.NO_SOURCE: "not downloaded", ModState.NO_GAME: "no game folder"}.get(st.state, "")
            color = MUTED
        return (launcher, ("VR MOD", plain(version) if version else "-", note, color))

    def _center(self) -> None:
        self.root.update_idletasks()
        w, h = self.root.winfo_width(), self.root.winfo_height()
        sw, sh = self.root.winfo_screenwidth(), self.root.winfo_screenheight()
        self.root.geometry(f"+{(sw - w) // 2}+{max(0, (sh - h) // 3)}")

    def _set_icon(self) -> None:
        try:
            if os.name == "nt":
                ico = paths.resource("icon.ico")
                if ico.is_file():
                    self.root.iconbitmap(default=str(ico))      # default: the dialogs get it too
            else:
                self._icon_img = tk.PhotoImage(file=str(paths.resource("imgs", "icon.png")))
                self.root.iconphoto(True, self._icon_img)
        except Exception:
            pass

    # ------------------------------------------------------------------ actions
    def core_detect(self) -> None:
        self.core.detect_game()

    def browse(self) -> None:
        start = self.core.settings.portal2_path or str(Path.home())
        chosen = filedialog.askdirectory(title="Select your Portal 2 folder (the one with portal2.exe)", initialdir=start)
        if chosen:
            ok, msg = self.core.set_game_path(chosen)
            if not ok:
                messagebox.showwarning("Portal 2 VR Complete", msg)

    def play(self) -> None:
        self.core.play()

    def on_switch(self, want_on: bool) -> None:
        self.core.switch(want_on)

    def on_uninstall(self) -> None:
        if not self._screen_open:
            self.show_screen(lambda: RemoveScreen(self))

    def open_advanced(self) -> None:
        if not self._screen_open:
            self.show_screen(lambda: AdvancedScreen(self))

    # ------------------------------------------------------------------ screens
    def show_screen(self, make: Callable[[], tk.Frame]) -> None:
        """Turn the tiles over to another screen in this same window."""
        self._screen_open = True

        def swap() -> None:
            self.screen = make()
            self.screen.place(x=0, y=0, relwidth=1, relheight=1)
            self.wipe.cover()                            # it must not be seen before the tiles bring it
            self.screen.focus_set()
            self.screen.update_idletasks()
            need, have = self.screen.winfo_reqheight(), self.root.winfo_height()
            if need > have > 1:                          # a wider fallback font can make a screen taller
                self.root.geometry(f"{self.width}x{need}")

        self.wipe.start(swap, plate=self._screen_plate, origin=self._tile_origin())

    def back(self) -> None:
        """Back to the status screen."""
        if not self._screen_open:
            return
        self.wipe.finish()                              # a screen still turning in has to exist before it can leave
        self._screen_open = False

        def swap() -> None:
            if self.screen is not None:
                self.screen.destroy()
                self.screen = None
            self.root.geometry("")                       # back to the size the status screen asks for
            self.root.focus_set()

        self.wipe.start(swap, back=True, plate=self._screen_plate, origin=self._tile_origin())

    def _screen_plate(self) -> Optional[Tuple[int, int, int, int]]:
        """What turns as one dialog: the plates and grey buttons of both screens."""
        if self.screen is None:
            return None
        boxes = [self.menu.dialog_box, self.screen.menu.dialog_box]
        return (min(b[0] for b in boxes), min(b[1] for b in boxes), max(b[2] for b in boxes), max(b[3] for b in boxes))

    def _tile_origin(self) -> Tuple[int, int]:
        return self.menu.plate_box[0], self.menu.plate_box[1]

    def update_found(self) -> bool:
        c = self.core
        return (c.latest_release is not None and c.update_available()) or c.launcher_update_available()

    def bring_to_front(self) -> None:
        """Put the main window on top, where the update button is."""
        root = self.root
        root.deiconify()
        root.lift()
        root.attributes("-topmost", True)      # Windows ignores a plain lift() when another program is in front
        root.attributes("-topmost", False)
        root.focus_force()

    def close(self) -> None:
        self.core.shutdown()
        self.root.destroy()

    # ------------------------------------------------------------------ refresh
    def refresh(self) -> None:
        core = self.core
        st = core.status()
        procs = core.procs
        busy = bool(core.busy)
        game_ok = bool(core.game_dir) and st.state != ModState.NO_GAME
        running = procs.get("portal2", False)
        steamvr = bool(procs.get("steamvr"))

        installed = st.state in (ModState.INSTALLED, ModState.DISABLED) or (st.state == ModState.NEEDS_UPDATE and not st.missing)
        can_touch = game_ok and not busy and not running
        mod_color, mod_text = self._mod_line(st)
        self.mod_text = mod_text

        if not game_ok:
            game_row = MenuRow("Portal 2", value="Not found", dot=RED)
        else:
            game_row = MenuRow("Portal 2", value=str(core.game_dir) + ("   (running)" if running else ""), dot=GREEN)
        game_row.buttons = [("FIND", self.core_detect, not busy), ("BROWSE", self.browse, not busy)]

        mod_row = MenuRow("VR mod", value=mod_text, dot=mod_color)
        switch_on: Optional[bool] = None if not installed else st.state != ModState.DISABLED
        switch_row = MenuRow("VR mod switch", kind="toggle", on=switch_on, enabled=can_touch and installed,
                             click=(lambda: self.on_switch(not switch_on)) if switch_on is not None else None)

        vr_row = MenuRow("SteamVR", value="Running" if steamvr else "Not running", dot=GREEN if steamvr else GREY)
        play_row = MenuRow("PLAY IN VR", kind="play", enabled=can_touch and st.can_switch_on, click=self.play)

        buttons = [[MenuButton("ADVANCED", self.open_advanced)]]
        # INSTALL / REPAIR only when needed. UPDATE when the mod or the launcher has a newer version.
        if not busy:                  # while a task runs keep what was there (greyed), so nothing jumps around
            self._mod_acts = [x for x in (core.install_action(), core.update_action()) if x]
            self._removable = core.mod_in_game()
        if self._removable:
            buttons[0].append(MenuButton("REMOVE VR MOD", self.on_uninstall, can_touch))
        for action_id, _ in self._mod_acts:
            if action_id == "update_files":
                text = "update"
            else:
                text = f"{action_id} vr mod" if action_id in ("install", "download") else f"{action_id} mod"
            buttons[0].append(MenuButton(text.upper(), lambda a=action_id: core.perform(a),
                                         not running and not busy, primary=True))
        self._versions = self.menu.header_state = self._version_cards(st)
        self.menu.set([game_row, mod_row, vr_row, switch_row, play_row], buttons)     # PLAY is always the last row

        self._set_hint(st, game_ok, running, busy)
        self._draw_bar(busy)
        self._sync_log()

    def _mod_line(self, st) -> Tuple[str, str]:
        core = self.core
        newer = f"  -  update available ({core.latest_release.tag})" if core.update_available() and core.latest_release else ""
        v = st.installed_version or st.source_version or ""
        if st.state == ModState.INSTALLED:
            return GREEN, f"Installed {v}".strip() + newer
        if st.state == ModState.DISABLED:
            return GREY, f"Installed {v}".strip() + newer
        if st.state == ModState.NEEDS_UPDATE:
            if st.missing:
                return AMBER, "Needs repair - some files are missing"
            return AMBER, "An older version is installed" + newer
        if st.state == ModState.NOT_INSTALLED:
            return AMBER, "Not installed" + newer
        if st.state == ModState.NO_SOURCE:
            return RED, "Not downloaded yet"
        return GREY, "-"

    def _set_hint(self, st, game_ok: bool, running: bool, busy: bool) -> None:
        if busy:
            text = self.core.progress_text or self.core.busy or ""
        elif not game_ok:
            text = "Start by pointing the launcher at your Portal 2 folder."
        elif running:
            text = "Portal 2 is running. Close it to switch the VR mod on or off."
        else:
            text = ""
            if st.state == ModState.DISABLED:
                text = "The VR mod is off, so Portal 2 starts normally from Steam. PLAY IN VR switches it back on first."
            if st.state == ModState.NEEDS_UPDATE and not st.missing:
                text = "A different mod version is installed. Press REMOVE VR MOD, then install again."
            elif st.state == ModState.NOT_INSTALLED:
                text = "Install the VR mod to play in VR."
        self.hint.show(text)

    def _draw_bar(self, busy: bool) -> None:
        w = self.bar.winfo_width()
        if not busy and self._bar_idle == w:
            return                                   # nothing moving: leave the strip alone
        self._bar_idle = -1 if busy else w
        self.bar.delete("all")
        h = self.px(4)
        self.bar.create_rectangle(0, 0, w, h, fill="#262b31", outline="")
        if not busy:
            return
        frac = self.core.progress
        if frac is not None:
            self.bar.create_rectangle(0, 0, int(w * max(0.02, min(1.0, frac))), h, fill=TEAL, outline="")
        else:
            t = (time.monotonic() * 0.9) % 1.0
            x = int((w + 120) * t) - 120
            self.bar.create_rectangle(max(0, x), 0, min(w, x + 120), h, fill=TEAL, outline="")

    def _sync_log(self) -> None:
        core = self.core
        if core.log_version == self._log_seen:
            return
        self._log_seen = core.log_version
        with core._lock:
            lines = list(core.log_lines)[-60:]
        colours = {"ok": "#5fd394", "warn": "#f0b84a", "error": "#ff7a6e"}
        self.log.show([(f"{time.strftime('%H:%M', time.localtime(line.ts))}  {line.text}", colours.get(line.level, MUTED))
                       for line in lines])

    # ------------------------------------------------------------------ run
    def run(self) -> None:
        core = self.core
        core.start_monitor()
        core.refresh_procs()
        announce = core.settings.check_updates_on_start and core.check_update()

        def tick() -> None:
            nonlocal announce
            try:
                if core.restart_requested and not core.busy:
                    self.close()
                    return
                if core.manual_update_page and not core.busy:
                    open_url(core.manual_update_page)
                    core.manual_update_page = None
                if not self.wipe.busy:                  # redrawing underneath would make the tiles stutter
                    self.refresh()
                if announce and not core.checking:      # the check on start just finished: once only
                    announce = False
                    if self.update_found() and not core.procs.get("portal2"):
                        self.bring_to_front()
            except tk.TclError:
                return
            self.root.after(POLL_MS if not core.busy else 60, tick)

        self.root.after(50, tick)
        self.root.after(400, self._prepare_screens)
        self.root.mainloop()

    def _prepare_screens(self) -> None:
        """Work out the other screens' plates now, so the first turn doesn't have to wait for them."""
        for screen in (AdvancedScreen, RemoveScreen):
            screen(self).destroy()


class AdvancedScreen(tk.Frame):
    """Launch options and a few switches that almost nobody needs - same menu look as the status screen."""

    def __init__(self, win: LauncherWindow) -> None:
        super().__init__(win.root, bg=BG)
        self.win, self.core = win, win.core
        s = self.core.settings
        px = win.px

        self.vals: Dict[str, bool] = {"steam": s.launch_mode == "steam", "check": s.check_updates_on_start,
                                      "pre": s.include_prereleases, "keep": s.keep_vr_settings}
        self.menu = GameMenu(self, win.width, win.scale, "ADVANCED", header=win._draw_header)
        self.menu.pack()
        self.entry = TextBox(self.menu, (FONT, -px(21)), s.launch_options)
        self._checked = False       # CHECK UPDATES was pressed: the button shows the result
        self._render()
        if win.core.checking:       # the check on start is still going: redraw the button when it is done
            self._wait_for_check(leave=False)

    def _toggle(self, key: str, label: str) -> MenuRow:
        return MenuRow(label, kind="toggle", on=self.vals[key], click=lambda: self._flip(key))

    def _render(self) -> None:
        rows = [MenuRow("Launch options for VR", kind="entry", sub="The mod needs -insecure or the game closes on start.", widget=self.entry),
                self._toggle("steam", "Start through Steam (not portal2.exe)"),
                self._toggle("check", "Check for updates on start"),
                self._toggle("pre", "Include preview releases"),
                self._toggle("keep", "Keep my VR settings when removing")]
        core = self.core
        rows.append(MenuRow("Folders", buttons=[("GAME", self.open_game, bool(core.game_dir)),
                                                ("LOGS", lambda: open_folder(paths.data_dir()), True)]))
        rows.append(MenuRow("Project", buttons=[(self._check_text(), self.check, not (core.busy or core.checking)),
                                                ("GITHUB", lambda: open_url(GITHUB_URL), True)]))
        buttons = [[MenuButton("SAVE", self.save, primary=True), MenuButton("CANCEL", self.win.back),
                    MenuButton("RESET OPTIONS", self.reset)]]
        self.menu.set(rows, buttons)

    def _flip(self, key: str) -> None:
        self.vals[key] = not self.vals[key]
        self._render()

    def _check_text(self) -> str:
        c = self.core
        if c.checking:
            return "CHECKING..."
        if not self._checked:
            return "CHECK UPDATES"
        if (c.latest_release is not None and c.update_available()) or c.launcher_update_available():
            return "UPDATE FOUND"
        return "CHECK FAILED" if c.update_error else "UP TO DATE"

    def check(self) -> None:
        self._checked = self.core.check_update()
        self._render()
        self._wait_for_check()

    def _wait_for_check(self, leave: bool = True) -> None:
        """Show the result once the background check is done (this screen only redraws when told to)."""
        try:
            if not self.winfo_exists():
                return
            if self.core.checking:
                self.after(300, self._wait_for_check, leave)
            else:
                self._render()
                if leave and self.win.update_found() and not self._unsaved():
                    self.win.back()                    # the update button is on the status screen
                    self.win.bring_to_front()
        except tk.TclError:
            pass          # the screen was left meanwhile

    def _unsaved(self) -> bool:
        s = self.core.settings
        return (self.entry.get() != s.launch_options or
                self.vals != {"steam": s.launch_mode == "steam", "check": s.check_updates_on_start,
                              "pre": s.include_prereleases, "keep": s.keep_vr_settings})

    def open_game(self) -> None:
        if self.core.game_dir:
            open_folder(self.core.game_dir)

    def reset(self) -> None:
        """Put every option on this screen (not only the launch options) back to its default. SAVE keeps it."""
        d = Settings()
        self.entry.set(d.launch_options)
        self.vals.update({"steam": d.launch_mode == "steam", "check": d.check_updates_on_start,
                          "pre": d.include_prereleases, "keep": d.keep_vr_settings})
        self._render()

    def save(self) -> None:
        c = self.core
        c.update_setting("launch_options", " ".join(self.entry.get().split()) or DEFAULT_LAUNCH_OPTIONS)
        c.update_setting("launch_mode", "steam" if self.vals["steam"] else "exe")
        c.update_setting("check_updates_on_start", bool(self.vals["check"]))
        c.update_setting("include_prereleases", bool(self.vals["pre"]))
        c.update_setting("keep_vr_settings", bool(self.vals["keep"]))
        self.win.back()


class RemoveScreen(tk.Frame):
    """"Are you sure?" the way the game asks it: title tab, info badge, grey text, two small buttons underneath."""

    def __init__(self, win: LauncherWindow) -> None:
        super().__init__(win.root, bg=BG)
        self.win = win
        self.keep = win.core.settings.keep_vr_settings
        kept = ("Your VR settings are kept and come back if you install again." if self.keep
                else "Your VR settings are deleted too (see Advanced to change this).")
        message = ("Are you sure you want to remove the VR mod?\n\n"
                   f"Portal 2 goes back to the way it was before. {kept}\n\n"
                   "To just play without VR, switch the VR mod off instead.")
        self.menu = GameMenu(self, win.width, win.scale, "Remove VR mod", header=win._draw_header)
        self.menu.pack()
        self.menu.set([MenuRow(message, kind="message")],
                      [[MenuButton("REMOVE", self.remove), MenuButton("CANCEL", win.back)]])

    def remove(self) -> None:
        self.win.back()
        self.win.core.uninstall(self.keep)
