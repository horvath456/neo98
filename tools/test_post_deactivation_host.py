#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""A read that starts with a posted message and the deactivation of another
thread's switch both waiting.

tools/post_deactivation_fixture.c: process A, in front, stops reading its
messages; B, a second process, posts WM_APP to A's window and calls
SetForegroundWindow on its own window, in this order or the other, and A
reads again, with GetMessage or PeekMessage, with and without a paint
pending. Windows 98 SE and 95 OSR2 under QEMU hand out the posted message
first in every case, whether it was posted before or after the switch, and
deactivate A's window (WM_NCACTIVATE, WM_ACTIVATE) only after it, before
the WM_PAINT: orders PNA and PNAW. Neo98 took the deactivation first
(docs/ACTIVATION-QUEUES.md).

    build/analysis-venv/bin/python tools/test_post_deactivation_host.py [--no-build]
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

# Windows 98 SE and 95 OSR2 under QEMU, line for line (the same in both).
EXPECTED = [
    'start=1',
    'before=PNA,2',
    'after=PNA,2',
    'before.paint=PNAW,2',
    'after.paint=PNAW,2',
    'before.peek=PNA,2',
    'after.peek=PNA,2',
    'before.paint.peek=PNAW,2',
    'after.paint.peek=PNAW,2',
    'done=1',
]


def main():
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    pristine = win98_c.use_pristine()
    out = neo98.output_directory('post-deactivation')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    drive = out / 'c'
    subprocess.run([*__import__('test_support').CLONE, f'{pristine}/.', str(drive)], check=True)
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    if win98_c.journal(pristine).is_file():
        shutil.copy2(win98_c.journal(pristine), out / 'c.registry')
    shell_fixture.build('post_deactivation_fixture.c', drive / 'POSTDEA.EXE')
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='120',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(key, None)
    with (out / 'log.txt').open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\POSTDEA.EXE', '--quiet',
                        '--desktop', '800x600', '--system-tree', str(drive), '--drive-c', str(drive),
                        '--registry', str(out / 'c.registry'), '--crash-report-dir', str(out / 'reports')],
                       cwd=out, env=env, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=240)
    written = win98_c.path('C:\\POSTDEA\\RESULT.TXT', drive)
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
    print(f'post deactivation host: {sum(map(bool, checks.values()))} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1

if __name__ == '__main__':
    raise SystemExit(main())
