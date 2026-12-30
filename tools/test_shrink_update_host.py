#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""A window that gets smaller loses the invalid part beyond its new edges.

RollerCoaster Tycoon makes a window of the screen's 800 x 600, DirectDraw
makes it 640 x 480 with the display mode, and the game answers WM_PAINT with
ValidateRect. The update region stayed 800 x 600, ValidateRect took the
640 x 480 of the window off it, and the rest brought WM_PAINT forever: the
game stayed on a black screen before its title.

tools/shrink_update_fixture.c does the same with a window whose class keeps
the pixels (no CS_HREDRAW, CS_VREDRAW) and with one that is drawn anew. The
expected lines follow from the rule, an update region lies inside its window;
they are not measured in Windows.

    build/analysis-venv/bin/python tools/test_shrink_update_host.py [--no-build]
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

EXPECTED = '''
keeps.whole invalid=1 0,0,200,150 paints=1
keeps.side invalid=0 0,0,0,0 paints=0
keeps.back invalid=1 0,0,400,300 paints=1
redraws.whole invalid=1 0,0,200,150 paints=1
redraws.side invalid=1 0,0,200,150 paints=1
redraws.back invalid=1 0,0,400,300 paints=1
MEASURE_DONE
'''


def main():
    out = neo98.output_directory('shrink-update')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = plain_fixture.drive_for(out)
    plain_fixture.build('shrink_update_fixture.c', drive / 'SHRINK.EXE')
    got, _ = plain_fixture.run(out, binary, drive, 'C:\\SHRINK.EXE', 'C:\\SHRINK.TXT', 60)
    shutil.rmtree(drive, ignore_errors=True)
    want = EXPECTED.strip().splitlines()
    failed = len(got) != len(want)
    for index, line in enumerate(want):
        mine = got[index] if index < len(got) else None
        print('ok  ' if mine == line else 'FAIL', line)
        if mine != line:
            print('     Neo98:', mine)
            failed = True
    if failed:
        print(f'shrink update host: failed; log: {out / "log.txt"}')
        return 1
    print(f'shrink update host: all {len(want)} lines as expected')
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
