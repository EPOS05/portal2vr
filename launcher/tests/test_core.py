# Portal 2 VR Complete. Copyright (C) 2026 EPOS05
# SPDX-License-Identifier: GPL-3.0-only
import json
import time
from pathlib import Path

import pytest

from p2vr import paths
from p2vr.core import LauncherCore, version_key
from p2vr.updater import UpdateError
from p2vr.installer import ModState
from p2vr.settings import DEFAULT_LAUNCH_OPTIONS, Settings

REAL_DATA_DIR = paths.data_dir     # taken at import, before the fixture swaps it out


@pytest.fixture
def core(game_dir, mod_source, monkeypatch):
    monkeypatch.setattr(paths, "bundled_mod_dir", lambda: mod_source)
    monkeypatch.setattr("p2vr.steam.find_portal2", lambda: None)
    c = LauncherCore()
    ok, _ = c.set_game_path(str(game_dir))
    assert ok
    return c


def wait(core, timeout=10):
    end = time.time() + timeout
    while core.busy and time.time() < end:
        time.sleep(0.02)
    assert not core.busy


def test_version_ordering():
    assert version_key("v0.2.0") > version_key("v0.2.0-preview.3")
    assert version_key("v0.2.0-preview.2") > version_key("v0.2.0-preview.1")
    assert version_key("v0.10.0") > version_key("v0.9.9")
    assert version_key(None) < version_key("v0.0.1")


def test_bad_game_folder_rejected(core, tmp_path):
    ok, msg = core.set_game_path(str(tmp_path))
    assert not ok and "portal2.exe" in msg


def launched_text(game_dir, timeout=5):
    for _ in range(int(timeout / 0.05)):
        if (game_dir / "launched.txt").exists():
            time.sleep(0.05)
            return (game_dir / "launched.txt").read_text()
        time.sleep(0.05)
    return None


def fake_procs(monkeypatch, portal2=False):
    monkeypatch.setattr("p2vr.procs.snapshot", lambda: {"steam": True, "steamvr": True, "portal2": portal2})

    def fake_start(command, cwd=None):
        """Record what would have been started (the same on every OS; a fake portal2.exe can't run on Windows)."""
        text = command if isinstance(command, str) else " ".join(command)
        (Path(cwd) / "launched.txt").write_text(f"{text}\n{cwd}\n")
    monkeypatch.setattr("p2vr.procs.start_detached", fake_start)


def test_install_play_uninstall_flow(core, game_dir, monkeypatch):
    fake_procs(monkeypatch)
    assert not core.play()                     # VR needs the mod first
    assert core.install()
    wait(core)
    assert core.status(force=True).state == ModState.INSTALLED
    assert core.play()
    wait(core)
    out = launched_text(game_dir)
    assert "-insecure" in out and "-width 1280" in out
    assert str(game_dir) in out                    # started in the game folder
    assert core.status(force=True).state == ModState.INSTALLED
    assert core.uninstall()
    wait(core)
    assert core.status(force=True).state == ModState.NOT_INSTALLED


def test_switch_off_then_play_vr_turns_it_back_on(core, game_dir, monkeypatch):
    fake_procs(monkeypatch)
    core.install(); wait(core)
    core.switch(False); wait(core)
    assert core.status(force=True).state == ModState.DISABLED
    assert not (game_dir / "bin" / "d3d9.dll").exists()      # Portal 2 from Steam now starts like the normal game

    assert core.play()
    wait(core)
    assert core.status(force=True).state == ModState.INSTALLED
    assert (game_dir / "bin" / "d3d9.dll").is_file()
    assert "-insecure" in launched_text(game_dir)


def test_play_needs_the_mod(core, monkeypatch):
    fake_procs(monkeypatch)
    assert not core.play()


def test_updating_while_switched_off_keeps_it_off(core, mod_source, game_dir, monkeypatch):
    fake_procs(monkeypatch)
    core.install(); wait(core)
    core.switch(False); wait(core)
    (mod_source / "bin" / "openvr_api.dll").write_bytes(b"newer")
    core.install(); wait(core)
    st = core.status(force=True)
    assert st.state == ModState.DISABLED
    assert not (game_dir / "bin" / "d3d9.dll").exists()


@pytest.mark.parametrize("switched_off", [False, True])
def test_updating_an_installed_mod_reinstalls_it(core, monkeypatch, switched_off):
    fake_procs(monkeypatch)
    core.install(); wait(core)
    if switched_off:
        core.switch(False); wait(core)
    core.latest_release = type("Release", (), {"tag": "v99.0.0"})()
    assert core.update_action()[0] == "update_files"
    monkeypatch.setattr("p2vr.core.download_and_stage", lambda *a, **k: None)
    core.update_mod(); wait(core)
    assert core.status(force=True).state == (ModState.DISABLED if switched_off else ModState.INSTALLED)


def test_install_action_follows_state(core, monkeypatch):
    fake_procs(monkeypatch)
    assert core.install_action()[0] == "install"
    core.install(); wait(core)
    assert core.install_action() is None
    core.switch(False); wait(core)
    assert core.install_action() is None
    (core.game_dir / "bin" / "d3d9.dll.vr_off").unlink()
    core.invalidate_status()
    assert core.install_action()[0] == "repair"


