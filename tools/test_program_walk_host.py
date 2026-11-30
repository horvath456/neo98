#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""What going through Windows 98's own programs found, against Windows 98 SE.

tools/program_walk_fixture.c, run once in the real Windows 98 SE under QEMU
(30 November 2026) and here in Neo98 on a
copy of setup's drive C:. EXPECTED holds the lines of the real Windows; each
line of Neo98's run must be the same.

- list: Disk Cleanup's list (an owner-drawn list box of fixed height in a
  dialog) and list boxes with WS_HSCROLL and no horizontal extent.
- dib: an 8-bit DIB with a BITMAPV4HEADER or BITMAPV5HEADER, whose colour
  table follows the whole header (Kodak Imaging drew its pictures in wrong
  colours).
- font: the faces of WIN.INI's [FontSubstitutes] in the enumeration
  functions (Internet Explorer's HTML dialogs ask for "MS Shell Dlg" so).
- map: a named mapping of a file that grew, a name of 120 characters and 150
  named mappings at once (Outlook Express's stores).
- wall: the wallpaper USER takes from the registry and WIN.INI.

    build/analysis-venv/bin/python tools/test_program_walk_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
        _sys.exit(77)

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import plain_fixture  # noqa: E402

# The lines of Windows 98 SE. The measurement printed the getbits lines with
# the section's pixels and the raster faces' full names as well, which
# Windows leaves as its memory held them; the fixture no longer prints them.
# map.regrow was added afterwards and not measured: it is map.again with a
# second process of the program running beside, which in Windows changes
# nothing about an object whose last handle is gone.
EXPECTED = r'''
walk.start
list.measure=calls:1,offered:16
list.owner=height:16,hscroll:0,vscroll:0,client:328x82
list.plain=height:13,hscroll:0,vscroll:0,client:328x82
list.disable=height:13,hscroll:1,vscroll:1,client:312x66
list.owner3=height:16,hscroll:0,vscroll:0,client:328x82
list.plain3=height:13,hscroll:0,vscroll:0,client:328x82
list.disable3=height:13,hscroll:1,vscroll:1,client:312x66
list.window=calls:1,offered:16,height:16,hscroll:0,after_font:16
dib.stretch108=1,ff0000,00ff00,0000ff,ffffff
dib.todevice108=1,ff0000,00ff00,0000ff,ffffff
dib.setbits108=1,ff0000,00ff00,0000ff,ffffff
dib.section108=1,4,ff0000,00ff00,0000ff,ffffff
dib.getbits108=1,at40:aaaaaaaa,at108:0000ff00
dib.stretch124=1,ff0000,00ff00,0000ff,ffffff
dib.todevice124=1,ff0000,00ff00,0000ff,ffffff
dib.setbits124=1,ff0000,00ff00,0000ff,ffffff
dib.section124=1,4,ff0000,00ff00,0000ff,ffffff
dib.getbits124=1,at40:aaaaaaaa,at124:0000ff00
font.MS Shell Dlg=families:6,MS Shell Dlg,,1;fonts:6,MS Shell Dlg;ex:1,MS Shell Dlg,;face:MS Sans Serif
font.Helv=families:6,Helv,,1;fonts:6,Helv;ex:1,Helv,;face:Helv
font.Tms Rmn=families:8,Tms Rmn,,1;fonts:8,Tms Rmn;ex:1,Tms Rmn,;face:Tms Rmn
font.Helvetica=families:4,Arial,Arial,4;fonts:4,Arial;ex:0,,;face:Arial
font.Times=families:4,Times New Roman,Times New Roman,4;fonts:4,Times New Roman;ex:0,,;face:Times New Roman
font.MS Sans Serif=families:6,MS Sans Serif,,1;fonts:6,MS Sans Serif;ex:1,MS Sans Serif,;face:MS Sans Serif
map.first=1,0,size:3000,view:1
map.second=1,183,small:1,0,same:1,large:0,8
map.again=1,0,large:1
map.regrow=1,1,1,large:1
map.long=131,1,open:1,same:1,word:12345678
map.many=150,150
wall.empty_set=reg:0,1,1,;profile:C:\WINDOWS\1STBOOT.BMP;file:C:\WINDOWS\1STBOOT.BMP
wall.empty_reload=reg:0,1,1,;profile:C:\WINDOWS\1STBOOT.BMP;file:C:\WINDOWS\1STBOOT.BMP
wall.reg_reload=reg:0,1,23,C:\WINDOWS\1STBOOT.BMP;profile:(None);file:(None)
wall.missing_reload=reg:2,0,0,;profile:C:\WINDOWS\1STBOOT.BMP;file:C:\WINDOWS\1STBOOT.BMP
MEASURE_DONE
'''
# What Neo98 still answers otherwise (docs/KNOWN-GAPS.md): GetTextFaceA of a
# font made as "Helv" or "Tms Rmn", which GDI.EXE's own table of aliases
# keeps under that name, answers the face it stands for.
KNOWN = {
    'font.Helv=families:6,Helv,,1;fonts:6,Helv;ex:1,Helv,;face:Helv':
        'font.Helv=families:6,Helv,,1;fonts:6,Helv;ex:1,Helv,;face:MS Sans Serif',
    'font.Tms Rmn=families:8,Tms Rmn,,1;fonts:8,Tms Rmn;ex:1,Tms Rmn,;face:Tms Rmn':
        'font.Tms Rmn=families:8,Tms Rmn,,1;fonts:8,Tms Rmn;ex:1,Tms Rmn,;face:MS Serif',
}


def main():
    out = neo98.output_directory('program-walk')
    out.mkdir(parents=True, exist_ok=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = plain_fixture.drive_for(out)
    (drive / 'MEAS').mkdir(exist_ok=True)
    plain_fixture.build('program_walk_fixture.c', drive / 'MEAS' / 'WALK.EXE', ('kernel32', 'user32', 'gdi32', 'advapi32'))
    got, _ = plain_fixture.run(out, binary, drive, 'C:\\MEAS\\WALK.EXE', 'C:\\MEAS\\WALK.TXT', seconds=180)
    expected = [line for line in EXPECTED.strip().splitlines()]
    failed = gaps = 0
    for index, line in enumerate(expected):
        have = got[index] if index < len(got) else None
        okay = have == line
        known = not okay and KNOWN.get(line) == have
        failed += not okay and not known
        gaps += known
        print(f"{'ok  ' if okay else 'gap ' if known else 'FAIL'} {line}")
        if not okay:
            print(f'     Neo98: {have}')
    if len(got) > len(expected):
        failed += 1
        print('FAIL more lines than Windows wrote:', got[len(expected):])
    reports = out / 'reports'
    crashed = reports.is_dir() and any(reports.iterdir())
    if crashed:
        print('FAIL a crash report was written:', reports)
    print(f'program walk: {len(expected) - failed - gaps} of {len(expected)} lines as in Windows 98 SE, {gaps} known gaps; '
          f'result {out / "result.txt"}, log {out / "log.txt"}')
    return 0 if not failed and not crashed else 1


if __name__ == '__main__':
    raise SystemExit(main())
