# Portal 2 VR Complete. Copyright (C) 2026 EPOS05
# SPDX-License-Identifier: GPL-3.0-only
import os
import shutil
import sys
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT))

from p2vr import paths  # noqa: E402

# As in the launcher itself, and before any test makes a window. Without it Windows stretches the window on a scaled
# display (125% and up), so the tests that compare it with a screen grab fail.
try:
    from p2vr.ui.window import enable_dpi_awareness
except ImportError:
    pass                            # no tkinter: the window tests skip themselves
else:
    enable_dpi_awareness()


@pytest.fixture(autouse=True)
def isolated_data_dir(tmp_path, monkeypatch):
    """Every test gets its own data folder; the checkout's launcher/data is never touched."""
    data = tmp_path / "data"
    monkeypatch.setattr(paths, "data_dir", lambda: (data.mkdir(parents=True, exist_ok=True), data)[1])
    monkeypatch.setenv("HOME", str(tmp_path / "home"))
    return data


@pytest.fixture
def mod_source(tmp_path) -> Path:
    """A private copy of the repository's mod files so tests can edit them freely."""
    dst = tmp_path / "source"
    shutil.copytree(ROOT.parent / "modfiles", dst)
    return dst


@pytest.fixture
def game_dir(tmp_path) -> Path:
    """A fake Portal 2 install (the bits the launcher cares about)."""
    g = tmp_path / "Portal 2"
    (g / "bin").mkdir(parents=True)
    (g / "portal2").mkdir()
    (g / "portal2.exe").write_text("#!/bin/sh\necho \"$@\" > \"$(dirname \"$0\")/launched.txt\"\npwd >> \"$(dirname \"$0\")/launched.txt\"\n")
    os.chmod(g / "portal2.exe", 0o755)
    (g / "bin" / "engine.dll").write_text("vanilla")
    return g
