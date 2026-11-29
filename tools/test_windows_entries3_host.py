#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The third set of entries: what Windows 98 SE answers and Neo98 now does.

tools/windows_entries3_fixture.c (GAPS32.EXE) starts
tools/windows_entries3_win16_fixture.asm (GAPS16.EXE) twice, closes the boxes
it opens and writes one line per measurement; EXPECTED is the same pair in
Windows 98 SE under QEMU (29 November 2026, the second of two runs):

- LOCALE_FONTSIGNATURE (58h) of GetLocaleInfoA for the 99 locales of the
  registry, the 32 bytes of LOCALE.NLS, and TranslateCharsetInfo with
  TCI_SRCLOCALE, 32-bit (GDI32) and 16-bit (USER.831, MAINCP16): the
  character set, the code page and the locale's fsCsb (Neo98 had no
  signature and answered 0).
- The up-down control of COMCTL32 beside an edit: UDS_ALIGNRIGHT and
  UDS_ALIGNLEFT give the buddy 15 pixels less and put the up-down, 17 wide,
  over the 2 next to it; the UDM_ messages; its pixels (Neo98's own up-down,
  which the 16-bit COMMCTRL makes, refused the alignment styles).
- TOOLHELP's task, module and heap walks (MSINFO32's "16-bit Modules
  Loaded"), GlobalInfo, SystemHeapInfo and MemManInfo.
- GDI.175 EnumMetaFile with GDI.176 PlayMetaFileRecord, GDI.100 LineDDA,
  GDI.308 GetOutlineTextMetrics, GDI.412 IsDCCurrentPalette, GDI.493
  DeleteEnhMetaFile.
- SHELL.300 SHGetFileInfo, SHELL.263 SH16To32DriveIoctl and SHELL.264
  SH16To32Int2526, SHELL.400 SHFormatDrive (and SHELL32's, which thunks to
  it): the boxes Windows shows for C: and for a drive that is not there.
- KERNEL.700, GetHeapSpaces and GetCodeInfo.
- WM_DROPFILES of a 32-bit program to a 16-bit window: posted, sent, with
  wide names, outside the client area, in a fixed block; the 16-bit window
  gets a copy in a block of its own, the 32-bit handle is gone.

The lines of the session (tasks, modules, the global heap) are checked for
what they must hold, not compared. KNOWN lists where Neo98 is not Windows 98
SE, with the reason; the rows of the up-down's pixels where it overlaps its
buddy (left, horz, border) are printed, not compared: Windows paints the
up-down over the edit there, Neo98 in other cases the edit over the
up-down (docs/KNOWN-GAPS.md). Windows ran at 8 bits per pixel, where
COLOR_3DLIGHT is COLOR_3DFACE, so the pixels compare with l as '.'.

    build/analysis-venv/bin/python tools/test_windows_entries3_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    _missing = [_t for _t in ['nasm', 'i686-w64-mingw32-gcc'] if not _shutil.which(_t)]
    if _missing:  # this test builds its fixtures with them; docs/BUILDING.md
        print('SKIP: needs ' + ', '.join(_missing))
        _sys.exit(77)

import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import win16_fixture  # noqa: E402
import win98_c  # noqa: E402

