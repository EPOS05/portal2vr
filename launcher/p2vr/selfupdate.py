# Portal 2 VR Complete. Copyright (C) 2026 EPOS05
# SPDX-License-Identifier: GPL-3.0-only
"""Replace the running launcher. Windows locks a running exe's files, so a small batch file waits for the launcher
to close, swaps the program files (never the data folder), starts it again and restores the old ones on failure."""
import os
import subprocess
import sys
from pathlib import Path

from . import paths

# paths are passed as environment variables, so spaces and & in folder names are safe
SCRIPT = r"""@echo off
set tries=0
:wait
ping -n 2 127.0.0.1 >nul
set /a tries+=1
if %tries% gtr 60 goto start
if exist "%P2VR_APP%\_internal" move /y "%P2VR_APP%\_internal" "%P2VR_APP%\_internal.old" >nul 2>&1
if exist "%P2VR_APP%\_internal" goto wait
move /y "%P2VR_APP%\portal2_vr_complete.exe" "%P2VR_APP%\portal2_vr_complete.exe.old" >nul
xcopy "%P2VR_NEW%\*" "%P2VR_APP%\" /e /i /y /q >nul
if errorlevel 1 goto restore
rmdir /s /q "%P2VR_APP%\_internal.old"
del "%P2VR_APP%\portal2_vr_complete.exe.old"
rmdir /s /q "%P2VR_NEW%"
goto start
:restore
rmdir /s /q "%P2VR_APP%\_internal"
move /y "%P2VR_APP%\_internal.old" "%P2VR_APP%\_internal" >nul
move /y "%P2VR_APP%\portal2_vr_complete.exe.old" "%P2VR_APP%\portal2_vr_complete.exe" >nul
:start
start "" "%P2VR_APP%\portal2_vr_complete.exe"
del "%~f0"
"""


def supported() -> bool:
    """Only a packaged Windows build in a writable folder can replace itself."""
    return os.name == "nt" and bool(getattr(sys, "frozen", False)) and paths.writable(paths.app_dir())


def start(new_dir: Path) -> None:
    script = paths.data_dir() / "self_update.bat"
    script.write_text(SCRIPT, encoding="ascii")
    env = dict(os.environ, P2VR_APP=str(paths.app_dir()), P2VR_NEW=str(new_dir), PYINSTALLER_RESET_ENVIRONMENT="1")
    subprocess.Popen(["cmd", "/c", str(script)], env=env, cwd=str(paths.data_dir()),
                     creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
