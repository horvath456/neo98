#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The lock of the foreground and the flash of a refused SetForegroundWindow.

tools/foreground_flash_fixture.c, started under Explorer, lets a process
behind the one in front call SetForegroundWindow on its window W1 and on
W2, which W1 owns, after a key of the front process, with the lock time-out
at 3000 ms, 0, and the flash count 1, and writes the SHELLHOOK messages
RegisterShellHook brings and the messages of B's windows. EXPECTED is the
same program in Windows 98 SE under QEMU (29 November 2026), the times taken
out: the call is refused within the time-out and let through after it;
refused, the window is activated in its own queue (WM_NCACTIVATE(FALSE),
WM_ACTIVATE) and the taskbar button of its top owner lights (8006h), goes
out (6) and lights again on each tick of the caret blink time, the flash
count times, and stays lit; another refusal while it is lit starts nothing;
when the program has the foreground the next tick puts the button back (6)
and sends WM_NCACTIVATE(TRUE). Windows ticks every 550 ms (500 in ticks of
55 ms), Neo98 every 500: the times are only checked loosely, the first
flash within a second and each step between 300 and 1000 ms
(docs/ACTIVATION-QUEUES.md).

    build/analysis-venv/bin/python tools/test_foreground_flash_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
        _sys.exit(77)

import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import win98_c  # noqa: E402

EXPECTED = r'''
locktimeout=15000 flashcount=3 blink=500
start.fg=A
set locktimeout=3000
hook 8006 W1 
hook 6 W1 
hook 8006 W1 
hook 6 W1 
hook 8006 W1 
hook 6 W1 
hook 8006 W1 
lock.w1.b=tryW1 W1:nca0 W1:act1 =0,fg=other 
lock.w1.fg=A
lock.w2.b=tryW2 W1:nca0 W1:act0 W2:nca0 W2:act1 =0,fg=other 
lock.w2.fg=A
t2500.b=tryW1 W2:nca0 W2:act0 W1:nca0 W1:act1 =0,fg=other 
t2500.fg=A
hook 6 W1 
t3500.b=tryW1 W1:nca1 =1,fg=self W1:nca1 
t3500.fg=W1
a.self=1
a.self.b=W1:nca0 W1:act0 
a.self.fg=A
zero.b=tryW1 W1:nca1 W1:act1 =1,fg=self 
zero.fg=W1
set flashcount=1
hook 8006 W1 
hook 6 W1 
hook 8006 W1 
count1.b=W1:nca0 W1:act0 tryW1 W1:nca0 W1:act1 =0,fg=other 
count1.fg=A
MEASURE_DONE
'''


def run(binary, out, pristine):
    drive = out / 'c'
    shutil.rmtree(drive, ignore_errors=True)
    subprocess.run([*__import__('test_support').CLONE, f'{pristine}/.', str(drive)], check=True)
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    if win98_c.journal(pristine).is_file():
        shutil.copy2(win98_c.journal(pristine), out / 'c.registry')
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/foreground_flash_fixture.c'), '-ffreestanding',
                    '-fno-builtin', '-nostartfiles', '-nostdlib', '-Wl,-e,_mainCRTStartup', '-mwindows',
                    '-march=pentium', '-mno-sse', '-mno-mmx', '-Wl,--major-subsystem-version,4', '-lkernel32',
                    '-luser32', '-o', str(drive / 'FGFLASH.EXE')], check=True)
    result = drive / 'FGFLASH.END'
    steps = ['0:wait=Shell_TrayWnd', '0:idle=1500', '1:guestopen=C:\\FGFLASH.EXE', f'2:waitfile={result}',
             '2:idle=1000', '3:menu=quit']
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='200',
               NEO98_KEYMAP='US', NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    for name in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU'):
        env.pop(name, None)
    env['NEO98_HOST_INPUT'] = ';'.join(steps)
    with (out / 'log.txt').open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\WINDOWS\\EXPLORER.EXE',
                        '--quiet', '--desktop', '800x600', '--system-tree', str(drive), '--drive-c', str(drive),
                        '--registry', str(out / 'c.registry'), '--crash-report-dir', str(out / 'reports')],
                       cwd=out, env=env, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=400)
    written = win98_c.path('C:\\FGFLASH.TXT', drive)
    got = written.read_bytes().decode('cp1252', errors='replace').replace('\r', '').splitlines() if written else []
    shutil.rmtree(drive, ignore_errors=True)
    return [line for line in got if not line.startswith('registershellhook')]


def main():
    pristine = win98_c.use_pristine()
    out = neo98.output_directory('foreground-flash')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    got = run(binary, out, pristine)
    want = EXPECTED.strip().splitlines()
    checks = {}
    mine = [re.sub(r'@\d+', '', line) for line in got]
    for index, line in enumerate(want):
        have = mine[index] if index < len(mine) else None
        checks[f'{index + 1}: {line}' + ('' if have == line else f' (Neo98: {have})')] = have == line
    checks[f'{len(want)} lines as in Windows ({len(mine)})'] = len(mine) == len(want)
    # The flash of the first case: the first at once, then a step of the
    # caret blink time.
    times = [int(m[1]) for m in (re.match(r'hook [0-9a-f]+ W1 @(\d+)$', line) for line in got[:12]) if m]
    steps = [b - a for a, b in zip(times, times[1:])]
    checks[f'the button lights at once and flashes every 300 to 1000 ms (a loaded machine stretches it): {times}'] = \
        len(times) >= 7 and times[0] < 1000 and all(300 <= step <= 1000 for step in steps[:6])
    for name, passed in checks.items():
        print('ok  ' if passed else 'FAIL', name, flush=True)
    if not all(checks.values()):
        print('    log:', out / 'log.txt')
    print(f'foreground flash host: {sum(checks.values())} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    raise SystemExit(main())