EXPECTED = r'''
sig.count=99
sig 401=32/0:af60008048380010080000000000000840000000000000204000000000000820 tci=1/0,178,1256,00000000000000000000000000000000,0000004000000000
sig 402=32/0:0302008048380000000000000000000004000000000002000400000000000202 tci=1/0,204,1251,00000000000000000000000000000000,0000000400000000
sig 403=32/0:2f0000800838000000000000000000000100000000000040030000000000d4c5 tci=1/0,0,1252,00000000000000000000000000000000,0000000300000000
sig 404=32/0:a30000807878c938160000000000000000001000000000000000100000000000 tci=1/0,136,950,00000000000000000000000000000000,0010000000000000
sig 405=32/0:270000800838000000000000000000000200000000000004130000000000d4c5 tci=1/0,238,1250,00000000000000000000000000000000,0000001300000000
sig 406=32/0:2f0000800838000000000000000000000100000000000040130000000000d4c5 tci=1/0,0,1252,00000000000000000000000000000000,0000001300000000
sig 407=32/0:2f0000800838000000000000000000000100000000000040930000000000d4cd tci=1/0,0,1252,00000000000000000000000000000000,0000009300000000
sig 408=32/0:8b00008049380010000000000000000008000000000000100800000000000110 tci=1/0,161,1253,00000000000000000000000000000000,0000000800000000
sig 409=32/0:af000080cb38000000000000000000000100000000000080ff003f000000ffff tci=1/0,0,1252,00000000000000000000000000000000,003f00ff00000000
sig 40a=32/0:2f0000800838000000000000000000000100000000000040130000000000d4c5 tci=1/0,0,1252,00000000000000000000000000000000,0000001300000000
sig 40b=32/0:2f0000800838000000000000000000000100000000000040130000000000d4c5 tci=1/0,0,1252,00000000000000000000000000000000,0000001300000000
sig 40c=32/0:2f0000800838000000000000000000000100000000000040130000000000d4c5 tci=1/0,0,1252,00000000000000000000000000000000,0000001300000000
sig 40d=32/0:ab180080cb380010000000000000000820000000000020002000000000002000 tci=1/0,177,1255,00000000000000000000000000000000,0000002000000000
sig 40e=32/0:270000800838000000000000000000000200000000000004120000000000d4c5 tci=1/0,238,1250,00000000000000000000000000000000,0000001200000000
sig 40f=32/0:2f0000800838000000000000000000000100000000000040030000000000d4c5 tci=1/0,0,1252,00000000000000000000000000000000,0000000300000000
sig 410=32/0:2f0000800838000000000000000000000100000000000040130000000000d4c5 tci=1/0,0,1252,00000000000000000000000000000000,0000001300000000
sig 411=32/0:83020080f86cc738100000000000000000000200000000000000020000000000 tci=1/0,128,932,00000000000000000000000000000000,0002000000000000
sig 412=32/0:a7020080f97cd739100000000000000000000800000000000000080000000000 tci=1/0,129,949,00000000000000000000000000000000,0008000000000000
sig 413=32/0:2f0000800838000000000000000000000100000000000040130000000000d4c5 tci=1/0,0,1252,00000000000000000000000000000000,0000001300000000
sig 414=32/0:2f0000800838000000000000000000000100000000000040130000000000d4c5 tci=1/0,0,1252,00000000000000000000000000000000,0000001300000000
sig 415=32/0:270000800838000000000000000000000200000000000004120000000000d4c5 tci=1/0,238,1250,00000000000000000000000000000000,0000001200000000
sig 416=32/0:2f0000800838000000000000000000000100000000000040130000000000d4c5 tci=1/0,0,1252,00000000000000000000000000000000,0000001300000000
sig 418=32/0:270000800838000000000000000000000200000000000004120000000000d4c5 tci=1/0,238,1250,00000000000000000000000000000000,0000001200000000
sig 419=32/0:0302008048380000000000000000000004000000000002000400000000000202 tci=1/0,204,1251,00000000000000000000000000000000,0000000400000000
sig 41a=32/0:270000800838000000000000000000000200000000000004120000000000d4c5 tci=1/0,238,1250,00000000000000000000000000000000,0000001200000000
sig 41b=32/0:270000800838000000000000000000000200000000000004120000000000d4c5 tci=1/0,238,1250,00000000000000000000000000000000,0000001200000000
sig 41c=32/0:270000800838000000000000000000000200000000000004120000000000d4c5 tci=1/0,238,1250,00000000000000000000000000000000,0000001200000000
sig 41d=32/0:2f0000800838000000000000000000000100000000000040130000000000d4c5 tci=1/0,0,1252,00000000000000000000000000000000,0000001300000000
sig 41e=32/0:0300008100000010000000000000000000000100000000000000010000000000 tci=1/0,222,874,00000000000000000000000000000000,0001000000000000
sig 41f=32/0:2f0000800838001000000000000000001000000000000001120000000000d4c5 tci=1/0,162,1254,00000000000000000000000000000000,0000001200000000
sig 421=32/0:2f0000800838000000000000000000000100000000000040130000000000d4c5 tci=1/0,0,1252,00000000000000000000000000000000,0000001300000000
sig 422=32/0:0302008048380000000000000000000004000000000002000400000000000202 tci=1/0,204,1251,00000000000000000000000000000000,0000000400000000
sig 423=32/0:0302008048380000000000000000000004000000000002000400000000000202 tci=1/0,204,1251,00000000000000000000000000000000,0000000400000000
sig 424=32/0:270000800838000000000000000000000200000000000004120000000000d4c5 tci=1/0,238,1250,00000000000000000000000000000000,0000001200000000
sig 425=32/0:070000804838001000000000000000008000000000000008920000000000d4cd tci=1/0,186,1257,00000000000000000000000000000000,0000009200000000
sig 426=32/0:070000804838001000000000000000008000000000000008920000000000d4cd tci=1/0,186,1257,00000000000000000000000000000000,0000009200000000
sig 427=32/0:070000804838001000000000000000008000000000000008920000000000d4cd tci=1/0,186,1257,00000000000000000000000000000000,0000009200000000
sig 429=32/0:af60008048380010080000000000000840000000000000204000000000000820 tci=1/0,178,1256,00000000000000000000000000000000,0000004000000000
sig 42d=32/0:2f0000800838000000000000000000000100000000000040130000000000d4c5 tci=1/0,0,1252,00000000000000000000000000000000,0000001300000000
sig 42f=32/0:0302008048380000000000000000000004000000000002000400000000000202 tci=1/0,204,1251,00000000000000000000000000000000,0000000400000000
sig 436=32/0:2f0000800838000000000000000000000100000000000040ff003f000000ffff tci=1/0,0,1252,00000000000000000000000000000000,003f00ff00000000
sig 801=32/0:af60008048380010080000000000000840000000000000204000000000000820 tci=1/0,178,1256,00000000000000000000000000000000,0000004000000000
sig 804=32/0:af020080f86c4f18100000000000000000000400000000000000040000000000 tci=1/0,134,936,00000000000000000000000000000000,0004000000000000
sig 807=32/0:2f0000800838000000000000000000000100000000000040930000000000d4cd tci=1/0,0,1252,00000000000000000000000000000000,0000009300000000
sig 809=32/0:2f0000800838000000000000000000000100000000000040ff003f000000ffff tci=1/0,0,1252,00000000000000000000000000000000,003f00ff00000000
sig 80a=32/0:2f0000800838000000000000000000000100000000000040130000000000d4c5 tci=1/0,0,1252,00000000000000000000000000000000,0000001300000000
sig 80c=32/0:2f0000800838000000000000000000000100000000000040130000000000d4c5 tci=1/0,0,1252,00000000000000000000000000000000,0000001300000000
sig 810=32/0:2f0000800838000000000000000000000100000000000040130000000000d4c5 tci=1/0,0,1252,00000000000000000000000000000000,0000001300000000
sig 813=32/0:2f0000800838000000000000000000000100000000000040130000000000d4c5 tci=1/0,0,1252,00000000000000000000000000000000,0000001300000000
sig 814=32/0:2f0000800838000000000000000000000100000000000040130000000000d4c5 tci=1/0,0,1252,00000000000000000000000000000000,0000001300000000
sig 816=32/0:2f0000800838000000000000000000000100000000000040130000000000d4c5 tci=1/0,0,1252,00000000000000000000000000000000,0000001300000000
sig c01=32/0:af60008048380010080000000000000840000000000000204000000000000820 tci=1/0,178,1256,00000000000000000000000000000000,0000004000000000
sig c04=32/0:af020080f86c4f18100000000000000000000400000000000000040000000000 tci=1/0,134,936,00000000000000000000000000000000,0004000000000000
sig c07=32/0:2f0000800838000000000000000000000100000000000040930000000000d4cd tci=1/0,0,1252,00000000000000000000000000000000,0000009300000000
sig c09=32/0:2f0000800838000000000000000000000100000000000040ff003f000000ffff tci=1/0,0,1252,00000000000000000000000000000000,003f00ff00000000
sig c0a=32/0:2f0000800838000000000000000000000100000000000040130000000000d4c5 tci=1/0,0,1252,00000000000000000000000000000000,0000001300000000
sig c0c=32/0:2f0000800838000000000000000000000100000000000040130000000000d4c5 tci=1/0,0,1252,00000000000000000000000000000000,0000001300000000
sig c1a=32/0:0302008048380000000000000000000004000000000002000400000000000202 tci=1/0,204,1251,00000000000000000000000000000000,0000000400000000
sig 1001=32/0:af60008048380010080000000000000840000000000000204000000000000820 tci=1/0,178,1256,00000000000000000000000000000000,0000004000000000
sig 1004=32/0:af020080f86c4f18100000000000000000000400000000000000040000000000 tci=1/0,134,936,00000000000000000000000000000000,0004000000000000
sig 1007=32/0:2f0000800838000000000000000000000100000000000040930000000000d4cd tci=1/0,0,1252,00000000000000000000000000000000,0000009300000000
sig 1009=32/0:2f0000800838000000000000000000000100000000000040ff003f000000ffff tci=1/0,0,1252,00000000000000000000000000000000,003f00ff00000000
sig 100a=32/0:2f0000800838000000000000000000000100000000000040130000000000d4c5 tci=1/0,0,1252,00000000000000000000000000000000,0000001300000000
sig 100c=32/0:2f0000800838000000000000000000000100000000000040130000000000d4c5 tci=1/0,0,1252,00000000000000000000000000000000,0000001300000000
sig 1401=32/0:af60008048380010080000000000000840000000000000204000000000000820 tci=1/0,178,1256,00000000000000000000000000000000,0000004000000000
sig 1407=32/0:2f0000800838000000000000000000000100000000000040930000000000d4cd tci=1/0,0,1252,00000000000000000000000000000000,0000009300000000
sig 1409=32/0:2f0000800838000000000000000000000100000000000040ff003f000000ffff tci=1/0,0,1252,00000000000000000000000000000000,003f00ff00000000
sig 140a=32/0:2f0000800838000000000000000000000100000000000040130000000000d4c5 tci=1/0,0,1252,00000000000000000000000000000000,0000001300000000
sig 140c=32/0:2f0000800838000000000000000000000100000000000040130000000000d4c5 tci=1/0,0,1252,00000000000000000000000000000000,0000001300000000
sig 1801=32/0:af60008048380010080000000000000840000000000000204000000000000820 tci=1/0,178,1256,00000000000000000000000000000000,0000004000000000
sig 1809=32/0:2f0000800838000000000000000000000100000000000040ff003f000000ffff tci=1/0,0,1252,00000000000000000000000000000000,003f00ff00000000
sig 180a=32/0:2f0000800838000000000000000000000100000000000040130000000000d4c5 tci=1/0,0,1252,00000000000000000000000000000000,0000001300000000
sig 1c01=32/0:af60008048380010080000000000000840000000000000204000000000000820 tci=1/0,178,1256,00000000000000000000000000000000,0000004000000000
sig 1c09=32/0:af000080cb38000000000000000000000100000000000080ff003f000000ffff tci=1/0,0,1252,00000000000000000000000000000000,003f00ff00000000
sig 1c0a=32/0:2f0000800838000000000000000000000100000000000040130000000000d4c5 tci=1/0,0,1252,00000000000000000000000000000000,0000001300000000
sig 2001=32/0:af60008048380010080000000000000840000000000000204000000000000820 tci=1/0,178,1256,00000000000000000000000000000000,0000004000000000
sig 2009=32/0:2f0000800838000000000000000000000100000000000040ff003f000000ffff tci=1/0,0,1252,00000000000000000000000000000000,003f00ff00000000
sig 200a=32/0:2f0000800838000000000000000000000100000000000040130000000000d4c5 tci=1/0,0,1252,00000000000000000000000000000000,0000001300000000
sig 2401=32/0:af60008048380010080000000000000840000000000000204000000000000820 tci=1/0,178,1256,00000000000000000000000000000000,0000004000000000
sig 2409=32/0:2f0000800838000000000000000000000100000000000040ff003f000000ffff tci=1/0,0,1252,00000000000000000000000000000000,003f00ff00000000
sig 240a=32/0:2f0000800838000000000000000000000100000000000040130000000000d4c5 tci=1/0,0,1252,00000000000000000000000000000000,0000001300000000
sig 2801=32/0:af60008048380010080000000000000840000000000000204000000000000820 tci=1/0,178,1256,00000000000000000000000000000000,0000004000000000
sig 280a=32/0:2f0000800838000000000000000000000100000000000040130000000000d4c5 tci=1/0,0,1252,00000000000000000000000000000000,0000001300000000
sig 2c01=32/0:af60008048380010080000000000000840000000000000204000000000000820 tci=1/0,178,1256,00000000000000000000000000000000,0000004000000000
sig 2c0a=32/0:2f0000800838000000000000000000000100000000000040130000000000d4c5 tci=1/0,0,1252,00000000000000000000000000000000,0000001300000000
sig 3001=32/0:af60008048380010080000000000000840000000000000204000000000000820 tci=1/0,178,1256,00000000000000000000000000000000,0000004000000000
sig 300a=32/0:2f0000800838000000000000000000000100000000000040130000000000d4c5 tci=1/0,0,1252,00000000000000000000000000000000,0000001300000000
sig 3401=32/0:af60008048380010080000000000000840000000000000204000000000000820 tci=1/0,178,1256,00000000000000000000000000000000,0000004000000000
sig 340a=32/0:2f0000800838000000000000000000000100000000000040130000000000d4c5 tci=1/0,0,1252,00000000000000000000000000000000,0000001300000000
sig 3801=32/0:af60008048380010080000000000000840000000000000204000000000000820 tci=1/0,178,1256,00000000000000000000000000000000,0000004000000000
sig 380a=32/0:2f0000800838000000000000000000000100000000000040130000000000d4c5 tci=1/0,0,1252,00000000000000000000000000000000,0000001300000000
sig 3c01=32/0:af60008048380010080000000000000840000000000000204000000000000820 tci=1/0,178,1256,00000000000000000000000000000000,0000004000000000
sig 3c0a=32/0:2f0000800838000000000000000000000100000000000040130000000000d4c5 tci=1/0,0,1252,00000000000000000000000000000000,0000001300000000
sig 4001=32/0:af60008048380010080000000000000840000000000000204000000000000820 tci=1/0,178,1256,00000000000000000000000000000000,0000004000000000
sig 400a=32/0:2f0000800838000000000000000000000100000000000040130000000000d4c5 tci=1/0,0,1252,00000000000000000000000000000000,0000001300000000
sig 440a=32/0:2f0000800838000000000000000000000100000000000040130000000000d4c5 tci=1/0,0,1252,00000000000000000000000000000000,0000001300000000
sig 480a=32/0:2f0000800838000000000000000000000100000000000040130000000000d4c5 tci=1/0,0,1252,00000000000000000000000000000000,0000001300000000
sig 4c0a=32/0:2f0000800838000000000000000000000100000000000040130000000000d4c5 tci=1/0,0,1252,00000000000000000000000000000000,0000001300000000
sig 500a=32/0:2f0000800838000000000000000000000100000000000040130000000000d4c5 tci=1/0,0,1252,00000000000000000000000000000000,0000001300000000
sig.size=32/0 small=0/122:af000080cbcc number=32/0 user=32/0:af000080cb38000000000000000000000100000000000080ff003f000000ffff
updown.right=edit:20,40,105,64,updown:103,40,120,64,style:50000036,buddy:1,text:"1,234",pos:4d2,up:4d3/"1,235"
updown.right.px0=ggggggggggggggggw
updown.right.px1=###############.w
updown.right.px2=..............#.w
updown.right.px3=.wwwwwwwwwwwwg#.w
updown.right.px4=.w...........g#.w
updown.right.px5=.w...........g#.w
updown.right.px6=.w....#......g#.w
updown.right.px7=.w...###.....g#.w
updown.right.px8=.w...........g#.w
updown.right.px9=.w...........g#.w
updown.right.px10=.ggggggggggggg#.w
updown.right.px11=###############.w
updown.right.px12=..............#.w
updown.right.px13=.wwwwwwwwwwwwg#.w
updown.right.px14=.w...........g#.w
updown.right.px15=.w...........g#.w
updown.right.px16=.w...###.....g#.w
updown.right.px17=.w....#......g#.w
updown.right.px18=.w...........g#.w
updown.right.px19=.w...........g#.w
updown.right.px20=.ggggggggggggg#.w
updown.right.px21=###############.w
updown.right.px22=................w
updown.right.px23=wwwwwwwwwwwwwwwww
updown.left=edit:35,40,120,64,updown:20,40,37,64,style:5000001a,buddy:1,text:"1,234",pos:4d2
updown.left.px0=ggggggggggggggggg
updown.left.px1=g################
updown.left.px2=g#..............#
updown.left.px3=g#.wwwwwwwwwwwwg#
updown.left.px4=g#.w...........g#
updown.left.px5=g#.w...........g#
updown.left.px6=g#.w....#......g#
updown.left.px7=g#.w...###.....g#
updown.left.px8=g#.w...........g#
updown.left.px9=g#.w...........g#
updown.left.px10=g#.ggggggggggggg#
updown.left.px11=g################
updown.left.px12=g#..............#
updown.left.px13=g#.wwwwwwwwwwwwg#
updown.left.px14=g#.w...........g#
updown.left.px15=g#.w...........g#
updown.left.px16=g#.w...###.....g#
updown.left.px17=g#.w....#......g#
updown.left.px18=g#.w...........g#
updown.left.px19=g#.w...........g#
updown.left.px20=g#.ggggggggggggg#
updown.left.px21=g################
updown.left.px22=g................
updown.left.px23=wwwwwwwwwwwwwwwww
updown.horz=edit:20,40,105,64,updown:103,40,120,64,style:50000054,buddy:1,text:"7",pos:104d2
updown.horz.px0=ggggggggggggggggw
updown.horz.px1=###############.w
updown.horz.px2=......#.......#.w
updown.horz.px3=.wwwwg#..wwwwg#.w
updown.horz.px4=.w...g#..w...g#.w
updown.horz.px5=.w...g#..w...g#.w
updown.horz.px6=.w...g#..w...g#.w
updown.horz.px7=.w...g#..w...g#.w
updown.horz.px8=.w...g#..w...g#.w
updown.horz.px9=.w...g#..w...g#.w
updown.horz.px10=.w...g#..w...g#.w
updown.horz.px11=.w.#.g#..w.#.g#.w
updown.horz.px12=.w...g#..w...g#.w
updown.horz.px13=.w...g#..w...g#.w
updown.horz.px14=.w...g#..w...g#.w
updown.horz.px15=.w...g#..w...g#.w
updown.horz.px16=.w...g#..w...g#.w
updown.horz.px17=.w...g#..w...g#.w
updown.horz.px18=.w...g#..w...g#.w
updown.horz.px19=.w...g#..w...g#.w
updown.horz.px20=.ggggg#..ggggg#.w
updown.horz.px21=#######.#######.w
updown.horz.px22=................w
updown.horz.px23=wwwwwwwwwwwwwwwww
updown.border=edit:20,40,105,64,updown:103,40,120,64,style:50000016,buddy:1,text:"1,234",pos:4d2
updown.border.px0=ggggggggggggggggw
updown.border.px1=###############.w
updown.border.px2=..............#.w
updown.border.px3=.wwwwwwwwwwwwg#.w
updown.border.px4=.w...........g#.w
updown.border.px5=.w...........g#.w
updown.border.px6=.w....#......g#.w
updown.border.px7=.w...###.....g#.w
updown.border.px8=.w...........g#.w
updown.border.px9=.w...........g#.w
updown.border.px10=.ggggggggggggg#.w
updown.border.px11=###############.w
updown.border.px12=..............#.w
updown.border.px13=.wwwwwwwwwwwwg#.w
updown.border.px14=.w...........g#.w
updown.border.px15=.w...........g#.w
updown.border.px16=.w...###.....g#.w
updown.border.px17=.w....#......g#.w
updown.border.px18=.w...........g#.w
updown.border.px19=.w...........g#.w
updown.border.px20=.ggggggggggggg#.w
updown.border.px21=###############.w
updown.border.px22=................w
updown.border.px23=wwwwwwwwwwwwwwwww
updown.plain=edit:20,40,105,64,updown:103,40,120,64,style:50000014,buddy:1,text:"7",pos:104d2
updown.none=edit:20,40,120,64,updown:150,5,166,35,style:50000012,buddy:1,text:"1,234",pos:4d2
updown.sized=edit:20,40,105,64,updown:103,40,120,64,style:50000016,buddy:1,text:"1,234",pos:4d2
updown.nothousands=edit:20,40,105,64,updown:103,40,120,64,style:50000096,buddy:1,text:"1234",pos:4d2
updown.later.setbuddy=0,edit:20,40,105,64,updown:103,40,120,64,style:50000006,buddy:1,text:"1,234",pos:4d2
updown.wrapleft=edit:35,40,120,64,updown:20,40,37,64,style:5000003b,buddy:1,text:"1,234",pos:4d2,up:4d3/"1,235"
udm range=640000,setrange=0,getrange=fff6000a,setpos=0,getpos=1000a,setbuddy=0,getbuddy=1,setaccel=1,getaccel=3,accel=4/20,setbase=a,getbase=10,badbase=0,setrange32=0,range32=-100000,100000,setpos32=a,getpos32=186a0/0,text="0x186A0",unicode=0,user0=0,user64=0,user73=0,user7f=0
updown.create=1,edit:20,40,105,64,updown:103,40,120,64,text:"7",range:2003f
win16.start=1
box=Format|Button:2:OK|Static:10:ÿ\x04\x7f|Static:65535:Windows cannot format this drive because it contains files in use by Windows.
box=Format|Button:2:OK|Static:10:ÿ\x04\x7f|Static:65535:This drive cannot be formatted.
box=Format - 3½ Floppy (A:)|Button:4610:Format type|Button:4611:Other options|Static:37:|msctls_progress:36:|Static:4616:Ca&pacity:|ComboBox:32:|Button:1:&Start|Button:2:&Close|Button:34:&Quick (erase)|Button:33:&Full|Button:35:Copy system files &only|Static:4617:&Label:|Edit:38:|Button:39:&No label|Button:41:&Display summary when finished|Button:40:Copy s&ystem files
win16.end=1
tasks= Systray Taskmon Welcome Gaps32 Explorer Spool32 Mstask Mprexe MSGSRV32 KERNEL32 GAPS16
module KERNEL,114,C:\WINDOWS\SYSTEM\KRNL386.EXE
module SYSTEM,99,C:\WINDOWS\SYSTEM\system.drv
module KEYBOARD,99,C:\WINDOWS\SYSTEM\keyboard.drv
module MOUSE,99,C:\WINDOWS\SYSTEM\mouse.drv
module DISPLAY,2,C:\WINDOWS\SYSTEM\cirrus.drv
module DIBENG,4,C:\WINDOWS\SYSTEM\DIBENG.DLL
module SOUND,1,C:\WINDOWS\SYSTEM\mmsound.drv
module COMM,99,C:\WINDOWS\SYSTEM\comm.drv
module GDI,103,C:\WINDOWS\SYSTEM\gdi.exe
module FONTS,1,C:\WINDOWS\fonts\vgasys.fon
module FIXFONTS,1,C:\WINDOWS\fonts\vgafix.fon
module OEMFONTS,1,C:\WINDOWS\fonts\vgaoem.fon
module USER,98,C:\WINDOWS\SYSTEM\user.exe
module DDEML,98,C:\WINDOWS\SYSTEM\DDEML.DLL
module MSPLUS,1,C:\WINDOWS\SYSTEM\COOL.DLL
module SERIFE,1,C:\WINDOWS\fonts\serife.fon
module SSERIFE,1,C:\WINDOWS\fonts\sserife.fon
module COURE,1,C:\WINDOWS\fonts\coure.fon
module SYMBOLE,1,C:\WINDOWS\fonts\symbole.fon
module SMALLE,1,C:\WINDOWS\fonts\smalle.fon
module MSGSRV32,1,C:\WINDOWS\SYSTEM\MSGSRV32.EXE
module MMSYSTEM,6,C:\WINDOWS\SYSTEM\mmsystem.dll
module POWER,1,C:\WINDOWS\SYSTEM\power.drv
module LZEXPAND,15,C:\WINDOWS\SYSBCKUP\LZEXPAND.DLL
module VER,5,C:\WINDOWS\SYSBCKUP\VER.DLL
module SHELL,24,C:\WINDOWS\SYSTEM\SHELL.DLL
module COMMCTRL,30,C:\WINDOWS\SYSTEM\COMMCTRL.DLL
module COMMDLG,1,C:\WINDOWS\SYSTEM\COMMDLG.DLL
module SYSTHUNK,9,C:\WINDOWS\SYSTEM\SYSTHUNK.DLL
module OLECLI,9,C:\WINDOWS\SYSTEM\OLECLI.DLL
module OLESVR,9,C:\WINDOWS\SYSTEM\OLESVR.DLL
module PIFMGR,1,C:\WINDOWS\SYSTEM\PIFMGR.DLL
module DOSAPP,1,C:\WINDOWS\fonts\dosapp.fon
module GAPS16,1,C:\GAPS16.EXE
module TOOLHELP,1,C:\WINDOWS\SYSTEM\TOOLHELP.DLL
modules=35
modfind=319,1,own=9783:TOOLHELP,none=0
global=1,first=9,count=581,types=3ff
gentry=1,block=1,type=1,owner=m
gentry.none=0
ginfo=1,items=1
sysheap=1,user=1,gdi=1,segments=1,1
memman=1,page=4096
charset 409=1:0000e40400000000000000000000000000000000ff003f0000000000
charset 419=1:cc00e304000000000000000000000000000000000400000000000000
charset 407=1:0000e404000000000000000000000000000000009300000000000000
charset 411=1:8000a403000000000000000000000000000000000000020000000000
charset 804=1:8600a803000000000000000000000000000000000000040000000000
charset 404=1:8800b603000000000000000000000000000000000000100000000000
charset 412=1:8100b503000000000000000000000000000000000000080000000000
charset 408=1:a100e504000000000000000000000000000000000800000000000000
charset 41f=1:a200e604000000000000000000000000000000001200000000000000
charset 40d=1:b100e704000000000000000000000000000000002000000000000000
charset 401=1:b200e804000000000000000000000000000000004000000000000000
charset 41e=1:de006a03000000000000000000000000000000000000010000000000
charset 415=1:ee00e204000000000000000000000000000000001200000000000000
charset 405=1:ee00e204000000000000000000000000000000001300000000000000
charset 425=1:ba00e904000000000000000000000000000000009200000000000000
meta=1,played=4910: 2fa:9:1@12345678 12d:4:1 41b:7:1 214:5:1 213:5:1 209:5:1
meta.record=09000000fa02000001000000ff0000002200
meta.pixels= ff ff ff ff ffffff ffffff
meta.stop=0: 2fa:9:1@0 12d:4:1
dda 1,1,6,3= 1,1 2,1 3,2 4,2 5,3
dda 5,5,2,2= 5,5 4,4 3,3
dda 3,3,3,3=
dda 0,0,0,4= 0,0 0,1 0,2 0,3
otm=182,1
otm.0=b600170013000400030001000900360090010000001fff1f20270000006000600001020b06040202020202044000000001000000000000080f00fcff03000a00
otm.64=0500f3ff15002900faff1200fcff010009000e000d00000003000e000d0000000a0001000500feff0100720078007e008600417269616c00417269616c005265
otm.128=67756c6172004d6f6e6f747970653a417269616c20526567756c61723a56657273696f6e20322e373620284d6963726f736f66742900
otm.system=0
palette=0,0
emf=0
shgfi.dir=1,icon=0,index=0,attr=e0000177,name=Windows,type=File Folder
shgfi.icon=8270a638,icon=1,index=53,attr=40000177,name=,type=
shgfi.exe=4004550,icon=0,index=0,attr=0,name=,type=
shgfi.usefile=1,icon=0,index=0,attr=0,name=,type=XYZ File
shgfi.nofile=0,icon=0,index=0,attr=0,name=,type=
shgfi.short=1,icon=0,index=0,attr=0,name=Windows,type=
ioctl 2,86f=1:10100380000000000008000000000000
ioctl 2,860=1:00050100080200000208200002000200
ioctl 2,866=1:00004cb8a5604e454f39382020202020
ioctl 19,86f=0:10000000000000000000000000000000
sector 2,0=94900000:eb58904d5357494e342e310002082000
sector 19,0=94900207:eeeeeeeeeeeeeeeeeeeeeeeeeeeeeeee
format 2=fffffffd
format 20=fffffffd
format 0=fffffffe
heapspaces=c550/ec0f,c804/f90f
taskqueue=1,priority=0,master=1
codeinfo=5:4b0cdc2d5651dc2dbe170500
k700=ffff,1235,2223
DONE16C
drop.start=1,window=1
drop32.post=1,size=0,flags=8000/6
drop32.send=0,size=0,flags=8000/6
drop32.wide=1,size=0,flags=8000/6
drop32.nc=1,size=0,flags=8000/6
drop32.fixed=1,size=0,flags=8000/6
drop.end=1
drop=1,size=96,flags=0,lock=1:1400000007000000090000000000000000000000433a5c50
drop.names=2: 32:C:\PROGRA~1\ACCESS~1\WORDPAD.EXE 19:C:\NO SUCH FILE.TXT,point=7,9,client=1
drop=1,size=96,flags=0,lock=1:140000000b0000000c0000000000000000000000433a5c50
drop.names=2: 32:C:\PROGRA~1\ACCESS~1\WORDPAD.EXE 19:C:\NO SUCH FILE.TXT,point=11,12,client=1
drop=1,size=160,flags=0,lock=1:140000000d0000000e000000000000000100000043003a00
drop.names=40: 1:C 1:: 3:C:\ 1:P,point=13,14,client=1
drop=1,size=96,flags=0,lock=1:14000000fdffffff050000000100000000000000433a5c50
drop.names=2: 32:C:\PROGRA~1\ACCESS~1\WORDPAD.EXE 19:C:\NO SUCH FILE.TXT,point=-3,5,client=0
drop=1,size=96,flags=0,lock=1:140000000f000000100000000000000000000000433a5c50
drop.names=2: 32:C:\PROGRA~1\ACCESS~1\WORDPAD.EXE 19:C:\NO SUCH FILE.TXT,point=15,16,client=1
DONE16C
otm32=280,1
otm32.0=1801000017000000130000000400000003000000010000000900000036000000900100000000000060000000600000001fff1f20000000270000ccf963020b06
otm32.64=04020202020204e04000000000000000010000000000000000000000000800000f000000fcffffff030000000a00000005000000f3ffffff1500000029000000
otm32.128=faffffff12000000fcffffff01000000090000000e0000000d00000000000000030000000e0000000d000000000000000a000000010000000500000001000000
otm32.192=feffffffd4000000da000000e0000000e8000000417269616c00417269616c00526567756c6172004d6f6e6f747970653a417269616c20526567756c61723a56
otm32.256=657273696f6e20322e373620284d6963726f736f66742900
meta32=1: 2fa:9:1:00000001000000ff00000022 12d:4:1:0000 41b:7:1:0028001e00020001 209:5:1:000000ff
shgfi32.usefile=1,type=XYZ File
box=Format|Button:2:OK|Static:10:ÿ\x04\x7f|Static:65535:Windows cannot format this drive because it contains files in use by Windows.
format32 2=fffffffd
DONE32
'''

