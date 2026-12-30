#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
""""Warn before entering MS-DOS mode": WINOLDAP's question before Windows goes.

tools/dos_mode_warn_fixture.c makes a PIF set to MS-DOS mode without
PRGINIT_REALMODESILENT for a batch file and starts it twice: No leaves
Windows as it is and runs nothing; Yes ends Windows, the batch file runs in
MS-DOS mode alone, and Windows starts again when it has ended, which starts
the program again. The question's text is string 318 of WINOA386.MOD; its
title and icon are not measured (docs/DOS-WINDOW-START.md).

    build/analysis-venv/bin/python tools/test_dos_mode_warn_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    _missing = [_t for _t in ['i686-w64-mingw32-gcc'] if not _shutil.which(_t)]
    if _missing:  # the fixture is built with it; docs/BUILDING.md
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

QUESTION = ('This program is set to run in MS-DOS mode and cannot run while other programs are running. '
            'All other programs will close if you choose to continue. ||Do you want to continue?')
EXPECTED = {
    'pif': ['1'],
    'ask1': [QUESTION],
    'ask2': [QUESTION],
    'buttons': ['6:&Yes 7:&No ', '6:&Yes 7:&No '],
    'no': ['alive 1 dos 0 ran 0'],
    'back': ['1'],
    'ran': ['ran|'],
    'done': ['1'],
}


def main():
    out = neo98.output_directory('dos-mode-warn')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/dos_mode_warn_fixture.c'),
                    '-ffreestanding', '-fno-builtin', '-nostartfiles', '-nostdlib', '-Wl,-e,_mainCRTStartup',
                    '-mwindows', '-luser32', '-lkernel32', '-o', str(out / 'DOSWARN.EXE')], check=True)
    drive = out / 'c'
    subprocess.run([*__import__('test_support').CLONE, f'{win98_c.use_pristine()}/.', str(drive)], check=True)
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    (drive / 'MEAS').mkdir(exist_ok=True)
    shutil.copy(out / 'DOSWARN.EXE', drive / 'MEAS' / 'DOSWARN.EXE')
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='300',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'), NEO98_KEYMAP='US')
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT', 'NEO98_DOS_MODE', 'NEO98_DOS_MODE_COMMAND'):
        env.pop(key, None)
    log_path = out / 'log.txt'
    with log_path.open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\MEAS\\DOSWARN.EXE',
                        '--quiet', '--desktop', '640x480', '--system-tree', str(drive), '--drive-c', str(drive),
                        '--registry', str(out / 'c.registry'), '--crash-report-dir', str(out / 'reports')],
                       cwd=out, env=env, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=600)
    written = win98_c.path('C:\\MEAS\\DOSWARN.TXT', drive)
    lines = written.read_text(errors='replace').splitlines() if written else []
    got = {}
    for line in lines:
        if '=' in line:
            key, value = line.split('=', 1)
            got.setdefault(key, []).append(value)
    checks = {}

    def check(label, mine, value):
        checks[label if mine == value else f'{label}\n      got      {mine}\n      expected {value}'] = mine == value

    for key, value in EXPECTED.items():
        check(f'{key}', got.get(key), value)
    host = log_path.read_text(errors='replace')
    check('Windows ended once, for the PIF that was answered Yes, and the host started it alone',
          sum(line.lower().endswith('\\warnrun.pif') for line in host.splitlines()
              if line.startswith('NEO98 HOST MS-DOS mode: ')), 1)
    check('Windows started again when MS-DOS mode ended',
          host.count('NEO98 HOST MS-DOS mode ends; Windows starts again'), 1)
    for label, passed in checks.items():
        print('ok  ' if passed else 'FAIL', label, flush=True)
    if not all(checks.values()):
        print('    log:', log_path)
    print(f'dos mode warn host: {sum(checks.values())} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    sys.exit(main())
