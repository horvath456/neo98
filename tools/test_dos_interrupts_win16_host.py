#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""DOS, the BIOS clock, MSCDEX and DPMI as a 16-bit Windows program sees them.

tools/dos_interrupts_win16_fixture.asm (INTS16.EXE) raises INT 21h, 1Ah, 2Fh
and 31h in protected mode case by case and writes one line each: the
registers the case names, the carry flag, and bytes of the buffer or the far
pointer it answered. EXPECTED holds the lines of Windows 98 SE under QEMU
(measured on 30 November 2026, docs/WIN16-INTERRUPTS.md). KNOWN lists where
Neo98 answers otherwise, with the reason; SESSION the lines whose values
belong to the machine (selectors, sizes of the disk, the clock), which are
checked to be there and not compared.

    build/analysis-venv/bin/python tools/test_dos_interrupts_win16_host.py [--no-build]
    build/analysis-venv/bin/python tools/test_dos_interrupts_win16_host.py --fixture FOLDER
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    _missing = [_t for _t in ['nasm'] if not _shutil.which(_t)]
    if _missing:  # this test builds its fixture with them; docs/BUILDING.md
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
import win16_fixture  # noqa: E402
import win98_c  # noqa: E402

# Each boot of the measurement started the program with C:\\INTS16.SKP, the
# cases it leaves out: the FCB calls that hung Windows 98 (a close, 10h, of
# a block Windows does not translate) and, for the later boots, everything
# before the first case named after ">". Neo98 runs the program the same
# way, once for each boot, on a fresh drive. The 29h lines say how far SI
# moved into the text instead of its offset.
HUNG = ('f10 f0f f14 f14r f21 f21r f22 f23 f24 f27 f27d f28 f28z f27e f10b f0fz f0fd l10 l11b l17 l11c l13 l11d '
        'f17 f17b f13 f13b')
