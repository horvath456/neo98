#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""CreateIconIndirect reads bitmaps that are still selected in a DC.

INTERNAT.EXE hands over the mask of its language indicator while a DC of its
own holds it. The mask counted as empty, and the letters of the indicator had
the colours of the taskbar mixed into their own.

    build/analysis-venv/bin/python tools/test_icon_selected_bitmap_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
        _sys.exit(77)
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT), str(ROOT / 'tools')]
import neo98  # noqa: E402
import shell_fixture  # noqa: E402
from native_app import build_host  # noqa: E402

# COLORREF: blue where the mask is 0, the green below where it is 1.
EXPECTED = {'made': '1', 'still': '1', 'pixels': 'ff0000,00ff00'}


def main():
    out = neo98.output_directory('icon-selected-bitmap')
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    got = shell_fixture.run_alone(out, binary, 'icon_selected_bitmap_fixture.c', 'SELICON.EXE', 'SELICON', ('kernel32', 'user32', 'gdi32'))
    lines = dict(line.split('=', 1) for line in got if '=' in line)
    failed = 0
    for name, value in EXPECTED.items():
        passed = lines.get(name) == value
        failed += not passed
        print('ok  ' if passed else 'FAIL', f'{name}: {lines.get(name)} (expected {value})', flush=True)
    return 1 if failed else 0


if __name__ == '__main__':
    raise SystemExit(main())
