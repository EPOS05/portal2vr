# Portal 2 VR Complete. Copyright (C) 2026 EPOS05
# SPDX-License-Identifier: GPL-3.0-only
"""The tile turn between two screens: the same one as in the VR menu (L4D2VR/menu/assemble.h), with the same timing.

The old screen stays until a diagonal of square tiles reaches it, then each tile turns over to the new screen, showing
black around itself while it does. Forward sweeps from the top left, going back from the top right.

The window is pictured before and after the change (raster.py) and a canvas over it plays the turn. Without Pillow the
screens simply change.
"""
from __future__ import annotations

import math
import os
import time
import tkinter as tk
from typing import Callable, List, Optional, Tuple

try:
    from PIL import Image, ImageChops, ImageDraw, ImageTk
    from . import raster
except ImportError:                                     # running from source without it
    Image = None

SECONDS = 0.75      # the whole change (kAssembleSeconds)
TURN = 0.3          # the part of that one tile takes
TILE = 90           # at 100 % scale: one square of the plate's grid
FRAME_MS = 15

Box = Tuple[int, int, int, int]


def _column_mask(size: int, parts) -> "Image.Image":
    """Upright strips (x0, x1, height), centred vertically, with smooth left and right edges."""
    mask = Image.new("L", (size, size), 0)
    draw = ImageDraw.Draw(mask)
    for x0, x1, height in parts:
        x0, x1 = max(0.0, x0), min(float(size), x1)
        if x1 <= x0:
            continue
        top, bottom = int(round((size - height) / 2)), int(round((size + height) / 2)) - 1
        solid0, solid1 = int(math.ceil(x0)), int(x1)               # whole columns at once, the two edges by how full
        if solid1 > solid0:
            draw.rectangle((solid0, top, solid1 - 1, bottom), fill=255)
        for x in {int(x0), int(x1)}:
            cover = min(x1, x + 1) - max(x0, x)
            if 0 < cover < 1 and x < size:
                draw.line((x, top, x, bottom), fill=int(round(255 * cover)))
    return mask


def _shape(size: int, p: float, strength: float):
    """How a tile looks part of the way through its turn: the black behind it, and where its face goes."""
    angle = p * math.pi
    wide, sine = abs(math.cos(angle)), math.sin(angle)
    lean = 0.22 * sine                                   # the far edge looks shorter
    light = 0.25 + 0.75 * wide
    dark = sine * sine * strength
    edge = 0.3 * sine * size
    half = max(0.5, wide * size / 2)
    left, right = (size - edge) / 2 - half, (size - edge) / 2 + half
    tall_left, tall_right = (size, size * (1 - lean)) if p < 0.5 else (size * (1 - lean), size)

    back = _column_mask(size, ((left, right, size * (1 - lean / 2)), (right, right + edge, size * (1 - lean))))
    back = back.point([int(v * dark) for v in range(256)])

    # which part of the screen each corner of the tile shows (Pillow maps output back to input)
    sx0, sx1 = -left / (right - left) * size, (size - left) / (right - left) * size
    grow = (tall_right - tall_left) / (right - left)

    def sy(x: float, y: float) -> float:
        tall = max(1.0, tall_left + grow * (x - left))
        return ((y - size / 2) / tall + 0.5) * size

    quad = (sx0, sy(0, 0), sx0, sy(0, size), sx1, sy(size, size), sx1, sy(size, 0))
    return back, quad, [int(i * light) for i in range(256)] * 3


class Turn:
    """The frames of one change. `frame(t)` for t from 0 to 1."""

    def __init__(self, before: "Image.Image", after: "Image.Image", plate: Optional[Box], tile: int,
                 origin: Tuple[int, int], closing: bool, background: Tuple[int, int, int]) -> None:
        self.before, self.after, self.tile, self.background = before, after, tile, background
        w, h = before.size
        x0, y0 = origin[0] % tile - tile, origin[1] % tile - tile          # tiles lie on the plate's grid
        cols, rows = (w - x0 + tile - 1) // tile, (h - y0 + tile - 1) // tile
        changed = ImageChops.difference(before, after)
        flat = Image.new("RGB", before.size, background)
        used = [ImageChops.difference(s, flat) for s in (before, after)]
        boxes = {(c, r): (x0 + c * tile, y0 + r * tile, x0 + (c + 1) * tile, y0 + (r + 1) * tile)
                 for c in range(cols) for r in range(rows)}
        turning = {cell for cell, box in boxes.items() if changed.crop(box).getbbox()}
        bare = {cell for cell, box in boxes.items() if not any(u.crop(box).getbbox() for u in used)}
        if plate:           # as in the game: every tile of the dialog, changed or not, and empty ones all around it
            for (c, r), (a, b, d, e) in boxes.items():
                if a < plate[2] and d > plate[0] and b < plate[3] and e > plate[1]:
                    turning.add((c, r))
                    turning |= {(i, j) for i in (c - 1, c, c + 1) for j in (r - 1, r, r + 1)
                                if (i, j) in bare and boxes[i, j][3] > plate[1]}      # none up beside the logo
        diagonal = {(c, r): (cols - 1 - c if closing else c) + r for c, r in turning}
        first, last = min(diagonal.values(), default=0), max(diagonal.values(), default=0)

        self.tiles: List[tuple] = []
        for cell in turning:
            box = boxes[cell]
            faces = []
            for screen, difference in zip((before, after), used):
                rgb = screen.crop(box)
                if box[2] > w or box[3] > h or box[0] < 0 or box[1] < 0:   # past the window: background
                    rgb = Image.new("RGB", (tile, tile), background)
                    rgb.paste(screen, (-box[0], -box[1]))
                r_, g_, b_ = ImageChops.difference(rgb, Image.new("RGB", (tile, tile), background)).split()
                mask = ImageChops.lighter(ImageChops.lighter(r_, g_), b_).point(lambda v: 255 if v else 0)
                rgba = rgb.convert("RGBA")
                rgba.putalpha(mask)                                        # nothing on it: turns as a black tile
                faces.append(rgba)
            empty = faces[0].getchannel("A").getbbox() is None and faces[1].getchannel("A").getbbox() is None
            start = (1.0 - TURN) * (diagonal[cell] - first) / max(1, last - first)
            self.tiles.append((box, faces, start, 0.6 if empty else 0.95))

    def frame(self, t: float) -> "Image.Image":
        out = self.before.copy()
        size = self.tile
        turning = []
        for box, faces, start, strength in self.tiles:          # the flat ones first: turning tiles lie over them
            p = min(1.0, max(0.0, (t - start) / TURN))
            if p >= 1.0:
                out.paste(self.after.crop(box) if box[2] <= out.width and box[3] <= out.height and min(box) >= 0
                          else faces[1].convert("RGB"), box[:2])
            elif p > 0.0:
                turning.append((box, faces, p, strength))
        black = Image.new("RGB", (size, size), (0, 0, 0))
        shapes: dict = {}                    # tiles on one diagonal are equally far: worked out once between them
        for box, faces, p, strength in turning:
            if (p, strength) not in shapes:
                shapes[p, strength] = _shape(size, p, strength)
            back, quad, light = shapes[p, strength]
            face = faces[0] if p < 0.5 else faces[1]
            tile = Image.new("RGB", (size, size), self.background)
            tile.paste(black, (0, 0), back)
            shown = face.transform((size, size), Image.Transform.QUAD, quad, Image.Resampling.BILINEAR)
            tile.paste(shown.convert("RGB").point(light), (0, 0), shown.getchannel("A"))
            out.paste(tile, box[:2])
        return out


