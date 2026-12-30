#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The window in front that loses the foreground while its thread waits for
the answer of a SendMessage.

tools/foreground_deferred_fixture.c: A, in front with the last input, starts
B, sends a message to its own second thread, which lets B show its window
(and take the foreground with its start permission) before it answers; then
A sets the focus in its window again and reads its messages. Windows 98 SE
under QEMU: during the send A's window hears nothing and stays the active
window of A's queue, SetFocus does not activate it again (no
WM_ACTIVATEAPP), and only A's next message read deactivates it
(WM_NCACTIVATE, WM_ACTIVATEAPP); B stays in front. Neo98 deactivated A's
window from B's thread during the send, and A's SetFocus activated it again
(docs/ACTIVATION-QUEUES.md, "A program started from the Run box").

    build/analysis-venv/bin/python tools/test_foreground_deferred_host.py [--no-build]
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

# Windows 98 SE under QEMU, line for line.
EXPECTED = [
    'b=1',
    'send=1,2,0,0',
    'focus=0,1,1',
    'read=1,1,0,2',
    'done=1',
]


def main():
    if win98_c.kernel_version(win98_c.use_pristine()) < (4, 10):
        print('SKIP: measured in Windows 98 SE only')
        return 77
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    pristine = win98_c.use_pristine()
    out = neo98.output_directory('foreground-deferred')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    drive = out / 'c'
    subprocess.run([*__import__('test_support').CLONE, f'{pristine}/.', str(drive)], check=True)
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    if win98_c.journal(pristine).is_file():
        shutil.copy2(win98_c.journal(pristine), out / 'c.registry')
    shell_fixture.build('foreground_deferred_fixture.c', drive / 'FGDEF.EXE')
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='120',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(key, None)
    with (out / 'log.txt').open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\FGDEF.EXE', '--quiet',
                        '--desktop', '800x600', '--system-tree', str(drive), '--drive-c', str(drive),
                        '--registry', str(out / 'c.registry'), '--crash-report-dir', str(out / 'reports')],
                       cwd=out, env=env, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=240)
    written = win98_c.path('C:\\FGDEF\\RESULT.TXT', drive)
    got = written.read_text(errors='replace').splitlines() if written else []
    (out / 'result.txt').write_text('\n'.join(got) + '\n')
    shutil.rmtree(drive, ignore_errors=True)
    reports = sorted(p.name for p in (out / 'reports').glob('*')) if (out / 'reports').is_dir() else []
    checks = {}
    for i, want in enumerate(EXPECTED):
        have = got[i] if i < len(got) else None
        checks[want + ('' if have == want else f'\n      got {have}')] = have == want
    checks[f'no more lines than in Windows ({len(got)} of {len(EXPECTED)})'] = len(got) == len(EXPECTED)
    checks['no crash report' if not reports else f'no crash report\n      got {", ".join(reports)}'] = not reports
    for check, passed in checks.items():
        print('ok  ' if passed else 'FAIL', check, flush=True)
    if not all(checks.values()):
        print('    result:', out / 'result.txt', ' log:', out / 'log.txt')
    print(f'foreground deferred host: {sum(map(bool, checks.values()))} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1

if __name__ == '__main__':
    raise SystemExit(main())