RUNS = {
    'first': ('', r'''
v3000 ax=0A07 bx=FF00 cx=0000
v3001 ax=0A07 bx=0000 cx=0000
v3306 ax=3306 bx=0A07 dx=1000 cf=0
v3300 ax=3300 dx=FF00
v3302 ax=3302 dx=0000
v3305 ax=3305 dx=0003
v33ff ax=33FF dx=0000 cf=0
v3700 ax=3700 dx=002F
v3701 ax=3701 dx=002F
v3702 ax=3702 dx=00FF
v5400 ax=5400
v2e01 ax=2E01
v5400b ax=5401
v2e00 ax=2E00
v18 ax=1800 cf=0
v1d ax=1D00 cf=0
v1e ax=1E00 cf=0
v20 ax=2000 cf=0
v61 ax=6100 cf=0
v6b ax=6B00 cf=0
v6d ax=6D00 cf=0
v6e ax=6E00 cf=0
v6f ax=6F00 cf=0
v7000 ax=003A cf=0
v72 ax=7200 cf=1
v74 ax=7400 cf=0
v7f ax=7F00 cf=0
v80 ax=8000 cf=0
vea00 ax=EA00 bx=0000 cf=0
vff ax=FF00 cf=0
v19 ax=1902
v0e ax=0E1A
v0ez ax=0E1A
v19b ax=1902
v34 bx=0321 cf=0 :00
v52 bx=0026 cf=0 :1A
v6300 ax=6300 si=0D02 cf=0 :00000000
v6301 ax=6301 cf=0
v6302 ax=6302 dx=0000 cf=0
v6601 ax=6601 bx=01B5 dx=01B5 cf=0
v6602 ax=0001 cf=1
v6602x ax=0001 cf=1
v3800 ax=0001 bx=0001 cf=0 :000024000000002C002E002D003A000002006B0DC9002C00CCCCCCCCCCCCCCCCCCCC
v3801 ax=0001 bx=0000 cf=0
v6501 ax=01B5 cx=0029 cf=0 :0126000100B5010000240000
v6501s ax=01B5 cx=0008 cf=0 :0105000100B50100CCCC
v6502 ax=01B5 cx=0005 cf=0 :02
v6503 ax=0001 cx=0005 cf=1 :CC
v6504 ax=01B5 cx=0005 cf=0 :04
v6505 ax=01B5 cx=0005 cf=0 :05
v6506 ax=01B5 cx=0005 cf=0 :06
v6507 ax=01B5 cx=0005 cf=0 :07
v6502s ax=0001 cx=0004 cf=1 :CC
v6501c ax=0001 cx=0029 cf=1
v6520 ax=6541 dx=0041 cf=0
v6520u ax=658E dx=008E cf=0
v6521 ax=655A cx=0004 cf=0 :41428E5A00
v6522 ax=6500 cf=0 :4D4958454400
v6523y ax=0001 cf=0
v6523n ax=0000 cf=0
v6523x ax=0002 cf=0
v65a0 ax=0001 dx=0061 cf=1
v65a1 ax=0001 cf=1 :7181727300
v65a2 ax=0001 cf=1 :6E616D652E00
v65ff ax=0001 cf=1
v5800 ax=0000 cf=0
v5801 ax=5801 cf=0
v5801x ax=0001 cf=1
v5802 ax=5800 cf=0
v5803a ax=0001 cf=1
v5803b ax=0001 cf=1
v5803c ax=0001 cf=1
v5804 ax=0001 cf=1
v5e00 ax=0000 cx=0000 cf=0 :t               
v5f00 ax=0001 bx=0003 cf=1
v5f00d ax=0001 bx=0004 cf=1
v5f02 ax=0012 cf=1
v5f05 ax=0012 cf=1
v5f07 ax=5F07 cf=0
v5f30 ax=0001 cf=1
v4400 ax=80D3 dx=80D3 cf=0
v4400p ax=A0C0 dx=A0C0 cf=0
v4400x ax=0006 cf=1
v0b ax=0B00
v06 ax=0600 zf=1
v40c ax=0000 cf=0
v5d0a ax=5D22 cf=0
v59 ax=0000 bx=0000 cx=0400
v1b ax=1B40 cx=0200 :F8
v1c3 ax=1C40 cx=0200 :00
v1cz ax=1CFF
v1f ax=1FFF
v32c ax=32FF :9E0F
v32z ax=32FF
v36c ax=0040 cx=0200
v36z ax=FFFF
v7302 ax=7302 cf=0 :3D000202
v7302s ax=0018 cf=1 :CCCCCCCC
v7302z ax=000F cf=1
v7300 ax=0600 cx=0600 cf=0
v7303z ax=FFFF cf=1
v7303c ax=7303 cf=0 :2C000000
v7305z ax=0207 cf=1
v7305c ax=7305 cf=0 :tMSWIN4.1
v440d66 ax=440D cf=0 :tFAT32   
v440d66l :tNEO98      
v440d60 ax=0000 cf=0 :0005010008020000
v440d6f ax=0005 cf=1 :00CCCCCC
v440d71 ax=0001 dx=0E7B cf=1
v440d40z ax=000F cf=1
v4404 ax=0001 cf=1
v4408 ax=0001 cf=0
v4408z ax=000F cf=1
v4409 ax=0000 dx=0840 cf=0
v440e ax=0000 cf=0
v440f ax=0000 cf=0
v440fz ax=000F cf=1
v4411 ax=4411 cf=0
v4412 ax=0001 cf=1
v6900 ax=6900 cf=0 :tFAT32   
v6900l :tNEO98      
v6900w :CCCC
v6900z ax=000F cf=1
v71a0 ax=0200 bx=4006 cx=00FF dx=0104 cf=0 :tFAT32
v71a0z ax=000F cf=1
v710d ax=0D00 cf=0
v71aa ax=000F cf=1 :t........
v39 ax=3900 cf=0
v39b ax=0005 cf=1
v3b ax=0000 cf=0
v47 ax=0000 cf=0 :tI16
v60a ax=6000 cf=0 :tC:\I16\A.TXT
v60b ax=6000 cf=0 :tC:\WINDOWS\WIN.INI
v60c ax=6000 cf=0 :tC:\WINDOWS
v60d ax=0003 cf=1 :t
v60e ax=6000 cf=0 :tC:/CON
v60f ax=6000 cf=0 :tC:\I16\????????.???
v60g ax=6000 cf=0 :tC:\I16\ABCDEFGH.EXT
v60h ax=0003 cf=1 :t
v60i ax=6000 cf=0 :tC:\NODIR\X.TXT
v3c ax=0007 cf=0
v4400f ax=4400 dx=0042 cf=0
v40 ax=000A cf=0
v4400g ax=4400 dx=0002 cf=0
v4406 ax=4400 cf=0
v4407 ax=44FF cf=0
v440a ax=0000 dx=0002 cf=0
v440b ax=440B cf=0
v440c ax=0001 cf=1
v4410 ax=0001 cf=1
v4401a ax=0001 dx=0000 cf=1
v4401b ax=0001 dx=0100 cf=1
v4401c ax=0001 dx=0020 cf=1
v4400h ax=4400 dx=0002 cf=0
v45 ax=0008 cf=0
v4201 ax=000A dx=0000 cf=0
v46 ax=0006 cf=1
v4201b ax=0006 dx=0000 cf=1
v4202 ax=000A dx=0000 cf=0
v4200n ax=FFFA dx=FFFF cf=0
v4203 ax=0001 dx=0000 cf=1
v3e2 ax=0006 cf=1
v3e3 ax=3E00 cf=0
v3e4 ax=0006 cf=1
v46x ax=0006 cf=1
v45x ax=0006 cf=1
v5705 ax=5705 cf=0
v5704 ax=5704 cx=0000 dx=2822 cf=0
v5707 ax=5707 cf=0
v5706 ax=5706 cx=645C dx=279F si=0032 cf=0
v5701 ax=5701 cf=0
v5700 ax=5700 cx=5000 dx=2821 cf=0
v5702 ax=0001 cf=1
v5703 ax=0001 cf=1
v5708 ax=0001 cf=1
v5704x ax=0006 cf=1
v67 ax=0008 cf=1
v68 ax=6800 cf=0
v3e1 ax=3E00 cf=0
v6c1 ax=0007 cx=0001 cf=0
v6c2 ax=0007 cx=0002 cf=0
v6c3 ax=0007 cx=0003 cf=0
v6c4 ax=0002 cx=0000 cf=1
v6c5 ax=0050 cx=0000 cf=1
v6c6 ax=0007 cx=0001 cf=0
v6c7 ax=0001 cx=0000 cf=1
v6c8 ax=0007 cx=0001 cf=0
v6c9 ax=000C cx=0000 cf=1
v716c ax=0007 cx=0002 cf=0
v40l ax=0005 cf=0
v71a6 ax=71A6 cf=0 :20000000
v71a6s :0500000001000000
v71a6n :1E620000
v71a6x ax=7100 cf=1
v3e5 ax=3E00 cf=0
v7143_0 ax=0020 cx=0020 cf=0
v7143_2 ax=1000 dx=0000 cf=0
v7143_3 ax=4303 cf=0
v7143_4 ax=4304 cx=5000 di=2821 cf=0
v7143_5 ax=4305 cf=0
v7143_6 ax=4306 cx=0000 di=2822 cf=0
v7143_7 ax=4307 cf=0
v7143_8 ax=4308 cx=645C si=0032 di=279F cf=0
v7143_9 ax=0001 cf=1
v7143_1 ax=4301 cf=0
v7143_n ax=0002 cf=1
v714e ax=02DD cx=0000 cf=0 :tLong Name File.text
v714e_s :tLONGNA~1.TEX
v714e_a :20000000
v714e_z :0000000005000000
v714f ax=0012 cf=1
v71a1 ax=71A1 cf=0
v71a1b ax=0006 cf=1
v714ez ax=0002 cf=1
v714e0 ax=02DF cf=0 :20000000
v714e0t :00E854953654BF01
v71a1c ax=0006 cf=1
v1a ax=1A00
v4e ax=0000 cf=0 :tA.TXT
v4e_a :20
v4e_s :00000000
v4f ax=0012 cf=1
v60l ax=6000 cf=0 :tC:\I16\LONG NAM.TEX
v7160_0 ax=6000 cf=0 :tC:\I16\Long Name File.text
v7160_1 ax=6000 cf=0 :tC:\I16\LONGNA~1.TEX
v7160_2 ax=6000 cf=0 :tC:\I16\Long Name File.text
v7160_1n ax=0003 cf=1 :t
v7160_2n ax=0003 cf=1 :t
v7160_0r ax=6000 cf=0 :tC:\I16\long name file.text
v7160_3 ax=0001 cf=1
v71a8a ax=0005 cf=0 :tLONGNAMETEX
v71a8b ax=0005 cf=0 :tLONGNAME.TEX#
v71a8c ax=0006 cf=0 :tA_B_C.TXT....
v71a7_0 ax=71A7 bx=9C00 cx=2142 dx=2906 cf=0
v71a7_1 ax=71A7 cf=0 :00D8A8C3E253BF01
v71a7_2 ax=0001 cf=1
v71a9 ax=0001 cx=0000 cf=1
v7156 ax=5600 cf=0
v7156b ax=0002 cf=1
v7141 ax=4100 cf=0
v7141b ax=0002 cf=1
v7141w ax=0002 cf=1
v7139 ax=3900 cf=0
v713b ax=0000 cf=0
v7147 ax=0000 cf=0 :tI16\Long Folder
v4747 ax=0000 cf=0 :tI16\LONGFO~1
v713b2 ax=0000 cf=0
v713a ax=3A00 cf=0
v713ab ax=0003 cf=1
v71ff ax=7100 cf=1
f1a ax=1A00
f16 ax=16FF :0000000000000000
f15 ax=1501 :0000000000000000
f15r :00
f15b ax=1501 :0000000000000000
'''),
    'second': ('>v29a', r'''
v29a ax=2900 :0346494C4520202020545854
v29a.si=000B
v29b ax=2901 :003F3F3F3F3F3F3F3F443F43
v29b.si=0005
v29c ax=29FF :184120202020202020202020
v29c.si=0003
v29d ax=2900 :004142434445464748455854
v29d.si=0014
v29e ax=2900 :002020202020202020202020
v29e.si=0001
v29f ax=2900 :032020202020202020202020
v29f.si=0002
v29g ax=2900 :004120202020202020422020
v29g.si=0003
v29h ax=2900 :002020202020202020202020
v29h.si=0000
v29i ax=2900 :044142202020202020545854
v29i.si=0004
f39 ax=3900 cf=0
f3b ax=0000 cf=0
f3c ax=0007 cf=0
f1a ax=1A00
f16 ax=16FF :0000000000000000
f15 ax=1501 :0000000000000000
f15r :00
f15b ax=1501 :0000000000000000
f11 ax=1100 :t.A       TXT
f11s :00000000
f12 ax=12FF
v48 cf=0
block.low=0000
block.limit=00FF
v4a ax=4A00 cf=0
block.low=0000
block.limit=01FF
v4ax ax=0008 cf=1
v49 ax=0009 cf=1
v48big ax=0008 cf=1
v48big.bx=0001
v62 ax=6200
v51 ax=5100
v51.same=0000
v50 ax=5000 cf=0
v4d ax=001F cf=0
v35_00h cf=0
v35_00h.set=0001
v35_21h cf=0
v35_21h.set=0001
v35_1ah cf=0
v35_1ah.set=0001
v35_2fh cf=0
v35_2fh.set=0001
v35_31h cf=0
v35_31h.set=0001
v35_23h cf=0
v35_23h.set=0001
v35_24h cf=0
v35_24h.set=0001
v35_60h cf=0
v35_60h.set=0001
v2560 ax=2560 cf=0
v3560b cf=0
v3560.ours=0000
int60.called=0001
int60.ax=1235
v2560r ax=2560 cf=0
d0204 cf=0
d0205 ax=0205 cf=0
d0204b cf=0
d0204.ours=0000
int61.called=0001
d0205x ax=0205 cf=0
d0205r ax=0205 cf=0
c2c
c1a00 ax=0000
c1a00.near=0001
c1a01 ax=0100 cf=0
c1a00b
c1a01.near=0001
c1a02 cf=0
c1a02.dl=5100
c1a02.near=0001
c1a03 ax=0002 cf=0
c2a
c1a04 cf=0
c1a04.same=0001
c1a05 ax=0002 cf=0
c1a06 ax=0000 cf=0
c1a06b ax=0000 cf=1
c1a07 ax=0022 cf=0
c1a07b ax=0002 cf=0
c1a0a ax=0A00 cx=0000 cf=1
c1a0b ax=0B00 cf=1
c1a0e ax=0E00 cf=1
c1a80 ax=8000 cf=1
c1a55 ax=5500 cf=1
c1ab101 ax=0001 bx=0210 cx=0000 dx=4350 cf=0
c2b ax=2B00
c2bx ax=2BFF
c2by ax=2BFF
c2b2100 ax=2BFF
c2bfeb ax=2BFF
c2bb ax=2B00
c2a2
c2a2.same=0000
c2c2
c2d ax=2D00
c2dx ax=2DFF
c2dy ax=2DFF
c2dz ax=2DFF
c2dw ax=2DFF
c2dr ax=2D00
x1500 ax=15FF bx=0001 cx=0003
x150b2 ax=0000 bx=ADAD
x150bc ax=0001 bx=ADAD
x150c ax=150C bx=025F
x150d ax=150D cf=0 :CCCCCCCC
x1501 ax=1501 cf=0 :CCCCCCCCCC
x1502 ax=001E cf=1 :CCCCCCCC
x1502c ax=000F cf=1
x1505 ax=0015 cf=1
x150e ax=000F bx=0000 dx=0000 cf=1
x150f ax=000F bx=0000 cf=1
x15ff ax=0001 bx=0000 cf=1
x1600 ax=0A04
x1680 ax=1600
x1683 ax=1600 bx=0001
x1686 ax=0000
x1687 ax=1687 bx=0000 cx=0000 dx=0000 si=0000
x1688 ax=1688 cf=0
x168a ax=1600
x1605 ax=1605 cx=0000
x1611 ax=1611
x4a10 ax=4A10 bx=0000
x4a11 ax=4A11 bx=0000
x4a12 ax=4A12 bx=0000
x4300 ax=4300
x1100 ax=11FF
x0600 ax=0600
xb700 ax=B700
x1a00 ax=1A00
xad80 ax=AD80 bx=0000
x4b02 ax=4B02 bx=0000
d0000 cf=0
d0003 ax=0008 cf=0
d0001 ax=0001 cf=0
d0001b ax=0001 cf=0
d0000c cf=0
d0006c ax=0006 cx=0000 dx=0000 cf=0
d0006d cx=0000 dx=0000 cf=0
d0001c cf=0
d0001d cf=0
d0001e cf=0
d0001x ax=0001 cf=1
d0002 cf=0
d0006 ax=0006 cx=0000 dx=0400 cf=0
d0002.limit=FFFF
d0002b cf=0
d0002.same=0000
d0004 ax=0004 cf=0
d0005 ax=0005 cf=0
d000d ax=000D cf=0
d000df ax=0001 cf=0
d000d2 ax=000D cf=0
d000d2f ax=0001 cf=0
d000e ax=000E cf=1
d000f ax=000F cf=1
d0100 cf=1
d0100.low=0001
d0100.limit=0010
d0102 ax=0007 cf=1
d0102.limit=0014
d0102x ax=0102 cf=1
d0101 ax=0101 cf=1
d0101b ax=0101 cf=1
d0100big ax=0008 cf=1
d0200 cf=0
d0201 ax=0201 cf=0
d0200b cx=1234 dx=5678 cf=0
d0201r ax=0201 cf=0
d0200c cf=0
d0200c.set=0001
d0202 cf=0
d0203 ax=0203 cf=1
d0202b cf=0
d0202.ours=DEED
d0203r ax=0203 cf=1
d0203x ax=0203 cf=1
d0300v ax=0300 cf=0 :00FF00000000000000000000070A000002300000000000000000000000000000
d0300d ax=0300 cf=0 :0000000000000000000000000219000002300000000000000000000000000000
d0300k ax=0300 cf=0 :0000000000500000531300001300000002300000000000000000000000000000
d0300w ax=0300 cf=0 :000000000000000000000000040A000002300000000000000000000000000000
d0300e ax=0300 cf=0 :01000000D380000000000000D380000002300000000000000000000000000000
d0300s ax=0300 cf=0 :B7E400005FFF0000000200004000000002300000000000000000000000000000
d0300s3 ax=0300 cf=0 :B7E400005FFF0000000200004000000002300000000000000000000000000000
d0300c ax=0300 cf=0 :010000000000000003000000FF15000002300000000000000000000000000000
d0300x ax=0300 cf=0 :00000000000000000000000000EA000002300000000000000000000000000000
d0305 ax=0024 cf=0
d0306 cf=0
d0400 ax=005A bx=000D cx=0104 dx=0870 cf=0
d0401 ax=0401 cf=1
d0500 ax=0500 cf=0 :FFFFFFFF
d0501 cf=0
d0501.rw=0001
d0600 ax=0600 cf=0
d0601 ax=0601 cf=0
d0702 ax=0702 cf=0
d0703 ax=0703 cf=0
d0503 cf=0
d0503.rw=0001
d0502 ax=0502 cf=0
d0502b ax=0502 cf=1
d0501z ax=0501 cf=1
d0602 ax=0602 cf=1
d0603 ax=0603 cf=1
d0604 ax=0604 bx=0000 cx=1000 cf=0
d0800 cf=0
d0800.rom=0001
d0801 ax=0801 cf=1
d0800h cf=0
d0900=0901
d0902=0900
d0901=0900
d0902b=0901
d0a00 ax=0A00 cf=1
d0006w cf=0
d0b00 cf=0
d0b02 ax=0000 cf=0
d0b03 ax=0B03 cf=0
d0b01 ax=0B01 cf=0
d0b01b ax=0B01 cf=1
d0e00 ax=0035 cf=0
d0e01 ax=0E01 cf=0
d0e00b ax=0037 cf=0
d0e01r ax=0E01 cf=0
d0c00 ax=0C00 cf=1
d0d00 ax=0D00 cf=1
d0700 ax=0700 cf=0
d0504 ax=0504 cf=1
d0210 ax=0210 cf=1
dffff ax=FFFF cf=1
l1a ax=1A00
l11 ax=1100 :tNEO98      
l16 ax=16FF
'''),
    'third': ('>S_exec', r'''
v4b00z ax=0003 cf=1
v4b01z ax=0003 cf=1
v4b03z ax=0003 cf=1
v4b00 cf=0
v4b00.instance=0001
v4d2 ax=001F cf=0
v4b00.closed=0001
v02 ax=0207
v09 ax=0900
z41a ax=0003 cf=1
z41b ax=0003 cf=1
z41f ax=0003 cf=1
z41n ax=0003 cf=1
z3b ax=0000 cf=0
z3a ax=0003 cf=1
'''),
}

