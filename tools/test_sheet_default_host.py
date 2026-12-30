#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The default button of a property sheet as its pages change.

tools/sheet_default_fixture.c: a sheet of three pages; the first sends
itself DM_SETDEFID with its push button while it is made, as the Network
applet's Configuration page does; then the pages change with PSM_SETCURSEL
(the focus on a control, on the tab) and with a click on a tab, Enter on an
edit, and a dialog inside a dialog without a sheet. Windows 98 SE under QEMU:

- when a page becomes the current one and the focus is not on the tab,
  COMCTL32 gives the page's first tab stop the focus (an edit with its text
  selected) and the sheet its default IDOK again, or the page the push
  button that is its first tab stop; a page change with the focus on the
  tab changes nothing, and Enter then presses the button the page set;
- a dialog that is a control of another (WS_CHILD and DS_CONTROL, every
  page) shares the default of that dialog: a DM_SETDEFID to it sets the
  outer dialog's, and DM_GETDEFID answers the outer dialog's, also for a
  page that never set one (Neo98's page kept the ID it had set).

The sheet here is COMCTL32's own; the sheet a 16-bit program makes
(COMMCTRL, Neo98's src/x86_property_sheet.cpp) is checked by
tools/test_network_identification_host.py.

    build/analysis-venv/bin/python tools/test_sheet_default_host.py [--no-build]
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
    'init=534b00d1,00,534b00d1,00000000,1',
    'start=534b0001,01,534b0001,00000000,c8',
    'qif=1,1',
    'aset=534b00d1,00,534b00d1,00000000,c8',
    'cursel=534b0001,01,534b0001,534b0001,12c',
    'sel=0-3,qifb=1,1',
    'enter1= 1:0:o apply',
    'back=534b00d1,00,534b00d1,534b00d1,3020',
    'tabsel=534b00d1,00,534b00d1,534b00d1,3020',
    'enter2= d1:0:0',
    'editfocus=534b00d1,00,534b00d1,534b00d1,12c',
    'enter3= d1:0:0',
    'back2=534b00d1,00,534b00d1,534b00d1,c8',
    'tabclick=534b0001,01,534b0001,534b0001,12c',
    'editclick=534b0001,01,534b0001,534b0001,12c',
    'enter4= 1:0:o apply',
    'pagec=534b0190,534b0190,191,qifc=1,1',
    'afocus=534b0001,01,534b0001,534b0001,d1',
    'acheck=534b0001,01,534b0001,534b0001,ca',
    'nested.init=534b0096,534b0096,1',
    'nested.focus=534b0096,534b0096,96',
    'nested.check=534b0096,534b0096,97',
    'nested.outer=534b0002,534b0002,97',
    'nested.enter= 2:0:c',
    'done=1',
]


def main():
    if win98_c.kernel_version(win98_c.use_pristine()) < (4, 10):
        print('SKIP: measured in Windows 98 SE only')
        return 77
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    pristine = win98_c.use_pristine()
    out = neo98.output_directory('sheet-default')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    drive = out / 'c'
    subprocess.run([*__import__('test_support').CLONE, f'{pristine}/.', str(drive)], check=True)
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    if win98_c.journal(pristine).is_file():
        shutil.copy2(win98_c.journal(pristine), out / 'c.registry')
    shell_fixture.build('sheet_default_fixture.c', drive / 'SHEETDEF.EXE', ('kernel32', 'user32', 'gdi32', 'comctl32'))
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='120',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(key, None)
    with (out / 'log.txt').open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\SHEETDEF.EXE', '--quiet',
                        '--desktop', '800x600', '--system-tree', str(drive), '--drive-c', str(drive),
                        '--registry', str(out / 'c.registry'), '--crash-report-dir', str(out / 'reports')],
                       cwd=out, env=env, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=240)
    written = win98_c.path('C:\\SHEETDEF\\RESULT.TXT', drive)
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
    print(f'sheet default host: {sum(map(bool, checks.values()))} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    raise SystemExit(main())
