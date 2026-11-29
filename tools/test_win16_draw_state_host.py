#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""GrayString and DrawState of a 16-bit program with an output procedure.

tools/draw_state_win16_fixture.asm calls GrayString (USER.185) and DrawState
(USER.449) with DST_COMPLEX, once straight onto the DC and once with
DSS_DISABLED, each with a Pascal procedure of its own that counts its calls
and keeps its arguments. USER calls the procedure with the program's lData
(docs/GDI-COMPARE.md); Neo98 stopped the program there before.

    build/analysis-venv/bin/python tools/test_win16_draw_state_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    _missing = [_t for _t in ['nasm'] if not _shutil.which(_t)]
    if _missing:  # this test builds its fixture with them; docs/BUILDING.md
        print('SKIP: needs ' + ', '.join(_missing))
        _sys.exit(77)

import os
import shutil
import struct
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import win16_fixture  # noqa: E402
import win98_c  # noqa: E402


def main():
    pristine = win98_c.use_pristine()
    out = neo98.output_directory('win16-draw-state')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = out / 'c'
    subprocess.run(['cp', *(['-c'] if __import__('sys').platform == 'darwin' else ['--reflink=auto']), '-R', str(pristine.resolve()), str(drive)], check=True)
    win16_fixture.assemble(ROOT / 'tools/draw_state_win16_fixture.asm', out / 'DS16.EXE', 'DS16',
                           neo98.tool_environment())
    shutil.copyfile(out / 'DS16.EXE', drive / 'DS16.EXE')
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='60',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(key, None)
    with (out / 'log.txt').open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\DS16.EXE', '--quiet',
                        '--system-tree', str(drive), '--drive-c', str(drive), '--registry', str(out / 'c.registry'),
                        '--crash-report-dir', str(out / 'reports')], cwd=out, env=env, stdout=log,
                       stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=180)
    written = win98_c.path('C:\\DS16OUT.TXT', drive)
    data = written.read_bytes() if written else b''
    shutil.rmtree(drive, ignore_errors=True)
    words = struct.unpack('<16H', data) if len(data) == 32 else (0,) * 16
    checks = {
        'the program wrote its results': len(data) == 32,
        'GrayString answers TRUE': words[0] == 1,
        'GrayString calls the procedure once': words[1] == 1,
        'with the program\'s lData and nCount': words[2:5] == (0x5678, 0x1234, 5),
        'DrawState DST_COMPLEX answers TRUE': words[5] == 1,
        'and calls the procedure once': words[6] == 1,
        'with lData, wData, cx and cy': words[7:12] == (0x0def, 0x9abc, 7, 30, 12),
        'DSS_DISABLED answers TRUE and calls the procedure': words[12] == 1 and words[13] == 1,
        'with the program\'s lData': words[14:16] == (0x0def, 0x9abc),
    }
    for name, passed in checks.items():
        print('ok  ' if passed else 'FAIL', name, flush=True)
    if not all(checks.values()):
        print('    result:', data, '\n    log:', out / 'log.txt')
    print(f'win16 draw state host: {sum(checks.values())} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    raise SystemExit(main())