# Where Neo98 is not Windows 98 SE: the line of Windows (normalized) and what
# Neo98 writes there, with the reason.
KNOWN = {
    'box=Format - 3\xbd Floppy (A:)|Button:4610:Format type|Button:4611:Other options|Static:37:|msctls_progress:36:|'
    'Static:4616:Ca&pacity:|ComboBox:32:|Button:1:&Start|Button:2:&Close|Button:34:&Quick (erase)|Button:33:&Full|'
    'Button:35:Copy system files &only|Static:4617:&Label:|Edit:38:|Button:39:&No label|'
    'Button:41:&Display summary when finished|Button:40:Copy s&ystem files':
        ('box=Format|Button:2:OK|Static:10:\xff\\x04\\x7f|Static:65535:This drive cannot be formatted.',
         'there is no floppy drive A: here; the Format dialog of a drive that can be formatted is not ported'),
    'format 0=fffffffe': ('format 0=fffffffd', 'no drive A: here'),
    'meta=1,played=*: 2fa:9:1@12345678 12d:4:1 41b:7:1 214:5:1 213:5:1 209:5:1':
        ('meta=1,played=*: 2fa:8:1@12345678 12d:4:1 41b:7:1 214:5:1 213:5:1 209:5:1',
         'GDI writes META_CREATEPENINDIRECT with a word more (9 words, the last 0022h)'),
    'meta.record=09000000fa02000001000000ff0000002200':
        ('meta.record=08000000fa02000001000000ff0000000400', 'the same pen record'),
    'meta.stop=0: 2fa:9:1@0 12d:4:1': ('meta.stop=0: 2fa:8:1@0 12d:4:1', 'the same pen record'),
    'meta32=1: 2fa:9:1:00000001000000ff00000022 12d:4:1:0000 41b:7:1:0028001e00020001 209:5:1:000000ff':
        ('meta32=1: 2fa:8:1:00000001000000ff0000 12d:4:1:0000 41b:7:1:0028001e00020001 209:5:1:000000ff',
         'the same pen record of GDI32'),
    'shgfi.usefile=1,icon=0,index=0,attr=0,name=,type=XYZ File':
        ('shgfi.usefile=1,icon=0,index=0,attr=0,name=,type=',
         "no shell runs here: SHELL32 loads the texts of an unregistered type when a view first runs, as the "
         "desktop does under Explorer (tools/test_shell_type_name_host.py)"),
    'shgfi32.usefile=1,type=XYZ File': ('shgfi32.usefile=1,type=', 'the same in SHELL32'),
    'ioctl 2,86f=1:10100380000000000008000000000000':
        ('ioctl 2,86f=1:10100380000000000000000000000000', 'a folder of the host has no partition to start at'),
    'ioctl 2,860=1:00050100080200000208200002000200':
        ('ioctl 2,860=0:00000000000000000000000000000000', 'the drives here have no block driver'),
    'ioctl 2,866=1:00004cb8a5604e454f39382020202020':
        ('ioctl 2,866=0:00000000000000000000000000000000', 'the drives here have no block driver'),
    'sector 2,0=0000:eb58904d5357494e342e310002082000':
        ('sector 2,0=0207:eeeeeeeeeeeeeeeeeeeeeeeeeeeeeeee', 'the drives here have no sectors'),
    'taskqueue=1,priority=0,master=1':
        ('taskqueue=0,priority=0,master=0', 'GetTaskQueue and GlobalMasterHandle answer 0 here (rank 2)'),
    'codeinfo=5:4b0cdc2d5651dc2dbe170500':
        ('codeinfo=0:000000000000000000000000', 'USER is of our side here and has no file segments'),
}

