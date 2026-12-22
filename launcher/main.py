# Portal 2 VR Complete. Copyright (C) 2026 EPOS05
# SPDX-License-Identifier: GPL-3.0-only
"""Portal 2 VR Complete entry point:  python main.py"""
import argparse
import sys


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description="Portal 2 VR Complete")
    ap.add_argument("--version", action="store_true")
    args = ap.parse_args(argv)

    from p2vr import __version__
    if args.version:
        print(__version__)
        return 0

    from p2vr.core import LauncherCore
    from p2vr.ui.window import LauncherWindow
    LauncherWindow(LauncherCore()).run()
    return 0


if __name__ == "__main__":
    sys.exit(main())
