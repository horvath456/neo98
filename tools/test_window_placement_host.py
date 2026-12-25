#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Andreas Horvath
"""SetWindowPlacement with the flags and the places programs keep.

A program that was left maximized keeps WPF_RESTORETOMAXIMIZED with its place
and hands both back at the next start. Neo98 took no flags at all: the call
failed, and the window of Outlook Express, which has no other first show,
never came up. GetWindowPlacement answered no flags either. The expected lines
follow Get- and SetWindowPlacement of USER.EXE of Windows 98 SE, which also
bring a place beyond the work area back into it.

    build/analysis-venv/bin/python tools/test_window_placement_host.py [--no-build]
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
created: flags=0 show=1 normal=20,30,320,230 visible=0 iconic=0 zoomed=0 sized=0
answer=1
maximized: flags=2 show=3 normal=50,60,450,360 visible=1 iconic=0 zoomed=1 sized=1
minimized: flags=2 show=2 normal=50,60,450,360 visible=1 iconic=1 zoomed=0 sized=1
restored: flags=2 show=3 normal=50,60,450,360 visible=1 iconic=0 zoomed=1 sized=1
normal: flags=0 show=1 normal=50,60,450,360 visible=1 iconic=0 zoomed=0 sized=1
answer=1
moved: flags=0 show=1 normal=70,80,370,280 visible=1 iconic=0 zoomed=0 sized=1
answer=1
icon of a maximized window: flags=2 show=2 normal=70,80,370,280 visible=1 iconic=1 zoomed=0 sized=1
restored: flags=2 show=3 normal=70,80,370,280 visible=1 iconic=0 zoomed=1 sized=1
answer=1
icon of a normal window: flags=0 show=2 normal=90,100,390,300 visible=1 iconic=1 zoomed=0 sized=1
restored: flags=0 show=1 normal=90,100,390,300 visible=1 iconic=0 zoomed=0 sized=1
answer=1
beyond right and bottom: flags=0 show=1 normal=500,400,800,600 visible=1 iconic=0 zoomed=0 sized=0
beyond left and top: flags=0 show=1 normal=0,0,300,200 visible=1 iconic=0 zoomed=0 sized=0
partly outside: flags=0 show=1 normal=700,500,1000,700 visible=1 iconic=0 zoomed=0 sized=0
below: flags=0 show=1 normal=10,400,310,600 visible=1 iconic=0 zoomed=0 sized=0
answer=1
unknown command: flags=0 show=1 normal=40,50,340,250 visible=1 iconic=0 zoomed=0 sized=0
answer=1
hidden: flags=0 show=1 normal=40,50,340,250 visible=0 iconic=0 zoomed=0 sized=0
tool window beyond: flags=0 show=1 normal=1000,700,1300,900 visible=1 iconic=0 zoomed=0 sized=1
no window=0
done
'''


def main():
    pristine = win98_c.use_pristine()
    out = neo98.output_directory('window-placement')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = out / 'c'
    copy = ['-c'] if sys.platform == 'darwin' else ['--reflink=auto']
    subprocess.run(['cp', *copy, '-R', str(pristine.resolve()), str(drive)], check=True)
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/window_placement_fixture.c'), '-ffreestanding',
                    '-fno-builtin', '-nostartfiles', '-nostdlib', '-Wl,-e,_mainCRTStartup', '-mwindows',
                    '-march=pentium', '-mno-sse', '-mno-mmx', '-Wl,--major-subsystem-version,4',
                    '-lkernel32', '-luser32', '-lgdi32', '-o', str(drive / 'PLACE.EXE')], check=True)
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='60',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(key, None)
    with (out / 'log.txt').open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\PLACE.EXE', '--quiet',
                        '--system-tree', str(drive), '--drive-c', str(drive), '--registry', str(out / 'c.registry'),
                        '--crash-report-dir', str(out / 'reports')], cwd=out, env=env, stdout=log,
                       stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=180)
    written = win98_c.path('C:\\PLACE.TXT', drive)
    got = written.read_text(errors='replace').splitlines() if written else []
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
    print(f'window placement host: {good} of {len(want)} checks passed')
    return 0 if good == len(want) and len(got) == len(want) else 1


if __name__ == '__main__':
    raise SystemExit(main())
