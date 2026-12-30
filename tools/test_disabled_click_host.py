#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""A click on a window that its modal box has disabled activates the box.

tools/disabled_click_fixture.c: Main has a menu bar and a modal box; the
window of another process is in front. Measured with the same program in
Windows 98 SE and 95 OSR2 under QEMU, for a click on Main's client area, its
caption and its menu bar alike: Main gets WM_SETCURSOR with HTERROR for the
move, the press and the release (and no WM_NCHITTEST, no WM_MOUSEACTIVATE,
no press, no menu); its DefWindowProc brings Main to the front without the
activation, activates the box, which takes the foreground (one
WM_NCACTIVATE(TRUE), no flashing) and beeps; the change of the order makes
one more move. Neo98 found the window below the disabled one for the press
(so the press gave nothing to the box's queue), sent no WM_SETCURSOR with
HTERROR, and delivered a press on the menu bar: the disabled window became
active and opened its menu.

    build/analysis-venv/bin/python tools/test_disabled_click_host.py [--no-build]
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
    'start=2,2,0',
    'other=3',
    'client=2,2,1:0,-2/200;-2/201;-2/202;-2/200,0:0,0:0:0',
    'caption=2,2,1:0,-2/200;-2/201;-2/202;-2/200,0:0,0:0:0',
    'menu=2,2,1:0,-2/200;-2/201;-2/202;-2/200,0:0,0:0:0',
    'done=1',
]


def main():
    pristine = win98_c.use_pristine()
    out = neo98.output_directory('disabled-click')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = out / 'c'
    subprocess.run([*__import__('test_support').CLONE, f'{pristine}/.', str(drive)], check=True)
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    if win98_c.journal(pristine).is_file():
        shutil.copy2(win98_c.journal(pristine), out / 'c.registry')
    shell_fixture.build('disabled_click_fixture.c', drive / 'DISCLICK.EXE')
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='120',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(key, None)
    with (out / 'log.txt').open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\DISCLICK.EXE', '--quiet',
                        '--desktop', '800x600', '--system-tree', str(drive), '--drive-c', str(drive),
                        '--registry', str(out / 'c.registry'), '--crash-report-dir', str(out / 'reports')],
                       cwd=out, env=env, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=240)
    written = win98_c.path('C:\\DISCLICK\\RESULT.TXT', drive)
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
    print(f'disabled click host: {sum(map(bool, checks.values()))} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    raise SystemExit(main())
