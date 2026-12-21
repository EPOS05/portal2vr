# Portal 2 VR Launcher. Copyright (C) 2026 EPOS05
# SPDX-License-Identifier: GPL-3.0-only
from p2vr import steam
from p2vr.vdf import parse_vdf

NEW_FMT = '''
"libraryfolders"
{
	"0"
	{
		"path"		"C:\\\\Program Files (x86)\\\\Steam"
		"apps" { "620" "123" }
	}
	"1"
	{
		"path"		"D:\\\\SteamLibrary"
	}
}
'''
OLD_FMT = '"LibraryFolders" { "TimeNextStatsReport" "123" "1" "E:\\\\Games" }'


def test_vdf_parsing():
    d = parse_vdf(NEW_FMT)
    assert d["libraryfolders"]["1"]["path"] == "D:\\SteamLibrary"
    assert d["libraryfolders"]["0"]["apps"]["620"] == "123"


def test_library_folders_both_formats(tmp_path):
    root = tmp_path / "Steam"
    (root / "steamapps").mkdir(parents=True)
    (root / "steamapps" / "libraryfolders.vdf").write_text(NEW_FMT)
    libs = [str(p) for p in steam.library_folders(root)]
    assert "D:\\SteamLibrary" in libs and str(root) in libs
    (root / "steamapps" / "libraryfolders.vdf").write_text(OLD_FMT)
    libs = [str(p) for p in steam.library_folders(root)]
    assert "E:\\Games" in libs and "123" not in libs


def test_find_portal2_in_second_library(tmp_path, monkeypatch, game_dir):
    root = tmp_path / "Steam"
    (root / "steamapps").mkdir(parents=True)
    lib2 = tmp_path / "lib2"
    target = lib2 / "steamapps" / "common" / "Portal 2"
    target.parent.mkdir(parents=True)
    game_dir.rename(target)
    (lib2 / "steamapps" / "appmanifest_620.acf").write_text('"AppState" { "appid" "620" "installdir" "Portal 2" }')
    (root / "steamapps" / "libraryfolders.vdf").write_text(
        '"libraryfolders" { "0" { "path" "%s" } "1" { "path" "%s" } }' % (str(root).replace("\\", "\\\\"), str(lib2).replace("\\", "\\\\")))
    monkeypatch.setattr(steam, "find_steam_root", lambda: root)
    assert steam.find_portal2() == target


def test_normalize_game_dir_accepts_subfolders(game_dir):
    assert steam.normalize_game_dir(game_dir) == game_dir
    assert steam.normalize_game_dir(game_dir / "portal2") == game_dir
    assert steam.normalize_game_dir(game_dir / "bin") == game_dir
    assert steam.normalize_game_dir(game_dir.parent) is None
