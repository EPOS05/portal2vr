# Portal 2 VR Complete. Copyright (C) 2026 EPOS05
# SPDX-License-Identifier: GPL-3.0-only
"""A picture of the launcher window, drawn from its widgets, for the tile turn (tiles.py).

Not a screen capture: the screen that is about to come must be pictured before anyone has seen it. Only the kinds of
widgets and canvas items the launcher uses are drawn.
"""
from __future__ import annotations

import base64
import io
import math
import os
import tkinter as tk
from tkinter import font as tkfont
from typing import Dict, List, Tuple

from PIL import Image, ImageDraw, ImageFont

from .. import paths

_FONTS: Dict[Tuple[str, int, bool], object] = {}
_MADE: Dict[tuple, object] = {}
PAD = 3             # room around a text picture for letters that stick out


def _pil_font(family: str, size: int, bold: bool):
    key = (family, size, bold)
    if key not in _FONTS:
        style = "Bold" if bold else "Regular"
        if "Barlow" in family:
            names = [str(paths.resource("assets", "fonts", f"BarlowCondensed-{style}.ttf"))]
        elif family.startswith("Consolas"):
            names = ["consolab.ttf" if bold else "consola.ttf"]
        elif "Mono" in family:
            names = ["DejaVuSansMono.ttf"]
        else:
            names = ["segoeuib.ttf" if bold else "segoeui.ttf"]
        names.append("DejaVuSans-Bold.ttf" if bold else "DejaVuSans.ttf")
        for name in names:
            try:
                _FONTS[key] = ImageFont.truetype(name, size)
                break
            except OSError:
                pass
        else:
            _FONTS[key] = ImageFont.load_default()
    return _FONTS[key]


def _asked_size(widget: tk.Misc, spec) -> int:
    """The size the font was asked for. `actual` can answer in whole points on Windows, which loses a pixel or two."""
    try:
        parts = widget.tk.splitlist(spec) if not isinstance(spec, tkfont.Font) else (str(spec),)
        if len(parts) > 1:
            return int(parts[1])
        return int(widget.tk.call("font", "configure", parts[0], "-size"))
    except (tk.TclError, ValueError):
        return 0


class _Font:
    """The same font twice: Tk's for measuring and line breaks, Pillow's for drawing."""

    def __init__(self, widget: tk.Misc, spec) -> None:
        self.tk = tkfont.Font(widget, font=spec)
        a = self.tk.actual()
        size = _asked_size(widget, spec) or a["size"]
        px = -size if size < 0 else int(round(size * widget.winfo_fpixels("1p")))
        self.pil = _pil_font(a["family"], max(1, px), a["weight"] == "bold")
        self.ascent = self.tk.metrics("ascent")
        self.line = self.tk.metrics("linespace")

    def wrap(self, text: str, width: int) -> List[str]:
        out: List[str] = []
        for part in text.split("\n"):
            line = ""
            for word in part.split(" "):
                longer = f"{line} {word}" if line else word
                if width > 0 and line and self.tk.measure(longer) > width:
                    out.append(line)
                    line = word
                else:
                    line = longer
            out.append(line)
        return out


def _font(widget: tk.Misc, spec) -> _Font:
    """Making a Tk font object is slow, so each is made once."""
    key = (widget.tk, str(spec))
    if key not in _MADE:
        _MADE[key] = _Font(widget, spec)
    return _MADE[key]


def _colour(widget: tk.Misc, name) -> Tuple[int, int, int]:
    r, g, b = widget.winfo_rgb(str(name))
    return r >> 8, g >> 8, b >> 8


def _image(canvas: tk.Canvas, name: str) -> Image.Image:
    source = getattr(canvas, "pictures", {}).get(name)          # what it was made from: much quicker than asking Tk
    if isinstance(source, Image.Image):
        return source
    if isinstance(source, bytes):
        return Image.open(io.BytesIO(source)).convert("RGBA")
    if source is None:
        data = canvas.tk.call(name, "data", "-format", "png")
        source = io.BytesIO(base64.b64decode(data) if isinstance(data, str) else data)
    return Image.open(source).convert("RGBA")


