#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The formatting rectangle of an edit control, at 96 and 144 dots per inch.

tools/edit_rect_fixture.c makes multi-line and single-line edits without a
border, with WS_BORDER, with WS_EX_CLIENTEDGE and with both, three heights
each, in the System font and in DEFAULT_GUI_FONT, and writes their client
area, style, the pixels of their edges and EM_GETRECT after EM_SETRECT,
EM_SETRECTNP, EM_SETMARGINS and EM_SETRECT with no rectangle. At 96 dots per
inch it stores 144 the way Display Properties does and asks Windows to
restart; the second run measures at 144 (here the test starts it again). EXPECTED is the same program in
Windows 95 OSR2, which Windows 98 SE answers line for line the same.

- An EDIT with WS_BORDER and no WS_EX_CLIENTEDGE takes the bit out of its
  style and draws the border, one pixel of COLOR_WINDOWFRAME, in its client
  area, which is the whole window: its rectangle is two pixels wider than
  Neo98's was, whose WS_BORDER took a pixel of frame on each side.
- The rectangle is the client inset by 2 for that border, 1 for
  WS_EX_CLIENTEDGE, and by the margins; it starts at the inset when the
  client holds a line and both insets. A multi-line EDIT cuts it to whole
  lines and has none while its client holds less than a line; Neo98 gave it
  one line.
- EM_SETRECT and EM_SETRECTNP of a multi-line EDIT inset the rectangle the
  same way, cut it to whole lines, change nothing for less than a line and
  answer 1; with no rectangle they put the client's back. A single-line EDIT
  keeps its rectangle and answers 0. Neo98 took the rectangle as it came and
  answered 0.

Not compared: the outer pixel of an EDIT with WS_BORDER and
WS_EX_CLIENTEDGE, which DefWindowProc paints c0c0c0 in Windows and Neo98
808080.

    build/analysis-venv/bin/python tools/test_edit_rect_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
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

