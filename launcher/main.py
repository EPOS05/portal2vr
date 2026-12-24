# Portal 2 VR Complete. Copyright (C) 2026 EPOS05
# SPDX-License-Identifier: GPL-3.0-only
"""Portal 2 VR Complete entry point:  python main.py"""
import argparse
import sys


def _cannot_write(folder) -> None:
    """Everything is kept next to the launcher, so without write access there is nothing sensible to do."""
    from tkinter import Tk, messagebox
    root = Tk()
    root.withdraw()
    messagebox.showerror("Portal 2 VR Complete",
                         f"The launcher can't write to its own folder:\n{folder}\n\n"
                         "Move the whole folder somewhere you can write to (for example your Documents or a Games "
                         "folder) and start it again.")
    root.destroy()


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description="Portal 2 VR Complete")
    ap.add_argument("--version", action="store_true")
    args = ap.parse_args(argv)

    from p2vr import __version__
    if args.version:
        print(__version__)
        return 0

    from p2vr import paths
    if not paths.writable(paths.app_dir() / "data"):
        _cannot_write(paths.app_dir())
        return 1

    from p2vr.core import LauncherCore
    from p2vr.ui.window import LauncherWindow
    LauncherWindow(LauncherCore()).run()
    return 0


if __name__ == "__main__":
    sys.exit(main())
