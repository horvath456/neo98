#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The foreground after a program started by the one in front showed its
window before the starter was done.

tools/foreground_return_fixture.c: process A, in front, takes a key and uses
up the right to the foreground its queue got from it, starts B, which shows
its window and takes the foreground with its start permission; then A sets
the focus in its window again (its queue is not the foreground) and, as
Explorer does when its window hears WM_ACTIVATEAPP(TRUE), asks
SetForegroundWindow for another window of its own. Measured in Windows 98 SE
and 95 OSR2 under QEMU: SetFocus activates A's window in A's own queue
without the foreground (WM_ACTIVATEAPP(TRUE), B stays in front), and
SetForegroundWindow succeeds, since A's queue took the last input: A is in
front again. Neo98 does the same; it is the order in which Explorer's Run box
can hand a program it started back to the desktop
(docs/ACTIVATION-QUEUES.md).

Then the Run box's own order: A, whose window asks SetForegroundWindow for
its other window when it hears WM_ACTIVATEAPP(TRUE) as Explorer's does,
starts C, sends a message to a window of its second thread right after
CreateProcess and sets the focus again. Windows 98 SE and 95 OSR2: C comes
in front, and A hears no WM_ACTIVATEAPP (C runs at once, in Windows 95 it
even made its window before CreateProcess returned, but it shows it and
takes the foreground only after those steps of A); and C shows within the
two seconds A then computes without waiting. The test runs the fixture a
second time with the round of a process ended where one of its threads
starts to wait for another thread of its own (NEO98_TEST_SEND_YIELDS=1), an
order a busy machine brings about: Neo98 then ran C while A waited for its
second thread, C came in front first, A's SetFocus took the activation back
into A's queue, and A's window got A in front again (race=0,0,1,1,1,1), as
Notepad from the Run box once ended behind the desktop. A program started
by another one now waits while the thread that started it goes on, up to
its next wait for something other than its own process, half a second at
most (Application::HeldByStarter).

    build/analysis-venv/bin/python tools/test_foreground_return_host.py [--no-build]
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
import shell_fixture  # noqa: E402
import win98_c  # noqa: E402

# Windows 98 SE and Windows 95 OSR2 under QEMU, line for line; of race and
# busy only the outcome (who is in front, WM_ACTIVATEAPP, C shown at all):
# when C makes its window is the timing of each system.
EXPECTED = [
    'start=1',
    'focus=2,1,1',
    'asked=1,1',
    'race=*,*,*,*,2,0',
    'busy=*,2',
    'done=1',
]


def matches(want, have):
    if have is None:
        return False
    w, h = want.split('='), have.split('=')
    if len(w) != 2 or len(h) != 2 or w[0] != h[0]:
        return False
    wv, hv = w[1].split(','), h[1].split(',')
    if w[0] == 'busy' and hv and hv[0] == '-1':
        return False
    return len(wv) == len(hv) and all(a == '*' or a == b for a, b in zip(wv, hv))


def main():
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    passed = run(binary, 'foreground-return', {})
    passed = run(binary, 'foreground-return-send', {'NEO98_TEST_SEND_YIELDS': '1'}) and passed
    return 0 if passed else 1


def run(binary, name, variables):
    pristine = win98_c.use_pristine()
    out = neo98.output_directory(name)
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    drive = out / 'c'
    subprocess.run([*__import__('test_support').CLONE, f'{pristine}/.', str(drive)], check=True)
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    if win98_c.journal(pristine).is_file():
        shutil.copy2(win98_c.journal(pristine), out / 'c.registry')
    shell_fixture.build('foreground_return_fixture.c', drive / 'FGRET.EXE')
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='120',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'), **variables)
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(key, None)
    with (out / 'log.txt').open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\FGRET.EXE', '--quiet',
                        '--desktop', '800x600', '--system-tree', str(drive), '--drive-c', str(drive),
                        '--registry', str(out / 'c.registry'), '--crash-report-dir', str(out / 'reports')],
                       cwd=out, env=env, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=240)
    written = win98_c.path('C:\\FGRET\\RESULT.TXT', drive)
    got = written.read_text(errors='replace').splitlines() if written else []
    (out / 'result.txt').write_text('\n'.join(got) + '\n')
    shutil.rmtree(drive, ignore_errors=True)
    reports = sorted(p.name for p in (out / 'reports').glob('*')) if (out / 'reports').is_dir() else []
    checks = {}
    for i, line in enumerate(EXPECTED):
        have = got[i] if i < len(got) else None
        checks[f'{line}' + (f' ({have})' if matches(line, have) else f'\n      got {have}')] = matches(line, have)
    checks[f'no more lines than in Windows ({len(got)} of {len(EXPECTED)})'] = len(got) == len(EXPECTED)
    checks['no crash report' if not reports else f'no crash report\n      got {", ".join(reports)}'] = not reports
    print(f'-- {", ".join(f"{k}={v}" for k, v in variables.items()) or "plain rounds"}')
    for check, passed in checks.items():
        print('ok  ' if passed else 'FAIL', check, flush=True)
    if not all(checks.values()):
        print('    result:', out / 'result.txt', ' log:', out / 'log.txt')
    print(f'foreground return host ({name}): {sum(map(bool, checks.values()))} of {len(checks)} checks passed')
    return all(checks.values())


if __name__ == '__main__':
    raise SystemExit(main())
