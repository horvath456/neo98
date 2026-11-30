#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""A 16-bit program's windows of CW_USEDEFAULT, and CreateMappedBitmap with
CMB_MASKED.

tools/win16_default_window_fixture.asm creates windows of class STATIC with
CW_USEDEFAULT (8000h) in ten cases and writes where each went, then asks
COMMCTRL's CreateMappedBitmap for PIFMGR's bitmap 100 with CMB_MASKED and
counts the colours of both halves.

USER of Windows 98 SE places a 16-bit window of CW_USEDEFAULT by the rule of
the 32-bit one (docs/WINDOW-CREATION.md, "Where a window goes by default";
measured in Windows 98 SE): at 800 by 600 without a taskbar the default
windows are 600 by 432, from 0,0 down in steps of 22, a pop-up gets 0,0 and
no size, a default y beside a place of the caller's stays 8000h. COMMCTRL.DLL
makes the bitmap twice as wide: in its left half the picture with the mapped
colours (72 black, 62 grey, 173 white and 173 navy, as without CMB_MASKED,
docs/FIRST-START.md), in its right half the mask, white where the
resource's colour is magenta and black elsewhere (COMMCTRL.DLL of Windows 98
SE; measured there: twice as wide, the mask on the right). Neo98 stopped the
program at CMB_MASKED.

    build/analysis-venv/bin/python tools/test_win16_default_window_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if not _shutil.which('nasm'):  # the fixture is assembled with it; docs/BUILDING.md
        print('SKIP: needs nasm')
        _sys.exit(77)

import shutil
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
import win98_c  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import plain_fixture  # noqa: E402
import win16_fixture  # noqa: E402

EXPECTED = [
    'screen=800,600 work=0,0,800,600',
    'win.1=0,0,600,432 zoomed=0 visible=0',          # every field default
    'win.2=22,22,622,454 zoomed=0 visible=0',        # the next step
    'win.3=44,44,344,244 zoomed=0 visible=0',        # a default place, its own size
    'win.4=100,100,666,498 zoomed=0 visible=0',      # its own place, the size to the next rectangle
    'win.5=0,0,0,0 zoomed=0 visible=0',              # a pop-up
    'win.6=66,66,666,498 zoomed=0 visible=0',
    'win.7=100,-32768,400,-32741 zoomed=0 visible=0',  # a default y beside its own x stays
    'win.8=-4,-4,804,604 zoomed=1 visible=1',        # visible, y = SW_SHOWMAXIMIZED
    'win.9=110,110,710,542 zoomed=0 visible=0',
    'win.10=132,132,432,332 zoomed=0 visible=1',
    'masked 40x24 black 379 grey 62 light 0 white 346 blue 0 magenta 0 navy 173 other 0',
    'maskedleft 40x24 black 72 grey 62 light 0 white 173 blue 0 magenta 0 navy 173 other 0',
    'maskedright 40x24 black 307 grey 0 light 0 white 173 blue 0 magenta 0 navy 0 other 0',
    'end',
]


def main():
    if win98_c.kernel_version(win98_c.use_pristine()) < (4, 10):
        print('SKIP: measured in Windows 98 SE only')
        return 77
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    out = neo98.output_directory('win16-default-window')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    drive = plain_fixture.drive_for(out)
    (drive / 'MEAS').mkdir(exist_ok=True)
    win16_fixture.assemble(ROOT / 'tools/win16_default_window_fixture.asm', drive / 'W16.EXE', 'W16',
                           neo98.tool_environment(), ('KERNEL', 'USER', 'GDI', 'COMMCTRL'), stack=0x2000)
    lines, log = plain_fixture.run(out, binary, drive, 'C:\\W16.EXE', 'C:\\MEAS\\W16.TXT', 60)
    shutil.rmtree(drive, ignore_errors=True)
    got = [line for line in lines if not line.startswith('env=')]
    checks = {}
    for i, want in enumerate(EXPECTED):
        have = got[i] if i < len(got) else None
        checks[want + ('' if have == want else f'\n      got {have}')] = have == want
    checks['no fault box in the program'] = 'FAULT BOX' not in log
    for check, passed in checks.items():
        print('ok  ' if passed else 'FAIL', check, flush=True)
    print(f'win16 default window host: {sum(checks.values())} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    raise SystemExit(main())
