#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""ValidateRect of a whole window leaves it nothing to paint.

A window that answers WM_PAINT with ValidateRect(window, NULL) alone gets one
WM_PAINT, or a second one after the WM_NCPAINT it was owed: USER of Windows 98
SE takes only the client area out of the update region while a WM_NCPAINT is
owed and drops the region afterwards. The port always took out the client area,
and what a region had beyond it, from before the window became smaller, stayed.
Deus Ex takes the frame off its window for the full screen that way and got
WM_PAINT without end: with Direct3D its picture stayed black (issue #89).

    build/analysis-venv/bin/python tools/test_validate_whole_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
        _sys.exit(77)

import shutil
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import plain_fixture  # noqa: E402

CASES = ('shown', 'client', 'smaller', 'style', 'no_frame', 'frame', 'half')


def main():
    out = neo98.output_directory('validate-whole')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = plain_fixture.drive_for(out)
    plain_fixture.build('validate_whole_fixture.c', drive / 'VALIDATE.EXE')
    lines, _ = plain_fixture.run(out, binary, drive, 'C:\\VALIDATE.EXE', 'C:\\VALIDATE.TXT', 60)
    shutil.rmtree(drive, ignore_errors=True)
    got = dict(line.split('=', 1) for line in lines if '=' in line)
    failed = 'done' not in got
    for name in CASES:
        numbers = [int(value) for value in got.get(name, '').split()]
        # WM_PAINTs, WM_NCPAINTs, GetUpdateRect afterwards.
        good = len(numbers) == 3 and 1 <= numbers[0] <= 3 and numbers[1] <= 2 and not numbers[2]
        failed |= not good
        print('ok  ' if good else 'FAIL', f'{name}: {got.get(name)}')
    print(f'validate whole host: {"failed" if failed else "passed"}')
    if failed:
        print('    log:', out / 'log.txt')
    return 1 if failed else 0


if __name__ == '__main__':
    raise SystemExit(main())
