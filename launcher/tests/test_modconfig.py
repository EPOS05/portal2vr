# Portal 2 VR Launcher. Copyright (C) 2026 EPOS05
# SPDX-License-Identifier: GPL-3.0-only
from p2vr.modconfig import OPTION_BY_KEY, OPTIONS, ConfigFile, coerce


def test_defaults_match_shipped_file(mod_source):
    cfg = ConfigFile.load(mod_source / "VR" / "config.txt")
    for o in OPTIONS:
        assert cfg.has(o.key), o.key
        assert cfg.get(o) == o.default, o.key


def test_edit_preserves_comments_and_style(mod_source):
    cfg = ConfigFile.load(mod_source / "VR" / "config.txt")
    cfg.set(OPTION_BY_KEY["VRScale"], 50)
    cfg.set(OPTION_BY_KEY["SnapTurning"], True)       # file uses true/false
    cfg.set(OPTION_BY_KEY["RenderWindow"], True)      # file uses 0/1
    text = cfg.text()
    assert "VRScale=50.0 # Real word units" in text
    assert "SnapTurning=true" in text
    assert "RenderWindow=1 #" in text
    assert text.count("\n") == (mod_source / "VR" / "config.txt").read_text().count("\n")


def test_crlf_and_missing_trailing_newline():
    cfg = ConfigFile("A=1\r\nTurnSpeed=0.15")
    cfg.set(OPTION_BY_KEY["TurnSpeed"], 0.3)
    cfg.set(OPTION_BY_KEY["IPDScale"], 1.1)          # appended
    assert cfg.text() == "A=1\r\nTurnSpeed=0.3\r\nIPDScale=1.1\r\n"


def test_merge_missing_keeps_user_values():
    user = ConfigFile("TurnSpeed=0.9\nSnapTurning=true\n")
    defaults = ConfigFile("TurnSpeed=0.15\nSnapTurning=false\nNewOption=7 # new in v2\n")
    added = user.merge_missing(defaults)
    assert added == ["NewOption"]
    assert user.get_raw("TurnSpeed") == "0.9"
    assert user.get_raw("SnapTurning") == "true"
    assert "NewOption=7 # new in v2" in user.text()


def test_coerce_clamps_and_survives_garbage():
    speed = OPTION_BY_KEY["TurnSpeed"]
    assert coerce(speed, 99) == speed.max
    assert coerce(speed, -5) == speed.min
    assert coerce(speed, "abc") == speed.default
    assert coerce(OPTION_BY_KEY["AntiAliasing"], 3) == 0          # not an allowed choice
    assert coerce(OPTION_BY_KEY["AntiAliasing"], 4) == 4
    assert coerce(OPTION_BY_KEY["LeftHanded"], "TRUE") is True


def test_unknown_keys_survive():
    cfg = ConfigFile("# header\nFutureThing=abc # keep me\nTurnSpeed=0.2\n")
    cfg.set(OPTION_BY_KEY["TurnSpeed"], 0.25)
    assert "FutureThing=abc # keep me" in cfg.text()
    assert "# header" in cfg.text()
