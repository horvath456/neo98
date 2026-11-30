#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Entries of the 16-bit GDI that Windows 95 added beside the 32-bit ones or
that USER.EXE and NetMeeting call: what Windows 98 SE answers and Neo98 does.

tools/gdi_entries_win16_fixture.asm writes one line per measurement;
EXPECTED is the same program in Windows 98 SE under QEMU (30 November 2026,
640 by 480 at 8 bits per pixel, run from tools/win16_fixture_chain.asm).
Before, each entry stopped the run ("Win16 gate GDI.71 has no native
provider yet"). Two lines are written as booleans where the program printed
a handle (ExtCreateRegion of a bad count, SaveVisRgn), and the LOGBRUSHes of
EnumObjects as their eight bytes (the program printed two more of its
stack). In Windows the program ended with a fault after its last line
("emf end", on the way back from that part, twice); Neo98 writes DONE16.

The visible region, the state and the hook of a context (GDI.73, 98, 102,
105, 129 to 131, 179, 180, 190 to 192) run only in Windows: Neo98 has no
entries for them (docs/KNOWN-GAPS.md); their lines are kept here as
measured. GAPS lists where Neo98 is not Windows 98 SE, with the reason.

    build/analysis-venv/bin/python tools/test_gdi_entries_win16_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    _missing = [_t for _t in ['nasm'] if not _shutil.which(_t)]
    if _missing:  # this test builds its fixture with them; docs/BUILDING.md
        print('SKIP: needs ' + ', '.join(_missing))
        _sys.exit(77)

import shutil
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import win16_measured_lines as lines  # noqa: E402
import win98_c  # noqa: E402

EXPECTED = r'''
enum pens=1,calls=80,00000000000000000000 00000000000080000000 00000000000000800000 
enum brushes=0,calls=100,0000000000000000 0000800000000000 0000008000000000 
enum stop=0,calls=1,00000000000000000000 
enum other=1,calls=0,
enum screen pens=80
cliprgn none=0
selectclip=2
cliprgn=1,same=0,box=2,1,2,30,20
metargn=2
after metargn clip=0,box=2,1,2,30,20
cleared clip=0,box=2,1,2,30,20
extentex=26,16,fit=4,dx=10,8,4,4,21845
extentex nomax=73,16,fit=11
extentex flag20=26,16
placement=73,16,glyphs=11,fit=11,out=Hello world
placement order=0,1,10,dx=10,8,8,caret=0,10,65
placement max=73,16,glyphs=11,fit=11
realizedefault memory=0
realizedefault screen=0
dibbrush=1,object=8,style=5,color=0,dib=1
dibbrush pixels=ffffffff,ffffffff,ffffffff,ffffffff
dibbrush null=0
path begin
path end=1
path count=3
path=3,0,0,14,3,14,c,types=55030206
path small=-1
region combine=3
regiondata size=80
regiondata=80,32,1,3,48,1,2,40,25
regiondata rects=1,2,30,15,1,15,40,20
regiondata small=80
extcreate=1,equal=1,box=3,1,2,40,25
extcreate bad=1
vis inquire=1,box=2,0,0,64,32
vis save=1
vis intersect=2
vis exclude=3
vis offset=3
vis box=3,3,4,21,13
vis fill row3=0,row6=14
vis restore=2
vis box=2,0,0,64,32
vis select=1
vis box=2,30,4,50,14
dcstate get=1
dcstate set=1
dchook get=0,0
dchook set=1
dchook get=da91,fe24,256f1410
hookflags 1=2
hookflags 2=1
dchook clear=0
emf create=1
emf polybezier=1
emf polybezierto=1
emf comment=1
emf close=1
emf header=88,type=1,size=108,bounds=2,3,25,40,bytes=272,records=7,handles=1,desc=9,88,palette=0
emf description=9,Neo|Pic||xxxxxxxxxxx
emf description size=9
emf bits size=272
emf bits=272
emf records=1,43,85,27,88,70,14,
emf palette=-1
emf palette count=-1
emf header=88,type=1,size=108,bounds=2,3,25,40,bytes=272,records=7,handles=1,desc=9,88,palette=0
emf header=88,type=1,size=108,bounds=2,3,25,40,bytes=272,records=7,handles=1,desc=9,88,palette=0
emf copy file=1
emf header=88,type=1,size=108,bounds=2,3,25,40,bytes=272,records=7,handles=1,desc=9,88,palette=0
emf get none=0
emf play=0
emf pixels=ffffffff,ffffffff,ffffffff
emf delete=1
emf delete again=0
emf end
'''

# The part of the visible region and the hook, which the fixture runs only
# where it starts from C:\MEAS.
VISIBLE = {line for line in EXPECTED.split('\n') if line.startswith(('vis ', 'dcstate ', 'dchook ', 'hookflags '))}

GAPS = {
    # EnumObjects enumerates the colours of the display device, also for a
    # memory context: 16 at 8 bits per pixel under QEMU (five pen styles
    # each). Neo98 enumerates those of the memory context's own bitmap (two
    # for a monochrome one) and none on a display deeper than 8 bits.
    'enum pens=1,calls=80,00000000000000000000 00000000000080000000 00000000000000800000 ': 'enum pens=1,calls=10,00000000000000000000 000000000000ffffff00 01000000000000000000 ',
    'enum brushes=0,calls=100,0000000000000000 0000800000000000 0000008000000000 ': 'enum brushes=1,calls=14,0000000000000000 0000ffffff000000 0200000000000500 ',
    'enum screen pens=80': 'enum screen pens=0',
    # A path begun with a MoveTo of GDI.20 inside it starts at the position
    # the context had at BeginPath in Windows (0,0); in Neo98 at the MoveTo.
    'path=3,0,0,14,3,14,c,types=55030206': 'path=3,2,3,14,3,14,c,types=55030206',
    # The 32-bit recorder of an enhanced metafile writes the MoveToEx a
    # PolyBezier does not need after it in Windows 98.
    'emf records=1,43,85,27,88,70,14,': 'emf records=1,43,27,85,88,70,14,',
    # PlayEnhMetaFileRecord outside an enumeration of the metafile fails in
    # Windows 98 and draws in Neo98; the pixels after it differ also because
    # the part of the visible region did not run.
    'emf play=0': 'emf play=1',
    'emf pixels=ffffffff,ffffffff,ffffffff': 'emf pixels=0,ffffff,ffffff',
}


def main():
    pristine = win98_c.use_pristine()
    out = neo98.output_directory('gdi-entries-win16')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    got = lines.run(binary, out, pristine, 'gdi_entries_win16_fixture.asm', 'GDIENT16.EXE',
                    ('KERNEL', 'USER', 'GDI'), 'GDIENT16.TXT')
    windows = EXPECTED.strip().splitlines()
    expected = lines.expected_lines(windows, extra={'emf end': ['DONE16']}, skipped=VISIBLE)
    failed = lines.compare(expected, got, GAPS)
    if failed:
        print(f'gdi entries win16: {failed} of {len(expected)} lines differ; logs in {out}')
        return 1
    print(f'gdi entries win16: all {len(expected)} lines as Windows 98 SE answers them '
          f'({len(GAPS)} of them the known gaps, {len(VISIBLE)} lines only in Windows)')
    return 0


if __name__ == '__main__':
    sys.exit(main())
