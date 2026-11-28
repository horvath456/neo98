#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The activation another process asks for while the window's own process is
still activating it.

tools/foreground_event_fixture.c: process A has its window in front and
starts a copy of itself, B. B shows a pop-up and calls SetForegroundWindow on
it. B's activation deactivates A's window, and in its WM_NCACTIVATE(FALSE) A
brings B's window to the front with SetForegroundWindow, as a shell does for
a program it started.

Windows 95 and 98 post the activation of a window of another queue into that
queue as an event, which the queue's thread carries out when it next reads
messages (GetMessage, PeekMessage), never inside a SendMessage it waits in.
B's window gets WM_ACTIVATEAPP(TRUE), WM_NCACTIVATE(TRUE), WM_ACTIVATE
(WA_ACTIVE) and the focus once, and nothing else. Neo98 ran A's request
inside B's own activation, while B waited for A's answer to WM_NCACTIVATE:
the request activated B's window completely, and B's own activation then went
on with the active window it read again, B's window, and sent it
WM_ACTIVATE(WA_INACTIVE) while it was the foreground window.

Measured in Windows 95 OSR2 and Windows 98 SE under QEMU with the same
program (docs/ACTIVATION-QUEUES.md, "An activation another queue asks for").

    build/analysis-venv/bin/python tools/test_foreground_event_host.py [--no-build]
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

# What B's window hears, Windows 95 OSR2 and Windows 98 SE alike.
EXPECTED_B = [
    'b-msg WM_ACTIVATEAPP 1 fg=1',
    'b-msg WM_NCACTIVATE 1 fg=1',
    'b-msg WM_ACTIVATE 1 fg=1',
    'b-msg WM_SETFOCUS 0 fg=1',
]
# What A's window hears once B's activation begins: A's request comes between
# WM_NCACTIVATE and WM_ACTIVATE, and SetForegroundWindow answers TRUE.
EXPECTED_A = [
    'a-msg WM_NCACTIVATE 0 fg=0',
    'a-sfw found=1 1',
    'a-msg WM_ACTIVATE 0 fg=0',
    'a-msg WM_ACTIVATEAPP 0 fg=0',
    'a-msg WM_KILLFOCUS 0 fg=0',
]


def build(target):
    # Built as for the real Windows under QEMU: no SSE, subsystem 4.0.
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/foreground_event_fixture.c'), '-ffreestanding',
                    '-fno-builtin', '-nostartfiles', '-nostdlib', '-Wl,-e,_mainCRTStartup', '-mwindows',
                    '-march=pentium', '-mno-sse', '-mno-mmx', '-Wl,--major-subsystem-version,4',
                    '-lkernel32', '-luser32', '-lgdi32', '-o', str(target)], check=True)


def main():
    pristine = win98_c.use_pristine()
    out = neo98.output_directory('foreground-event')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = out / 'c'
    subprocess.run(['cp', *(['-c'] if sys.platform == 'darwin' else ['--reflink=auto']), '-R',
                    str(pristine.resolve()), str(drive)], check=True)
    build(drive / 'FGEVENT.EXE')
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='120',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(key, None)
    with (out / 'log.txt').open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\FGEVENT.EXE', '--quiet',
                        '--system-tree', str(drive), '--drive-c', str(drive), '--registry', str(out / 'c.registry'),
                        '--crash-report-dir', str(out / 'reports')], cwd=out, env=env, stdout=log,
                       stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=240)
    written = win98_c.path('C:\\FGEV\\RESULT.TXT', drive)
    lines = written.read_text(errors='replace').splitlines() if written else []
    (out / 'result.txt').write_text('\n'.join(lines) + '\n')
    shutil.rmtree(drive, ignore_errors=True)
    heard = [line for line in lines if line.startswith('b-msg ')]
    after = lines.index('a-front fg=1') + 1 if 'a-front fg=1' in lines else len(lines)
    told = lines[after:after + len(EXPECTED_A)]
    checks = {
        'A was in front before B started': 'a-front fg=1' in lines,
        'B reported': 'done' in lines,
        f"A's window heard {' / '.join(x[2:] for x in EXPECTED_A)} (got {' / '.join(x[2:] for x in told)})":
            told == EXPECTED_A,
        "B's SetForegroundWindow on its window in front answered FALSE": 'b-sfw 0 fg=1' in lines,
        f"B's window heard {' / '.join(x[6:] for x in EXPECTED_B)} (got {' / '.join(x[6:] for x in heard)})":
            heard == EXPECTED_B,
        "no WM_ACTIVATE(WA_INACTIVE) for B's window": not any(x.startswith('b-msg WM_ACTIVATE 0') for x in heard),
        "B's window is the foreground and the active window at the end": 'b-end fg=1 active=1' in lines,
    }
    for name, passed in checks.items():
        print('ok  ' if passed else 'FAIL', name, flush=True)
    if not all(checks.values()):
        print('    result:', out / 'result.txt', ' log:', out / 'log.txt')
    print(f'foreground event host: {sum(map(bool, checks.values()))} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    raise SystemExit(main())