# The up-down rows where Windows paints the up-down over its buddy.
OVERLAP = ('updown.left.px', 'updown.horz.px', 'updown.border.px')
# Lines that describe the session: checked for what they must hold.
SESSION = ('tasks=', 'module ', 'modules=', 'global=', 'modfind=', 'heapspaces=')


def normal(line):
    """What of a line is compared: garbage bytes and handles masked, control
    characters spelled out (the icon of a message box is the text \\xff and
    its resource number)."""
    line = ''.join(c if 32 <= ord(c) != 127 else '\\x%02x' % ord(c) for c in line)
    m = re.match(r'(updown\.[a-z]+\.px\d+=)(.*)', line)
    if m:
        return m.group(1) + m.group(2).replace('l', '.')
    line = re.sub(r'^(meta=\d+,played=)\d+', r'\g<1>*', line)
    # The byte GDI.EXE leaves in otmFiller and the padding GDI32 leaves
    # behind the TEXTMETRIC and the PANOSE: what the stack held.
    m = re.match(r'(otm\.0=)(.*)', line)
    if m and len(m.group(2)) >= 68:
        line = m.group(1) + m.group(2)[:66] + '..' + m.group(2)[68:]
    m = re.match(r'(otm32\.0=)(.*)', line)
    if m and len(m.group(2)) >= 122:
        line = m.group(1) + m.group(2)[:114] + '........' + m.group(2)[122:]
    m = re.match(r'(otm32\.64=)(.*)', line)
    if m and len(m.group(2)) >= 16:
        line = m.group(1) + m.group(2)[:14] + '..' + m.group(2)[16:]
    # The system image list and a place in it.
    line = re.sub(r'^shgfi\.icon=[0-9a-f]+,icon=1,index=\d+', 'shgfi.icon=*,icon=1,index=*', line)
    # SH16To32Int2526 answers a word; DX is what the thunk left there.
    m = re.match(r'(sector \d+,[0-9a-f]+=)([0-9a-f]+):(.*)', line)
    if m:
        line = '%s%04x:%s' % (m.group(1), int(m.group(2), 16) & 0xffff, m.group(3))
    return line


