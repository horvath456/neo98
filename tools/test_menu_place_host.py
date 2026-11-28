#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Timer procedures run while a menu is tracked; where a submenu opens.

USER's menu loop dispatches the messages of the thread while a popup menu
is tracked: a WM_TIMER of a timer with a procedure (SetTimer's TIMERPROC)
calls that procedure. The port's loop sent every message to the window
instead, so a program's timer callbacks stopped as long as a menu was open
(an animation, a clock, a program that ends its own menu from a timer).

tools/menu_place_fixture.c tracks a popup menu with a submenu three times
(near the right edge, near the bottom right corner, in the middle of the
screen); a timer callback presses Down, Down and Right to open the submenu,
records the rectangles of both menu windows and calls EndMenu. Without the
callbacks the first TrackPopupMenu never returns. The test checks that every
case ends with both menus open and writes the rectangles; where Windows 98
places the submenu is in docs/MENU-LOOP.md.

    build/analysis-venv/bin/python tools/test_menu_place_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
        _sys.exit(77)

import json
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


def main():
    pristine = win98_c.use_pristine()
    out = neo98.output_directory('menu-place')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = out / 'c'
    subprocess.run(['cp', '-a', '--reflink=auto', f'{pristine}/.', str(drive)], check=True)
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/menu_place_fixture.c'), '-ffreestanding',
                    '-fno-builtin', '-nostartfiles', '-nostdlib', '-Wl,-e,_mainCRTStartup', '-mwindows',
                    '-luser32', '-lkernel32', '-lgdi32', '-o', str(drive / 'MENUPLAC.EXE')], check=True)
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='60',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(key, None)
    with (out / 'log.txt').open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\MENUPLAC.EXE', '--quiet',
                        '--system-tree', str(drive), '--drive-c', str(drive), '--registry', str(out / 'c.registry'),
                        '--crash-report-dir', str(out / 'reports')], cwd=out, env=env, stdout=log,
                       stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=180)
    written = win98_c.path('C:\\MENUPLAC.TXT', drive)
    lines = written.read_text(errors='replace').splitlines() if written else []
    got = dict(line.split('=', 1) for line in lines if '=' in line)
    shutil.rmtree(drive, ignore_errors=True)
    (out / 'results.json').write_text(json.dumps(got, indent=2) + '\n')
    checks = {'every TrackPopupMenu returned (the timer ran inside the menu loop)': got.get('end.done') == '1'}
    for case in ('right', 'corner', 'middle'):
        checks[f'{case}: the keys of the timer opened the submenu ({got.get(case + ".menus")} menus)'] = \
            got.get(case + '.menus') == '2'
    for name, passed in checks.items():
        print('ok  ' if passed else 'FAIL', name, flush=True)
    if not all(checks.values()):
        print('    log:', out / 'log.txt')
    print(f'menu place host: {sum(map(bool, checks.values()))} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    raise SystemExit(main())
