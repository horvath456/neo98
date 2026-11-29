#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Where GDI puts the glyphs of TrueType fonts, and how many sizes it makes.

tools/text_metrics_fixture.c realizes Arial, Times New Roman and Courier
New at every em (negative height) and every cell height from 6 to 50
pixels, 270 fonts, and writes for each its TEXTMETRIC, the rows of ink of
"H", "g" and A ring drawn with TA_TOP and of "H" with TA_BASELINE, the rows
an opaque run fills, GetGlyphOutline's origin of "H" and a hash of every
pixel of "Hg" and A ring. EXPECTED is Windows 98 SE under QEMU, the same
fixture (Windows 95 OSR2 the same but for the widest character, which its
older font files make narrower: WINDOWS95_MAXIMUM); the ems from 6 to 50 hold every size the phone's 144 dots per inch
and the desktop's 96 and 120 ask for (a point size is an em in pixels at
the resolution, and the TrueType driver hints by the em).

Neo98's realization was the same as Windows' in every line. But it kept
every font it had made and refused the 257th: from there on CreateFont gave
a raster font (Courier New of 44 and more pixels here). A realized font no
GDI object holds is given up now when the table is full
(src/gdi_truetype.cpp). Arial of 24 pixels stood a row higher than in
Windows only in a menu bar: that was the label's place, not the font
(docs/POPUP-MENUS.md).

    build/analysis-venv/bin/python tools/test_text_metrics_host.py [--no-build]