def session_checks(lines):
    """The lines of the session: what Windows answers in any session."""
    get = lambda prefix: [line for line in lines if line.startswith(prefix)]
    tasks = (get('tasks=') or [''])[0].split()
    modules = [line[7:].split(',')[0] for line in get('module ')]
    global_line = (get('global=') or [''])[0]
    heap = re.match(r'heapspaces=([0-9a-f]+)/([0-9a-f]+),([0-9a-f]+)/([0-9a-f]+)', (get('heapspaces=') or [''])[0])
    m = re.match(r'modfind=(\d+),1,own=(\d+):', (get('modfind=') or [''])[0])
    return {
        'the task list holds the program, the process that started it and KERNEL32':
            {'GAPS16', 'Gaps32', 'KERNEL32'} <= set(tasks),
        'the module list starts with KERNEL and holds USER, GDI, the program and TOOLHELP':
            modules[:1] == ['KERNEL'] and {'USER', 'GDI', 'GAPS16', 'TOOLHELP'} <= set(modules),
        'modules= counts the module lines': get('modules=') == [f'modules={len(modules)}'],
        'ModuleFindName finds KERNEL, ModuleFindHandle the program': bool(m and int(m.group(1)) and int(m.group(2))),
        'the global heap walk has entries': bool(re.match(r'global=1,first=\d+,count=[1-9]\d*,', global_line)),
        "USER's and GDI's heaps have free bytes within their size":
            bool(heap) and all(0 < int(heap.group(i), 16) <= int(heap.group(i + 1), 16) for i in (1, 3)),
    }


