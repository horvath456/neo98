#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""A program started from Explorer's Run box comes to the front.

tools/run_foreground_fixture.c, started by WIN.INI's run= under Explorer,
opens Start > Run (the taskbar's command 401), puts the command line of a
copy of itself into the field and presses Enter with keybd_event (down,
30 ms, up). The copy shows a window, at once or after 2.5 seconds as on a
busy machine, and writes after three seconds whether its window is the
foreground and the active window. Windows 95 OSR2 and Windows 98 SE: both
copies in front and active (measured with the same program under QEMU).

A second session runs with Explorer's threads pausing 150 ms after each of
their turns (NEO98_TEST_TURN_PAUSE), as on a busy machine: the program that
shows its window at once came up behind the desktop without an active
window (0,0,Progman) while the new process waited for its starter half a
second of the clock at most (docs/ACTIVATION-QUEUES.md).

    build/analysis-venv/bin/python tools/test_run_foreground_host.py [--no-build]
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
import first_logon  # noqa: E402
import win98_c  # noqa: E402

EXPECTED = {'fast': '1,1,RunForeground', 'slow': '1,1,RunForeground', 'done': '1'}


def session(binary, out, busy):
    """One session under Explorer. busy: Explorer's threads pause 150 ms after
    each of their turns (NEO98_TEST_TURN_PAUSE), as on a machine where other
    programs have the processor; the Run thread then needs more than a
    second between CreateProcess and the end of its box."""
    out.mkdir(parents=True, exist_ok=True)
    drive, registry = first_logon.clone(out / 'session')
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/run_foreground_fixture.c'), '-ffreestanding',
                    '-fno-builtin', '-nostartfiles', '-nostdlib', '-Wl,-e,_mainCRTStartup', '-mwindows',
                    '-march=pentium', '-mno-sse', '-mno-mmx', '-Wl,--major-subsystem-version,4',
                    '-lkernel32', '-luser32', '-lgdi32', '-o', str(drive / 'RUNFG.EXE')], check=True)
    # WIN.INI of the session, or setup's when the first logon left it as it
    # was (the drive holds only what the logon wrote).
    ini = win98_c.path('C:\\WINDOWS\\WIN.INI', drive)
    if ini is None:
        folder = win98_c.path('C:\\WINDOWS', drive) or drive / 'WINDOWS'
        folder.mkdir(parents=True, exist_ok=True)
        ini = folder / 'WIN.INI'
        shutil.copyfile(win98_c.path('C:\\WINDOWS\\WIN.INI', win98_c.FOLDER), ini)
    text = ini.read_bytes().decode('latin-1')
    text = re.sub(r'(?im)^run=.*\r?\n', '', text)
    text = re.sub(r'(?i)\[windows\]\r?\n', lambda m: m.group(0) + 'run=C:\\RUNFG.EXE\r\n', text, count=1)
    ini.write_bytes(text.encode('latin-1'))
    steps = ['0:wait=Shell_TrayWnd', '0:wait=RunForeground|slow', '0:wait=RunForeground|slow', '5:menu=quit']
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_INPUT=';'.join(steps),
               NEO98_HOST_DEADLINE='600', NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'),
               NEO98_TEST_CAMERA='none')
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_TEST_TURN_PAUSE'):
        env.pop(key, None)
    if busy:
        env['NEO98_TEST_TURN_PAUSE'] = '150000:EXPLORER.EXE'
    with (out / 'host.log').open('w') as log:
        subprocess.run([str(binary), '-', str(ROOT / 'build/generated/notepad-fixedsys.fnt'), '--system-tree',
                        '--exe', 'C:\\WINDOWS\\EXPLORER.EXE', '--drive-c', str(drive), '--registry', str(registry),
                        '--crash-report-dir', str(out / 'reports')], cwd=ROOT, env=env, stdout=log,
                       stderr=subprocess.STDOUT, timeout=700)
    written = win98_c.path('C:\\RUNFG\\RESULT.TXT', drive)
    got = dict(line.split('=', 1) for line in (written.read_text(errors='replace').splitlines() if written else [])
               if '=' in line)
    label = 'busy, ' if busy else ''
    checks = {f'{label}{key}: {got.get(key)} (Windows: {value})': got.get(key) == value
              for key, value in EXPECTED.items()}
    for name, passed in checks.items():
        print('ok  ' if passed else 'FAIL', name, flush=True)
    if not all(checks.values()):
        print('    log:', out / 'host.log')
    return checks


def main():
    out = neo98.output_directory('run-foreground')
    out.mkdir(parents=True, exist_ok=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    checks = session(binary, out / 'normal', False)
    checks.update(session(binary, out / 'busy', True))
    print(f'run foreground host: {sum(checks.values())} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    raise SystemExit(main())
