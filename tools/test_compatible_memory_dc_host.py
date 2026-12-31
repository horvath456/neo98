#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""A bitmap made for a memory DC of a 256-colour display takes DIBs.

CreateCompatibleBitmap gave a bitmap the colours of the display only when it
was made for a DC of the screen. COMCTL32 makes its toolbar strips for a
memory DC, StretchDIBits refused them, and the buttons of the Open dialog
stayed black in 256 colours. A bitmap of CreateBitmapIndirect had none either:
the masks of the toolbars were empty, and disabled buttons grey squares.

    build/analysis-venv/bin/python tools/test_compatible_memory_dc_host.py [--no-build]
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

EXPECTED = {'mode': '0', 'depth': '8', 'mono': '1', 'color': '8', 'dib': '1,0000ff,ff0000',
            'mask': 'ffffff,000000'}


def main():
    out = neo98.output_directory('compatible-memory-dc')
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    got = shell_fixture.run_alone(out, binary, 'compatible_memory_dc_fixture.c', 'COMPATDC.EXE', 'COMPATDC', ('kernel32', 'user32', 'gdi32'))
    lines = dict(line.split('=', 1) for line in got if '=' in line)
    failed = 0
    for name, value in EXPECTED.items():
        passed = lines.get(name) == value
        failed += not passed
        print('ok  ' if passed else 'FAIL', f'{name}: {lines.get(name)} (expected {value})', flush=True)
    return 1 if failed else 0


if __name__ == '__main__':
    raise SystemExit(main())
