# Portal 2 VR Complete. Copyright (C) 2026 EPOS05
# SPDX-License-Identifier: GPL-3.0-only
"""UI-independent brain of the launcher.

The window drives this class and simply *polls* its public state (busy / progress / log / procs / status).
That keeps all threading in one place: long jobs run through `start_task`, everything else is quick.

What the launcher is for: installing the VR mod, and starting Portal 2 either *in VR* or *normally*. The mod
replaces game files, so "normally" means switching those files off first (installer.set_enabled) - launching does
that automatically. VR settings live inside the game now (pause menu), not here.
"""
from __future__ import annotations

import logging
import logging.handlers
import os
import re
import shlex
import threading
import time
import urllib.parse
from collections import deque
from dataclasses import dataclass
from pathlib import Path
from typing import Callable, Deque, Dict, Optional, Tuple

from . import __version__, paths, procs, selfupdate, steam
from .fsutil import HashCache
from .installer import MANIFEST, InstallError, Installer, ModState, ModStatus
from .settings import DEFAULT_LAUNCH_OPTIONS, Settings
from .updater import (LAUNCHER_TAG_PREFIX, ReleaseInfo, UpdateError, download_and_stage, fetch_bundle, read_version)

log = logging.getLogger("p2vr.core")


@dataclass
class LogLine:
    ts: float
    level: str       # info | ok | warn | error
    text: str


def version_key(tag: Optional[str]) -> tuple:
    """Loose ordering for tags like v0.2.0-preview.1 (a final release outranks its previews)."""
    if not tag:
        return ((), 0, ())
    base, _, pre = tag.lstrip("vV").partition("-")
    nums = tuple(int(n) for n in re.findall(r"\d+", base))
    pre_nums = tuple(int(n) for n in re.findall(r"\d+", pre))
    return (nums, 0 if pre else 1, pre_nums)


def setup_file_logging(name: str = "launcher.log") -> None:
    root = logging.getLogger("p2vr")
    if any(isinstance(h, logging.handlers.RotatingFileHandler) for h in root.handlers):
        return
    root.setLevel(logging.DEBUG)
    try:
        handler = logging.handlers.RotatingFileHandler(
            paths.data_dir() / name, maxBytes=512_000, backupCount=2, encoding="utf-8", delay=True)
        handler.setFormatter(logging.Formatter("%(asctime)s %(levelname)s %(name)s: %(message)s"))
        root.addHandler(handler)
    except OSError:
        pass
    logging.raiseExceptions = False


@dataclass
class PrimaryAction:
    """What the big main button should say/do right now (shared by the desktop and VR UIs)."""
    id: str            # detect | install | repair | download | launch | running | busy
    label: str
    hint: str
    enabled: bool