EXPECTED = r'''
dpi=96
multi.plain.100.system=client 200,100|line 16|style 50000044|across ffffff ffffff ffffff ffffff|down ffffff ffffff ffffff ffffff|init 0,0,200,96|margins 00000000|set 1:10,7,150,55|null0 0,0,200,96|set 1:10,7,150,55|np 1:5,3,120,35|small 1:5,3,120,35|wide 1:-5,-6,500,394|margin -1,-6,494,394|again 1:10,7,150,55|null 4,0,194,96
multi.plain.100.gui=client 200,100|line 13|style 50000044|across ffffff ffffff ffffff ffffff|down ffffff ffffff ffffff ffffff|init 0,0,200,91|margins 00000000|set 1:10,7,150,46|null0 0,0,200,91|set 1:10,7,150,46|np 1:5,3,120,29|small 1:5,3,120,29|wide 1:-5,-6,500,397|margin -1,-6,494,397|again 1:10,7,150,46|null 4,0,194,91
multi.plain.12.system=client 200,12|line 16|style 50000044|across ffffff ffffff ffffff ffffff|down ffffff ffffff ffffff ffffff|init 0,0,0,0|margins 00000000|set 1:10,7,150,55|null0 10,7,150,55|set 1:10,7,150,55|np 1:5,3,120,35|small 1:5,3,120,35|wide 1:-5,-6,500,394|margin -1,-6,494,394|again 1:10,7,150,55|null 10,7,150,55
multi.plain.12.gui=client 200,12|line 13|style 50000044|across ffffff ffffff ffffff ffffff|down ffffff ffffff ffffff ffffff|init 0,0,0,0|margins 00000000|set 1:10,7,150,46|null0 10,7,150,46|set 1:10,7,150,46|np 1:5,3,120,29|small 1:5,3,120,29|wide 1:-5,-6,500,397|margin -1,-6,494,397|again 1:10,7,150,46|null 10,7,150,46
multi.plain.26.system=client 200,26|line 16|style 50000044|across ffffff ffffff ffffff ffffff|down ffffff ffffff ffffff ffffff|init 0,0,200,16|margins 00000000|set 1:10,7,150,55|null0 0,0,200,16|set 1:10,7,150,55|np 1:5,3,120,35|small 1:5,3,120,35|wide 1:-5,-6,500,394|margin -1,-6,494,394|again 1:10,7,150,55|null 4,0,194,16
multi.plain.26.gui=client 200,26|line 13|style 50000044|across ffffff ffffff ffffff ffffff|down ffffff ffffff ffffff ffffff|init 0,0,200,26|margins 00000000|set 1:10,7,150,46|null0 0,0,200,26|set 1:10,7,150,46|np 1:5,3,120,29|small 1:5,3,120,29|wide 1:-5,-6,500,397|margin -1,-6,494,397|again 1:10,7,150,46|null 4,0,194,26
multi.border.100.system=client 200,100|line 16|style 50000044|across 000000 ffffff ffffff ffffff|down 000000 ffffff ffffff ffffff|init 2,2,198,98|margins 00000000|set 1:12,9,148,41|null0 2,2,198,98|set 1:12,9,148,41|np 1:7,5,118,37|small 1:7,5,118,37|wide 1:-3,-4,498,396|margin 1,-4,492,396|again 1:12,9,148,41|null 6,2,192,98
multi.border.100.gui=client 200,100|line 13|style 50000044|across 000000 ffffff ffffff ffffff|down 000000 ffffff ffffff ffffff|init 2,2,198,93|margins 00000000|set 1:12,9,148,48|null0 2,2,198,93|set 1:12,9,148,48|np 1:7,5,118,31|small 1:7,5,118,31|wide 1:-3,-4,498,386|margin 1,-4,492,386|again 1:12,9,148,48|null 6,2,192,93
multi.border.12.system=client 200,12|line 16|style 50000044|across 000000 ffffff ffffff ffffff|down 000000 ffffff ffffff ffffff|init 0,0,0,0|margins 00000000|set 1:12,9,148,41|null0 12,9,148,41|set 1:12,9,148,41|np 1:7,5,118,37|small 1:7,5,118,37|wide 1:-3,-4,498,396|margin 1,-4,492,396|again 1:12,9,148,41|null 12,9,148,41
multi.border.12.gui=client 200,12|line 13|style 50000044|across 000000 ffffff ffffff ffffff|down 000000 ffffff ffffff ffffff|init 0,0,0,0|margins 00000000|set 1:12,9,148,48|null0 12,9,148,48|set 1:12,9,148,48|np 1:7,5,118,31|small 1:7,5,118,31|wide 1:-3,-4,498,386|margin 1,-4,492,386|again 1:12,9,148,48|null 12,9,148,48
multi.border.26.system=client 200,26|line 16|style 50000044|across 000000 ffffff ffffff ffffff|down 000000 ffffff ffffff ffffff|init 2,2,198,18|margins 00000000|set 1:12,9,148,41|null0 2,2,198,18|set 1:12,9,148,41|np 1:7,5,118,37|small 1:7,5,118,37|wide 1:-3,-4,498,396|margin 1,-4,492,396|again 1:12,9,148,41|null 6,2,192,18
multi.border.26.gui=client 200,26|line 13|style 50000044|across 000000 ffffff ffffff ffffff|down 000000 ffffff ffffff ffffff|init 2,2,198,15|margins 00000000|set 1:12,9,148,48|null0 2,2,198,15|set 1:12,9,148,48|np 1:7,5,118,31|small 1:7,5,118,31|wide 1:-3,-4,498,386|margin 1,-4,492,386|again 1:12,9,148,48|null 6,2,192,15
multi.edge.100.system=client 196,96|line 16|style 50000044|across 808080 000000 ffffff ffffff|down 808080 000000 ffffff ffffff|init 1,1,195,81|margins 00000000|set 1:11,8,149,56|null0 1,1,195,81|set 1:11,8,149,56|np 1:6,4,119,36|small 1:6,4,119,36|wide 1:-4,-5,499,395|margin 0,-5,493,395|again 1:11,8,149,56|null 5,1,189,81
multi.edge.100.gui=client 196,96|line 13|style 50000044|across 808080 000000 ffffff ffffff|down 808080 000000 ffffff ffffff|init 1,1,195,92|margins 00000000|set 1:11,8,149,47|null0 1,1,195,92|set 1:11,8,149,47|np 1:6,4,119,30|small 1:6,4,119,30|wide 1:-4,-5,499,398|margin 0,-5,493,398|again 1:11,8,149,47|null 5,1,189,92
multi.edge.12.system=client 196,8|line 16|style 50000044|across 808080 000000 ffffff ffffff|down 808080 000000 ffffff ffffff|init 0,0,0,0|margins 00000000|set 1:11,8,149,56|null0 11,8,149,56|set 1:11,8,149,56|np 1:6,4,119,36|small 1:6,4,119,36|wide 1:-4,-5,499,395|margin 0,-5,493,395|again 1:11,8,149,56|null 11,8,149,56
multi.edge.12.gui=client 196,8|line 13|style 50000044|across 808080 000000 ffffff ffffff|down 808080 000000 ffffff ffffff|init 0,0,0,0|margins 00000000|set 1:11,8,149,47|null0 11,8,149,47|set 1:11,8,149,47|np 1:6,4,119,30|small 1:6,4,119,30|wide 1:-4,-5,499,398|margin 0,-5,493,398|again 1:11,8,149,47|null 11,8,149,47
multi.edge.26.system=client 196,22|line 16|style 50000044|across 808080 000000 ffffff ffffff|down 808080 000000 ffffff ffffff|init 1,1,195,17|margins 00000000|set 1:11,8,149,56|null0 1,1,195,17|set 1:11,8,149,56|np 1:6,4,119,36|small 1:6,4,119,36|wide 1:-4,-5,499,395|margin 0,-5,493,395|again 1:11,8,149,56|null 5,1,189,17
multi.edge.26.gui=client 196,22|line 13|style 50000044|across 808080 000000 ffffff ffffff|down 808080 000000 ffffff ffffff|init 1,1,195,14|margins 00000000|set 1:11,8,149,47|null0 1,1,195,14|set 1:11,8,149,47|np 1:6,4,119,30|small 1:6,4,119,30|wide 1:-4,-5,499,398|margin 0,-5,493,398|again 1:11,8,149,47|null 5,1,189,14
multi.both.100.system=client 194,94|line 16|style 50800044|across c0c0c0 808080 000000 ffffff|down c0c0c0 808080 000000 ffffff|init 1,1,193,81|margins 00000000|set 1:11,8,149,56|null0 1,1,193,81|set 1:11,8,149,56|np 1:6,4,119,36|small 1:6,4,119,36|wide 1:-4,-5,499,395|margin 0,-5,493,395|again 1:11,8,149,56|null 5,1,187,81
multi.both.100.gui=client 194,94|line 13|style 50800044|across c0c0c0 808080 000000 ffffff|down c0c0c0 808080 000000 ffffff|init 1,1,193,92|margins 00000000|set 1:11,8,149,47|null0 1,1,193,92|set 1:11,8,149,47|np 1:6,4,119,30|small 1:6,4,119,30|wide 1:-4,-5,499,398|margin 0,-5,493,398|again 1:11,8,149,47|null 5,1,187,92
multi.both.12.system=client 194,6|line 16|style 50800044|across c0c0c0 808080 000000 ffffff|down c0c0c0 808080 000000 ffffff|init 0,0,0,0|margins 00000000|set 1:11,8,149,56|null0 11,8,149,56|set 1:11,8,149,56|np 1:6,4,119,36|small 1:6,4,119,36|wide 1:-4,-5,499,395|margin 0,-5,493,395|again 1:11,8,149,56|null 11,8,149,56
multi.both.12.gui=client 194,6|line 13|style 50800044|across c0c0c0 808080 000000 ffffff|down c0c0c0 808080 000000 ffffff|init 0,0,0,0|margins 00000000|set 1:11,8,149,47|null0 11,8,149,47|set 1:11,8,149,47|np 1:6,4,119,30|small 1:6,4,119,30|wide 1:-4,-5,499,398|margin 0,-5,493,398|again 1:11,8,149,47|null 11,8,149,47
multi.both.26.system=client 194,20|line 16|style 50800044|across c0c0c0 808080 000000 ffffff|down c0c0c0 808080 000000 ffffff|init 1,1,193,17|margins 00000000|set 1:11,8,149,56|null0 1,1,193,17|set 1:11,8,149,56|np 1:6,4,119,36|small 1:6,4,119,36|wide 1:-4,-5,499,395|margin 0,-5,493,395|again 1:11,8,149,56|null 5,1,187,17
multi.both.26.gui=client 194,20|line 13|style 50800044|across c0c0c0 808080 000000 ffffff|down c0c0c0 808080 000000 ffffff|init 1,1,193,14|margins 00000000|set 1:11,8,149,47|null0 1,1,193,14|set 1:11,8,149,47|np 1:6,4,119,30|small 1:6,4,119,30|wide 1:-4,-5,499,398|margin 0,-5,493,398|again 1:11,8,149,47|null 5,1,187,14
single.plain.100.system=client 200,100|line 16|style 50000080|across ffffff ffffff ffffff ffffff|down ffffff ffffff ffffff ffffff|init 0,0,200,16|margins 00000000|set 0:0,0,200,16|null0 0,0,200,16|set 0:0,0,200,16|np 0:0,0,200,16|small 0:0,0,200,16|wide 0:0,0,200,16|margin 4,0,194,16|again 0:4,0,194,16|null 4,0,194,16
single.plain.100.gui=client 200,100|line 13|style 50000080|across ffffff ffffff ffffff ffffff|down ffffff ffffff ffffff ffffff|init 0,0,200,13|margins 00000000|set 0:0,0,200,13|null0 0,0,200,13|set 0:0,0,200,13|np 0:0,0,200,13|small 0:0,0,200,13|wide 0:0,0,200,13|margin 4,0,194,13|again 0:4,0,194,13|null 4,0,194,13
single.plain.12.system=client 200,12|line 16|style 50000080|across ffffff ffffff ffffff 000000|down ffffff ffffff ffffff ffffff|init 0,0,200,12|margins 00000000|set 0:0,0,200,12|null0 0,0,200,12|set 0:0,0,200,12|np 0:0,0,200,12|small 0:0,0,200,12|wide 0:0,0,200,12|margin 4,0,194,12|again 0:4,0,194,12|null 4,0,194,12
single.plain.12.gui=client 200,12|line 13|style 50000080|across ffffff ffffff ffffff 000000|down ffffff ffffff ffffff ffffff|init 0,0,200,12|margins 00000000|set 0:0,0,200,12|null0 0,0,200,12|set 0:0,0,200,12|np 0:0,0,200,12|small 0:0,0,200,12|wide 0:0,0,200,12|margin 4,0,194,12|again 0:4,0,194,12|null 4,0,194,12
single.plain.26.system=client 200,26|line 16|style 50000080|across ffffff ffffff ffffff ffffff|down ffffff ffffff ffffff ffffff|init 0,0,200,16|margins 00000000|set 0:0,0,200,16|null0 0,0,200,16|set 0:0,0,200,16|np 0:0,0,200,16|small 0:0,0,200,16|wide 0:0,0,200,16|margin 4,0,194,16|again 0:4,0,194,16|null 4,0,194,16
single.plain.26.gui=client 200,26|line 13|style 50000080|across ffffff ffffff ffffff ffffff|down ffffff ffffff ffffff ffffff|init 0,0,200,13|margins 00000000|set 0:0,0,200,13|null0 0,0,200,13|set 0:0,0,200,13|np 0:0,0,200,13|small 0:0,0,200,13|wide 0:0,0,200,13|margin 4,0,194,13|again 0:4,0,194,13|null 4,0,194,13
single.border.100.system=client 200,100|line 16|style 50000080|across 000000 ffffff ffffff ffffff|down 000000 ffffff ffffff ffffff|init 2,2,198,18|margins 00000000|set 0:2,2,198,18|null0 2,2,198,18|set 0:2,2,198,18|np 0:2,2,198,18|small 0:2,2,198,18|wide 0:2,2,198,18|margin 6,2,192,18|again 0:6,2,192,18|null 6,2,192,18
single.border.100.gui=client 200,100|line 13|style 50000080|across 000000 ffffff ffffff ffffff|down 000000 ffffff ffffff ffffff|init 2,2,198,15|margins 00000000|set 0:2,2,198,15|null0 2,2,198,15|set 0:2,2,198,15|np 0:2,2,198,15|small 0:2,2,198,15|wide 0:2,2,198,15|margin 6,2,192,15|again 0:6,2,192,15|null 6,2,192,15
single.border.12.system=client 200,12|line 16|style 50000080|across 000000 ffffff ffffff ffffff|down 000000 ffffff ffffff ffffff|init 2,0,198,12|margins 00000000|set 0:2,0,198,12|null0 2,0,198,12|set 0:2,0,198,12|np 0:2,0,198,12|small 0:2,0,198,12|wide 0:2,0,198,12|margin 6,0,192,12|again 0:6,0,192,12|null 6,0,192,12
single.border.12.gui=client 200,12|line 13|style 50000080|across 000000 ffffff ffffff ffffff|down 000000 ffffff ffffff ffffff|init 2,0,198,12|margins 00000000|set 0:2,0,198,12|null0 2,0,198,12|set 0:2,0,198,12|np 0:2,0,198,12|small 0:2,0,198,12|wide 0:2,0,198,12|margin 6,0,192,12|again 0:6,0,192,12|null 6,0,192,12
single.border.26.system=client 200,26|line 16|style 50000080|across 000000 ffffff ffffff ffffff|down 000000 ffffff ffffff ffffff|init 2,2,198,18|margins 00000000|set 0:2,2,198,18|null0 2,2,198,18|set 0:2,2,198,18|np 0:2,2,198,18|small 0:2,2,198,18|wide 0:2,2,198,18|margin 6,2,192,18|again 0:6,2,192,18|null 6,2,192,18
single.border.26.gui=client 200,26|line 13|style 50000080|across 000000 ffffff ffffff ffffff|down 000000 ffffff ffffff ffffff|init 2,2,198,15|margins 00000000|set 0:2,2,198,15|null0 2,2,198,15|set 0:2,2,198,15|np 0:2,2,198,15|small 0:2,2,198,15|wide 0:2,2,198,15|margin 6,2,192,15|again 0:6,2,192,15|null 6,2,192,15
single.edge.100.system=client 196,96|line 16|style 50000080|across 808080 000000 ffffff ffffff|down 808080 000000 ffffff ffffff|init 1,1,195,17|margins 00000000|set 0:1,1,195,17|null0 1,1,195,17|set 0:1,1,195,17|np 0:1,1,195,17|small 0:1,1,195,17|wide 0:1,1,195,17|margin 5,1,189,17|again 0:5,1,189,17|null 5,1,189,17
single.edge.100.gui=client 196,96|line 13|style 50000080|across 808080 000000 ffffff ffffff|down 808080 000000 ffffff ffffff|init 1,1,195,14|margins 00000000|set 0:1,1,195,14|null0 1,1,195,14|set 0:1,1,195,14|np 0:1,1,195,14|small 0:1,1,195,14|wide 0:1,1,195,14|margin 5,1,189,14|again 0:5,1,189,14|null 5,1,189,14
single.edge.12.system=client 196,8|line 16|style 50000080|across 808080 000000 ffffff ffffff|down 808080 000000 ffffff ffffff|init 1,0,195,8|margins 00000000|set 0:1,0,195,8|null0 1,0,195,8|set 0:1,0,195,8|np 0:1,0,195,8|small 0:1,0,195,8|wide 0:1,0,195,8|margin 5,0,189,8|again 0:5,0,189,8|null 5,0,189,8
single.edge.12.gui=client 196,8|line 13|style 50000080|across 808080 000000 ffffff ffffff|down 808080 000000 ffffff ffffff|init 1,0,195,8|margins 00000000|set 0:1,0,195,8|null0 1,0,195,8|set 0:1,0,195,8|np 0:1,0,195,8|small 0:1,0,195,8|wide 0:1,0,195,8|margin 5,0,189,8|again 0:5,0,189,8|null 5,0,189,8
single.edge.26.system=client 196,22|line 16|style 50000080|across 808080 000000 ffffff ffffff|down 808080 000000 ffffff ffffff|init 1,1,195,17|margins 00000000|set 0:1,1,195,17|null0 1,1,195,17|set 0:1,1,195,17|np 0:1,1,195,17|small 0:1,1,195,17|wide 0:1,1,195,17|margin 5,1,189,17|again 0:5,1,189,17|null 5,1,189,17
single.edge.26.gui=client 196,22|line 13|style 50000080|across 808080 000000 ffffff ffffff|down 808080 000000 ffffff ffffff|init 1,1,195,14|margins 00000000|set 0:1,1,195,14|null0 1,1,195,14|set 0:1,1,195,14|np 0:1,1,195,14|small 0:1,1,195,14|wide 0:1,1,195,14|margin 5,1,189,14|again 0:5,1,189,14|null 5,1,189,14
single.both.100.system=client 194,94|line 16|style 50800080|across c0c0c0 808080 000000 ffffff|down c0c0c0 808080 000000 ffffff|init 1,1,193,17|margins 00000000|set 0:1,1,193,17|null0 1,1,193,17|set 0:1,1,193,17|np 0:1,1,193,17|small 0:1,1,193,17|wide 0:1,1,193,17|margin 5,1,187,17|again 0:5,1,187,17|null 5,1,187,17
single.both.100.gui=client 194,94|line 13|style 50800080|across c0c0c0 808080 000000 ffffff|down c0c0c0 808080 000000 ffffff|init 1,1,193,14|margins 00000000|set 0:1,1,193,14|null0 1,1,193,14|set 0:1,1,193,14|np 0:1,1,193,14|small 0:1,1,193,14|wide 0:1,1,193,14|margin 5,1,187,14|again 0:5,1,187,14|null 5,1,187,14
single.both.12.system=client 194,6|line 16|style 50800080|across c0c0c0 808080 000000 ffffff|down c0c0c0 808080 000000 ffffff|init 1,0,193,6|margins 00000000|set 0:1,0,193,6|null0 1,0,193,6|set 0:1,0,193,6|np 0:1,0,193,6|small 0:1,0,193,6|wide 0:1,0,193,6|margin 5,0,187,6|again 0:5,0,187,6|null 5,0,187,6
single.both.12.gui=client 194,6|line 13|style 50800080|across c0c0c0 808080 000000 ffffff|down c0c0c0 808080 000000 ffffff|init 1,0,193,6|margins 00000000|set 0:1,0,193,6|null0 1,0,193,6|set 0:1,0,193,6|np 0:1,0,193,6|small 0:1,0,193,6|wide 0:1,0,193,6|margin 5,0,187,6|again 0:5,0,187,6|null 5,0,187,6
single.both.26.system=client 194,20|line 16|style 50800080|across c0c0c0 808080 000000 ffffff|down c0c0c0 808080 000000 ffffff|init 1,1,193,17|margins 00000000|set 0:1,1,193,17|null0 1,1,193,17|set 0:1,1,193,17|np 0:1,1,193,17|small 0:1,1,193,17|wide 0:1,1,193,17|margin 5,1,187,17|again 0:5,1,187,17|null 5,1,187,17
single.both.26.gui=client 194,20|line 13|style 50800080|across c0c0c0 808080 000000 ffffff|down c0c0c0 808080 000000 ffffff|init 1,1,193,14|margins 00000000|set 0:1,1,193,14|null0 1,1,193,14|set 0:1,1,193,14|np 0:1,1,193,14|small 0:1,1,193,14|wide 0:1,1,193,14|margin 5,1,187,14|again 0:5,1,187,14|null 5,1,187,14
nullw=|init 2,2,238,114|set 1:32,22,98,38|null 2,2,238,114
nullh=|init 2,2,238,114|set 1:32,22,98,38|null 2,2,238,114
done
dpi=144
multi.plain.100.system=client 200,100|line 20|style 50000044|across ffffff ffffff ffffff ffffff|down ffffff ffffff ffffff ffffff|init 0,0,200,100|margins 00000000|set 1:10,7,150,47|null0 0,0,200,100|set 1:10,7,150,47|np 1:5,3,120,23|small 1:5,3,120,23|wide 1:-5,-6,500,394|margin -1,-6,494,394|again 1:10,7,150,47|null 4,0,194,100
multi.plain.100.gui=client 200,100|line 20|style 50000044|across ffffff ffffff ffffff ffffff|down ffffff ffffff ffffff ffffff|init 0,0,200,100|margins 00000000|set 1:10,7,150,47|null0 0,0,200,100|set 1:10,7,150,47|np 1:5,3,120,23|small 1:5,3,120,23|wide 1:-5,-6,500,394|margin -1,-6,494,394|again 1:10,7,150,47|null 4,0,194,100
multi.plain.12.system=client 200,12|line 20|style 50000044|across ffffff ffffff ffffff ffffff|down ffffff ffffff ffffff ffffff|init 0,0,0,0|margins 00000000|set 1:10,7,150,47|null0 10,7,150,47|set 1:10,7,150,47|np 1:5,3,120,23|small 1:5,3,120,23|wide 1:-5,-6,500,394|margin -1,-6,494,394|again 1:10,7,150,47|null 10,7,150,47
multi.plain.12.gui=client 200,12|line 20|style 50000044|across ffffff ffffff ffffff ffffff|down ffffff ffffff ffffff ffffff|init 0,0,0,0|margins 00000000|set 1:10,7,150,47|null0 10,7,150,47|set 1:10,7,150,47|np 1:5,3,120,23|small 1:5,3,120,23|wide 1:-5,-6,500,394|margin -1,-6,494,394|again 1:10,7,150,47|null 10,7,150,47
multi.plain.26.system=client 200,26|line 20|style 50000044|across ffffff ffffff ffffff ffffff|down ffffff ffffff ffffff ffffff|init 0,0,200,20|margins 00000000|set 1:10,7,150,47|null0 0,0,200,20|set 1:10,7,150,47|np 1:5,3,120,23|small 1:5,3,120,23|wide 1:-5,-6,500,394|margin -1,-6,494,394|again 1:10,7,150,47|null 4,0,194,20
multi.plain.26.gui=client 200,26|line 20|style 50000044|across ffffff ffffff ffffff ffffff|down ffffff ffffff ffffff ffffff|init 0,0,200,20|margins 00000000|set 1:10,7,150,47|null0 0,0,200,20|set 1:10,7,150,47|np 1:5,3,120,23|small 1:5,3,120,23|wide 1:-5,-6,500,394|margin -1,-6,494,394|again 1:10,7,150,47|null 4,0,194,20
multi.border.100.system=client 200,100|line 20|style 50000044|across 000000 ffffff ffffff ffffff|down 000000 ffffff ffffff ffffff|init 2,2,198,82|margins 00000000|set 1:12,9,148,49|null0 2,2,198,82|set 1:12,9,148,49|np 1:7,5,118,25|small 1:7,5,118,25|wide 1:-3,-4,498,396|margin 1,-4,492,396|again 1:12,9,148,49|null 6,2,192,82
multi.border.100.gui=client 200,100|line 20|style 50000044|across 000000 ffffff ffffff ffffff|down 000000 ffffff ffffff ffffff|init 2,2,198,82|margins 00000000|set 1:12,9,148,49|null0 2,2,198,82|set 1:12,9,148,49|np 1:7,5,118,25|small 1:7,5,118,25|wide 1:-3,-4,498,396|margin 1,-4,492,396|again 1:12,9,148,49|null 6,2,192,82
multi.border.12.system=client 200,12|line 20|style 50000044|across 000000 ffffff ffffff ffffff|down 000000 ffffff ffffff ffffff|init 0,0,0,0|margins 00000000|set 1:12,9,148,49|null0 12,9,148,49|set 1:12,9,148,49|np 1:7,5,118,25|small 1:7,5,118,25|wide 1:-3,-4,498,396|margin 1,-4,492,396|again 1:12,9,148,49|null 12,9,148,49
multi.border.12.gui=client 200,12|line 20|style 50000044|across 000000 ffffff ffffff ffffff|down 000000 ffffff ffffff ffffff|init 0,0,0,0|margins 00000000|set 1:12,9,148,49|null0 12,9,148,49|set 1:12,9,148,49|np 1:7,5,118,25|small 1:7,5,118,25|wide 1:-3,-4,498,396|margin 1,-4,492,396|again 1:12,9,148,49|null 12,9,148,49
multi.border.26.system=client 200,26|line 20|style 50000044|across 000000 ffffff ffffff ffffff|down 000000 ffffff ffffff ffffff|init 2,2,198,22|margins 00000000|set 1:12,9,148,49|null0 2,2,198,22|set 1:12,9,148,49|np 1:7,5,118,25|small 1:7,5,118,25|wide 1:-3,-4,498,396|margin 1,-4,492,396|again 1:12,9,148,49|null 6,2,192,22
multi.border.26.gui=client 200,26|line 20|style 50000044|across 000000 ffffff ffffff ffffff|down 000000 ffffff ffffff ffffff|init 2,2,198,22|margins 00000000|set 1:12,9,148,49|null0 2,2,198,22|set 1:12,9,148,49|np 1:7,5,118,25|small 1:7,5,118,25|wide 1:-3,-4,498,396|margin 1,-4,492,396|again 1:12,9,148,49|null 6,2,192,22
multi.edge.100.system=client 196,96|line 20|style 50000044|across 808080 000000 ffffff ffffff|down 808080 000000 ffffff ffffff|init 1,1,195,81|margins 00000000|set 1:11,8,149,48|null0 1,1,195,81|set 1:11,8,149,48|np 1:6,4,119,24|small 1:6,4,119,24|wide 1:-4,-5,499,395|margin 0,-5,493,395|again 1:11,8,149,48|null 5,1,189,81
multi.edge.100.gui=client 196,96|line 20|style 50000044|across 808080 000000 ffffff ffffff|down 808080 000000 ffffff ffffff|init 1,1,195,81|margins 00000000|set 1:11,8,149,48|null0 1,1,195,81|set 1:11,8,149,48|np 1:6,4,119,24|small 1:6,4,119,24|wide 1:-4,-5,499,395|margin 0,-5,493,395|again 1:11,8,149,48|null 5,1,189,81
multi.edge.12.system=client 196,8|line 20|style 50000044|across 808080 000000 ffffff ffffff|down 808080 000000 ffffff ffffff|init 0,0,0,0|margins 00000000|set 1:11,8,149,48|null0 11,8,149,48|set 1:11,8,149,48|np 1:6,4,119,24|small 1:6,4,119,24|wide 1:-4,-5,499,395|margin 0,-5,493,395|again 1:11,8,149,48|null 11,8,149,48
multi.edge.12.gui=client 196,8|line 20|style 50000044|across 808080 000000 ffffff ffffff|down 808080 000000 ffffff ffffff|init 0,0,0,0|margins 00000000|set 1:11,8,149,48|null0 11,8,149,48|set 1:11,8,149,48|np 1:6,4,119,24|small 1:6,4,119,24|wide 1:-4,-5,499,395|margin 0,-5,493,395|again 1:11,8,149,48|null 11,8,149,48
multi.edge.26.system=client 196,22|line 20|style 50000044|across 808080 000000 ffffff ffffff|down 808080 000000 ffffff ffffff|init 1,1,195,21|margins 00000000|set 1:11,8,149,48|null0 1,1,195,21|set 1:11,8,149,48|np 1:6,4,119,24|small 1:6,4,119,24|wide 1:-4,-5,499,395|margin 0,-5,493,395|again 1:11,8,149,48|null 5,1,189,21
multi.edge.26.gui=client 196,22|line 20|style 50000044|across 808080 000000 ffffff ffffff|down 808080 000000 ffffff ffffff|init 1,1,195,21|margins 00000000|set 1:11,8,149,48|null0 1,1,195,21|set 1:11,8,149,48|np 1:6,4,119,24|small 1:6,4,119,24|wide 1:-4,-5,499,395|margin 0,-5,493,395|again 1:11,8,149,48|null 5,1,189,21
multi.both.100.system=client 194,94|line 20|style 50800044|across c0c0c0 808080 000000 ffffff|down c0c0c0 808080 000000 ffffff|init 1,1,193,81|margins 00000000|set 1:11,8,149,48|null0 1,1,193,81|set 1:11,8,149,48|np 1:6,4,119,24|small 1:6,4,119,24|wide 1:-4,-5,499,395|margin 0,-5,493,395|again 1:11,8,149,48|null 5,1,187,81
multi.both.100.gui=client 194,94|line 20|style 50800044|across c0c0c0 808080 000000 ffffff|down c0c0c0 808080 000000 ffffff|init 1,1,193,81|margins 00000000|set 1:11,8,149,48|null0 1,1,193,81|set 1:11,8,149,48|np 1:6,4,119,24|small 1:6,4,119,24|wide 1:-4,-5,499,395|margin 0,-5,493,395|again 1:11,8,149,48|null 5,1,187,81
multi.both.12.system=client 194,6|line 20|style 50800044|across c0c0c0 808080 000000 ffffff|down c0c0c0 808080 000000 ffffff|init 0,0,0,0|margins 00000000|set 1:11,8,149,48|null0 11,8,149,48|set 1:11,8,149,48|np 1:6,4,119,24|small 1:6,4,119,24|wide 1:-4,-5,499,395|margin 0,-5,493,395|again 1:11,8,149,48|null 11,8,149,48
multi.both.12.gui=client 194,6|line 20|style 50800044|across c0c0c0 808080 000000 ffffff|down c0c0c0 808080 000000 ffffff|init 0,0,0,0|margins 00000000|set 1:11,8,149,48|null0 11,8,149,48|set 1:11,8,149,48|np 1:6,4,119,24|small 1:6,4,119,24|wide 1:-4,-5,499,395|margin 0,-5,493,395|again 1:11,8,149,48|null 11,8,149,48
multi.both.26.system=client 194,20|line 20|style 50800044|across c0c0c0 808080 000000 ffffff|down c0c0c0 808080 000000 ffffff|init 1,0,193,20|margins 00000000|set 1:11,8,149,48|null0 1,0,193,20|set 1:11,8,149,48|np 1:6,4,119,24|small 1:6,4,119,24|wide 1:-4,-5,499,395|margin 0,-5,493,395|again 1:11,8,149,48|null 5,0,187,20
multi.both.26.gui=client 194,20|line 20|style 50800044|across c0c0c0 808080 000000 ffffff|down c0c0c0 808080 000000 ffffff|init 1,0,193,20|margins 00000000|set 1:11,8,149,48|null0 1,0,193,20|set 1:11,8,149,48|np 1:6,4,119,24|small 1:6,4,119,24|wide 1:-4,-5,499,395|margin 0,-5,493,395|again 1:11,8,149,48|null 5,0,187,20
single.plain.100.system=client 200,100|line 20|style 50000080|across ffffff ffffff ffffff ffffff|down ffffff ffffff ffffff ffffff|init 0,0,200,20|margins 00000000|set 0:0,0,200,20|null0 0,0,200,20|set 0:0,0,200,20|np 0:0,0,200,20|small 0:0,0,200,20|wide 0:0,0,200,20|margin 4,0,194,20|again 0:4,0,194,20|null 4,0,194,20
single.plain.100.gui=client 200,100|line 20|style 50000080|across ffffff ffffff ffffff ffffff|down ffffff ffffff ffffff ffffff|init 0,0,200,20|margins 00000000|set 0:0,0,200,20|null0 0,0,200,20|set 0:0,0,200,20|np 0:0,0,200,20|small 0:0,0,200,20|wide 0:0,0,200,20|margin 4,0,194,20|again 0:4,0,194,20|null 4,0,194,20
single.plain.12.system=client 200,12|line 20|style 50000080|across ffffff ffffff ffffff ffffff|down ffffff ffffff ffffff ffffff|init 0,0,200,12|margins 00000000|set 0:0,0,200,12|null0 0,0,200,12|set 0:0,0,200,12|np 0:0,0,200,12|small 0:0,0,200,12|wide 0:0,0,200,12|margin 4,0,194,12|again 0:4,0,194,12|null 4,0,194,12
single.plain.12.gui=client 200,12|line 20|style 50000080|across ffffff ffffff ffffff ffffff|down ffffff ffffff ffffff ffffff|init 0,0,200,12|margins 00000000|set 0:0,0,200,12|null0 0,0,200,12|set 0:0,0,200,12|np 0:0,0,200,12|small 0:0,0,200,12|wide 0:0,0,200,12|margin 4,0,194,12|again 0:4,0,194,12|null 4,0,194,12
single.plain.26.system=client 200,26|line 20|style 50000080|across ffffff ffffff ffffff ffffff|down ffffff ffffff ffffff ffffff|init 0,0,200,20|margins 00000000|set 0:0,0,200,20|null0 0,0,200,20|set 0:0,0,200,20|np 0:0,0,200,20|small 0:0,0,200,20|wide 0:0,0,200,20|margin 4,0,194,20|again 0:4,0,194,20|null 4,0,194,20
single.plain.26.gui=client 200,26|line 20|style 50000080|across ffffff ffffff ffffff ffffff|down ffffff ffffff ffffff ffffff|init 0,0,200,20|margins 00000000|set 0:0,0,200,20|null0 0,0,200,20|set 0:0,0,200,20|np 0:0,0,200,20|small 0:0,0,200,20|wide 0:0,0,200,20|margin 4,0,194,20|again 0:4,0,194,20|null 4,0,194,20
single.border.100.system=client 200,100|line 20|style 50000080|across 000000 ffffff ffffff ffffff|down 000000 ffffff ffffff ffffff|init 2,2,198,22|margins 00000000|set 0:2,2,198,22|null0 2,2,198,22|set 0:2,2,198,22|np 0:2,2,198,22|small 0:2,2,198,22|wide 0:2,2,198,22|margin 6,2,192,22|again 0:6,2,192,22|null 6,2,192,22
single.border.100.gui=client 200,100|line 20|style 50000080|across 000000 ffffff ffffff ffffff|down 000000 ffffff ffffff ffffff|init 2,2,198,22|margins 00000000|set 0:2,2,198,22|null0 2,2,198,22|set 0:2,2,198,22|np 0:2,2,198,22|small 0:2,2,198,22|wide 0:2,2,198,22|margin 6,2,192,22|again 0:6,2,192,22|null 6,2,192,22
single.border.12.system=client 200,12|line 20|style 50000080|across 000000 ffffff ffffff ffffff|down 000000 ffffff ffffff ffffff|init 2,0,198,12|margins 00000000|set 0:2,0,198,12|null0 2,0,198,12|set 0:2,0,198,12|np 0:2,0,198,12|small 0:2,0,198,12|wide 0:2,0,198,12|margin 6,0,192,12|again 0:6,0,192,12|null 6,0,192,12
single.border.12.gui=client 200,12|line 20|style 50000080|across 000000 ffffff ffffff ffffff|down 000000 ffffff ffffff ffffff|init 2,0,198,12|margins 00000000|set 0:2,0,198,12|null0 2,0,198,12|set 0:2,0,198,12|np 0:2,0,198,12|small 0:2,0,198,12|wide 0:2,0,198,12|margin 6,0,192,12|again 0:6,0,192,12|null 6,0,192,12
single.border.26.system=client 200,26|line 20|style 50000080|across 000000 ffffff ffffff ffffff|down 000000 ffffff ffffff ffffff|init 2,2,198,22|margins 00000000|set 0:2,2,198,22|null0 2,2,198,22|set 0:2,2,198,22|np 0:2,2,198,22|small 0:2,2,198,22|wide 0:2,2,198,22|margin 6,2,192,22|again 0:6,2,192,22|null 6,2,192,22
single.border.26.gui=client 200,26|line 20|style 50000080|across 000000 ffffff ffffff ffffff|down 000000 ffffff ffffff ffffff|init 2,2,198,22|margins 00000000|set 0:2,2,198,22|null0 2,2,198,22|set 0:2,2,198,22|np 0:2,2,198,22|small 0:2,2,198,22|wide 0:2,2,198,22|margin 6,2,192,22|again 0:6,2,192,22|null 6,2,192,22
single.edge.100.system=client 196,96|line 20|style 50000080|across 808080 000000 ffffff ffffff|down 808080 000000 ffffff ffffff|init 1,1,195,21|margins 00000000|set 0:1,1,195,21|null0 1,1,195,21|set 0:1,1,195,21|np 0:1,1,195,21|small 0:1,1,195,21|wide 0:1,1,195,21|margin 5,1,189,21|again 0:5,1,189,21|null 5,1,189,21
single.edge.100.gui=client 196,96|line 20|style 50000080|across 808080 000000 ffffff ffffff|down 808080 000000 ffffff ffffff|init 1,1,195,21|margins 00000000|set 0:1,1,195,21|null0 1,1,195,21|set 0:1,1,195,21|np 0:1,1,195,21|small 0:1,1,195,21|wide 0:1,1,195,21|margin 5,1,189,21|again 0:5,1,189,21|null 5,1,189,21
single.edge.12.system=client 196,8|line 20|style 50000080|across 808080 000000 ffffff 000000|down 808080 000000 ffffff ffffff|init 1,0,195,8|margins 00000000|set 0:1,0,195,8|null0 1,0,195,8|set 0:1,0,195,8|np 0:1,0,195,8|small 0:1,0,195,8|wide 0:1,0,195,8|margin 5,0,189,8|again 0:5,0,189,8|null 5,0,189,8
single.edge.12.gui=client 196,8|line 20|style 50000080|across 808080 000000 ffffff 000000|down 808080 000000 ffffff ffffff|init 1,0,195,8|margins 00000000|set 0:1,0,195,8|null0 1,0,195,8|set 0:1,0,195,8|np 0:1,0,195,8|small 0:1,0,195,8|wide 0:1,0,195,8|margin 5,0,189,8|again 0:5,0,189,8|null 5,0,189,8
single.edge.26.system=client 196,22|line 20|style 50000080|across 808080 000000 ffffff ffffff|down 808080 000000 ffffff ffffff|init 1,1,195,21|margins 00000000|set 0:1,1,195,21|null0 1,1,195,21|set 0:1,1,195,21|np 0:1,1,195,21|small 0:1,1,195,21|wide 0:1,1,195,21|margin 5,1,189,21|again 0:5,1,189,21|null 5,1,189,21
single.edge.26.gui=client 196,22|line 20|style 50000080|across 808080 000000 ffffff ffffff|down 808080 000000 ffffff ffffff|init 1,1,195,21|margins 00000000|set 0:1,1,195,21|null0 1,1,195,21|set 0:1,1,195,21|np 0:1,1,195,21|small 0:1,1,195,21|wide 0:1,1,195,21|margin 5,1,189,21|again 0:5,1,189,21|null 5,1,189,21
single.both.100.system=client 194,94|line 20|style 50800080|across c0c0c0 808080 000000 ffffff|down c0c0c0 808080 000000 ffffff|init 1,1,193,21|margins 00000000|set 0:1,1,193,21|null0 1,1,193,21|set 0:1,1,193,21|np 0:1,1,193,21|small 0:1,1,193,21|wide 0:1,1,193,21|margin 5,1,187,21|again 0:5,1,187,21|null 5,1,187,21
single.both.100.gui=client 194,94|line 20|style 50800080|across c0c0c0 808080 000000 ffffff|down c0c0c0 808080 000000 ffffff|init 1,1,193,21|margins 00000000|set 0:1,1,193,21|null0 1,1,193,21|set 0:1,1,193,21|np 0:1,1,193,21|small 0:1,1,193,21|wide 0:1,1,193,21|margin 5,1,187,21|again 0:5,1,187,21|null 5,1,187,21
single.both.12.system=client 194,6|line 20|style 50800080|across c0c0c0 808080 000000 ffffff|down c0c0c0 808080 000000 ffffff|init 1,0,193,6|margins 00000000|set 0:1,0,193,6|null0 1,0,193,6|set 0:1,0,193,6|np 0:1,0,193,6|small 0:1,0,193,6|wide 0:1,0,193,6|margin 5,0,187,6|again 0:5,0,187,6|null 5,0,187,6
single.both.12.gui=client 194,6|line 20|style 50800080|across c0c0c0 808080 000000 ffffff|down c0c0c0 808080 000000 ffffff|init 1,0,193,6|margins 00000000|set 0:1,0,193,6|null0 1,0,193,6|set 0:1,0,193,6|np 0:1,0,193,6|small 0:1,0,193,6|wide 0:1,0,193,6|margin 5,0,187,6|again 0:5,0,187,6|null 5,0,187,6
single.both.26.system=client 194,20|line 20|style 50800080|across c0c0c0 808080 000000 ffffff|down c0c0c0 808080 000000 ffffff|init 1,0,193,20|margins 00000000|set 0:1,0,193,20|null0 1,0,193,20|set 0:1,0,193,20|np 0:1,0,193,20|small 0:1,0,193,20|wide 0:1,0,193,20|margin 5,0,187,20|again 0:5,0,187,20|null 5,0,187,20
single.both.26.gui=client 194,20|line 20|style 50800080|across c0c0c0 808080 000000 ffffff|down c0c0c0 808080 000000 ffffff|init 1,0,193,20|margins 00000000|set 0:1,0,193,20|null0 1,0,193,20|set 0:1,0,193,20|np 0:1,0,193,20|small 0:1,0,193,20|wide 0:1,0,193,20|margin 5,0,187,20|again 0:5,0,187,20|null 5,0,187,20
nullw=|init 2,2,238,102|set 1:32,22,98,42|null 2,2,238,102
nullh=|init 2,2,238,102|set 1:32,22,98,42|null 2,2,238,102
done
'''


