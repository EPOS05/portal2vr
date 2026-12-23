# Portal 2 VR Complete. Copyright (C) 2026 EPOS05
# SPDX-License-Identifier: GPL-3.0-only
"""The tile turn between the screens."""
import time
from pathlib import Path

import pytest

tk = pytest.importorskip("tkinter")
Image = pytest.importorskip("PIL.Image")

from p2vr.ui.tiles import TileWipe, Turn

BG = (20, 24, 29)


def screens():
    a, b = Image.new("RGB", (400, 300), BG), Image.new("RGB", (400, 300), BG)
    a.paste((200, 200, 200), (40, 80, 360, 240))
    b.paste((90, 160, 200), (40, 80, 360, 200))
    for s in (a, b):
        s.paste((255, 255, 255), (10, 10, 60, 30))          # a header both share
    return a, b


@pytest.mark.parametrize("closing", [False, True])
def test_turn_goes_from_one_screen_to_the_other(closing):
    a, b = screens()
    turn = Turn(a, b, (40, 80, 360, 240), 90, (40, 80), closing, BG)
    assert turn.frame(0.0).tobytes() == a.tobytes()
    assert turn.frame(1.0).tobytes() == b.tobytes()
    early = turn.frame(0.33)
    first, last = ((300, 100), (60, 210)) if closing else ((60, 100), (300, 210))
    assert early.getpixel(first) != a.getpixel(first)       # the sweep has started on its own side
    assert early.getpixel(last) == a.getpixel(last)         # and not reached the other


@pytest.fixture
def root():
    try:
        r = tk.Tk()
    except tk.TclError:
        pytest.skip("no display")
    r.geometry("600x500")
    r.attributes("-topmost", True)              # a screen grab must not catch another program's window
    r.update()
    yield r
    r.destroy()


def test_swaps_once_under_the_overlay_and_leaves_nothing_behind(root):
    wipe, seen = TileWipe(root), []
    wipe.start(lambda: seen.append(tk.Frame(root).pack()))
    assert wipe.busy and len(seen) == 1 and wipe.overlay.winfo_ismapped()
    end = time.time() + 5
    while wipe.busy and time.time() < end:
        root.update()
        time.sleep(0.005)
    assert not wipe.busy and wipe.overlay is None and len(seen) == 1


def test_finish_and_restart_never_lose_a_swap(root):
    wipe, seen = TileWipe(root), []
    wipe.start(lambda: seen.append("a"))
    wipe.start(lambda: seen.append("b"), back=True)         # the first one lands right away
    assert seen == ["a", "b"]
    wipe.finish()
    assert seen == ["a", "b"] and root.winfo_children() == []


def test_the_picture_of_the_window_matches_the_window(root):
    """Any difference shows as things jumping when a turn starts."""
    from PIL import ImageChops, ImageGrab
    from p2vr.ui import raster
    from p2vr.ui.window import Caption, GameMenu, MenuButton, MenuRow

    menu = GameMenu(root, 600, 1.0, "STATUS")
    menu.pack()
    menu.set([MenuRow("Portal 2", value="C:/Games/Portal 2", dot="#2e9e62"), MenuRow("Switch", kind="toggle", on=True)],
             [[MenuButton("ADVANCED", lambda: None)]])
    Caption(root, 500, "VR SETTINGS ARE IN THE GAME", ("DejaVu Sans", -17), "#eef0f2").pack(anchor="w")
    root.geometry("600x500+0+0")
    root.update()
    time.sleep(0.2)
    root.update()
    x, y = root.winfo_rootx(), root.winfo_rooty()
    try:
        real = ImageGrab.grab((x, y, x + 600, y + 500)).convert("RGB")
    except OSError:
        pytest.skip("cannot read the screen here")
    off = ImageChops.difference(real, raster.picture(root)).convert("L").point(lambda v: 255 if v > 8 else 0)
    assert off.histogram()[255] < 60


