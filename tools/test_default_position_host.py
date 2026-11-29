#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Where CreateWindowEx puts a window of the top level that asks for
CW_USEDEFAULT.

tools/default_position_fixture.c under Explorer at 640 by 480, as Windows 95
OSR2 and 98 SE under QEMU, which answer every line alike (EXPECTED; the line
of how many windows it took to reach the corner first is left out). USER
keeps one counter of default windows; a window gets the work area less one
row of minimized windows at the corner they are arranged from, moved down
and right by the counter times SM_CXSIZE + SM_CXFRAME, three quarters of that
area wide and high, and the counter starts again once the step is more than a
quarter of the area. Every window of the top level moves the counter on, a
hidden one, an owned one; one at a place of its own takes the step back (and
resets the counter when the next step would not fit); pop-ups and children
get 0,0 and 0 by 0. STARTUPINFO's position and size go to the first window
that asks for a default place or size. A window placed by default keeps on
the monitor. Neo98 gave every such window 64,55 and 672 by 480, and refused
STARTF_USEPOSITION and STARTF_USESIZE in CreateProcess.

    build/analysis-venv/bin/python tools/test_default_position_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if _sys.platform != 'linux':
        print('SKIP: this test requires the Linux host')
        _sys.exit(77)
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
        _sys.exit(77)

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import shell_fixture  # noqa: E402

# Windows 98 SE and Windows 95 OSR2 under QEMU, 640 by 480, line for line.
EXPECTED = '''
metrics=640,480,work=0,0,640,452,size=18,18,frame=4,4,min=160,24,arrange=8,mm=154,0,0
cascade=22,22,480,321;44,44,480,321;66,66,480,321;88,88,480,321;0,0,480,321;22,22,480,321;44,44,480,321;66,66,480,321
xonly=22,22,300,200;44,44,300,200
cxonly=100,50,402,293;100,50,402,293;22,22,480,321
yonly=100,-32768,300,200;22,22,480,321;44,44,480,321
cyonly=100,50,300,27;22,22,480,321
popup=0,0,0,0;0,0,0,0;22,22,480,321
popupframe=0,0,112,27;0,0,0,0;44,44,480,321
child=14,33,0,0;14,33,0,0;66,66,480,321
styleless=22,22,480,321;44,44,480,321;66,66,480,321
count=22,22,480,321;44,44,480,321;66,66,480,321
count.owned=22,22,480,321;44,44,480,321
count.other=0,0,0,0;14,33,0,0;33,44,200,100;33,44,469,299;22,22,480,321
count.dialog=0,0,0,0;22,22,480,321
wrap=22,22,480,321;44,44,480,321;66,66,480,321;88,88,480,321;33,44,200,100;0,0,480,321
wrap.early=22,22,480,321;33,44,200,100;44,44,480,321
work.small.area=0,0,640,266
work.small=22,22,480,182;44,44,480,182;0,0,480,182;22,22,480,182;44,44,480,182;0,0,480,182;22,22,480,182
work.inset.area=100,50,600,422
work.inset=122,72,375,261;144,94,375,261;166,116,375,261;100,50,375,261;122,72,375,261;144,94,375,261;166,116,375,261
work.upright.area=0,0,300,452
work.upright=22,22,225,321;44,44,225,321;66,66,225,321;0,0,225,321;22,22,225,321;44,44,225,321;66,66,225,321
work.top.area=0,40,640,452
work.top=22,62,480,291;44,84,480,291;66,106,480,291;88,128,480,291;0,40,480,291;22,62,480,291;44,84,480,291
metrics.restored=640,480,work=0,0,640,452,size=18,18,frame=4,4,min=160,24,arrange=8,mm=154,0,0
arrange.topleft.metrics=10,160,24
arrange.topleft=22,46,480,321;44,68,480,321
arrange.bottomright.metrics=9,160,24
arrange.bottomright=22,22,480,321;44,44,480,321
arrange.leftup.metrics=12,160,24
arrange.leftup=182,22,360,339;204,44,360,339
arrange.rightup.metrics=13,160,24
arrange.rightup=22,22,360,339;44,44,360,339
arrange.gap.metrics=8,136,54
arrange.gap=22,22,480,299;44,44,480,299
metrics.arranged=640,480,work=0,0,640,452,size=18,18,frame=4,4,min=160,24,arrange=8,mm=154,0,0
align.plain=22,22,480,321;44,44,480,321;66,66,480,321;88,88,480,321
align=28,22,480,321;44,44,480,321;68,66,480,321;92,88,480,321
keep=22,22,600,422;40,44,600,422;40,58,600,422;40,58,600,422;0,0,652,60
start.plain=flags=0,0,0,0,0,show=1,;22,22,480,321;44,44,480,321;66,66,480,321
start.plain.after=88,88,480,321
start.position=flags=4,100,80,0,0,show=1,;100,80,402,263;44,44,480,321;66,66,480,321
start.position.after=88,88,480,321
start.size=flags=2,0,0,300,200,show=1,;22,22,300,200;44,44,480,321;66,66,480,321
start.size.after=88,88,480,321
start.both=flags=6,100,80,300,200,show=1,;100,80,300,200;44,44,480,321;66,66,480,321
start.both.after=88,88,480,321
start.explicit=flags=6,100,80,300,200,show=1,;5,6,300,200;100,80,402,263;44,44,480,321
start.explicit.after=66,66,480,321
start.popup=flags=6,100,80,300,200,show=1,;0,0,0,0;100,80,300,200;44,44,480,321
start.popup.after=66,66,480,321
start.xonly=flags=6,100,80,300,200,show=1,;100,80,200,150;7,8,300,200;44,44,480,321
start.xonly.after=66,66,480,321
start.far=flags=6,500,400,300,200,show=1,;500,400,300,200;44,44,480,321;66,66,480,321
start.far.after=88,88,480,321
mode.800x600=800,600,work=0,0,800,572,size=18,18,frame=4,4,min=160,24,arrange=8,mm=154,0,0
mode.800x600=22,22,600,411;44,44,600,411;66,66,600,411;88,88,600,411;110,110,600,411;132,132,600,411;0,0,600,411;22,22,600,411;44,44,600,411
mode.1024x768=1024,768,work=0,0,1024,740,size=18,18,frame=4,4,min=160,24,arrange=8,mm=154,0,0
mode.1024x768=22,22,768,537;44,44,768,537;66,66,768,537;88,88,768,537;110,110,768,537;132,132,768,537;154,154,768,537;176,176,768,537;0,0,768,537
metrics.end=640,480,work=0,0,640,452,size=18,18,frame=4,4,min=160,24,arrange=8,mm=154,0,0
done
'''.strip().splitlines()


def main():
    out = neo98.output_directory('default-position')
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    got, log = shell_fixture.run(out, binary, 'default_position_fixture.c', 'DEFPOS.EXE', 'DEFPOS', 300,
                                 desktop='640x480')
    got = [line for line in got if not line.startswith('sync=')]
    checks = {}
    for i, line in enumerate(EXPECTED):
        have = got[i] if i < len(got) else None
        checks[line if have == line else f'{line}\n      got {have}'] = have == line
    checks[f'no more lines than in Windows ({len(got)} of {len(EXPECTED)})'] = len(got) == len(EXPECTED)
    checks['no fault box'] = 'FAULT BOX' not in log
    for name, passed in checks.items():
        print('ok  ' if passed else 'FAIL', name, flush=True)
    if not all(checks.values()):
        print('    result:', out / 'result.txt', ' log:', out / 'host.log')
    print(f'default position host: {sum(map(bool, checks.values()))} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    raise SystemExit(main())