# Where Neo98 answers otherwise: Windows' line, Neo98's line and why.
CD = "QEMU's machine has a CD-ROM drive D: without a disc, the test's drive none"
KNOWN = {
    'v3800 ax=0001 bx=0001 cf=0 :000024000000002C002E002D003A000002006B0DC9002C00CCCCCCCCCCCCCCCCCCCC':
        ('v3800 ax=0001 bx=0001 cf=0 :000024000000002C002E002D003A00000200A00160002C00CCCCCCCCCCCCCCCCCCCC',
         "the far address of DOS's case map routine is where each keeps it"),
    'v5d0a ax=5D22 cf=0': ('v5d0a ax=5D0A cf=0', 'Windows reads the list from the real mode address the selector makes; '
                                                 'Neo98 leaves the error alone'),
    'v59 ax=0000 bx=0000 cx=0400': ('v59 ax=0006 bx=0704 cx=0100', 'what 5D0Ah set in Windows from memory not the program\'s'),
    'v1c3 ax=1C40 cx=0200 :00': ('v1c3 ax=1C40 cx=0200 :F8', "Windows' DS:BX of 1Ch for C: names a 0 byte, not the media byte"),
    'v32c ax=32FF :9E0F': ('v32c ax=32FF', 'refused alike; the registers Windows left are of no use'),
    'v7305c ax=7305 cf=0 :tMSWIN4.1': ('v7305c ax=0207 cf=1 :t........', 'the drives here have no sectors'),
    'v440d60 ax=0000 cf=0 :0005010008020000': ('v440d60 ax=0001 cf=1 :00CCCCCCCCCCCCCC', 'no geometry of a disk here'),
    'v440d6f ax=0005 cf=1 :00CCCCCC': ('v440d6f ax=440D cf=0 :00100380',
                                       'Windows refuses the call from protected mode; SYSDM reads the protected mode '
                                       'bit of every drive this way through the drive tools and Neo98 answers it'),
    'v71a8a ax=0005 cf=0 :tLONGNAMETEX': ('v71a8a ax=71A8 cf=0 :tLONGNAMETEX', 'AX of 71A8h is not understood'),
    'v71a8b ax=0005 cf=0 :tLONGNAME.TEX#': ('v71a8b ax=71A8 cf=0 :tLONGNAME.TEX.', 'AX, and a byte behind the name'),
    'v71a8c ax=0006 cf=0 :tA_B_C.TXT....': ('v71a8c ax=71A8 cf=0 :tA_B_C.TXT....', 'AX of 71A8h is not understood'),
    'v49 ax=0009 cf=1': ('v49 ax=4900 cf=0', 'Windows refused to free the block after a resize that failed; Neo98 frees it'),
    'x1500 ax=15FF bx=0001 cx=0003': ('x1500 ax=15FF bx=0000 cx=0000', CD),
    'x150bc ax=0001 bx=ADAD': ('x150bc ax=0000 bx=ADAD', CD),
    'x1502 ax=001E cf=1 :CCCCCCCC': ('x1502 ax=000F cf=1 :CCCCCCCC', CD),
    'x1505 ax=0015 cf=1': ('x1505 ax=000F cf=1', CD),
    'd0300c ax=0300 cf=0 :010000000000000003000000FF15000002300000000000000000000000000000':
        ('d0300c ax=0300 cf=0 :000000000000000000000000FF15000002300000000000000000000000000000', CD),
    'x168a ax=1600': ('x168a ax=168A', "the vendor entry \"MS-DOS\" (LDT selector) is not offered; KNOWN-GAPS.md"),
    'd000d ax=000D cf=0': ('d000d ax=000D cf=1', 'a descriptor of the program\'s choosing is refused; KNOWN-GAPS.md'),
    'd000df ax=0001 cf=0': (None, 'nothing to free'),
    'd000d2 ax=000D cf=0': ('d000d2 ax=000D cf=1', 'a descriptor of the program\'s choosing is refused; KNOWN-GAPS.md'),
    'd000d2f ax=0001 cf=0': (None, 'nothing to free'),
    'd0200c.set=0001': ('d0200c.set=0000', 'the interrupt table of real mode is empty here; KNOWN-GAPS.md'),
}

