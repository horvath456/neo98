#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""USER32's AlignRects with several rectangles, as Windows 98 SE answers it.

tools/align_rects_fixture.c lays out one to four monitor rectangles in
sixteen arrangements with seven flag values and a few primary indexes.
EXPECTED is the same program in Windows 98 SE under QEMU (29 November 2026):
the rectangles snap to multiples of eight unless flag 1, overlaps are
pushed apart and gaps closed unless flag 2 (flag 4 keeps the gaps), the
first ends at 0,0 whatever the primary index, and no rectangle answers 0
(docs/CONTROL-PANEL.md). Neo98 stopped the program for two or more.

    build/analysis-venv/bin/python tools/test_align_rects_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
        _sys.exit(77)

import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import plain_fixture  # noqa: E402

EXPECTED = '''
ar.one p0 f0=1,0: 0,0,640,480
ar.side p0 f0=1,0: 0,0,640,480 640,0,1280,480
ar.gap p0 f0=1,0: 0,0,640,480 640,48,1280,528
ar.overlap p0 f0=1,0: 0,0,640,480 640,200,1280,680
ar.below p0 f0=1,0: 0,0,640,480 0,480,640,960
ar.three p0 f0=1,0: 0,0,640,480 640,0,1280,480 1280,0,1920,480
ar.left p0 f0=1,0: 0,0,800,600 -640,0,0,480
ar.quarter p0 f0=1,0: 0,0,640,480 640,240,1280,720
ar.four p0 f0=1,0: 0,0,640,480 640,0,1440,600 1440,0,2464,768 0,480,640,960
ar.off p0 f0=1,0: 0,0,640,480 640,24,1280,504
ar.far p0 f0=1,0: 0,0,640,480 640,480,1280,960
ar.mixed p0 f0=1,0: 0,0,640,480 664,0,1304,480 136,480,776,960
ar.gap1 p0 f0=1,0: 0,0,640,480 640,0,1280,480
ar.lap10 p0 f0=1,0: 0,0,640,480 640,0,1280,480
ar.same p0 f0=1,0: 0,0,640,480 640,0,1280,480
ar.one5 p0 f0=1,0: 0,0,640,480
ar.one p0 f1=1,0: 0,0,640,480
ar.side p0 f1=1,0: 0,0,640,480 640,0,1280,480
ar.gap p0 f1=1,0: 0,0,640,480 640,50,1280,530
ar.overlap p0 f1=1,0: 0,0,640,480 640,200,1280,680
ar.below p0 f1=1,0: 0,0,640,480 0,480,640,960
ar.three p0 f1=1,0: 0,0,640,480 640,0,1280,480 1280,0,1920,480
ar.left p0 f1=1,0: 0,0,800,600 -640,0,0,480
ar.quarter p0 f1=1,0: 0,0,640,480 640,240,1280,720
ar.four p0 f1=1,0: 0,0,640,480 640,0,1440,600 1440,0,2464,768 0,480,640,960
ar.off p0 f1=1,0: 0,0,640,480 640,20,1280,500
ar.far p0 f1=1,0: 0,0,640,480 640,480,1280,960
ar.mixed p0 f1=1,0: 0,0,640,480 660,0,1300,480 130,480,770,960
ar.gap1 p0 f1=1,0: 0,0,640,480 640,0,1280,480
ar.lap10 p0 f1=1,0: 0,0,640,480 640,0,1280,480
ar.same p0 f1=1,0: 0,0,640,480 640,0,1280,480
ar.one5 p0 f1=1,0: 0,0,640,480
ar.one p0 f2=1,0: 0,0,640,480
ar.side p0 f2=1,0: 0,0,640,480 640,0,1280,480
ar.gap p0 f2=1,0: 0,0,640,480 696,48,1336,528
ar.overlap p0 f2=1,0: 0,0,640,480 504,200,1144,680
ar.below p0 f2=1,0: 0,0,640,480 0,496,640,976
ar.three p0 f2=1,0: 0,0,640,480 640,0,1280,480 1280,0,1920,480
ar.left p0 f2=1,0: 0,0,800,600 -640,0,0,480
ar.quarter p0 f2=1,0: 0,0,640,480 320,240,960,720
ar.four p0 f2=1,0: 0,0,640,480 640,0,1440,600 1440,0,2464,768 0,480,640,960
ar.off p0 f2=1,0: 0,0,640,480 688,24,1328,504
ar.far p0 f2=1,0: 0,0,640,480 1000,1000,1640,1480
ar.mixed p0 f2=1,0: 0,0,640,480 664,16,1304,496 136,504,776,984
ar.gap1 p0 f2=1,0: 0,0,640,480 640,0,1280,480
ar.lap10 p0 f2=1,0: 0,0,640,480 632,0,1272,480
ar.same p0 f2=1,0: 0,0,640,480 0,0,640,480
ar.one5 p0 f2=1,0: 0,0,640,480
ar.one p0 f4=1,0: 0,0,640,480
ar.side p0 f4=1,0: 0,0,640,480 640,0,1280,480
ar.gap p0 f4=1,0: 0,0,640,480 696,48,1336,528
ar.overlap p0 f4=1,0: 0,0,640,480 640,200,1280,680
ar.below p0 f4=1,0: 0,0,640,480 0,496,640,976
ar.three p0 f4=1,0: 0,0,640,480 640,0,1280,480 1280,0,1920,480
ar.left p0 f4=1,0: 0,0,800,600 -640,0,0,480
ar.quarter p0 f4=1,0: 0,0,640,480 640,240,1280,720
ar.four p0 f4=1,0: 0,0,640,480 640,0,1440,600 1440,0,2464,768 0,480,640,960
ar.off p0 f4=1,0: 0,0,640,480 688,24,1328,504
ar.far p0 f4=1,0: 0,0,640,480 1000,1000,1640,1480
ar.mixed p0 f4=1,0: 0,0,640,480 664,16,1304,496 136,504,776,984
ar.gap1 p0 f4=1,0: 0,0,640,480 640,0,1280,480
ar.lap10 p0 f4=1,0: 0,0,640,480 640,0,1280,480
ar.same p0 f4=1,0: 0,0,640,480 640,0,1280,480
ar.one5 p0 f4=1,0: 0,0,640,480
ar.one p0 f8=1,0: 0,0,640,480
ar.side p0 f8=1,0: 0,0,640,480 640,0,1280,480
ar.gap p0 f8=1,0: 0,0,640,480 640,48,1280,528
ar.overlap p0 f8=1,0: 0,0,640,480 640,200,1280,680
ar.below p0 f8=1,0: 0,0,640,480 0,480,640,960
ar.three p0 f8=1,0: 0,0,640,480 640,0,1280,480 1280,0,1920,480
ar.left p0 f8=1,0: 0,0,800,600 -640,0,0,480
ar.quarter p0 f8=1,0: 0,0,640,480 640,240,1280,720
ar.four p0 f8=1,0: 0,0,640,480 640,0,1440,600 1440,0,2464,768 0,480,640,960
ar.off p0 f8=1,0: 0,0,640,480 640,24,1280,504
ar.far p0 f8=1,0: 0,0,640,480 640,480,1280,960
ar.mixed p0 f8=1,0: 0,0,640,480 664,0,1304,480 136,480,776,960
ar.gap1 p0 f8=1,0: 0,0,640,480 640,0,1280,480
ar.lap10 p0 f8=1,0: 0,0,640,480 640,0,1280,480
ar.same p0 f8=1,0: 0,0,640,480 640,0,1280,480
ar.one5 p0 f8=1,0: 0,0,640,480
ar.one p0 f16=1,0: 0,0,640,480
ar.side p0 f16=1,0: 0,0,640,480 640,0,1280,480
ar.gap p0 f16=1,0: 0,0,640,480 640,48,1280,528
ar.overlap p0 f16=1,0: 0,0,640,480 640,200,1280,680
ar.below p0 f16=1,0: 0,0,640,480 0,480,640,960
ar.three p0 f16=1,0: 0,0,640,480 640,0,1280,480 1280,0,1920,480
ar.left p0 f16=1,0: 0,0,800,600 -640,0,0,480
ar.quarter p0 f16=1,0: 0,0,640,480 640,240,1280,720
ar.four p0 f16=1,0: 0,0,640,480 640,0,1440,600 1440,0,2464,768 0,480,640,960
ar.off p0 f16=1,0: 0,0,640,480 640,24,1280,504
ar.far p0 f16=1,0: 0,0,640,480 640,480,1280,960
ar.mixed p0 f16=1,0: 0,0,640,480 664,0,1304,480 136,480,776,960
ar.gap1 p0 f16=1,0: 0,0,640,480 640,0,1280,480
ar.lap10 p0 f16=1,0: 0,0,640,480 640,0,1280,480
ar.same p0 f16=1,0: 0,0,640,480 640,0,1280,480
ar.one5 p0 f16=1,0: 0,0,640,480
ar.one p0 f-2147483648=1,0: 0,0,640,480
ar.side p0 f-2147483648=1,0: 0,0,640,480 640,0,1280,480
ar.gap p0 f-2147483648=1,0: 0,0,640,480 640,48,1280,528
ar.overlap p0 f-2147483648=1,0: 0,0,640,480 640,200,1280,680
ar.below p0 f-2147483648=1,0: 0,0,640,480 0,480,640,960
ar.three p0 f-2147483648=1,0: 0,0,640,480 640,0,1280,480 1280,0,1920,480
ar.left p0 f-2147483648=1,0: 0,0,800,600 -640,0,0,480
ar.quarter p0 f-2147483648=1,0: 0,0,640,480 640,240,1280,720
ar.four p0 f-2147483648=1,0: 0,0,640,480 640,0,1440,600 1440,0,2464,768 0,480,640,960
ar.off p0 f-2147483648=1,0: 0,0,640,480 640,24,1280,504
ar.far p0 f-2147483648=1,0: 0,0,640,480 640,480,1280,960
ar.mixed p0 f-2147483648=1,0: 0,0,640,480 664,0,1304,480 136,480,776,960
ar.gap1 p0 f-2147483648=1,0: 0,0,640,480 640,0,1280,480
ar.lap10 p0 f-2147483648=1,0: 0,0,640,480 640,0,1280,480
ar.same p0 f-2147483648=1,0: 0,0,640,480 640,0,1280,480
ar.one5 p0 f-2147483648=1,0: 0,0,640,480
ar.side p1 f0=1,0: 0,0,640,480 640,0,1280,480
ar.gap p1 f0=1,0: 0,0,640,480 640,48,1280,528
ar.mixed p2 f0=1,0: 0,0,640,480 664,0,1304,480 136,480,776,960
ar.far p1 f0=1,0: 0,0,640,480 640,480,1280,960
ar.left p1 f0=1,0: 0,0,800,600 -640,0,0,480
ar.zero p0 f0=0,0:
ar.mixed p5 f0=1,0: 0,0,640,480 664,0,1304,480 136,480,776,960
MEASURE_DONE
'''