"""
import sys as _sys
from test_support import skip as _skip
if _sys.platform != 'linux':
    _skip('this test requires the Linux host')
if __name__ == '__main__':
    import shutil as _shutil
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
        _sys.exit(77)
import argparse
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT / 'tools'), str(ROOT)]
import native_app  # noqa: E402
import win98_c  # noqa: E402

BINARY = ROOT / 'build/native-app/neo98-kms'
WORK = ROOT / 'build/text-metrics'
EXPECTED = '''
tm Arial -6 h=6 a=5 d=1 il=0 el=0 av=3 mx=16 H=1,4 g=5 A=0 base=-4 box=0,5 ggo=4,4 ink=7d82e33e
tm Arial 6 h=6 a=5 d=1 il=1 el=0 av=2 mx=13 H=1,4 g=5 A=0 base=-4 box=0,5 ggo=4,4 ink=58c8c19e
tm Arial -7 h=7 a=6 d=1 il=0 el=0 av=3 mx=19 H=1,5 g=6 A=0 base=-5 box=0,6 ggo=5,5 ink=751a66bb
tm Arial 7 h=7 a=6 d=1 il=0 el=0 av=3 mx=19 H=1,5 g=6 A=0 base=-5 box=0,6 ggo=5,5 ink=751a66bb
tm Arial -8 h=10 a=8 d=2 il=2 el=0 av=4 mx=22 H=2,7 g=9 A=0 base=-6 box=0,9 ggo=6,6 ink=85d3f072
tm Arial 8 h=7 a=6 d=1 il=0 el=0 av=3 mx=19 H=1,5 g=6 A=0 base=-5 box=0,6 ggo=5,5 ink=751a66bb
tm Arial -9 h=12 a=9 d=3 il=3 el=0 av=4 mx=24 H=2,8 g=10 A=0 base=-7 box=0,11 ggo=7,7 ink=9aaa5bb0
tm Arial 9 h=7 a=6 d=1 il=0 el=0 av=3 mx=19 H=1,5 g=6 A=0 base=-5 box=0,6 ggo=5,5 ink=751a66bb
tm Arial -10 h=13 a=10 d=3 il=3 el=0 av=4 mx=27 H=3,9 g=11 A=1 base=-7 box=0,12 ggo=7,7 ink=aa5f673d
tm Arial 10 h=10 a=8 d=2 il=2 el=0 av=4 mx=22 H=2,7 g=9 A=0 base=-6 box=0,9 ggo=6,6 ink=85d3f072
tm Arial -11 h=14 a=11 d=3 il=3 el=0 av=5 mx=30 H=3,10 g=12 A=1 base=-8 box=0,13 ggo=8,8 ink=b3f50b08
tm Arial 11 h=10 a=8 d=2 il=2 el=0 av=4 mx=22 H=2,7 g=9 A=0 base=-6 box=0,9 ggo=6,6 ink=85d3f072
tm Arial -12 h=15 a=12 d=3 il=3 el=0 av=5 mx=32 H=3,11 g=13 A=1 base=-9 box=0,14 ggo=9,9 ink=d48ad452
tm Arial 12 h=12 a=9 d=3 il=3 el=0 av=4 mx=24 H=2,8 g=10 A=0 base=-7 box=0,11 ggo=7,7 ink=9aaa5bb0
tm Arial -13 h=16 a=13 d=3 il=3 el=0 av=6 mx=35 H=3,12 g=15 A=1 base=-10 box=0,15 ggo=10,10 ink=4de1c061
tm Arial 13 h=13 a=10 d=3 il=3 el=0 av=4 mx=27 H=3,9 g=11 A=1 base=-7 box=0,12 ggo=7,7 ink=aa5f673d
tm Arial -14 h=16 a=13 d=3 il=2 el=0 av=6 mx=38 H=3,12 g=15 A=1 base=-10 box=0,15 ggo=10,10 ink=8f08b442
tm Arial 14 h=14 a=11 d=3 il=3 el=0 av=5 mx=30 H=3,10 g=12 A=1 base=-8 box=0,13 ggo=8,8 ink=b3f50b08
tm Arial -15 h=17 a=14 d=3 il=2 el=0 av=7 mx=40 H=3,13 g=16 A=1 base=-11 box=0,16 ggo=11,11 ink=2f0118ac
tm Arial 15 h=15 a=12 d=3 il=3 el=0 av=5 mx=32 H=3,11 g=13 A=1 base=-9 box=0,14 ggo=9,9 ink=d48ad452
tm Arial -16 h=18 a=15 d=3 il=2 el=1 av=7 mx=43 H=3,14 g=17 A=1 base=-12 box=0,17 ggo=12,12 ink=b0a503ac
tm Arial 16 h=16 a=13 d=3 il=3 el=0 av=6 mx=35 H=3,12 g=15 A=1 base=-10 box=0,15 ggo=10,10 ink=4de1c061
tm Arial -17 h=19 a=15 d=4 il=2 el=1 av=8 mx=46 H=3,14 g=17 A=1 base=-12 box=0,18 ggo=12,12 ink=0fb51f24
tm Arial 17 h=17 a=14 d=3 il=2 el=0 av=7 mx=40 H=3,13 g=16 A=1 base=-11 box=0,16 ggo=11,11 ink=2f0118ac
tm Arial -18 h=21 a=17 d=4 il=3 el=1 av=8 mx=48 H=4,16 g=20 A=2 base=-13 box=0,20 ggo=13,13 ink=722d73c1
tm Arial 18 h=18 a=15 d=3 il=2 el=1 av=7 mx=43 H=3,14 g=17 A=1 base=-12 box=0,17 ggo=12,12 ink=b0a503ac
tm Arial -19 h=22 a=18 d=4 il=3 el=1 av=8 mx=51 H=4,17 g=21 A=0 base=-14 box=0,21 ggo=14,14 ink=9f00f3c4
tm Arial 19 h=19 a=15 d=4 il=2 el=1 av=8 mx=46 H=3,14 g=17 A=1 base=-12 box=0,18 ggo=12,12 ink=0fb51f24
tm Arial -20 h=23 a=19 d=4 il=3 el=1 av=9 mx=54 H=4,18 g=22 A=0 base=-15 box=0,22 ggo=15,15 ink=b73a9538
tm Arial 20 h=19 a=15 d=4 il=2 el=1 av=8 mx=46 H=3,14 g=17 A=1 base=-12 box=0,18 ggo=12,12 ink=0fb51f24
tm Arial -21 h=24 a=19 d=5 il=3 el=1 av=9 mx=57 H=4,18 g=22 A=0 base=-15 box=0,23 ggo=15,15 ink=50d6d1cb
tm Arial 21 h=21 a=17 d=4 il=3 el=1 av=8 mx=48 H=4,16 g=20 A=2 base=-13 box=0,20 ggo=13,13 ink=722d73c1
tm Arial -22 h=25 a=20 d=5 il=3 el=1 av=10 mx=59 H=4,19 g=23 A=0 base=-16 box=0,24 ggo=16,16 ink=702c0321
tm Arial 22 h=22 a=18 d=4 il=3 el=1 av=8 mx=51 H=4,17 g=21 A=0 base=-14 box=0,21 ggo=14,14 ink=9f00f3c4
tm Arial -23 h=26 a=21 d=5 il=3 el=1 av=10 mx=62 H=4,20 g=25 A=0 base=-17 box=0,25 ggo=17,17 ink=d008f653
tm Arial 23 h=23 a=19 d=4 il=3 el=1 av=9 mx=54 H=4,18 g=22 A=0 base=-15 box=0,22 ggo=15,15 ink=b73a9538
tm Arial -24 h=27 a=21 d=6 il=3 el=1 av=11 mx=65 H=4,20 g=25 A=0 base=-17 box=0,26 ggo=17,17 ink=aa4c2ec7
tm Arial 24 h=24 a=19 d=5 il=3 el=1 av=9 mx=57 H=4,18 g=22 A=0 base=-15 box=0,23 ggo=15,15 ink=50d6d1cb
tm Arial -25 h=28 a=23 d=5 il=3 el=1 av=11 mx=67 H=5,22 g=27 A=1 base=-18 box=0,27 ggo=18,18 ink=12b1d099
tm Arial 25 h=25 a=20 d=5 il=3 el=1 av=10 mx=59 H=4,19 g=23 A=0 base=-16 box=0,24 ggo=16,16 ink=702c0321
tm Arial -26 h=31 a=25 d=6 il=5 el=1 av=11 mx=70 H=6,24 g=29 A=2 base=-19 box=0,30 ggo=19,19 ink=cdd8f17b
tm Arial 26 h=26 a=21 d=5 il=3 el=1 av=10 mx=62 H=4,20 g=25 A=0 base=-17 box=0,25 ggo=17,17 ink=d008f653
tm Arial -27 h=32 a=26 d=6 il=5 el=1 av=12 mx=73 H=6,25 g=30 A=2 base=-20 box=0,31 ggo=20,20 ink=7c574092
tm Arial 27 h=27 a=21 d=6 il=3 el=1 av=11 mx=65 H=4,20 g=25 A=0 base=-17 box=0,26 ggo=17,17 ink=aa4c2ec7
tm Arial -28 h=32 a=26 d=6 il=4 el=1 av=12 mx=75 H=6,25 g=31 A=2 base=-20 box=0,31 ggo=20,20 ink=b2db9201
tm Arial 28 h=28 a=23 d=5 il=3 el=1 av=11 mx=67 H=5,22 g=27 A=1 base=-18 box=0,27 ggo=18,18 ink=12b1d099
tm Arial -29 h=33 a=27 d=6 il=4 el=1 av=13 mx=78 H=6,26 g=32 A=2 base=-21 box=0,32 ggo=21,21 ink=0616f0a3
tm Arial 29 h=28 a=23 d=5 il=3 el=1 av=11 mx=67 H=5,22 g=27 A=1 base=-18 box=0,27 ggo=18,18 ink=12b1d099
tm Arial -30 h=35 a=28 d=7 il=5 el=1 av=13 mx=81 H=6,27 g=33 A=2 base=-22 box=0,34 ggo=22,22 ink=b94feaf4
tm Arial 30 h=28 a=23 d=5 il=3 el=1 av=11 mx=67 H=5,22 g=27 A=1 base=-18 box=0,27 ggo=18,18 ink=12b1d099
tm Arial -31 h=35 a=28 d=7 il=4 el=1 av=14 mx=83 H=6,27 g=33 A=2 base=-22 box=0,34 ggo=22,22 ink=d9ca46bc
tm Arial 31 h=31 a=25 d=6 il=5 el=1 av=11 mx=70 H=6,24 g=29 A=2 base=-19 box=0,30 ggo=19,19 ink=cdd8f17b
tm Arial -32 h=36 a=29 d=7 il=4 el=1 av=14 mx=86 H=6,28 g=34 A=2 base=-23 box=0,35 ggo=23,23 ink=73871056
tm Arial 32 h=32 a=26 d=6 il=5 el=1 av=12 mx=73 H=6,25 g=30 A=2 base=-20 box=0,31 ggo=20,20 ink=7c574092
tm Arial -33 h=38 a=31 d=7 il=5 el=1 av=15 mx=89 H=7,30 g=37 A=3 base=-24 box=0,37 ggo=24,24 ink=35acc5ad
tm Arial 33 h=33 a=27 d=6 il=4 el=1 av=13 mx=78 H=6,26 g=32 A=2 base=-21 box=0,32 ggo=21,21 ink=0616f0a3
tm Arial -34 h=39 a=32 d=7 il=5 el=1 av=15 mx=92 H=7,31 g=38 A=3 base=-25 box=0,38 ggo=25,25 ink=ae3f4601
tm Arial 34 h=33 a=27 d=6 il=4 el=1 av=13 mx=78 H=6,26 g=32 A=2 base=-21 box=0,32 ggo=21,21 ink=0616f0a3
tm Arial -35 h=40 a=32 d=8 il=5 el=1 av=15 mx=94 H=7,31 g=38 A=3 base=-25 box=0,39 ggo=25,25 ink=e597c465
tm Arial 35 h=35 a=28 d=7 il=5 el=1 av=13 mx=81 H=6,27 g=33 A=2 base=-22 box=0,34 ggo=22,22 ink=b94feaf4
tm Arial -36 h=41 a=33 d=8 il=5 el=1 av=16 mx=97 H=7,32 g=39 A=3 base=-26 box=0,40 ggo=26,26 ink=952f1111
tm Arial 36 h=36 a=29 d=7 il=4 el=1 av=14 mx=86 H=6,28 g=34 A=2 base=-23 box=0,35 ggo=23,23 ink=73871056
tm Arial -37 h=42 a=34 d=8 il=5 el=1 av=16 mx=100 H=7,33 g=40 A=1 base=-27 box=0,41 ggo=27,27 ink=985ab895
tm Arial 37 h=36 a=29 d=7 il=4 el=1 av=14 mx=86 H=6,28 g=34 A=2 base=-23 box=0,35 ggo=23,23 ink=73871056
tm Arial -38 h=43 a=34 d=9 il=5 el=1 av=17 mx=102 H=7,33 g=41 A=1 base=-27 box=0,42 ggo=27,27 ink=7995c2bd
tm Arial 38 h=38 a=31 d=7 il=5 el=1 av=15 mx=89 H=7,30 g=37 A=3 base=-24 box=0,37 ggo=24,24 ink=35acc5ad
tm Arial -39 h=44 a=35 d=9 il=5 el=1 av=17 mx=105 H=7,34 g=42 A=1 base=-28 box=0,43 ggo=28,28 ink=3c385794
tm Arial 39 h=39 a=32 d=7 il=5 el=1 av=15 mx=92 H=7,31 g=38 A=3 base=-25 box=0,38 ggo=25,25 ink=ae3f4601
tm Arial -40 h=45 a=36 d=9 il=5 el=1 av=18 mx=108 H=7,35 g=43 A=1 base=-29 box=0,44 ggo=29,29 ink=008ae4f2
tm Arial 40 h=40 a=32 d=8 il=5 el=1 av=15 mx=94 H=7,31 g=38 A=3 base=-25 box=0,39 ggo=25,25 ink=e597c465
tm Arial -41 h=47 a=38 d=9 il=6 el=1 av=18 mx=110 H=8,37 g=45 A=1 base=-30 box=0,46 ggo=30,30 ink=cce28374
tm Arial 41 h=41 a=33 d=8 il=5 el=1 av=16 mx=97 H=7,32 g=39 A=3 base=-26 box=0,40 ggo=26,26 ink=952f1111
tm Arial -42 h=47 a=38 d=9 il=5 el=1 av=19 mx=113 H=8,37 g=45 A=1 base=-30 box=0,46 ggo=30,30 ink=daf123b0
tm Arial 42 h=42 a=34 d=8 il=5 el=1 av=16 mx=100 H=7,33 g=40 A=1 base=-27 box=0,41 ggo=27,27 ink=985ab895
tm Arial -43 h=49 a=39 d=10 il=6 el=1 av=19 mx=116 H=8,38 g=47 A=1 base=-31 box=0,48 ggo=31,31 ink=a8c7ad3d
tm Arial 43 h=43 a=34 d=9 il=5 el=1 av=17 mx=102 H=7,33 g=41 A=1 base=-27 box=0,42 ggo=27,27 ink=7995c2bd
tm Arial -44 h=50 a=40 d=10 il=6 el=1 av=19 mx=118 H=8,39 g=48 A=1 base=-32 box=0,49 ggo=32,32 ink=3440971a
tm Arial 44 h=44 a=35 d=9 il=5 el=1 av=17 mx=105 H=7,34 g=42 A=1 base=-28 box=0,43 ggo=28,28 ink=3c385794
tm Arial -45 h=50 a=40 d=10 il=5 el=1 av=20 mx=121 H=8,39 g=48 A=1 base=-32 box=0,49 ggo=32,32 ink=092e59e2
tm Arial 45 h=45 a=36 d=9 il=5 el=1 av=18 mx=108 H=7,35 g=43 A=1 base=-29 box=0,44 ggo=29,29 ink=008ae4f2
tm Arial -46 h=52 a=42 d=10 il=6 el=2 av=20 mx=124 H=9,41 g=50 A=2 base=-33 box=0,51 ggo=33,33 ink=0eafe3a5
tm Arial 46 h=45 a=36 d=9 il=5 el=1 av=18 mx=108 H=7,35 g=43 A=1 base=-29 box=0,44 ggo=29,29 ink=008ae4f2
tm Arial -47 h=53 a=43 d=10 il=6 el=2 av=21 mx=127 H=9,42 g=51 A=2 base=-34 box=0,52 ggo=34,34 ink=adb7c3bf
tm Arial 47 h=47 a=38 d=9 il=6 el=1 av=18 mx=110 H=8,37 g=45 A=1 base=-30 box=0,46 ggo=30,30 ink=cce28374
tm Arial -48 h=55 a=45 d=10 il=7 el=2 av=21 mx=129 H=10,44 g=54 A=3 base=-35 box=0,54 ggo=35,35 ink=28f087ad
tm Arial 48 h=47 a=38 d=9 il=5 el=1 av=19 mx=113 H=8,37 g=45 A=1 base=-30 box=0,46 ggo=30,30 ink=daf123b0
tm Arial -49 h=56 a=45 d=11 il=7 el=2 av=22 mx=132 H=10,44 g=54 A=3 base=-35 box=0,55 ggo=35,35 ink=a0a7e65b
tm Arial 49 h=49 a=39 d=10 il=6 el=1 av=19 mx=116 H=8,38 g=47 A=1 base=-31 box=0,48 ggo=31,31 ink=a8c7ad3d
tm Arial -50 h=57 a=46 d=11 il=7 el=2 av=22 mx=135 H=10,45 g=55 A=3 base=-36 box=0,56 ggo=36,36 ink=16b299c2
tm Arial 50 h=50 a=40 d=10 il=6 el=1 av=19 mx=118 H=8,39 g=48 A=1 base=-32 box=0,49 ggo=32,32 ink=3440971a
tm Times New Roman -6 h=6 a=5 d=1 il=0 el=0 av=2 mx=16 H=1,4 g=5 A=0 base=-4 box=0,5 ggo=4,4 ink=90cfe6ef
tm Times New Roman 6 h=6 a=5 d=1 il=0 el=0 av=2 mx=16 H=1,4 g=5 A=0 base=-4 box=0,5 ggo=4,4 ink=90cfe6ef
tm Times New Roman -7 h=8 a=6 d=2 il=1 el=0 av=3 mx=18 H=1,5 g=7 A=0 base=-5 box=0,7 ggo=5,5 ink=3637133f
tm Times New Roman 7 h=6 a=5 d=1 il=0 el=0 av=2 mx=16 H=1,4 g=5 A=0 base=-4 box=0,5 ggo=4,4 ink=90cfe6ef
tm Times New Roman -8 h=10 a=8 d=2 il=2 el=0 av=3 mx=21 H=2,7 g=9 A=2 base=-6 box=0,9 ggo=6,6 ink=891c070e
tm Times New Roman 8 h=8 a=6 d=2 il=1 el=0 av=3 mx=18 H=1,5 g=7 A=0 base=-5 box=0,7 ggo=5,5 ink=3637133f
tm Times New Roman -9 h=12 a=10 d=2 il=3 el=0 av=4 mx=23 H=3,9 g=11 A=0 base=-7 box=0,11 ggo=7,7 ink=1b5d2fda
tm Times New Roman 9 h=8 a=6 d=2 il=1 el=0 av=3 mx=18 H=1,5 g=7 A=0 base=-5 box=0,7 ggo=5,5 ink=3637133f
tm Times New Roman -10 h=12 a=10 d=2 il=2 el=0 av=4 mx=26 H=3,9 g=11 A=0 base=-7 box=0,11 ggo=7,7 ink=bc6b4ebb
tm Times New Roman 10 h=10 a=8 d=2 il=2 el=0 av=3 mx=21 H=2,7 g=9 A=2 base=-6 box=0,9 ggo=6,6 ink=891c070e
tm Times New Roman -11 h=14 a=11 d=3 il=3 el=0 av=4 mx=29 H=3,10 g=12 A=0 base=-8 box=0,13 ggo=8,8 ink=a542d560
tm Times New Roman 11 h=10 a=8 d=2 il=2 el=0 av=3 mx=21 H=2,7 g=9 A=2 base=-6 box=0,9 ggo=6,6 ink=891c070e
tm Times New Roman -12 h=15 a=12 d=3 il=3 el=1 av=5 mx=31 H=3,11 g=14 A=0 base=-9 box=0,14 ggo=9,9 ink=8d3599d3
tm Times New Roman 12 h=12 a=10 d=2 il=3 el=0 av=4 mx=23 H=3,9 g=11 A=0 base=-7 box=0,11 ggo=7,7 ink=1b5d2fda
tm Times New Roman -13 h=15 a=12 d=3 il=2 el=1 av=5 mx=34 H=3,11 g=14 A=0 base=-9 box=0,14 ggo=9,9 ink=33c7971f
tm Times New Roman 13 h=12 a=10 d=2 il=2 el=0 av=4 mx=26 H=3,9 g=11 A=0 base=-7 box=0,11 ggo=7,7 ink=bc6b4ebb
tm Times New Roman -14 h=16 a=13 d=3 il=2 el=1 av=6 mx=36 H=3,12 g=15 A=0 base=-10 box=0,15 ggo=10,10 ink=bd5d807a
tm Times New Roman 14 h=14 a=11 d=3 il=3 el=0 av=4 mx=29 H=3,10 g=12 A=0 base=-8 box=0,13 ggo=8,8 ink=a542d560
tm Times New Roman -15 h=17 a=13 d=4 il=2 el=1 av=6 mx=39 H=3,12 g=15 A=0 base=-10 box=0,16 ggo=10,10 ink=12fd5fb5
tm Times New Roman 15 h=15 a=12 d=3 il=3 el=1 av=5 mx=31 H=3,11 g=14 A=0 base=-9 box=0,14 ggo=9,9 ink=8d3599d3
tm Times New Roman -16 h=19 a=15 d=4 il=3 el=1 av=6 mx=42 H=4,14 g=17 A=1 base=-11 box=0,18 ggo=11,11 ink=b273d329
tm Times New Roman 16 h=16 a=13 d=3 il=2 el=1 av=6 mx=36 H=3,12 g=15 A=0 base=-10 box=0,15 ggo=10,10 ink=bd5d807a
tm Times New Roman -17 h=19 a=15 d=4 il=2 el=1 av=7 mx=44 H=4,14 g=18 A=1 base=-11 box=0,18 ggo=11,11 ink=3cc361ff
tm Times New Roman 17 h=17 a=13 d=4 il=2 el=1 av=6 mx=39 H=3,12 g=15 A=0 base=-10 box=0,16 ggo=10,10 ink=12fd5fb5
tm Times New Roman -18 h=20 a=16 d=4 il=2 el=1 av=7 mx=47 H=4,15 g=19 A=1 base=-12 box=0,19 ggo=12,12 ink=577a7fc4
tm Times New Roman 18 h=17 a=13 d=4 il=2 el=1 av=6 mx=39 H=3,12 g=15 A=0 base=-10 box=0,16 ggo=10,10 ink=12fd5fb5
tm Times New Roman -19 h=21 a=16 d=5 il=2 el=1 av=8 mx=49 H=4,15 g=19 A=1 base=-12 box=0,20 ggo=12,12 ink=cd5b8206
tm Times New Roman 19 h=19 a=15 d=4 il=3 el=1 av=6 mx=42 H=4,14 g=17 A=1 base=-11 box=0,18 ggo=11,11 ink=b273d329
tm Times New Roman -20 h=22 a=17 d=5 il=2 el=1 av=8 mx=52 H=4,16 g=20 A=1 base=-13 box=0,21 ggo=13,13 ink=c41e3147
tm Times New Roman 20 h=20 a=16 d=4 il=2 el=1 av=7 mx=47 H=4,15 g=19 A=1 base=-12 box=0,19 ggo=12,12 ink=577a7fc4
tm Times New Roman -21 h=23 a=18 d=5 il=2 el=1 av=8 mx=55 H=4,17 g=21 A=1 base=-14 box=0,22 ggo=14,14 ink=2183e4f8
tm Times New Roman 21 h=21 a=16 d=5 il=2 el=1 av=8 mx=49 H=4,15 g=19 A=1 base=-12 box=0,20 ggo=12,12 ink=cd5b8206
tm Times New Roman -22 h=25 a=20 d=5 il=3 el=1 av=9 mx=57 H=5,19 g=24 A=2 base=-15 box=0,24 ggo=15,15 ink=404fd8c9
tm Times New Roman 22 h=22 a=17 d=5 il=2 el=1 av=8 mx=52 H=4,16 g=20 A=1 base=-13 box=0,21 ggo=13,13 ink=c41e3147
tm Times New Roman -23 h=26 a=20 d=6 il=3 el=1 av=9 mx=60 H=5,19 g=24 A=2 base=-15 box=0,25 ggo=15,15 ink=9a808e36
tm Times New Roman 23 h=23 a=18 d=5 il=2 el=1 av=8 mx=55 H=4,17 g=21 A=1 base=-14 box=0,22 ggo=14,14 ink=2183e4f8
tm Times New Roman -24 h=27 a=21 d=6 il=3 el=1 av=10 mx=62 H=5,20 g=25 A=2 base=-16 box=0,26 ggo=16,16 ink=779099c3
tm Times New Roman 24 h=23 a=18 d=5 il=2 el=1 av=8 mx=55 H=4,17 g=21 A=1 base=-14 box=0,22 ggo=14,14 ink=2183e4f8
tm Times New Roman -25 h=29 a=23 d=6 il=4 el=1 av=10 mx=65 H=6,22 g=27 A=3 base=-17 box=0,28 ggo=17,17 ink=51fff252
tm Times New Roman 25 h=25 a=20 d=5 il=3 el=1 av=9 mx=57 H=5,19 g=24 A=2 base=-15 box=0,24 ggo=15,15 ink=404fd8c9
tm Times New Roman -26 h=29 a=23 d=6 il=3 el=1 av=10 mx=68 H=6,22 g=28 A=1 base=-17 box=0,28 ggo=17,17 ink=f7b1ca5d
tm Times New Roman 26 h=26 a=20 d=6 il=3 el=1 av=9 mx=60 H=5,19 g=24 A=2 base=-15 box=0,25 ggo=15,15 ink=9a808e36
tm Times New Roman -27 h=31 a=24 d=7 il=4 el=1 av=11 mx=70 H=6,23 g=29 A=1 base=-18 box=0,30 ggo=18,18 ink=9460e5dc
tm Times New Roman 27 h=27 a=21 d=6 il=3 el=1 av=10 mx=62 H=5,20 g=25 A=2 base=-16 box=0,26 ggo=16,16 ink=779099c3
tm Times New Roman -28 h=33 a=26 d=7 il=5 el=1 av=11 mx=73 H=7,25 g=31 A=2 base=-19 box=0,32 ggo=19,19 ink=8bdca17c
tm Times New Roman 28 h=27 a=21 d=6 il=3 el=1 av=10 mx=62 H=5,20 g=25 A=2 base=-16 box=0,26 ggo=16,16 ink=779099c3
tm Times New Roman -29 h=33 a=26 d=7 il=4 el=1 av=12 mx=75 H=7,25 g=31 A=2 base=-19 box=0,32 ggo=19,19 ink=914ff842
tm Times New Roman 29 h=29 a=23 d=6 il=4 el=1 av=10 mx=65 H=6,22 g=27 A=3 base=-17 box=0,28 ggo=17,17 ink=51fff252
tm Times New Roman -30 h=34 a=27 d=7 il=4 el=1 av=12 mx=78 H=7,26 g=32 A=2 base=-20 box=0,33 ggo=20,20 ink=c454c18c
tm Times New Roman 30 h=29 a=23 d=6 il=3 el=1 av=10 mx=68 H=6,22 g=28 A=1 base=-17 box=0,28 ggo=17,17 ink=f7b1ca5d
tm Times New Roman -31 h=35 a=28 d=7 il=4 el=1 av=12 mx=80 H=7,27 g=34 A=2 base=-21 box=0,34 ggo=21,21 ink=7cda2bb7
tm Times New Roman 31 h=31 a=24 d=7 il=4 el=1 av=11 mx=70 H=6,23 g=29 A=1 base=-18 box=0,30 ggo=18,18 ink=9460e5dc
tm Times New Roman -32 h=36 a=28 d=8 il=4 el=1 av=13 mx=83 H=7,27 g=34 A=2 base=-21 box=0,35 ggo=21,21 ink=6c1b95a8
tm Times New Roman 32 h=31 a=24 d=7 il=4 el=1 av=11 mx=70 H=6,23 g=29 A=1 base=-18 box=0,30 ggo=18,18 ink=9460e5dc
tm Times New Roman -33 h=37 a=29 d=8 il=4 el=1 av=13 mx=86 H=7,28 g=35 A=2 base=-22 box=0,36 ggo=22,22 ink=2f656f7d
tm Times New Roman 33 h=33 a=26 d=7 il=5 el=1 av=11 mx=73 H=7,25 g=31 A=2 base=-19 box=0,32 ggo=19,19 ink=8bdca17c
tm Times New Roman -34 h=39 a=31 d=8 il=5 el=1 av=14 mx=88 H=8,30 g=37 A=3 base=-23 box=0,38 ggo=23,23 ink=11346a7d
tm Times New Roman 34 h=34 a=27 d=7 il=4 el=1 av=12 mx=78 H=7,26 g=32 A=2 base=-20 box=0,33 ggo=20,20 ink=c454c18c
tm Times New Roman -35 h=40 a=32 d=8 il=5 el=1 av=14 mx=91 H=8,31 g=38 A=3 base=-24 box=0,39 ggo=24,24 ink=fe68c25d
tm Times New Roman 35 h=35 a=28 d=7 il=4 el=1 av=12 mx=80 H=7,27 g=34 A=2 base=-21 box=0,34 ggo=21,21 ink=7cda2bb7
tm Times New Roman -36 h=41 a=32 d=9 il=5 el=2 av=14 mx=93 H=8,31 g=39 A=3 base=-24 box=0,40 ggo=24,24 ink=e760c194
tm Times New Roman 36 h=36 a=28 d=8 il=4 el=1 av=13 mx=83 H=7,27 g=34 A=2 base=-21 box=0,35 ggo=21,21 ink=6c1b95a8
tm Times New Roman -37 h=42 a=33 d=9 il=5 el=2 av=15 mx=96 H=8,32 g=40 A=3 base=-25 box=0,41 ggo=25,25 ink=ed5754f0
tm Times New Roman 37 h=37 a=29 d=8 il=4 el=1 av=13 mx=86 H=7,28 g=35 A=2 base=-22 box=0,36 ggo=22,22 ink=2f656f7d
tm Times New Roman -38 h=43 a=34 d=9 il=5 el=2 av=15 mx=99 H=8,33 g=41 A=3 base=-26 box=0,42 ggo=26,26 ink=58801c45
tm Times New Roman 38 h=37 a=29 d=8 il=4 el=1 av=13 mx=86 H=7,28 g=35 A=2 base=-22 box=0,36 ggo=22,22 ink=2f656f7d
tm Times New Roman -39 h=43 a=34 d=9 il=4 el=2 av=16 mx=101 H=8,33 g=41 A=3 base=-26 box=0,42 ggo=26,26 ink=9069d4db
tm Times New Roman 39 h=39 a=31 d=8 il=5 el=1 av=14 mx=88 H=8,30 g=37 A=3 base=-23 box=0,38 ggo=23,23 ink=11346a7d
tm Times New Roman -40 h=46 a=36 d=10 il=6 el=2 av=16 mx=104 H=9,35 g=44 A=4 base=-27 box=0,45 ggo=27,27 ink=f24eb378
tm Times New Roman 40 h=40 a=32 d=8 il=5 el=1 av=14 mx=91 H=8,31 g=38 A=3 base=-24 box=0,39 ggo=24,24 ink=fe68c25d
tm Times New Roman -41 h=47 a=37 d=10 il=6 el=2 av=16 mx=106 H=9,36 g=45 A=4 base=-28 box=0,46 ggo=28,28 ink=dc55bda6
tm Times New Roman 41 h=41 a=32 d=9 il=5 el=2 av=14 mx=93 H=8,31 g=39 A=3 base=-24 box=0,40 ggo=24,24 ink=e760c194
tm Times New Roman -42 h=48 a=38 d=10 il=6 el=2 av=17 mx=109 H=10,37 g=46 A=2 base=-28 box=0,47 ggo=28,28 ink=052c5e74
tm Times New Roman 42 h=42 a=33 d=9 il=5 el=2 av=15 mx=96 H=8,32 g=40 A=3 base=-25 box=0,41 ggo=25,25 ink=ed5754f0
tm Times New Roman -43 h=49 a=39 d=10 il=6 el=2 av=17 mx=112 H=10,38 g=47 A=2 base=-29 box=0,48 ggo=29,29 ink=524b77db
tm Times New Roman 43 h=43 a=34 d=9 il=5 el=2 av=15 mx=99 H=8,33 g=41 A=3 base=-26 box=0,42 ggo=26,26 ink=58801c45
tm Times New Roman -44 h=51 a=40 d=11 il=7 el=2 av=18 mx=114 H=10,39 g=48 A=2 base=-30 box=0,50 ggo=30,30 ink=eaa06c76
tm Times New Roman 44 h=43 a=34 d=9 il=4 el=2 av=16 mx=101 H=8,33 g=41 A=3 base=-26 box=0,42 ggo=26,26 ink=9069d4db
tm Times New Roman -45 h=52 a=41 d=11 il=7 el=2 av=18 mx=117 H=10,40 g=50 A=2 base=-31 box=0,51 ggo=31,31 ink=0eab6645
tm Times New Roman 45 h=43 a=34 d=9 il=4 el=2 av=16 mx=101 H=8,33 g=41 A=3 base=-26 box=0,42 ggo=26,26 ink=9069d4db
tm Times New Roman -46 h=53 a=42 d=11 il=7 el=2 av=18 mx=119 H=11,41 g=51 A=3 base=-31 box=0,52 ggo=31,31 ink=0d933953
tm Times New Roman 46 h=46 a=36 d=10 il=6 el=2 av=16 mx=104 H=9,35 g=44 A=4 base=-27 box=0,45 ggo=27,27 ink=f24eb378
tm Times New Roman -47 h=53 a=42 d=11 il=6 el=2 av=19 mx=122 H=11,41 g=51 A=3 base=-31 box=0,52 ggo=31,31 ink=df4f1dab
tm Times New Roman 47 h=47 a=37 d=10 il=6 el=2 av=16 mx=106 H=9,36 g=45 A=4 base=-28 box=0,46 ggo=28,28 ink=dc55bda6
tm Times New Roman -48 h=55 a=43 d=12 il=7 el=2 av=19 mx=125 H=11,42 g=52 A=2 base=-32 box=0,54 ggo=32,32 ink=a2a2caf9
tm Times New Roman 48 h=48 a=38 d=10 il=6 el=2 av=17 mx=109 H=10,37 g=46 A=2 base=-28 box=0,47 ggo=28,28 ink=052c5e74
tm Times New Roman -49 h=56 a=44 d=12 il=7 el=2 av=20 mx=127 H=12,43 g=53 A=3 base=-32 box=0,55 ggo=32,32 ink=7475ec4f
tm Times New Roman 49 h=49 a=39 d=10 il=6 el=2 av=17 mx=112 H=10,38 g=47 A=2 base=-29 box=0,48 ggo=29,29 ink=524b77db
tm Times New Roman -50 h=57 a=45 d=12 il=7 el=2 av=20 mx=130 H=12,44 g=55 A=3 base=-33 box=0,56 ggo=33,33 ink=99bccd86
tm Times New Roman 50 h=49 a=39 d=10 il=6 el=2 av=17 mx=112 H=10,38 g=47 A=2 base=-29 box=0,48 ggo=29,29 ink=524b77db
tm Courier New -6 h=7 a=5 d=2 il=1 el=0 av=4 mx=4 H=2,4 g=5 A=0 base=-3 box=0,6 ggo=3,3 ink=b6df9644
tm Courier New 6 h=6 a=4 d=2 il=1 el=0 av=3 mx=3 H=1,3 g=4 A=0 base=-3 box=0,5 ggo=3,3 ink=0a302c70
tm Courier New -7 h=8 a=6 d=2 il=1 el=0 av=4 mx=5 H=2,5 g=6 A=0 base=-4 box=0,7 ggo=4,4 ink=97ed49c7
tm Courier New 7 h=7 a=5 d=2 il=1 el=0 av=4 mx=4 H=2,4 g=5 A=0 base=-3 box=0,6 ggo=3,3 ink=b6df9644
tm Courier New -8 h=8 a=6 d=2 il=0 el=0 av=5 mx=5 H=1,5 g=7 A=0 base=-5 box=0,7 ggo=5,5 ink=5d1dadbc
tm Courier New 8 h=8 a=6 d=2 il=0 el=0 av=5 mx=5 H=1,5 g=7 A=0 base=-5 box=0,7 ggo=5,5 ink=5d1dadbc
tm Courier New -9 h=12 a=9 d=3 il=3 el=0 av=5 mx=6 H=3,8 g=10 A=0 base=-6 box=0,11 ggo=6,6 ink=ce829781
tm Courier New 9 h=8 a=6 d=2 il=0 el=0 av=5 mx=5 H=1,5 g=7 A=0 base=-5 box=0,7 ggo=5,5 ink=5d1dadbc
tm Courier New -10 h=12 a=9 d=3 il=2 el=0 av=6 mx=7 H=3,8 g=10 A=0 base=-6 box=0,11 ggo=6,6 ink=a561ab7f
tm Courier New 10 h=8 a=6 d=2 il=0 el=0 av=5 mx=5 H=1,5 g=7 A=0 base=-5 box=0,7 ggo=5,5 ink=5d1dadbc
tm Courier New -11 h=14 a=11 d=3 il=3 el=0 av=7 mx=7 H=4,10 g=12 A=0 base=-7 box=0,13 ggo=7,7 ink=165740f0
tm Courier New 11 h=8 a=6 d=2 il=0 el=0 av=5 mx=5 H=1,5 g=7 A=0 base=-5 box=0,7 ggo=5,5 ink=5d1dadbc
tm Courier New -12 h=15 a=12 d=3 il=3 el=0 av=7 mx=8 H=4,11 g=13 A=0 base=-8 box=0,14 ggo=8,8 ink=ff56be2e
tm Courier New 12 h=12 a=9 d=3 il=3 el=0 av=5 mx=6 H=3,8 g=10 A=0 base=-6 box=0,11 ggo=6,6 ink=ce829781
tm Courier New -13 h=16 a=12 d=4 il=3 el=0 av=8 mx=9 H=4,11 g=13 A=0 base=-8 box=0,15 ggo=8,8 ink=c0729f5b
tm Courier New 13 h=12 a=9 d=3 il=2 el=0 av=6 mx=7 H=3,8 g=10 A=0 base=-6 box=0,11 ggo=6,6 ink=a561ab7f
tm Courier New -14 h=17 a=13 d=4 il=3 el=0 av=8 mx=9 H=5,12 g=15 A=0 base=-8 box=0,16 ggo=8,8 ink=8bb945d1
tm Courier New 14 h=14 a=11 d=3 il=3 el=0 av=7 mx=7 H=4,10 g=12 A=0 base=-7 box=0,13 ggo=7,7 ink=165740f0
tm Courier New -15 h=17 a=13 d=4 il=2 el=0 av=9 mx=10 H=5,12 g=15 A=0 base=-8 box=0,16 ggo=8,8 ink=1654ae3c
tm Courier New 15 h=15 a=12 d=3 il=3 el=0 av=7 mx=8 H=4,11 g=13 A=0 base=-8 box=0,14 ggo=8,8 ink=ff56be2e
tm Courier New -16 h=18 a=14 d=4 il=2 el=0 av=10 mx=11 H=5,13 g=16 A=0 base=-9 box=0,17 ggo=9,9 ink=890965c2
tm Courier New 16 h=16 a=12 d=4 il=3 el=0 av=8 mx=9 H=4,11 g=13 A=0 base=-8 box=0,15 ggo=8,8 ink=c0729f5b
tm Courier New -17 h=20 a=15 d=5 il=3 el=0 av=10 mx=11 H=5,14 g=17 A=0 base=-10 box=0,19 ggo=10,10 ink=10c10110
tm Courier New 17 h=17 a=13 d=4 il=3 el=0 av=8 mx=9 H=5,12 g=15 A=0 base=-8 box=0,16 ggo=8,8 ink=8bb945d1
tm Courier New -18 h=20 a=15 d=5 il=2 el=0 av=11 mx=12 H=5,14 g=17 A=0 base=-10 box=0,19 ggo=10,10 ink=a24faa4e
tm Courier New 18 h=18 a=14 d=4 il=2 el=0 av=10 mx=11 H=5,13 g=16 A=0 base=-9 box=0,17 ggo=9,9 ink=890965c2
tm Courier New -19 h=21 a=16 d=5 il=2 el=0 av=11 mx=13 H=5,15 g=19 A=0 base=-11 box=0,20 ggo=11,11 ink=cf4958c5
tm Courier New 19 h=18 a=14 d=4 il=2 el=0 av=10 mx=11 H=5,13 g=16 A=0 base=-9 box=0,17 ggo=9,9 ink=890965c2
tm Courier New -20 h=22 a=17 d=5 il=2 el=0 av=12 mx=13 H=5,16 g=20 A=0 base=-12 box=0,21 ggo=12,12 ink=7da5dc4f
tm Courier New 20 h=20 a=15 d=5 il=3 el=0 av=10 mx=11 H=5,14 g=17 A=0 base=-10 box=0,19 ggo=10,10 ink=10c10110
tm Courier New -21 h=23 a=17 d=6 il=2 el=0 av=13 mx=14 H=5,16 g=20 A=0 base=-12 box=0,22 ggo=12,12 ink=483d78fc
tm Courier New 21 h=21 a=16 d=5 il=2 el=0 av=11 mx=13 H=5,15 g=19 A=0 base=-11 box=0,20 ggo=11,11 ink=cf4958c5
tm Courier New -22 h=24 a=18 d=6 il=2 el=0 av=13 mx=15 H=5,17 g=21 A=0 base=-13 box=0,23 ggo=13,13 ink=5de97b09
tm Courier New 22 h=22 a=17 d=5 il=2 el=0 av=12 mx=13 H=5,16 g=20 A=0 base=-12 box=0,21 ggo=12,12 ink=7da5dc4f
tm Courier New -23 h=25 a=19 d=6 il=2 el=0 av=14 mx=15 H=6,18 g=22 A=0 base=-13 box=0,24 ggo=13,13 ink=3559a6e5
tm Courier New 23 h=23 a=17 d=6 il=2 el=0 av=13 mx=14 H=5,16 g=20 A=0 base=-12 box=0,22 ggo=12,12 ink=483d78fc
tm Courier New -24 h=27 a=20 d=7 il=3 el=0 av=14 mx=16 H=6,19 g=24 A=0 base=-14 box=0,26 ggo=14,14 ink=67c2639f
tm Courier New 24 h=24 a=18 d=6 il=2 el=0 av=13 mx=15 H=5,17 g=21 A=0 base=-13 box=0,23 ggo=13,13 ink=5de97b09
tm Courier New -25 h=29 a=22 d=7 il=4 el=0 av=15 mx=16 H=7,21 g=26 A=0 base=-15 box=0,28 ggo=15,15 ink=d283cc6f
tm Courier New 25 h=25 a=19 d=6 il=2 el=0 av=14 mx=15 H=6,18 g=22 A=0 base=-13 box=0,24 ggo=13,13 ink=3559a6e5
tm Courier New -26 h=29 a=22 d=7 il=3 el=0 av=16 mx=17 H=7,21 g=26 A=0 base=-15 box=0,28 ggo=15,15 ink=6507247a
tm Courier New 26 h=25 a=19 d=6 il=2 el=0 av=14 mx=15 H=6,18 g=22 A=0 base=-13 box=0,24 ggo=13,13 ink=3559a6e5
tm Courier New -27 h=30 a=23 d=7 il=3 el=0 av=16 mx=18 H=7,22 g=27 A=0 base=-16 box=0,29 ggo=16,16 ink=187a6421
tm Courier New 27 h=27 a=20 d=7 il=3 el=0 av=14 mx=16 H=6,19 g=24 A=0 base=-14 box=0,26 ggo=14,14 ink=67c2639f
tm Courier New -28 h=31 a=23 d=8 il=3 el=0 av=17 mx=18 H=7,22 g=27 A=0 base=-16 box=0,30 ggo=16,16 ink=eb48162b
tm Courier New 28 h=27 a=20 d=7 il=3 el=0 av=14 mx=16 H=6,19 g=24 A=0 base=-14 box=0,26 ggo=14,14 ink=67c2639f
tm Courier New -29 h=32 a=24 d=8 il=3 el=0 av=17 mx=19 H=7,23 g=28 A=0 base=-17 box=0,31 ggo=17,17 ink=3dafcfd6
tm Courier New 29 h=29 a=22 d=7 il=4 el=0 av=15 mx=16 H=7,21 g=26 A=0 base=-15 box=0,28 ggo=15,15 ink=d283cc6f
tm Courier New -30 h=33 a=25 d=8 il=3 el=0 av=18 mx=20 H=7,24 g=30 A=0 base=-18 box=0,32 ggo=18,18 ink=e9c327ba
tm Courier New 30 h=30 a=23 d=7 il=3 el=0 av=16 mx=18 H=7,22 g=27 A=0 base=-16 box=0,29 ggo=16,16 ink=187a6421
tm Courier New -31 h=33 a=25 d=8 il=2 el=0 av=19 mx=20 H=7,24 g=30 A=0 base=-18 box=0,32 ggo=18,18 ink=2f7248ba
tm Courier New 31 h=31 a=23 d=8 il=3 el=0 av=17 mx=18 H=7,22 g=27 A=0 base=-16 box=0,30 ggo=16,16 ink=eb48162b
tm Courier New -32 h=36 a=27 d=9 il=4 el=0 av=19 mx=21 H=8,26 g=32 A=0 base=-19 box=0,35 ggo=19,19 ink=649446f1
tm Courier New 32 h=32 a=24 d=8 il=3 el=0 av=17 mx=19 H=7,23 g=28 A=0 base=-17 box=0,31 ggo=17,17 ink=3dafcfd6
tm Courier New -33 h=36 a=27 d=9 il=3 el=0 av=20 mx=22 H=8,26 g=32 A=0 base=-19 box=0,35 ggo=19,19 ink=3b7fe937
tm Courier New 33 h=33 a=25 d=8 il=3 el=0 av=18 mx=20 H=7,24 g=30 A=0 base=-18 box=0,32 ggo=18,18 ink=e9c327ba
tm Courier New -34 h=37 a=28 d=9 il=3 el=0 av=20 mx=22 H=8,27 g=33 A=0 base=-20 box=0,36 ggo=20,20 ink=48d55d53
tm Courier New 34 h=33 a=25 d=8 il=2 el=0 av=19 mx=20 H=7,24 g=30 A=0 base=-18 box=0,32 ggo=18,18 ink=2f7248ba
tm Courier New -35 h=39 a=29 d=10 il=4 el=0 av=21 mx=23 H=8,28 g=35 A=0 base=-21 box=0,38 ggo=21,21 ink=b50b1f6e
tm Courier New 35 h=33 a=25 d=8 il=2 el=0 av=19 mx=20 H=7,24 g=30 A=0 base=-18 box=0,32 ggo=18,18 ink=2f7248ba
tm Courier New -36 h=39 a=29 d=10 il=3 el=0 av=22 mx=24 H=8,28 g=35 A=0 base=-21 box=0,38 ggo=21,21 ink=630af643
tm Courier New 36 h=36 a=27 d=9 il=4 el=0 av=19 mx=21 H=8,26 g=32 A=0 base=-19 box=0,35 ggo=19,19 ink=649446f1
tm Courier New -37 h=39 a=29 d=10 il=2 el=0 av=22 mx=24 H=8,28 g=35 A=0 base=-21 box=0,38 ggo=21,21 ink=b6f2ab4d
tm Courier New 37 h=37 a=28 d=9 il=3 el=0 av=20 mx=22 H=8,27 g=33 A=0 base=-20 box=0,36 ggo=20,20 ink=48d55d53
tm Courier New -38 h=40 a=30 d=10 il=2 el=0 av=23 mx=25 H=8,29 g=36 A=0 base=-22 box=0,39 ggo=22,22 ink=6525be73
tm Courier New 38 h=37 a=28 d=9 il=3 el=0 av=20 mx=22 H=8,27 g=33 A=0 base=-20 box=0,36 ggo=20,20 ink=48d55d53
tm Courier New -39 h=42 a=31 d=11 il=3 el=0 av=23 mx=26 H=9,30 g=37 A=0 base=-22 box=0,41 ggo=22,22 ink=aaaafc7d
tm Courier New 39 h=39 a=29 d=10 il=4 el=0 av=21 mx=23 H=8,28 g=35 A=0 base=-21 box=0,38 ggo=21,21 ink=b50b1f6e
tm Courier New -40 h=42 a=31 d=11 il=2 el=0 av=24 mx=26 H=8,30 g=38 A=0 base=-23 box=0,41 ggo=23,23 ink=27988bbc
tm Courier New 40 h=40 a=30 d=10 il=2 el=0 av=23 mx=25 H=8,29 g=36 A=0 base=-22 box=0,39 ggo=22,22 ink=6525be73
tm Courier New -41 h=44 a=33 d=11 il=3 el=0 av=25 mx=27 H=10,32 g=40 A=0 base=-23 box=0,43 ggo=23,23 ink=b6a3a25f
tm Courier New 41 h=40 a=30 d=10 il=2 el=0 av=23 mx=25 H=8,29 g=36 A=0 base=-22 box=0,39 ggo=22,22 ink=6525be73
tm Courier New -42 h=45 a=33 d=12 il=3 el=0 av=25 mx=28 H=9,32 g=40 A=0 base=-24 box=0,44 ggo=24,24 ink=8cb9f006
tm Courier New 42 h=42 a=31 d=11 il=3 el=0 av=23 mx=26 H=9,30 g=37 A=0 base=-22 box=0,41 ggo=22,22 ink=aaaafc7d
tm Courier New -43 h=46 a=34 d=12 il=3 el=0 av=26 mx=28 H=9,33 g=41 A=0 base=-25 box=0,45 ggo=25,25 ink=d9c7bdc1
tm Courier New 43 h=42 a=31 d=11 il=2 el=0 av=24 mx=26 H=8,30 g=38 A=0 base=-23 box=0,41 ggo=23,23 ink=27988bbc
tm Courier New -44 h=47 a=35 d=12 il=3 el=0 av=26 mx=29 H=10,34 g=42 A=0 base=-25 box=0,46 ggo=25,25 ink=3d1e6767
tm Courier New 44 h=44 a=33 d=11 il=3 el=0 av=25 mx=27 H=10,32 g=40 A=0 base=-23 box=0,43 ggo=23,23 ink=b6a3a25f
tm Courier New -45 h=47 a=35 d=12 il=2 el=0 av=27 mx=30 H=9,34 g=42 A=0 base=-26 box=0,46 ggo=26,26 ink=673fa0da
tm Courier New 45 h=45 a=33 d=12 il=3 el=0 av=25 mx=28 H=9,32 g=40 A=0 base=-24 box=0,44 ggo=24,24 ink=8cb9f006
tm Courier New -46 h=49 a=36 d=13 il=3 el=0 av=28 mx=30 H=10,35 g=44 A=0 base=-26 box=0,48 ggo=26,26 ink=36404416
tm Courier New 46 h=46 a=34 d=12 il=3 el=0 av=26 mx=28 H=9,33 g=41 A=0 base=-25 box=0,45 ggo=25,25 ink=d9c7bdc1
tm Courier New -47 h=50 a=37 d=13 il=3 el=0 av=28 mx=31 H=10,36 g=45 A=0 base=-27 box=0,49 ggo=27,27 ink=c1e28e52
tm Courier New 47 h=47 a=35 d=12 il=3 el=0 av=26 mx=29 H=10,34 g=42 A=0 base=-25 box=0,46 ggo=25,25 ink=3d1e6767
tm Courier New -48 h=50 a=37 d=13 il=2 el=0 av=29 mx=32 H=9,36 g=45 A=0 base=-28 box=0,49 ggo=28,28 ink=00ca2b7e
tm Courier New 48 h=47 a=35 d=12 il=2 el=0 av=27 mx=30 H=9,34 g=42 A=0 base=-26 box=0,46 ggo=26,26 ink=673fa0da
tm Courier New -49 h=51 a=38 d=13 il=2 el=0 av=29 mx=32 H=10,37 g=46 A=0 base=-28 box=0,50 ggo=28,28 ink=7a8fe032
tm Courier New 49 h=49 a=36 d=13 il=3 el=0 av=28 mx=30 H=10,35 g=44 A=0 base=-26 box=0,48 ggo=26,26 ink=36404416
tm Courier New -50 h=53 a=39 d=14 il=3 el=0 av=30 mx=33 H=10,38 g=47 A=0 base=-29 box=0,52 ggo=29,29 ink=3cf76a0d
tm Courier New 50 h=50 a=37 d=13 il=3 el=0 av=28 mx=31 H=10,36 g=45 A=0 base=-27 box=0,49 ggo=27,27 ink=c1e28e52
'''

# Windows 95 OSR2 under QEMU, the same fixture: every line as in Windows 98
# but tmMaxCharWidth, which both take from the width of the font's bounding
# box (head xMin..xMax); the font files of Windows 95 are older and their
# boxes narrower (Arial -94..2048, where Windows 98's is wider). Face (an
# underscore for a space), height and the maximum width of Windows 95 for
# the lines that differ.
WINDOWS95_MAXIMUM = '''
Arial:-6:6 Arial:6:5 Arial:-7:7 Arial:7:7 Arial:-8:8 Arial:8:7 Arial:-9:9 Arial:9:7 Arial:-10:10
Arial:10:8 Arial:-11:12 Arial:11:8 Arial:-12:13 Arial:12:9 Arial:-13:14 Arial:13:10 Arial:-14:15
Arial:14:12 Arial:-15:16 Arial:15:13 Arial:-16:17 Arial:16:14 Arial:-17:18 Arial:17:16 Arial:-18:19
Arial:18:17 Arial:-19:20 Arial:19:18 Arial:-20:21 Arial:20:18 Arial:-21:22 Arial:21:19 Arial:-22:23
Arial:22:20 Arial:-23:24 Arial:23:21 Arial:-24:25 Arial:24:22 Arial:-25:26 Arial:25:23 Arial:-26:27
Arial:26:24 Arial:-27:28 Arial:27:25 Arial:-28:29 Arial:28:26 Arial:-29:30 Arial:29:26 Arial:-30:31
Arial:30:26 Arial:-31:32 Arial:31:27 Arial:-32:33 Arial:32:28 Arial:-33:35 Arial:33:30 Arial:-34:36
Arial:34:30 Arial:-35:37 Arial:35:31 Arial:-36:38 Arial:36:33 Arial:-37:39 Arial:37:33 Arial:-38:40
Arial:38:35 Arial:-39:41 Arial:39:36 Arial:-40:42 Arial:40:37 Arial:-41:43 Arial:41:38 Arial:-42:44
Arial:42:39 Arial:-43:45 Arial:43:40 Arial:-44:46 Arial:44:41 Arial:-45:47 Arial:45:42 Arial:-46:48
Arial:46:42 Arial:-47:49 Arial:47:43 Arial:-48:50 Arial:48:44 Arial:-49:51 Arial:49:45 Arial:-50:52
Arial:50:46 Times_New_Roman:-6:7 Times_New_Roman:6:7 Times_New_Roman:-7:8 Times_New_Roman:7:7
Times_New_Roman:-8:9 Times_New_Roman:8:8 Times_New_Roman:-9:10 Times_New_Roman:9:8
Times_New_Roman:-10:11 Times_New_Roman:10:9 Times_New_Roman:-11:12 Times_New_Roman:11:9
Times_New_Roman:-12:13 Times_New_Roman:12:10 Times_New_Roman:-13:14 Times_New_Roman:13:11
Times_New_Roman:-14:15 Times_New_Roman:14:12 Times_New_Roman:-15:16 Times_New_Roman:15:13
Times_New_Roman:-16:17 Times_New_Roman:16:15 Times_New_Roman:-17:18 Times_New_Roman:17:16
Times_New_Roman:-18:20 Times_New_Roman:18:16 Times_New_Roman:-19:21 Times_New_Roman:19:17
Times_New_Roman:-20:22 Times_New_Roman:20:20 Times_New_Roman:-21:23 Times_New_Roman:21:21
Times_New_Roman:-22:24 Times_New_Roman:22:22 Times_New_Roman:-23:25 Times_New_Roman:23:23
Times_New_Roman:-24:26 Times_New_Roman:24:23 Times_New_Roman:-25:27 Times_New_Roman:25:24
Times_New_Roman:-26:28 Times_New_Roman:26:25 Times_New_Roman:-27:29 Times_New_Roman:27:26
Times_New_Roman:-28:30 Times_New_Roman:28:26 Times_New_Roman:-29:31 Times_New_Roman:29:27
Times_New_Roman:-30:33 Times_New_Roman:30:28 Times_New_Roman:-31:34 Times_New_Roman:31:29
Times_New_Roman:-32:35 Times_New_Roman:32:29 Times_New_Roman:-33:36 Times_New_Roman:33:30
Times_New_Roman:-34:37 Times_New_Roman:34:33 Times_New_Roman:-35:38 Times_New_Roman:35:34
Times_New_Roman:-36:39 Times_New_Roman:36:35 Times_New_Roman:-37:40 Times_New_Roman:37:36
Times_New_Roman:-38:41 Times_New_Roman:38:36 Times_New_Roman:-39:42 Times_New_Roman:39:37
Times_New_Roman:-40:43 Times_New_Roman:40:38 Times_New_Roman:-41:45 Times_New_Roman:41:39
Times_New_Roman:-42:46 Times_New_Roman:42:40 Times_New_Roman:-43:47 Times_New_Roman:43:41
Times_New_Roman:-44:48 Times_New_Roman:44:42 Times_New_Roman:-45:49 Times_New_Roman:45:42
Times_New_Roman:-46:50 Times_New_Roman:46:43 Times_New_Roman:-47:51 Times_New_Roman:47:45
Times_New_Roman:-48:52 Times_New_Roman:48:46 Times_New_Roman:-49:53 Times_New_Roman:49:47
Times_New_Roman:-50:54 Times_New_Roman:50:47 Courier_New:-13:8 Courier_New:-16:10 Courier_New:16:8
Courier_New:18:10 Courier_New:-19:12 Courier_New:19:10 Courier_New:21:12 Courier_New:-22:14
Courier_New:24:14 Courier_New:-33:21 Courier_New:-36:23 Courier_New:-39:25 Courier_New:-42:27
Courier_New:42:25 Courier_New:-45:29 Courier_New:45:27 Courier_New:-48:31 Courier_New:48:29
'''


def expected(windows95):
    lines = EXPECTED.strip().splitlines()
    if not windows95:
        return lines
    maximum = {}
    for entry in WINDOWS95_MAXIMUM.split():
        face, height, value = entry.rsplit(':', 2)
        maximum[(face.replace('_', ' '), int(height))] = value
    out = []
    for line in lines:
        m = re.match(r'tm (.+?) (-?\d+) ', line)
        key = (m.group(1), int(m.group(2)))
        out.append(re.sub(r' mx=\d+ ', f' mx={maximum[key]} ', line) if key in maximum else line)
    return out


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--no-build', action='store_true')
    parser.add_argument('--kms', type=Path, default=BINARY)
    args = parser.parse_args()
    if not native_app.native_x64():
        raise SystemExit('neo98-kms is a Linux x64 host.')
    if not args.no_build:
        native_app.build_kms_host(vulkan=False)
    shutil.rmtree(WORK, ignore_errors=True)
    WORK.mkdir(parents=True)
    drive = WORK / 'c'
    pristine = win98_c.use_pristine()
    windows95 = win98_c.kernel_version(pristine) < (4, 10)
    subprocess.run(['cp', '-a', '--reflink=auto', str(pristine), str(drive)], check=True)
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    if win98_c.journal(pristine).is_file():
        shutil.copy2(win98_c.journal(pristine), win98_c.journal(drive))
    Path(str(drive) + '.clock').unlink(missing_ok=True)
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/text_metrics_fixture.c'), '-ffreestanding',
                    '-fno-builtin', '-nostartfiles', '-nostdlib', '-Wl,-e,_mainCRTStartup', '-mwindows',
                    '-march=pentium', '-mno-sse', '-mno-mmx', '-Wl,--major-subsystem-version,4',
                    '-luser32', '-lkernel32', '-lgdi32', '-o', str(drive / 'TXTMET.EXE')], check=True)
    env = dict(os.environ, SDL_AUDIODRIVER='dummy', NEO98_KMS_OUTPUT='image:640x480')
    for variable in ('DISPLAY', 'WAYLAND_DISPLAY', 'NEO98_KMS_CARD', 'NEO98_HOST_INPUT'):
        env.pop(variable, None)
    try:
        result = subprocess.run([str(args.kms), '--drive-c', str(drive), '--desktop', '640x480', '--exe',
                                 'C:\\TXTMET.EXE', '--time-limit', '240'], cwd=ROOT, env=env, capture_output=True,
                                text=True, timeout=300)
        (WORK / 'log.txt').write_text(result.stdout + result.stderr)
        report = win98_c.path('C:\\TXTMET.TXT', drive)
        lines = report.read_text(errors='replace').splitlines() if report else []
    finally:
        shutil.rmtree(drive, ignore_errors=True)
        win98_c.journal(drive).unlink(missing_ok=True)
        Path(str(drive) + '.clock').unlink(missing_ok=True)
    (WORK / 'TXTMET.TXT').write_text('\n'.join(lines) + '\n')
    def key(line):
        m = re.match(r'tm (.+?) (-?\d+) ', line)
        return (m.group(1), int(m.group(2))) if m else None
    got = {key(line): line for line in lines if line.startswith('tm ')}
    want = expected(windows95)
    checks = {f'the host ran: {result.returncode}': result.returncode == 0 and 'done' in lines}
    wrong = [line for line in want if got.get(key(line)) != line]
    for line in wrong[:12]:
        print(f'  Windows 98: {line}')
        print(f'  Neo98:      {got.get(key(line))}')
    windows = 'Windows 95' if windows95 else 'Windows 98'
    checks[f'{len(want) - len(wrong)} of {len(want)} fonts as in {windows} (metrics, glyph rows, pixels)'] = not wrong
    checks['Courier New of 50 pixels is still Courier New after 269 other sizes'] = \
        got.get(('Courier New', -50), '').startswith('tm Courier New -50 h=53 ')
    failed = [name for name, passed in checks.items() if not passed]
    for name, passed in checks.items():
        print(('ok  ' if passed else 'FAIL'), name, flush=True)
    print(f'Lines in {WORK}', flush=True)
    if failed:
        raise SystemExit(f'{len(failed)} of {len(checks)} checks failed')
    print(f'text metrics host: all {len(checks)} checks passed', flush=True)


if __name__ == '__main__':
    main()
