# Portal 2 VR Complete. Copyright (C) 2026 EPOS05
# SPDX-License-Identifier: GPL-3.0-only
"""The launcher's menu canvas: clicks must land even while the status refresh keeps rebuilding the rows, and pointing
at things must not repaint everything (that made the Advanced dialog's entry flicker)."""
import pytest

tk = pytest.importorskip("tkinter")

from p2vr.ui.window import GameMenu, MenuButton, MenuRow


@pytest.fixture
def root():
    try:
        r = tk.Tk()
    except tk.TclError:
        pytest.skip("no display")
    yield r
    r.destroy()


def build(clicked, entry=None):
    rows = [MenuRow("Portal 2", value="C:/Games/Portal 2", dot="#2e9e62", buttons=[("FIND", lambda: clicked.append("find"), True)]),
            MenuRow("VR mod switch", kind="toggle", on=True, click=lambda: clicked.append("toggle"))]
    if entry is not None:
        rows.insert(0, MenuRow("Launch options", kind="entry", sub="help", widget=entry))
    buttons = [[MenuButton("ADVANCED", lambda: clicked.append("advanced")),
                MenuButton("REMOVE VR MOD", lambda: clicked.append("remove"))]]
    return rows, buttons          # new objects every call, like LauncherWindow.refresh()


def make(root, clicked, entry=None):
    m = GameMenu(root, 720, 1.0, "STATUS")
    m.pack()
    m.set(*build(clicked, entry))
    root.update()
    return m


def centre(m, key):
    x0, y0, x1, y1 = next(r for k, r in m._hits if k == key)
    return (x0 + x1) // 2, (y0 + y1) // 2


def click(m, key, between=None):
    x, y = centre(m, key)
    m.event_generate("<Motion>", x=x, y=y)
    m.event_generate("<ButtonPress-1>", x=x, y=y)
    if between:
        between()
    m.event_generate("<ButtonRelease-1>", x=x, y=y)
    m.update()


def test_bottom_buttons_click_first_time_after_refreshes(root):
    clicked = []
    m = make(root, clicked)
    for _ in range(3):
        m.set(*build(clicked))                  # the 250 ms status refresh
        click(m, ("btn", 0, 0))
    assert clicked == ["advanced"] * 3          # used to need a second click after every refresh
    click(m, ("btn", 0, 1))
    assert clicked[-1] == "remove"


def test_refresh_between_press_and_release_keeps_the_click(root):
    clicked = []
    m = make(root, clicked)
    click(m, ("btn", 0, 0), between=lambda: m.set(*build(clicked)))
    click(m, ("row", 1), between=lambda: m.set(*build(clicked)))
    click(m, ("rowbtn", 0, 0), between=lambda: m.set(*build(clicked)))
    assert clicked == ["advanced", "toggle", "find"]


def test_disabled_button_does_nothing(root):
    clicked = []
    m = make(root, clicked)
    rows, buttons = build(clicked)
    buttons[0][1].enabled = False
    m.set(rows, buttons)
    click(m, ("btn", 0, 1))
    assert clicked == []


def test_pointing_does_not_redraw_everything_or_touch_the_entry(root):
    clicked = []
    entry = tk.Entry(root)
    m = make(root, clicked, entry)
    draws, places = [], []
    orig_draw, orig_place = m._draw, entry.place
    m._draw = lambda: (draws.append(1), orig_draw())
    entry.place = lambda **kw: (places.append(kw), orig_place(**kw))
    entry.place_forget = lambda: places.append("forget")

    for _ in range(3):
        for key in (("btn", 0, 0), ("btn", 0, 1), ("row", 2), ("rowbtn", 1, 0)):
            x, y = centre(m, key)
            m.event_generate("<Motion>", x=x, y=y)
        m.set(*build(clicked, entry))           # refresh with unchanged state
    m.update()
    assert draws == [] and places == []


def test_changed_value_repaints_only_that_row(root):
    clicked = []
    m = make(root, clicked)
    seen = []
    orig = m._paint_row
    m._paint_row = lambda i: (seen.append(i), orig(i))
    rows, buttons = build(clicked)
    rows[1].on = False
    m.set(rows, buttons)
    assert seen == [1]


def test_advanced_reset_options_restores_every_option(root):
    """RESET OPTIONS used to touch only the launch options text, so with default text nothing seemed to happen."""
    from types import SimpleNamespace
    from p2vr.settings import Settings
    from p2vr.ui.window import AdvancedScreen

    s = Settings(launch_options="-foo", launch_mode="steam", check_updates_on_start=False,
                 include_prereleases=False, keep_vr_settings=False)
    win = SimpleNamespace(root=root, px=lambda v: int(v), scale=1.0, width=720, _draw_header=lambda c, m: 18,
                          back=lambda: None,
                          core=SimpleNamespace(settings=s, game_dir=None, update_setting=lambda *a: None, busy=False,
                                               latest_release=None, latest_launcher=None,
                                               update_available=lambda: False, launcher_update_available=lambda: False, checking=False))
    dlg = AdvancedScreen(win)
    assert dlg.vals == {"steam": True, "check": False, "pre": False, "keep": False}
    dlg.reset()
    d = Settings()
    assert dlg.entry.get() == d.launch_options
    assert dlg.vals == {"steam": False, "check": True, "pre": True, "keep": True}
    dlg.destroy()


def test_toggle_shows_arrows_only_when_pointed_at(root):
    clicked = []
    m = make(root, clicked)
    polygons = lambda: [i for i in m.find_all() if m.type(i) == "polygon"]
    idle = len(polygons())
    toggle_key = next(k for k, _ in m._hits if k[0] == "row" and k != ("row", 0))
    x, y = centre(m, toggle_key)
    m.event_generate("<Motion>", x=x, y=y)
    m.update()
    assert len(polygons()) == idle + 2           # an arrow on each side while pointed at
    m.event_generate("<Leave>")
    m.update()
    assert len(polygons()) == idle               # and none when it is idle


def test_long_value_scrolls_while_pointed_at_and_shows_everything(root):
    long_path = r"D:\Games\SteamLibrary\steamapps\common\Portal 2 With A Very Long Folder Name"
    m = make(root, [])
    m.set([MenuRow("Portal 2", value=long_path)], [])
    root.update()
    assert m._truncated(0)
    room = m._value_room(0)
    seen = set()
    for tick in range(0, 200):
        m._mq_ticks = tick
        w = m._marquee_window(long_path, room)
        assert m.f_row.measure(w) <= room or len(w) == 1
        seen.add(w)
    assert any(w.endswith("Folder Name") for w in seen)      # the end of the text does get shown
    assert any(w.startswith("D:\\") for w in seen)