def main():
    pristine = win98_c.use_pristine()
    out = neo98.output_directory('edit-rect')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = out / 'c'
    subprocess.run(['cp', '-a', '--reflink=auto', f'{pristine}/.', str(drive)], check=True)
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    if win98_c.journal(pristine).is_file():
        shutil.copy2(win98_c.journal(pristine), out / 'c.registry')
    # Built as for the real Windows under QEMU: no SSE, subsystem 4.0.
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/edit_rect_fixture.c'), '-ffreestanding',
                    '-fno-builtin', '-nostartfiles', '-nostdlib', '-Wl,-e,_mainCRTStartup', '-mwindows',
                    '-march=pentium', '-mno-sse', '-mno-mmx', '-Wl,--major-subsystem-version,4',
                    '-lkernel32', '-luser32', '-lgdi32', '-ladvapi32', '-o', str(drive / 'EDRECT.EXE')], check=True)
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='120',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(key, None)
    # The program measures at 96 and stores 144; under Windows it restarts
    # Windows, here it ends (NOREBOOT.TXT) and the second start measures at
    # 144.
    (drive / 'EDRECT').mkdir(exist_ok=True)
    (drive / 'EDRECT' / 'NOREBOOT.TXT').write_text('')
    for run in ('96', '144'):
        with (out / f'log-{run}.txt').open('wb') as log:
            subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\EDRECT.EXE',
                            '--quiet', '--system-tree', str(drive), '--drive-c', str(drive),
                            '--registry', str(out / 'c.registry'), '--crash-report-dir', str(out / 'reports')],
                           cwd=out, env=env, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL,
                           timeout=300)
    written = win98_c.path('C:\\EDRECT\\RESULT.TXT', drive)
    got = written.read_text(errors='replace').splitlines() if written else []
    (out / 'result.txt').write_text('\n'.join(got) + '\n')
    shutil.rmtree(drive, ignore_errors=True)
    # Not compared: the outer pixel of an EDIT with WS_BORDER and
    # WS_EX_CLIENTEDGE, the border DefWindowProc paints, c0c0c0 in Windows
    # and 808080 here (docs/FRAME-PAINT.md, "What is left").
    def frame(line):
        return line.replace('across c0c0c0 ', 'across ?????? ').replace('down c0c0c0 ', 'down ?????? ') \
            .replace('across 808080 808080 ', 'across ?????? 808080 ').replace('down 808080 808080 ', 'down ?????? 808080 ')
    got = [frame(line) for line in got]
    want = [frame(line) for line in EXPECTED.strip().splitlines()]
    checks = {'both sizes measured to their end': got.count('done') == 2}
    for i, line in enumerate(want):
        if line == 'done':
            continue
        have = got[i] if i < len(got) else None
        name = line.split('=', 1)[0] + (' at 144' if i > want.index('done') else '')
        checks[name if have == line else f'{name}\n      got      {have}\n      expected {line}'] = have == line
    checks[f'no more lines than in Windows ({len(got)} of {len(want)})'] = len(got) == len(want)
    for name, passed in checks.items():
        print('ok  ' if passed else 'FAIL', name, flush=True)
    if not all(checks.values()):
        print('    result:', out / 'result.txt', ' logs:', out)
    print(f'edit rect host: {sum(map(bool, checks.values()))} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    raise SystemExit(main())