# Lines whose values belong to the machine (handles of searches, sizes of
# the disk, the clock, the exit code of an earlier program, the selectors
# of DOS's data and of the host's handlers): the name alone is compared.
SESSION = ('v6300', 'v440d71', 'v71a6n', 'v7143_2', 'v714e', 'v714e0', 'v4d', 'v4d2', 'c1a02.dl', 'd0202.ours',
           'd0300k', 'd0300s', 'd0300s3')


def build_fixture(out: Path) -> Path:
    out.mkdir(parents=True, exist_ok=True)
    return win16_fixture.assemble(ROOT / 'tools/dos_interrupts_win16_fixture.asm', out / 'INTS16.EXE', 'INTS16',
                                  neo98.tool_environment(), stack=0x2000)


def run(binary, out, pristine, program, skip):
    drive = out / 'c'
    shutil.rmtree(drive, ignore_errors=True)
    out.mkdir(parents=True, exist_ok=True)
    subprocess.run([*__import__('test_support').CLONE, f'{pristine}/.', str(drive)], check=True)
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    shutil.copyfile(program, drive / 'INTS16.EXE')
    (drive / 'INTS16.SKP').write_text((skip + ' ' + HUNG).strip() + '\r\n')
    # The measured program opened COM1 as well (handle 6; its files start at 7).
    (drive / 'INTS16.COM').write_bytes(b'')
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='150',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    for name in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT', 'NEO98_WIN16_REFUSED'):
        env.pop(name, None)
    with (out / 'log.txt').open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\INTS16.EXE', '--quiet',
                        '--system-tree', str(drive), '--drive-c', str(drive), '--registry', str(out / 'c.registry'),
                        '--crash-report-dir', str(out / 'reports')], cwd=out, env=env, stdout=log,
                       stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=300)
    written = win98_c.path('C:\\INTS16.TXT', drive)
    got = written.read_bytes().decode('cp1252', errors='replace').replace('\r', '').splitlines() if written else []
    shutil.rmtree(drive, ignore_errors=True)
    return got