def text_picture(widget: tk.Misc, text: str, spec, fill: str, width: int = 0):
    """Text as a see-through picture, plus its size. The window itself shows text this way, so that the pictures made
    of it for the tile turn are the very same and nothing moves when a turn starts or ends. None if it is empty."""
    font = _font(widget, spec)
    lines = font.wrap(text, width)
    wide = max(1, max(int(math.ceil(font.pil.getlength(s))) for s in lines))
    high = font.line * len(lines)
    colour = _colour(widget, fill)
    img = Image.new("RGBA", (wide + 2 * PAD, high + 2 * PAD), colour + (0,))
    draw = ImageDraw.Draw(img)
    for i, line in enumerate(lines):
        _line(draw, PAD, PAD + i * font.line, line, font, colour + (255,))
    return img, wide, high


def _line(draw: ImageDraw.ImageDraw, x: float, top: float, text: str, font: _Font, fill) -> None:
    draw.text((x, top + font.ascent), text, font=font.pil, fill=fill, anchor="ls")


def _canvas(c: tk.Canvas, size: Tuple[int, int]) -> Image.Image:
    img = Image.new("RGB", size, _colour(c, c.cget("bg")))
    draw = ImageDraw.Draw(img)
    for item in c.find_all():
        if c.itemcget(item, "state") == "hidden":
            continue
        kind, xy = c.type(item), [int(round(v)) for v in c.coords(item)]
        if kind == "rectangle":
            x0, y0, x1, y1 = xy
            fill, outline = c.itemcget(item, "fill"), c.itemcget(item, "outline")
            if fill and x1 > x0 and y1 > y0:
                draw.rectangle((x0, y0, x1 - 1, y1 - 1), fill=_colour(c, fill))
            if outline:
                width = max(1, int(round(float(c.itemcget(item, "width")))))
                grow = width // 2
                past = width - grow - 1                  # how Tk centres a wide line on the edge
                box = (x0 - grow, y0 - grow, x1 + past, y1 + past)
                if box[2] >= box[0] and box[3] >= box[1]:
                    draw.rectangle(box, outline=_colour(c, outline), width=width)
        elif kind == "polygon":
            draw.polygon(xy, fill=_colour(c, c.itemcget(item, "fill")))
        elif kind == "image":
            name = c.itemcget(item, "image")
            picture = _image(c, name)
            box = c.bbox(item)
            img.paste(picture, (box[0], box[1]), picture)
    return img


def _entry(w: tk.Entry, size: Tuple[int, int]) -> Image.Image:
    img = Image.new("RGB", size, _colour(w, w.cget("bg")))
    draw = ImageDraw.Draw(img)
    edge = w.winfo_pixels(w.cget("highlightthickness"))
    if edge:
        colour = w.cget("highlightcolor") if w.focus_displayof() == w else w.cget("highlightbackground")
        draw.rectangle((0, 0, size[0] - 1, size[1] - 1), outline=_colour(w, colour), width=edge)
    font = _font(w, w.cget("font"))
    inset = edge + w.winfo_pixels(w.cget("bd"))
    inner = img.crop((inset, inset, max(inset + 1, size[0] - inset), max(inset + 1, size[1] - inset)))
    _line(ImageDraw.Draw(inner), 1, (size[1] - font.line) // 2 - inset,
          w.get()[w.index("@0"):], font, _colour(w, w.cget("fg")))
    img.paste(inner, (inset, inset))                # long text stops at the border, as in Tk
    return img


def picture(root: tk.Misc, skip: tk.Misc = None) -> Image.Image:
    """The window as it is (or is about to be) painted, without `skip`."""
    out = Image.new("RGB", (root.winfo_width(), root.winfo_height()), _colour(root, root.cget("bg")))
    origin = (root.winfo_rootx(), root.winfo_rooty())

    def walk(w: tk.Misc) -> None:
        for name in root.tk.splitlist(root.tk.call("winfo", "children", str(w))):       # lowest first
            child = root.nametowidget(name)
            if child is skip or child.winfo_toplevel() is not root or not child.winfo_ismapped():
                continue
            size = (child.winfo_width(), child.winfo_height())
            if isinstance(child, tk.Canvas):
                part = _canvas(child, size)
            elif isinstance(child, tk.Entry):
                part = _entry(child, size)
            else:
                part = Image.new("RGB", size, _colour(child, child.cget("bg")))
            out.paste(part, (child.winfo_rootx() - origin[0], child.winfo_rooty() - origin[1]))
            walk(child)

    walk(root)
    return out