def run(binary, out, pristine):
    drive = out / 'c'
    shutil.rmtree(drive, ignore_errors=True)
    subprocess.run(['cp', '-a', '--reflink=auto', f'{pristine}/.', str(drive)], check=True)
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    (drive / 'MEAS').mkdir(exist_ok=True)
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/windows_entries3_fixture.c'), '-ffreestanding',
                    '-fno-builtin', '-nostartfiles', '-nostdlib', '-Wl,-e,_mainCRTStartup', '-mwindows',
                    '-march=pentium', '-mno-sse', '-mno-mmx', '-Wl,--major-subsystem-version,4', '-lkernel32',
                    '-luser32', '-lgdi32', '-lcomctl32', '-lshell32', '-o', str(drive / 'MEAS/GAPS32.EXE')], check=True)
    win16_fixture.assemble(ROOT / 'tools/windows_entries3_win16_fixture.asm', out / 'GAPS16.EXE', 'GAPS16',
                           neo98.tool_environment(), modules=('KERNEL', 'USER', 'GDI', 'SHELL', 'TOOLHELP'),
                           stack=0x2000)
    shutil.copyfile(out / 'GAPS16.EXE', drive / 'GAPS16.EXE')
    # No shell runs here: the program need not wait for the taskbar.
    (drive / 'GAPS16.NOWAIT').write_bytes(b'')
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='240',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    for name in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(name, None)
    with (out / 'log.txt').open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\MEAS\\GAPS32.EXE', '--quiet',
                        '--system-tree', str(drive), '--drive-c', str(drive), '--registry', str(out / 'c.registry'),
                        '--crash-report-dir', str(out / 'reports')], cwd=out, env=env, stdout=log,
                       stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=400)
    written = win98_c.path('C:\\GAPS32.TXT', drive)
    got = written.read_bytes().decode('cp1252', errors='replace').replace('\r', '').splitlines() if written else []
    shutil.rmtree(drive, ignore_errors=True)
    return [line.replace('\ufffd', '?') for line in got]


