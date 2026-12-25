#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Andreas Horvath
"""DefWindowProc of WM_PRINT, and WM_PRINTCLIENT of USER's controls.

A program that wants the picture of a window in a DC of its own sends
WM_PRINT. DefWindowProc draws the frame, moves the origin to the client area,
sends WM_ERASEBKGND and WM_PRINTCLIENT and goes on with the children (USER.EXE
of Windows 98 SE, segment 3, 4504h). Neo98 answered 0 and drew nothing: the
playlist of Windows Media Player 9 showed the task bar of the window behind it.

tools/print_window_fixture.c prints a frame with a control of each class and
compares it with the screen; then it writes the messages and origins.

    build/analysis-venv/bin/python tools/test_print_window_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
        _sys.exit(77)

import os
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import win98_c  # noqa: E402

EXPECTED = '''
all=1 differ=0
BUTTON0=0
BUTTON1=0
BUTTON2=0
STATIC3=0
STATIC4=0
EDIT5=0
EDIT6=0
LISTBOX7=0
COMBOBOX8=0
SCROLLBAR9=0
child=0
frame only
 frame print dc=1 flags=2 origin=0,0 clip=0,0,420,300
 answer=1 origin=0,0
client
 frame print dc=1 flags=4 origin=0,0 clip=0,0,420,300
 frame client dc=1 flags=4 origin=0,0 clip=0,0,412,273
 answer=1 origin=0,0
client erase
 child print dc=1 flags=12 origin=0,0 clip=0,0,420,300
 child erase dc=1 flags=0 origin=0,0 clip=0,0,86,56
 child client dc=1 flags=12 origin=0,0 clip=0,0,86,56
 answer=1 origin=0,0
nonclient client
 child print dc=1 flags=6 origin=0,0 clip=0,0,420,300
 child client dc=1 flags=6 origin=-2,-2 clip=0,0,86,56
 answer=1 origin=0,0
hidden checked
 child print dc=1 flags=5 origin=0,0 clip=0,0,420,300
 answer=0 origin=0,0
hidden
 child print dc=1 flags=4 origin=0,0 clip=0,0,420,300
 child client dc=1 flags=4 origin=0,0 clip=0,0,86,56
 answer=1 origin=0,0
children
 frame print dc=1 flags=21 origin=0,0 clip=0,0,420,300
 frame client dc=1 flags=21 origin=0,0 clip=0,0,412,273
 child print dc=1 flags=30 origin=-304,-83 clip=0,0,90,60
 child erase dc=1 flags=0 origin=-306,-85 clip=0,0,86,56
 child client dc=1 flags=30 origin=-306,-85 clip=0,0,86,56
 answer=1 origin=0,0
owned
 frame print dc=1 flags=36 origin=0,0 clip=0,0,420,300
 frame client dc=1 flags=36 origin=0,0 clip=0,0,412,273
 owned print dc=1 flags=36 origin=-40,-70 clip=-40,-70,380,230
 owned client dc=1 flags=36 origin=-40,-70 clip=0,0,80,40
 answer=1 origin=0,0
done
'''


def main():
    pristine = win98_c.use_pristine()
    out = neo98.output_directory('print-window')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = out / 'c'
    copy = ['-c'] if sys.platform == 'darwin' else ['--reflink=auto']
    subprocess.run(['cp', *copy, '-R', str(pristine.resolve()), str(drive)], check=True)
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/print_window_fixture.c'), '-ffreestanding',
                    '-fno-builtin', '-nostartfiles', '-nostdlib', '-Wl,-e,_mainCRTStartup', '-mwindows',
                    '-march=pentium', '-mno-sse', '-mno-mmx', '-Wl,--major-subsystem-version,4',
                    '-lkernel32', '-luser32', '-lgdi32', '-o', str(drive / 'PRINTWND.EXE')], check=True)
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='60',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(key, None)
    with (out / 'log.txt').open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\PRINTWND.EXE', '--quiet',
                        '--system-tree', str(drive), '--drive-c', str(drive), '--registry', str(out / 'c.registry'),
                        '--crash-report-dir', str(out / 'reports')], cwd=out, env=env, stdout=log,
                       stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=180)
    written = win98_c.path('C:\\PRINTWND.TXT', drive)
    got = written.read_text(errors='replace').splitlines() if written else []
    raw = win98_c.path('C:\\PRINTWND.RAW', drive)  # 420 by 300 at 32 bits, printed and shown
    if raw:
        shutil.copy(raw, out / 'pictures.raw')
    shutil.rmtree(drive, ignore_errors=True)
    want = EXPECTED.strip().splitlines()
    good = 0
    for i, line in enumerate(want):
        have = got[i] if i < len(got) else None
        good += have == line
        print('ok  ' if have == line else 'FAIL', line if have == line else f'{line}\n      got {have}', flush=True)
    if good != len(want) or len(got) != len(want):
        print('\n'.join(got))
        print('    log:', out / 'log.txt')
    print(f'print window host: {good} of {len(want)} checks passed')
    return 0 if good == len(want) and len(got) == len(want) else 1


if __name__ == '__main__':
    raise SystemExit(main())
