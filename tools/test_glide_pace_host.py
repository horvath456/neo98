#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The interval of grBufferSwap counts from the swap before it.

tools/glide_pace_fixture.c swaps twenty pictures with an interval of two, at
60 Hz 667 ms, once as fast as it can and once with 25 ms of work for each. The
work fits into the interval, so both take the same time; a wait for two whole
pictures of the monitor after the work, or for the second of them, takes
longer (Need for Speed III: 20 pictures a second instead of 30).

    build/analysis-venv/bin/python tools/test_glide_pace_host.py [--no-build] [--binary HOST]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
        _sys.exit(77)

import argparse
import re
import shutil
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import plain_fixture  # noqa: E402


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--no-build', action='store_true')
    parser.add_argument('--binary', type=Path)
    args = parser.parse_args()
    out = neo98.output_directory('glide-pace')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = args.binary or (ROOT / 'build/native-app/neo98-host' if args.no_build
                             else build_host() if sys.platform == 'darwin'
                             else build_host(name='neo98-host-vulkan', vulkan=True))
    drive = plain_fixture.drive_for(out)
    plain_fixture.build('glide_pace_fixture.c', drive / 'PACE.EXE')
    lines, log = plain_fixture.run(out, binary, drive, r'C:\PACE.EXE', r'C:\PACE.TXT', seconds=60)
    match = re.fullmatch(r'quick (\d+) slow (\d+)', lines[0]) if lines else None
    if not match:
        print('GLIDE PACE FAIL: no result', lines, log[-600:])
        return 1
    quick, slow = map(int, match.groups())
    good = 630 <= quick <= 740 and 630 <= slow <= 740
    print(f'GLIDE PACE {"PASS" if good else "FAIL"}: 20 pictures of 33 ms took {quick} ms, with 25 ms of work each {slow} ms')
    return 0 if good else 1


if __name__ == '__main__':
    raise SystemExit(main())
