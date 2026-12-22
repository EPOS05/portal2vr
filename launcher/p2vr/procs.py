# Portal 2 VR Complete. Copyright (C) 2026 EPOS05
# SPDX-License-Identifier: GPL-3.0-only
"""Process helpers: who is running, start things detached, open steam:// URLs."""
from __future__ import annotations

import logging
import os
import subprocess
import sys
from typing import Dict, Optional, Sequence, Union

log = logging.getLogger("p2vr.procs")

_CREATE_NO_WINDOW = 0x08000000
_DETACHED_PROCESS = 0x00000008
_CREATE_NEW_PROCESS_GROUP = 0x00000200


def running_process_names() -> set:
    """Lower-case names of all running processes (best effort; empty set on failure)."""
    try:
        if os.name == "nt":
            out = subprocess.run(
                ["tasklist", "/FO", "CSV", "/NH"], capture_output=True, text=True, timeout=8,
                creationflags=_CREATE_NO_WINDOW,
            ).stdout
            names = set()
            for line in out.splitlines():
                line = line.strip()
                if line.startswith('"'):
                    names.add(line.split('","')[0].strip('"').lower())
            return names
        out = subprocess.run(["ps", "-A", "-o", "comm="], capture_output=True, text=True, timeout=8).stdout
        return {ln.strip().lower() for ln in out.splitlines() if ln.strip()}
    except Exception as exc:
        log.debug("process listing failed: %s", exc)
        return set()


def snapshot() -> Dict[str, bool]:
    names = running_process_names()
    return {
        "steam": "steam.exe" in names or "steam" in names,
        "steamvr": bool(names & {"vrserver.exe", "vrmonitor.exe", "vrserver", "vrmonitor"}),
        "portal2": "portal2.exe" in names or "portal2_linux" in names,
    }


def start_detached(command: Union[str, Sequence[str]], cwd: Optional[str] = None) -> subprocess.Popen:
    """Start a process that survives the launcher closing and has no console window."""
    kwargs: dict = {"cwd": cwd, "close_fds": True}
    if os.name == "nt":
        kwargs["creationflags"] = _DETACHED_PROCESS | _CREATE_NEW_PROCESS_GROUP | _CREATE_NO_WINDOW
    else:
        kwargs["start_new_session"] = True
    return subprocess.Popen(command, **kwargs)


def open_url(url: str) -> bool:
    """Open a URL or steam:// link with the OS handler."""
    try:
        if os.name == "nt":
            os.startfile(url)  # type: ignore[attr-defined]
        elif sys.platform == "darwin":
            subprocess.Popen(["open", url])
        else:
            subprocess.Popen(["xdg-open", url])
        return True
    except Exception as exc:
        log.warning("Could not open %s: %s", url, exc)
        return False


def open_folder(path: str) -> None:
    open_url(path)