def key(line):
    return line.split(' ', 1)[0].split('=', 1)[0]


def compare(expected, got):
    """The lines of one boot: (failed, checked)."""
    # A name can come more than once (the block's lines after 48h and 4Ah):
    # the n-th line of a name is compared with the n-th one.
    mine, seen = {}, {}
    for line in got:
        mine.setdefault(key(line), []).append(line)
    failed = 0
    for line in expected:
        name = key(line)
        index = seen[name] = seen.get(name, -1) + 1
        have = mine.get(name, [])[index] if index < len(mine.get(name, [])) else None
        if name in SESSION:
            okay = have is not None
            shown = f'{name} (of the machine)'
        elif line in KNOWN:
            want, reason = KNOWN[line]
            okay = have == want
            shown = f'{want} (Windows 98 SE: {line}; {reason})'
        else:
            okay = have == line
            shown = line
        print(f"{'ok  ' if okay else 'FAIL'} {shown}")
        if not okay:
            print(f'     Neo98: {have}')
        failed += not okay
    if not got or got[-1] != 'END':
        print('FAIL the program did not reach its end')
        failed += 1
    return failed


def main():
    if '--fixture' in sys.argv:
        print(build_fixture(Path(sys.argv[sys.argv.index('--fixture') + 1])))
        return 0
    pristine = win98_c.use_pristine()
    if win98_c.kernel_version(pristine)[:2] != (4, 10):
        print('SKIP: the lines are measured in Windows 98 SE')
        return 77
    out = neo98.output_directory('dos-interrupts-win16')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    program = build_fixture(out / 'fixture')
    failed = checked = 0
    for name, (skip, text) in RUNS.items():
        print(f'-- the {name} boot')
        expected = [line for line in text.strip().splitlines() if line]
        got = run(binary, out / name, pristine, program, skip)
        failed += compare(expected, got)
        checked += len(expected)
    if failed:
        print(f'dos interrupts: {failed} of {checked} lines differ; logs in {out}')
        return 1
    print(f'dos interrupts: all {checked} lines as Windows 98 SE answers them '
          f'({len(KNOWN)} known differences, {len(SESSION)} of the machine)')
    return 0


if __name__ == '__main__':
    sys.exit(main())