def main():
    out = neo98.output_directory('align-rects')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = plain_fixture.drive_for(out)
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/align_rects_fixture.c'), '-ffreestanding',
                    '-fno-builtin', '-nostartfiles', '-nostdlib', '-Wl,-e,_mainCRTStartup', '-mwindows',
                    '-march=pentium', '-mno-sse', '-mno-mmx', '-Wl,--major-subsystem-version,4', '-lkernel32',
                    '-luser32', '-o', str(drive / 'ALIGN.EXE')], check=True)
    got, log = plain_fixture.run(out, binary, drive, 'C:\\ALIGN.EXE', 'C:\\ALIGN.TXT', 60)
    shutil.rmtree(drive, ignore_errors=True)
    want = EXPECTED.strip().splitlines()
    failed = 0
    for index, line in enumerate(want):
        mine = got[index] if index < len(got) else None
        okay = mine == line
        failed += not okay
        if not okay:
            print(f'FAIL {line}')
            print(f'     Neo98: {mine}')
    if len(got) != len(want):
        print(f'FAIL Neo98 wrote {len(got)} lines, Windows {len(want)}')
        failed += 1
    if failed:
        print(f'align rects host: {failed} checks fail; log: {out / "log.txt"}')
        return 1
    print(f'align rects host: all {len(want)} lines as Windows 98 SE answers them')
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