def test_text_box_is_there_from_the_start_and_keeps_long_text_inside(root):
    from p2vr.ui import raster
    from p2vr.ui.window import GameMenu, MenuRow, TextBox

    menu = GameMenu(root, 600, 1.0, "ADVANCED")
    menu.pack()
    box = TextBox(menu, ("Barlow Condensed", -21), "-insecure " * 30)
    menu.set([MenuRow("Launch options", kind="entry", widget=box)], [])
    root.update()
    assert box.winfo_ismapped()
    x0, y0, x1, y1 = menu._field_box(0)
    assert x0 < box.winfo_x() and box.winfo_x() + box.winfo_width() < x1
    shown = raster.picture(root)
    assert shown.getpixel((x1 - 2, (y0 + y1) // 2)) == (255, 255, 255)     # nothing runs over the right side


@pytest.mark.parametrize("focused", [False, True])
def test_text_box_looks_the_same_on_screen_and_in_the_tile_turn(root, focused):
    """Otherwise its text shifts when a turn starts or ends."""
    from PIL import ImageChops, ImageGrab
    from p2vr.ui import raster
    from p2vr.ui.window import TextBox

    box = TextBox(root, ("DejaVu Sans", -21), "-insecure -novid -width 1920")
    box.BLINK_MS = 60000                                    # the caret holds still
    box.place(x=10, y=10, width=400, height=34)
    root.geometry("440x60+0+0")
    root.update()
    if focused:
        box.focus_force()
    time.sleep(0.2)
    root.update()
    x, y = box.winfo_rootx(), box.winfo_rooty()
    drawn = raster.picture(root).crop((10, 10, 410, 44))
    until = time.time() + 3
    while True:                     # Windows may still be animating the new window in, so look again for a while
        try:
            real = ImageGrab.grab((x, y, x + 400, y + 34)).convert("RGB")
        except OSError:
            pytest.skip("cannot read the screen here")
        off = ImageChops.difference(real, drawn).convert("L").point(lambda v: 255 if v > 8 else 0)
        if off.histogram()[255] < 20 or time.time() > until:
            break
        time.sleep(0.1)
        root.update()
    count = off.histogram()[255]
    if count >= 20:                                         # keep what was compared, to see what differs
        folder = Path(__file__).resolve().parent.parent / "screen_debug"
        folder.mkdir(exist_ok=True)
        for name, image in (("screen", real), ("drawn", drawn), ("difference", off)):
            image.save(folder / f"textbox-{focused}-{name}.png")
    assert count < 20, f"differs inside {off.getbbox()}, scaling {root.winfo_fpixels('1i') / 96:.0%}"


def test_text_box_types_copies_and_pastes(root):
    from p2vr.ui.window import TextBox

    box = TextBox(root, ("DejaVu Sans", -21), "-novid")
    box.place(x=0, y=0, width=300, height=34)
    root.update()
    box.focus_force()
    root.update()
    box.event_generate("<KeyPress>", keysym="space")
    box.event_generate("<KeyPress>", keysym="x")
    assert box.get() == "-novid x"
    box.event_generate("<Control-a>")
    box.event_generate("<Control-c>")
    box.event_generate("<KeyPress>", keysym="End")
    box.event_generate("<Control-v>")
    assert box.get() == "-novid x-novid x"


@pytest.mark.parametrize("closing", [False, True])
def test_every_tile_of_the_dialog_turns_even_where_nothing_changes(closing):
    a, b = screens()
    turn = Turn(a, b, (40, 80, 360, 240), 90, (40, 80), closing, BG)
    turned = {box for box, *_ in turn.tiles}
    for x in range(40, 360, 90):
        for y in range(80, 240, 90):
            assert (x, y, x + 90, y + 90) in turned
    assert turn.tiles and not any(box[0] <= 20 and box[1] < 0 < box[3] - 40 for box in turned)     # the header stays
