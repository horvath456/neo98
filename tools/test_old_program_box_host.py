#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Andreas Horvath
"""The message box of a program for Windows 3.1 is grey throughout.

A dialog of such a program has white controls, but MessageBox hands the
dialog manager the instance of USER (USER.EXE of Windows 98 SE, segment 2,
0F3Fh), a module for 4.0, whoever calls it. Neo98 went by the program's
version, and the icon and the text of a box of Shanghai II stood in white
fields on the grey box.

A 16-bit program for 3.10 (tools/old_box_win16_fixture.asm) and a 32-bit one
of subsystem 3.10 (tools/old_box_fixture.c) each show a box; the picture of
it holds no white field. Enter closes the box.

    build/analysis-venv/bin/python tools/test_old_program_box_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    _missing = [_t for _t in ['nasm', 'i686-w64-mingw32-gcc'] if not _shutil.which(_t)]
    if _missing:  # this test builds its fixtures with them; docs/BUILDING.md
        print('SKIP: needs ' + ', '.join(_missing))
        _sys.exit(77)

from collections import Counter
import os
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import plain_fixture  # noqa: E402
import win16_fixture  # noqa: E402


def colours(path):
    """How often each colour stands in a binary PPM (P6)."""
    body = Path(path).read_bytes().split(b'\n', 3)[3]
    return Counter(body[at:at + 3] for at in range(0, len(body) - 2, 3))


def main():
    out = neo98.output_directory('old-program-box')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = plain_fixture.drive_for(out)
    win16_fixture.assemble(ROOT / 'tools/old_box_win16_fixture.asm', out / 'OLDBOX16.EXE', 'OLDBOX16',
                           neo98.tool_environment())
    subprocess.run(['i686-w64-mingw32-gcc', *plain_fixture.FLAGS, str(ROOT / 'tools/old_box_fixture.c'),
                    '-Wl,-e,_mainCRTStartup', '-mwindows',
                    '-Wl,--major-subsystem-version,3,--minor-subsystem-version,10', '-lkernel32', '-luser32',
                    '-o', str(out / 'OLDBOX32.EXE')], check=True)
    failed = 0
    for name in ('OLDBOX16', 'OLDBOX32'):
        shutil.copyfile(out / f'{name}.EXE', drive / f'{name}.EXE')
        shot = out / f'{name}.ppm'
        env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='30',
                   NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'),
                   NEO98_HOST_INPUT=f'0:wait=#32770|OldBox;1:shot={shot};1:menu=quit')
        for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU'):
            env.pop(key, None)
        with (out / f'{name}.log').open('wb') as log:
            subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', f'C:\\{name}.EXE', '--quiet',
                            '--desktop', '640x480', '--system-tree', str(drive), '--drive-c', str(drive),
                            '--registry', str(out / 'c.registry'), '--crash-report-dir', str(out / 'reports')],
                           cwd=out, env=env, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=160)
        count = colours(shot) if shot.exists() else Counter()
        face = max(count[bytes((212, 208, 200))], count[bytes((192, 192, 192))])
        white = count[b'\xff\xff\xff']
        for text, okay in ((f'{name}: the box is there, {face} pixels of its face', face > 15000),
                           (f'{name}: no white field in it, {white} white pixels', bool(count) and white < 2000)):
            failed += not okay
            print('ok  ' if okay else 'FAIL', text)
    shutil.rmtree(drive, ignore_errors=True)
    if failed:
        print('    logs and pictures:', out)
        return 1
    print('old program box: passed')
    return 0


if __name__ == '__main__':
    sys.exit(main())
