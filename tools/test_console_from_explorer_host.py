#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""A Windows console program that Explorer starts has a window.

Windows 98 shows it in an MS-DOS window of its own that goes with the
program. Start > Run starts tools/dos_console_fixture.c from a folder with a
long name, with a command line DOS would take apart; then twice as a program
that waits: Ctrl+C reaches the handler of the first, the close button that of
the second. Each window goes with its program, and START.EXE, which Explorer
starts at logon without asking for a console, has none.

    build/analysis-venv/bin/python tools/test_console_from_explorer_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    _missing = [_t for _t in ['i686-w64-mingw32-gcc'] if not _shutil.which(_t)]
    if _missing:
        print('SKIP: needs ' + ', '.join(_missing))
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
from test_support import CLONE  # noqa: E402

FOLDER = 'C:\\Program Files\\Console Test'
LINE = f'"{FOLDER}\\CONS.EXE" line C:\\LINE.TXT a "b  c" >d %PATH%'


def run_box(command, menu):
    """Start > Run, the command typed into the box and Enter."""
    return ['0:click=25,755', f'0:wait={menu}', '0.5:type=r', '0.5:wait=#32770|Run', '0.5:idle=300',
            f'1:type={command}', '1.5:key=0d']


def main():
    out = neo98.output_directory('console-from-explorer')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = out / 'c'
    pristine = win98_c.use_pristine()
    subprocess.run([*CLONE, f'{pristine}/.', str(drive)], check=True)
    if win98_c.journal(pristine).is_file():
        shutil.copy2(win98_c.journal(pristine), win98_c.journal(drive))
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/dos_console_fixture.c'), '-nostartfiles',
                    '-Wl,-e,_mainCRTStartup', '-mconsole', '-luser32', '-lkernel32',
                    '-o', str(drive / 'CONS.EXE')], check=True)
    folder = win98_c.path('C:\\Program Files', drive) / 'Console Test'
    folder.mkdir()
    shutil.copy2(drive / 'CONS.EXE', folder)
    menu = win98_c.start_menu_class(drive)
    steps = (['0:wait=Shell_TrayWnd', '0:idle=500'] + run_box(LINE, menu) +
             ['4:shot=line.png'] + run_box('C:\\CONS hold C:\\HELD.TXT', menu) +
             ['1:wait=tty|hold C:\\HELD.TXT', '1.5:shot=hold.png', '1.6:keydown=a2', '1.7:key=43', '1.8:keyup=a2', '4:shot=held.png'] +
             run_box('C:\\CONS hold C:\\SHUT.TXT', menu) +
             ['1:wait=tty|hold C:\\SHUT.TXT', '1.5:click=638,11@tty|hold C:\\SHUT.TXT', '3:shot=shut.png', '3.5:menu=quit'])
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='150',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'),
               NEO98_KEYMAP='US', NEO98_HOST_INPUT=';'.join(steps))
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_DOS_MODE', 'NEO98_DOS_MODE_COMMAND'):
        env.pop(key, None)
    with (out / 'host.txt').open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\WINDOWS\\EXPLORER.EXE', '--quiet',
                        '--desktop', '1024x768', '--system-tree', str(drive), '--drive-c', str(drive),
                        '--registry', str(out / 'c.registry'), '--crash-report-dir', str(out / 'reports')],
                       cwd=out, env=env, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=200)

    def text(name):
        path = win98_c.path(f'C:\\{name}.TXT', drive)
        return path.read_bytes() if path else b''

    log = (out / 'host.txt').read_text(errors='replace')
    ended = log.split('menu-script quit')[0]
    checks = {
        'the program gets the command line as it was typed': text('LINE').split(b'\r\n')[0] == LINE.encode(),
        'its file and its folder': text('LINE').upper().split(b'\r\n')[1:3] == [f'{FOLDER}\\CONS.EXE'.upper().encode(), FOLDER.upper().encode()],
        'Ctrl+C in the window calls the handler': text('HELD') == b'event=0\r\n',
        'the close button calls it with its own number': text('SHUT') == b'event=2\r\n',
        'three windows, each gone with its program': [ended.count(f'DOSVM {what}') for what in ('session', 'stopped')] == [3, 3],
        'no fault box': 'FAULT BOX' not in log,
    }
    for label, passed in checks.items():
        print('ok  ' if passed else 'FAIL', label, flush=True)
    if not all(checks.values()):
        print('    log:', out / 'host.txt', {name: text(name)[:300] for name in ('LINE', 'HELD', 'SHUT')}, log.count('DOSVM stopped'))
    print(f'console from explorer: {sum(checks.values())} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    sys.exit(main())