class TileWipe:
    def __init__(self, root: tk.Misc, scale: float = 1.0) -> None:
        self.root = root
        self.scale = scale
        self.busy = False
        self.overlay: Optional[tk.Canvas] = None
        self._swap: Optional[Callable[[], None]] = None
        self._job: Optional[str] = None
        self._turn: Optional[Turn] = None
        self._photo = None
        self._start = 0.0
        self._fast_timer = False

    def cover(self) -> None:
        """Keep the turn on top of whatever was made meanwhile."""
        if self.overlay is not None:
            self.root.tk.call("raise", str(self.overlay))       # Canvas.lift() would raise canvas items instead

    def start(self, swap: Callable[[], None], back: bool = False,
              plate: Callable[[], Optional[Box]] = lambda: None, origin: Tuple[int, int] = (0, 0)) -> None:
        """Call `swap` (which changes the screen) and turn the tiles from the old picture to the new one.
        `plate` gives the dialog's box of the screen that has one: going back it is asked before the change."""
        self.finish()                                   # one at a time: the previous one lands first
        if Image is None or not self.root.winfo_viewable() or self.root.winfo_width() < 2:
            swap()
            return
        self.busy, self._swap = True, swap
        try:
            self.root.update_idletasks()
            box = plate() if back else None
            before = raster.picture(self.root)
            self._photo = ImageTk.PhotoImage(before, master=self.root)
            self.overlay = tk.Canvas(self.root, highlightthickness=0, bd=0)
            self.overlay.create_image(0, 0, image=self._photo, anchor="nw")
            self.overlay.place(x=0, y=0, relwidth=1, relheight=1)
            self.root.update_idletasks()

            self._swap = None
            swap()
            self.cover()                                # before anything of the new screen gets painted
            self.root.update_idletasks()
            after = raster.picture(self.root, skip=self.overlay)
            if after.size != before.size:
                after = after.crop((0, 0) + before.size)
            if not back:
                box = plate()
            bg = self.root.winfo_rgb(self.root.cget("bg"))
            self._turn = Turn(before, after, box, max(8, int(round(TILE * self.scale))), origin, back,
                              tuple(v >> 8 for v in bg))
        except Exception:                               # never let a picture stand in the way of the screen
            self.finish()
            return
        self._set_fast_timer(True)
        self._start = time.perf_counter()
        self._step()

    def finish(self) -> None:
        """Jump to the end: the new screen shows and the turn is gone."""
        if self._job is not None:
            self.root.after_cancel(self._job)
            self._job = None
        swap, self._swap = self._swap, None
        if swap:
            swap()
        if self.overlay is not None:
            self.overlay.destroy()
            self.overlay = None
        self._turn = self._photo = None
        self._set_fast_timer(False)
        self.busy = False

    def _set_fast_timer(self, on: bool) -> None:
        """Windows rounds short waits up to 15.6 ms unless asked not to, which drops every other frame."""
        if os.name != "nt" or on == self._fast_timer:
            return
        try:
            import ctypes
            winmm = ctypes.windll.winmm                   # type: ignore[attr-defined]
            (winmm.timeBeginPeriod if on else winmm.timeEndPeriod)(1)
            self._fast_timer = on
        except Exception:
            pass

    def _step(self) -> None:
        self._job = None
        began = time.perf_counter()
        t = (began - self._start) / SECONDS
        if t >= 1.0:
            self.finish()
            return
        self._photo.paste(self._turn.frame(t))
        self.root.update_idletasks()
        spent = (time.perf_counter() - began) * 1000.0
        self._job = self.root.after(max(1, int(FRAME_MS - spent)), self._step)