def main():
    pristine = win98_c.use_pristine()
    if win98_c.kernel_version(pristine)[:2] != (4, 10):
        # The lines are those of Windows 98 SE; Windows 95 has other locales
        # and drops nothing of this through the same paths.
        print('SKIP: the lines are measured in Windows 98 SE')
        return 77
    out = neo98.output_directory('windows-entries3')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    got = run(binary, out, pristine)
    expected = EXPECTED.strip().splitlines()
    session = lambda line: line.startswith(SESSION)
    want = [line for line in expected if not session(line)]
    have = [line for line in got if not session(line)]
    failed = 0
    printed = 0
    for index, line in enumerate(want):
        mine = have[index] if index < len(have) else None
        target = normal(line)
        if line.startswith(OVERLAP):
            if mine is None or normal(mine) != target:
                printed += 1
            continue
        reason = KNOWN.get(target)
        okay = mine is not None and (normal(mine) == (reason[0] if reason else target))
        failed += not okay
        note = f' (not the same as Windows 98 SE: {reason[1]})' if reason else ''
        print(f"{'ok  ' if okay else 'FAIL'} {target[:150]}{note}")
        if not okay:
            print(f'     Neo98: {mine}')
    if len(have) != len(want):
        print(f'FAIL Neo98 wrote {len(have)} lines of the kind compared, Windows {len(want)}')
        failed += 1
    for name, yes in session_checks(got).items():
        print(f"{'ok  ' if yes else 'FAIL'} {name}")
        failed += not yes
    print(f'printed, not compared: {printed} rows of the up-down where it overlaps its buddy differ')
    if failed:
        print(f'windows entries 3: {failed} checks fail; log: {out / "log.txt"}')
        return 1
    print(f'windows entries 3: all {len(want)} lines as Windows 98 SE answers them ({len(KNOWN)} of them known '
          f'gaps) and {len(session_checks(got))} checks of the session')
    return 0


if __name__ == '__main__':
    sys.exit(main())