def test_mod_files_can_be_updated_once_the_mod_is_removed(core, game_dir, monkeypatch):
    fake_procs(monkeypatch)
    core.latest_release = type("Release", (), {"tag": "v99.0.0"})()
    core.install(); wait(core)
    core.uninstall(); wait(core)
    assert core.install_action()[0] == "install"
    assert core.update_action()[0] == "update_files"

    downloaded = []
    monkeypatch.setattr("p2vr.core.download_and_stage", lambda release, dest, progress=None, cancel=None, **kw: downloaded.append(dest))
    assert core.perform("update_files")
    wait(core)
    assert downloaded == [paths.data_dir()]
    assert not (game_dir / "bin" / "d3d9.dll").exists()      # updating the files doesn't install them


def test_where_the_mod_files_are(tmp_path, monkeypatch, isolated_data_dir):
    assert paths.bundled_mod_dir() == paths.app_dir().parent / "modfiles"       # from source: the repository's
    assert paths.downloaded_mod_dir() == isolated_data_dir / "modfiles"

    monkeypatch.setattr("sys.frozen", True, raising=False)
    monkeypatch.setattr(paths, "app_dir", lambda: tmp_path / "launcher")
    monkeypatch.setattr(paths, "data_dir", REAL_DATA_DIR)
    assert paths.bundled_mod_dir() == paths.downloaded_mod_dir() == tmp_path / "launcher" / "data" / "modfiles"


def test_refuses_to_touch_files_while_game_runs(core, monkeypatch):
    monkeypatch.setattr("p2vr.procs.snapshot", lambda: {"steam": True, "steamvr": True, "portal2": True})
    core.install()
    wait(core)
    assert core.status(force=True).state == ModState.NOT_INSTALLED
    assert "running" in core.last_message().text and core.last_message().level == "error"


def test_second_task_is_rejected_while_busy(core):
    import threading
    gate = threading.Event()
    assert core.start_task("slow", gate.wait)
    assert not core.start_task("other", lambda: None)
    gate.set()
    wait(core)


def test_a_slow_update_check_blocks_nothing(core, monkeypatch):
    import threading
    gate = threading.Event()

    def slow(*args, **kwargs):
        gate.wait(10)
        raise UpdateError("offline")

    monkeypatch.setattr("p2vr.core.fetch_bundle", slow)
    assert core.check_update()
    assert core.checking and not core.busy
    assert not core.check_update()                  # one check at a time
    assert core.start_task("Installing", lambda: None)
    wait(core)
    assert core.checking                            # still waiting for the network, and it held nothing up
    gate.set()
    end = time.time() + 10
    while core.checking and time.time() < end:
        time.sleep(0.02)
    assert not core.checking and core.update_error == "offline"


def test_task_exception_is_reported_not_raised(core):
    def boom():
        raise RuntimeError("kaboom")
    core.start_task("boom", boom)
    wait(core)
    assert "kaboom" in core.last_message().text


def test_update_available_logic(core):
    from p2vr.updater import ReleaseInfo
    mk = lambda tag: ReleaseInfo(tag, tag, False, "", "m.zip", "u", 1, None, "")
    have = core.source_version()
    core.latest_release = mk(have)
    assert not core.update_available()
    core.latest_release = mk("v99.0.0")
    assert core.update_available()


def test_launcher_update_available_logic(core):
    from p2vr import __version__
    from p2vr.updater import ReleaseInfo
    mk = lambda tag: ReleaseInfo(tag, tag, False, "", "l.exe", "u", 1, None, "")
    assert not core.launcher_update_available()
    core.latest_launcher = mk(f"launcher-v{__version__}")
    assert not core.launcher_update_available()
    core.latest_launcher = mk("launcher-v99.0.0")
    assert core.launcher_update_available()


def test_settings_corrupt_file_is_backed_up_not_wiped(isolated_data_dir):
    path = Settings.file_path()
    path.write_text("{ not json")
    s, warn = Settings.load()
    assert warn and s.launch_options == DEFAULT_LAUNCH_OPTIONS
    assert path.with_suffix(".json.bad").read_text() == "{ not json"


def test_settings_ignores_unknown_and_wrongly_typed_keys(isolated_data_dir):
    Settings.file_path().write_text(json.dumps({"keep_vr_settings": "yes", "portal2_path": "C:/x", "junk": 1, "launch_mode": "weird"}))
    s, warn = Settings.load()
    assert s.portal2_path == "C:/x" and s.launch_mode == "exe" and warn is None




@pytest.mark.parametrize("frozen", [False, True])
def test_data_is_always_next_to_the_launcher(tmp_path, monkeypatch, frozen):
    """Built or from source: `data` beside the launcher, whatever the per-user folders say."""
    monkeypatch.setattr("sys.frozen", frozen, raising=False)
    monkeypatch.setattr(paths, "app_dir", lambda: tmp_path / "launcher")
    monkeypatch.setenv("APPDATA", str(tmp_path / "roaming"))
    monkeypatch.setenv("XDG_CONFIG_HOME", str(tmp_path / "roaming"))
    assert REAL_DATA_DIR() == tmp_path / "launcher" / "data"
    assert not (tmp_path / "roaming").exists()