class LauncherCore:
    def __init__(self, log_name: str = "launcher.log") -> None:
        setup_file_logging(log_name)
        self.settings, warning = Settings.load()
        self.hashes = HashCache()
        self._lock = threading.RLock()

        # observable state ---------------------------------------------------
        self.log_lines: Deque[LogLine] = deque(maxlen=500)
        self.log_version = 0
        self.busy: Optional[str] = None
        self.checking = False                       # looking for updates, beside (never instead of) a task
        self.progress: Optional[float] = None       # 0..1, None = idle / indeterminate
        self.progress_text = ""
        self.procs: Dict[str, bool] = {"steam": False, "steamvr": False, "portal2": False}
        self.latest_release: Optional[ReleaseInfo] = None
        self.latest_launcher: Optional[ReleaseInfo] = None
        self.update_error: Optional[str] = None
        self.restart_requested = False          # the window closes so the launcher can be replaced
        self.manual_update_page: Optional[str] = None
        self.cancel_event = threading.Event()

        self._status_cache: Tuple[float, Optional[ModStatus]] = (0.0, None)
        self._monitor: Optional[threading.Thread] = None
        self._monitor_stop = threading.Event()

        if warning:
            self.log(warning, "warn")
        if not self.settings.portal2_path:
            found = steam.find_portal2()
            if found:
                self.settings.portal2_path = str(found)
                self.settings.save()
                self.log(f"Found Portal 2 automatically: {found}", "ok")

    # ------------------------------------------------------------------ logging
    def log(self, text: str, level: str = "info") -> None:
        with self._lock:
            self.log_lines.append(LogLine(time.time(), level, text))
            self.log_version += 1
        {"error": log.error, "warn": log.warning}.get(level, log.info)(text)

    def last_message(self, max_age: float = 1e9) -> Optional[LogLine]:
        with self._lock:
            if self.log_lines and time.time() - self.log_lines[-1].ts <= max_age:
                return self.log_lines[-1]
        return None

    def _progress(self, frac: Optional[float], text: str = "") -> None:
        self.progress, self.progress_text = frac, text

    # ------------------------------------------------------------------ paths / source
    @property
    def game_dir(self) -> Optional[Path]:
        p = self.settings.portal2_path
        return Path(p) if p else None

    def source_dir(self) -> Path:
        """Newest of: the downloaded mod files vs. the ones that came with the launcher."""
        bundled, downloaded = paths.bundled_mod_dir(), paths.downloaded_mod_dir()
        def valid(d: Path) -> bool:
            return (d / "bin" / "d3d9.dll").is_file()
        if valid(downloaded) and valid(bundled):
            if version_key(read_version(bundled)) > version_key(read_version(downloaded)):
                return bundled
            return downloaded
        return downloaded if valid(downloaded) else bundled

    def source_version(self) -> Optional[str]:
        return read_version(self.source_dir())

    def installer(self) -> Optional[Installer]:
        if not self.game_dir:
            return None
        return Installer(self.source_dir(), self.game_dir, hashes=self.hashes)

    def status(self, force: bool = False) -> ModStatus:
        now = time.monotonic()
        ts, cached = self._status_cache
        if not force and cached is not None and now - ts < 1.5:
            return cached
        inst = self.installer()
        st = inst.status() if inst else ModStatus(ModState.NO_GAME)
        self._status_cache = (now, st)
        return st

    def invalidate_status(self) -> None:
        self._status_cache = (0.0, None)

    def mod_in_game(self) -> bool:
        """Is the mod in the Portal 2 folder (switched on or off)? Its files must not be updated then."""
        state = self.status().state
        if state == ModState.NO_SOURCE:          # status can't compare files, but the game folder remembers
            return bool(self.game_dir and (self.game_dir / MANIFEST).is_file())
        return state in (ModState.INSTALLED, ModState.DISABLED, ModState.NEEDS_UPDATE)

    def update_available(self) -> bool:
        rel = self.latest_release
        return bool(rel and version_key(rel.tag) > version_key(self.source_version()))

    def launcher_update_available(self) -> bool:
        rel = self.latest_launcher
        return bool(rel and version_key(rel.tag[len(LAUNCHER_TAG_PREFIX):] if rel.tag.lower().startswith(LAUNCHER_TAG_PREFIX)
                                        else rel.tag) > version_key(__version__))

    # ------------------------------------------------------------------ game folder
    def set_game_path(self, path: str) -> Tuple[bool, str]:
        game = steam.normalize_game_dir(path)
        if game is None:
            msg = "That doesn't look like a Portal 2 folder (portal2.exe not found)."
            self.log(msg, "warn")
            return False, msg
        self.update_setting("portal2_path", str(game))
        self.invalidate_status()
        self.log(f"Portal 2 folder set to {game}", "ok")
        return True, str(game)

    def detect_game(self) -> bool:
        found = steam.find_portal2()
        if not found:
            self.log("Could not find Portal 2 automatically - choose the folder manually.", "warn")
            return False
        return self.set_game_path(str(found))[0]

    # ------------------------------------------------------------------ process monitor
    def refresh_procs(self) -> Dict[str, bool]:
        self.procs = procs.snapshot()
        return self.procs

    def start_monitor(self, interval: float = 3.0) -> None:
        if self._monitor and self._monitor.is_alive():
            return
        self._monitor_stop.clear()

        def loop() -> None:
            while not self._monitor_stop.is_set():
                self.refresh_procs()
                self._monitor_stop.wait(interval)

        self._monitor = threading.Thread(target=loop, name="p2vr-monitor", daemon=True)
        self._monitor.start()

    def stop_monitor(self) -> None:
        self._monitor_stop.set()

    # ------------------------------------------------------------------ tasks
    def start_task(self, name: str, fn: Callable[[], None], on_done: Optional[Callable[[], None]] = None) -> bool:
        with self._lock:
            if self.busy:
                self.log(f"Please wait - {self.busy} is still running.", "warn")
                return False
            self.busy = name
            self.cancel_event.clear()
            self._progress(None, name)

        def runner() -> None:
            try:
                fn()
            except (InstallError, UpdateError) as exc:
                self.log(str(exc), "error")
            except Exception as exc:  # unexpected: keep the app alive, details go to the log file
                log.exception("Unhandled error in task %s", name)
                self.log(f"Unexpected error: {exc}", "error")
            finally:
                self.invalidate_status()
                with self._lock:
                    self.busy = None
                    self._progress(None, "")
                if on_done:
                    try:
                        on_done()
                    except Exception:
                        log.exception("on_done failed")

        threading.Thread(target=runner, name=f"p2vr-{name}", daemon=True).start()
        return True

    def _require_game(self) -> Installer:
        inst = self.installer()
        if inst is None:
            raise InstallError("Set your Portal 2 folder first.")
        return inst

    def _refuse_if_game_running(self) -> None:
        if self.refresh_procs().get("portal2"):
            raise InstallError("Portal 2 is running - close it first, then try again.")

    # -- install / uninstall ------------------------------------------------
    def install_now(self) -> None:
        inst = self._require_game()
        self._refuse_if_game_running()
        was_off = inst.status().state == ModState.DISABLED
        self.log("Installing Portal 2 VR Complete mod...")
        notes = inst.install(self._progress)
        for n in notes:
            self.log(n)
        if was_off:                       # updating must not quietly turn VR back on for someone playing normally
            inst.set_enabled(False)
        self.invalidate_status()
        self.log(f"Mod {self.source_version() or ''} installed.".replace("  ", " "), "ok")

    def switch_now(self, enabled: bool) -> None:
        """VR mod on (Portal 2 starts in VR) or off (Portal 2 starts like the untouched game)."""
        inst = self._require_game()
        self._refuse_if_game_running()
        moved = inst.set_enabled(enabled, self._progress)
        self.invalidate_status()
        if moved:
            self.log("VR mod switched on." if enabled else "VR mod switched off - Portal 2 will start normally.", "ok")

    def switch(self, enabled: bool, on_done=None) -> bool:
        return self.start_task("Switching", lambda: self.switch_now(enabled), on_done)

    def uninstall_now(self, keep_settings: bool = True) -> None:
        inst = self._require_game()
        self._refuse_if_game_running()
        self.log("Uninstalling Portal 2 VR Complete mod...")
        for n in inst.uninstall(keep_settings, self._progress):
            self.log(n)
        self.invalidate_status()
        self.log("Mod uninstalled.", "ok")

    def install(self, on_done=None) -> bool:
        return self.start_task("Installing", self.install_now, on_done)

    def uninstall(self, keep_settings: bool = True, on_done=None) -> bool:
        return self.start_task("Uninstalling", lambda: self.uninstall_now(keep_settings), on_done)

    # -- updates --------------------------------------------------------------
    def check_update_now(self) -> Optional[ReleaseInfo]:
        self.update_error = None
        try:
            self.latest_release, self.latest_launcher = fetch_bundle(self.settings.include_prereleases)
        except UpdateError as exc:
            self.update_error = str(exc)
            self.latest_launcher = None
            self.log(f"Update check failed: {exc}", "warn")
            return None
        if self.update_available():
            self.log(f"Mod update available: {self.latest_release.tag} (you have {self.source_version() or 'unknown'}).", "ok")
        if self.launcher_update_available():
            self.log(f"Launcher update available: {self.latest_launcher.tag} (you have {__version__}).", "ok")
        if not (self.update_available() or self.launcher_update_available()):
            self.log("Launcher and mod files are up to date.")
        return self.latest_release

    def check_update(self, on_done=None) -> bool:
        """Look for updates in the background. Not a task: on a slow connection you can still install and play."""
        with self._lock:
            if self.checking:
                return False
            self.checking = True

        def runner() -> None:
            try:
                self.check_update_now()
            except Exception as exc:
                log.exception("Update check failed")
                self.log(f"Update check failed: {exc}", "warn")
            finally:
                with self._lock:
                    self.checking = False
                if on_done:
                    try:
                        on_done()
                    except Exception:
                        log.exception("on_done failed")

        threading.Thread(target=runner, name="p2vr-update-check", daemon=True).start()
        return True

    def update_mod_now(self) -> None:
        """Download the newest release and apply only what is newer: mod files, launcher, or both."""
        self.status(force=True)
        if not self.latest_release:
            self.latest_release, self.latest_launcher = fetch_bundle(self.settings.include_prereleases)
        rel, newest_launcher = self.latest_release, self.latest_launcher   # a check may replace these meanwhile
        mod = self.update_available() or self.status().state == ModState.NO_SOURCE
        launcher = self.launcher_update_available()
        replace = launcher and selfupdate.supported()
        if launcher and not replace:
            self.manual_update_page = newest_launcher.page
            self.log("This launcher can't replace itself here: download the new one from the release page.", "warn")
        if not (mod or replace):
            return
        installed = mod and self.mod_in_game()
        if installed:
            self._refuse_if_game_running()
        new_dir = paths.data_dir() / "_launcher_new" if replace else None
        self.log("Downloading update...")
        download_and_stage(rel, paths.data_dir(), self._progress, self.cancel_event, mod=mod, launcher_to=new_dir)
        self.invalidate_status()
        if mod:
            self.log(f"Mod files {rel.tag} downloaded.", "ok")
        if installed:
            self.install_now()
        if replace:
            selfupdate.start(new_dir)
            self.restart_requested = True

    def update_mod(self, on_done=None) -> bool:
        return self.start_task("Updating mod", self.update_mod_now, on_done)

    # ------------------------------------------------------------------ what the window shows
    def install_action(self) -> Optional[Tuple[str, str]]:
        """(id, label) of the install / repair button (or of the first download), None when not needed."""
        if self.busy or not self.game_dir:
            return None
        st = self.status()
        if st.state == ModState.NO_SOURCE:
            return None if self.mod_in_game() else ("download", "Download mod")
        if st.state == ModState.NOT_INSTALLED:
            return ("install", "Install VR mod")
        if st.state == ModState.NEEDS_UPDATE and st.missing:
            return ("repair", "Repair VR mod")
        return None

    def update_action(self) -> Optional[Tuple[str, str]]:
        """(id, label) of the one update button, for the mod, the launcher or both."""
        if self.busy or not (self.update_available() or self.launcher_update_available()):
            return None
        if self.status().state == ModState.NO_SOURCE and not self.launcher_update_available():
            return None                                   # install_action already offers the download
        return ("update_files", "Update")

    def perform(self, action_id: str) -> bool:
        if action_id == "detect":
            return self.detect_game()
        if action_id in ("install", "repair"):
            return self.install()
        if action_id in ("download", "update_files"):
            return self.update_mod()
        return False

    # ------------------------------------------------------------------ launching
    def play(self, on_done=None) -> bool:
        """Start Portal 2 in VR (switching the mod on first when it was switched off).

        Playing without VR is deliberately not done here: switch the mod off and start Portal 2 from Steam as usual.
        """
        if not self.game_dir:
            self.log("Set your Portal 2 folder first.", "error")
            return False
        st = self.status(force=True)
        if not st.can_switch_on:
            if st.state == ModState.NEEDS_UPDATE:
                self.log("The VR mod needs repairing first (some of its files are missing).", "error")
            else:
                self.log("The VR mod isn't installed yet - install it first.", "error")
            return False
        if self.refresh_procs()["portal2"]:
            self.log("Portal 2 is already running.", "warn")
            return False

        def job() -> None:
            if st.state == ModState.DISABLED:
                self.switch_now(True)
            self._start_game()

        return self.start_task("Starting Portal 2 VR", job, on_done)

    def _start_game(self) -> None:
        procs_now = self.refresh_procs()
        if self.status().state == ModState.NEEDS_UPDATE:
            self.log("Note: the installed mod files are older than the ones in the launcher.", "warn")
        if not procs_now["steam"]:
            self.log("Steam doesn't seem to be running - Portal 2 may start it for you.", "warn")
        if not procs_now["steamvr"]:
            self.log("SteamVR isn't running yet - the mod will try to start it.", "warn")
        options = " ".join(self.settings.launch_options.split())
        if "-insecure" not in options.split():
            self.log("Launch options have no -insecure flag; the VR mod needs it and will close the game without it.", "warn")
        try:
            if self.settings.launch_mode == "steam":
                url = f"steam://run/{steam.PORTAL2_APPID}//{urllib.parse.quote(options)}/"
                if not procs.open_url(url):
                    raise OSError("could not hand the launch to Steam")
            else:
                exe = self.game_dir / "portal2.exe"
                if not exe.is_file():
                    raise FileNotFoundError(f"{exe} not found")
                if os.name == "nt":
                    cmd = f'"{exe}" {options}'.strip()
                else:
                    cmd = [str(exe)] + (shlex.split(options) if options else [])
                procs.start_detached(cmd, cwd=str(self.game_dir))
        except Exception as exc:
            raise InstallError(f"Could not launch Portal 2: {exc}") from exc
        self.log("Launching Portal 2 in VR...", "ok")

    # ------------------------------------------------------------------ misc
    def update_setting(self, key: str, value) -> None:
        """Change a launcher setting and save it."""
        setattr(self.settings, key, value)
        self.settings.save()

    def reset_launch_options(self) -> None:
        self.update_setting("launch_options", DEFAULT_LAUNCH_OPTIONS)

    def shutdown(self) -> None:
        self.cancel_event.set()
        self.stop_monitor()
