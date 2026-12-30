#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""What Ultimate Paint (C++Builder) and QuickTime 6.5 rely on.

tools/borland_quicktime_fixture.c asks for three things:

  handler    the exception handler of Borland's C++ library reads its arguments
             through the EBP of its caller in KERNEL32 (EBP+8 to EBP+10h). The
             port called it with the EBP of the program: Ultimate Paint 2.88
             ended at its start (issue #100)
  combo      a combo box that is made higher after its creation gives the rest
             to its list. The list in the settings of QuickTime 6.5 was two
             pixels high (issue #139)
  icon       USER stretches the mask of an icon with BLACKONWHITE, so a thin
             line stays when a 32x32 icon is made 16x16: the check boxes of
             the file types in QuickTime 6.5 had two sides only (issue #139)

The bits of `icon` are the points of the box that are drawn: the middle of
the four sides and a corner (1 to 10h); inside and outside nothing (20h on).

    build/analysis-venv/bin/python tools/test_borland_quicktime_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
        _sys.exit(77)

import shutil
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import plain_fixture  # noqa: E402

EXPECTED = {
    'handler.record': '1', 'handler.frame': '1', 'handler.context': '1', 'handler.ebp_back': '1',
    'combo.field_stays': '1', 'combo.lines': 'e', 'combo.lines_after_width': 'e',
    'icon.copied': '1f', 'icon.made_small': '1f',
    'done': '1',
}


def main():
    out = neo98.output_directory('borland-quicktime')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = plain_fixture.drive_for(out)
    plain_fixture.build('borland_quicktime_fixture.c', drive / 'BORQT.EXE')
    lines, _ = plain_fixture.run(out, binary, drive, 'C:\\BORQT.EXE', 'C:\\BORQT.TXT', 60)
    shutil.rmtree(drive, ignore_errors=True)
    got = dict(line.split('=', 1) for line in lines if '=' in line)
    failed = 0
    for name, expected in EXPECTED.items():
        passed = got.get(name) == expected
        failed += not passed
        print('ok  ' if passed else 'FAIL', f'{name}: {got.get(name)} (expected {expected})')
    print(f'borland quicktime host: {len(EXPECTED) - failed} of {len(EXPECTED)} checks passed')
    if failed:
        print('    log:', out / 'log.txt')
    return 1 if failed else 0


if __name__ == '__main__':
    raise SystemExit(main())
