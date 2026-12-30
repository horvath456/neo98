#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""When USER sends WM_SETCURSOR.

tools/set_cursor_fixture.c, measured with the same program in Windows 98 SE
and 95 OSR2 under QEMU: USER sends WM_SETCURSOR to the window under the
pointer for every mouse message its queue takes, a move (also one to the
point the pointer is at already, from mouse_event), a press and a release,
after one WM_NCHITTEST; SetCursorPos makes one move. A window that appears,
goes or moves anywhere makes the window under the still pointer take a
move (WM_MOUSEMOVE, WM_NCHITTEST, WM_SETCURSOR), so its cursor shows.
Neo98 sent WM_SETCURSOR only when the hit code or the window under the
pointer changed, none for presses, and nothing when the windows changed under
a still pointer.

    build/analysis-venv/bin/python tools/test_set_cursor_host.py [--no-build]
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

# Windows 98 SE and Windows 95 OSR2 under QEMU, line for line.
EXPECTED = [
    'moves=5,5,5',
    'same=3,3,3',
    'setpos=1,1,1',
    'show=0,0,0,1,1,1',
    'hide=1,1,1,0,0,2',
    'elsewhere.show=1,1,1',
    'elsewhere.hide=1,1,1',
    'press=2,201/202',
    'idle=0,0,0',
    'done=1',
]


def main():
    pristine = win98_c.use_pristine()
    out = neo98.output_directory('set-cursor')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = out / 'c'
    subprocess.run([*__import__('test_support').CLONE, f'{pristine}/.', str(drive)], check=True)
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    if win98_c.journal(pristine).is_file():
        shutil.copy2(win98_c.journal(pristine), out / 'c.registry')
    shell_fixture.build('set_cursor_fixture.c', drive / 'SETCUR.EXE')
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='120',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(key, None)
    with (out / 'log.txt').open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\SETCUR.EXE', '--quiet',
                        '--desktop', '800x600', '--system-tree', str(drive), '--drive-c', str(drive),
                        '--registry', str(out / 'c.registry'), '--crash-report-dir', str(out / 'reports')],
                       cwd=out, env=env, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=240)
    written = win98_c.path('C:\\SETCUR\\RESULT.TXT', drive)
    got = written.read_text(errors='replace').splitlines() if written else []
    (out / 'result.txt').write_text('\n'.join(got) + '\n')
    shutil.rmtree(drive, ignore_errors=True)
    reports = sorted(p.name for p in (out / 'reports').glob('*')) if (out / 'reports').is_dir() else []
    checks = {}
    for i, line in enumerate(EXPECTED):
        have = got[i] if i < len(got) else None
        checks[line if have == line else f'{line}\n      got {have}'] = have == line
    checks[f'no more lines than in Windows ({len(got)} of {len(EXPECTED)})'] = len(got) == len(EXPECTED)
    checks['no crash report' if not reports else f'no crash report\n      got {", ".join(reports)}'] = not reports
    for name, passed in checks.items():
        print('ok  ' if passed else 'FAIL', name, flush=True)
    if not all(checks.values()):
        print('    result:', out / 'result.txt', ' log:', out / 'log.txt')
    print(f'set cursor host: {sum(map(bool, checks.values()))} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    raise SystemExit(main())
