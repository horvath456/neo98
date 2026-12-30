#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The DOS mouse reaches the last column, the last row and the last pixel of
its window.

Borland C++ ends the range of its mouse at the first pixel of the last cell
(INT 33h functions 7 and 8: 632 and 192), so the block of its mouse stopped
one column before the edge: the place was the pointer's part of the way times
632 and never reached it. In a graphics mode the last pixel was out of reach
the same way (tools/build_dosbox_pure.py, patch_mouse).

    build/analysis-venv/bin/python tools/test_dos_mouse_range_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    _missing = [_t for _t in ['nasm'] if not _shutil.which(_t)]
    if _missing:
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
from test_support import CLONE  # noqa: E402

LEFT, TOP = 6, 53       # the picture in its window (class tty): frame, caption, toolbar
# Text of 80 by 25 cells, 8 by 12 pixels each on the screen, 8 by 8 to the mouse.
TEXT = [((2, 2), (0, 0)), ((320, 150), (320, 96)), ((629, 297), (624, 192)), ((636, 297), (632, 192)), ((639, 5), (632, 0))]
PIXELS = [((0, 0), (0, 0)), ((319, 239), (319, 239)), ((480, 360), (480, 360)), ((639, 479), (639, 479))]


def main():
    out = neo98.output_directory('dos-mouse-range')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = out / 'c'
    subprocess.run([*CLONE, f'{win98_c.use_pristine()}/.', str(drive)], check=True)
    subprocess.run(['nasm', '-f', 'bin', '-o', str(drive / 'RANGE.COM'),
                    str(ROOT / 'tools/dos_mouse_range_fixture.asm')], check=True)
    (drive / 'GRAPHICS.BAT').write_bytes(b'@C:\\RANGE.COM G\r\n')
    good = 0
    for name, program, places in (('text', 'C:\\RANGE.COM', TEXT), ('graphics', 'C:\\GRAPHICS.BAT', PIXELS)):
        (drive / 'RANGE.TXT').unlink(missing_ok=True)
        script, at = ['0:wait=tty'], 4.0
        for (x, y), _ in places:
            script += [f'{at:.1f}:move={LEFT + x},{TOP + y}@tty', f'{at + 0.4:.1f}:key=41']
            at += 0.8
        script += [f'{at:.1f}:shot={name}.png', f'{at:.1f}:key=0d', f'{at + 2:.1f}:menu=quit']
        env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='60',
                   NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / f'logs-{name}'),
                   NEO98_KEYMAP='US', NEO98_HOST_INPUT=';'.join(script))
        for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_DOS_MODE', 'NEO98_DOS_MODE_COMMAND'):
            env.pop(key, None)
        with (out / f'{name}.txt').open('wb') as log:
            subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', program, '--quiet',
                            '--desktop', '1024x768', '--system-tree', str(drive), '--drive-c', str(drive),
                            '--registry', str(out / 'c.registry'), '--crash-report-dir', str(out / 'reports')],
                           cwd=out, env=env, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=120)
        path = win98_c.path('C:\\RANGE.TXT', drive)
        noted = [tuple(int(n) for n in line.split()) for line in path.read_text().splitlines()] if path else []
        for number, (at_pixel, expected) in enumerate(places):
            found = noted[number] if number < len(noted) else None
            if name == 'text' and found:
                found = tuple(n & ~7 for n in found)
            good += found == expected
            print('ok  ' if found == expected else 'FAIL', f'{name}: the pointer at {at_pixel} is {expected} to DOS',
                  '' if found == expected else f'(not {found})', flush=True)
    total = len(TEXT) + len(PIXELS)
    print(f'dos mouse range host: {good} of {total} checks passed')
    return 0 if good == total else 1


if __name__ == '__main__':
    sys.exit(main())
