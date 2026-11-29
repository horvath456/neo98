#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""A console program's console: its title, its window and its largest size.

tools/console_window_fixture.c, a console program started as
C:\\MEAS\\CONS.EXE, reads its console's title, looks for the console's window
by that title and by the class "tty", sets a title and asks
GetLargestConsoleWindowSize. Windows 98 SE under QEMU (29 November 2026):
the title is the program's name without folder and extension ("CONS"); the
window is of class tty, of the program's own process, visible, with the
title, and FindWindow finds it by it; at 640 by 480 the largest window is 102
by 37 with the console's first font, and it grows as WINOLDAP's automatic
font gets smaller for a larger window. Compared: the title lines; the rest
are known gaps of Neo98, which shows a console without such a window
(docs/KNOWN-GAPS.md), and is printed.

    build/analysis-venv/bin/python tools/test_console_window_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
        _sys.exit(77)

import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import plain_fixture  # noqa: E402

# Compared with Windows 98 SE.
EXPECTED = ['title=4 [CONS]', 'settitle=1', 'title2=17 [U10 Console Title]']
# What Windows 98 SE writes besides, a gap of Neo98.
WINDOWS = [
    'bytitle class=tty title=[CONS] style=16cf0000 ex=110 rect=44,44,536,353 client=484,282 visible=1 mypid=1 '
    'parent=0 owner=0',
    'bynew class=tty title=[U10 Console Title] style=16cf0000 ex=110 rect=44,44,536,353 client=484,282 visible=1 '
    'mypid=1 parent=0 owner=0',
    's0 largest=102,37 buffer=80,24 window=0,0,79,23 max=80,24 screen=640,480',
]


def main():
    out = neo98.output_directory('console-window')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = plain_fixture.drive_for(out)
    (drive / 'MEAS').mkdir(exist_ok=True)
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/console_window_fixture.c'), '-ffreestanding',
                    '-fno-builtin', '-nostartfiles', '-nostdlib', '-Wl,-e,_mainCRTStartup', '-mconsole',
                    '-march=pentium', '-mno-sse', '-mno-mmx', '-Wl,--major-subsystem-version,4', '-lkernel32',
                    '-luser32', '-o', str(drive / 'MEAS' / 'CONS.EXE')], check=True)
    got, log = plain_fixture.run(out, binary, drive, 'C:\\MEAS\\CONS.EXE', 'C:\\CONS.TXT', 90)
    shutil.rmtree(drive, ignore_errors=True)
    failed = 0
    for line in EXPECTED:
        okay = line in got
        failed += not okay
        print(f"{'ok  ' if okay else 'FAIL'} {line}")
    for line in WINDOWS:
        key = line.split(' ', 1)[0]
        mine = next((g for g in got if g.split(' ', 1)[0].split('=', 1)[0] == key.split('=', 1)[0]), None)
        print(f'     a known gap: Windows {line}')
        print(f'                  Neo98   {mine}')
    if failed:
        print(f'console window host: {failed} checks fail; log: {out / "log.txt"}')
        return 1
    print(f'console window host: {len(EXPECTED)} of {len(EXPECTED)} lines as Windows 98 SE writes them')
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
