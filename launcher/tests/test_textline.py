# Portal 2 VR Complete. Copyright (C) 2026 EPOS05
# SPDX-License-Identifier: GPL-3.0-only
"""The keyboard handling of the launch options box."""
from p2vr.ui.textline import TextLine


def press(line, *keys, **held):
    for key in keys:
        line.key(key, key if len(key) == 1 else "", **held)


def test_typing_and_deleting():
    line = TextLine("-insecure")
    press(line, " ", "-", "x")
    assert line.text == "-insecure -x"
    press(line, "BackSpace", "Home", "Delete")
    assert (line.text, line.cursor) == ("insecure -", 0)
    press(line, "BackSpace")
    assert line.text == "insecure -"


def test_selection_is_replaced_and_words_are_jumped():
    line = TextLine("-novid -width 1280")
    press(line, "Left", ctrl=True)
    assert line.cursor == 14
    press(line, "End", shift=True)
    assert line.selected() == "1280"
    line.insert("19\n20")
    assert line.text == "-novid -width 19 20"
    line.select_all()
    press(line, "a")
    assert line.text == "a"


def test_other_keys_are_left_alone():
    line = TextLine("x")
    assert not line.key("Escape", "\x1b")
    assert not line.key("Tab", "\t")
    assert line.text == "x"
