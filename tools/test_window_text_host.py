#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The text messages of windows and controls, in their process and from another.

tools/window_text_fixture.c sends WM_SETTEXT to windows and controls of its
own and WM_GETTEXTLENGTH, WM_GETTEXT and WM_SETTEXT to those of a copy of
itself and to FindText's dialog there. EXPECTED is the same program in
Windows 98 SE under QEMU (29 November 2026): DefWindowProc, STATIC, BUTTON
and LISTBOX answer 0 to WM_SETTEXT, an EDIT and a combo box with an edit 1,
a drop-down list CB_ERR without a change; WM_GETTEXT from another process
reads what the control shows (the selection of a drop-down list), and
GetWindowText of another process's window the window's own text, which an
EDIT and a combo box do not change. KNOWN lists where Neo98 is not Windows
98 SE.

    build/analysis-venv/bin/python tools/test_window_text_host.py [--no-build]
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

EXPECTED = r'''
send top=0 static=0 button=0 listbox=0 edit=1 dropdownlist=-1 dropdown=1 simple=1
set top=1 static=1 dropdownlist=0
def=0
dropdownlist text=[one] sel=0
dropdown text=[D2]
simple text=[C2]
dropdownlist(ComboBox): len=4 get=4 [beta] after=0000 gwt=0 []
dropdownlist: set=-1 get=4 [beta] gwt=0 [] server=[beta] local=4,4
dropdownlist: later=4 [beta]
dropdownlist.missing(ComboBox): len=4 get=4 [beta] after=0000 gwt=0 []
dropdownlist.missing: set=-1 get=4 [beta] gwt=0 [] server=[beta] local=4,4
dropdownlist.missing: later=4 [beta]
dropdown(ComboBox): len=5 get=5 [typed] after=0000 gwt=0 []
dropdown: set=1 get=1 [2] gwt=0 [] server=[2] local=1,1
dropdown: later=1 [2]
simple(ComboBox): len=10 get=10 [simpletext] after=0000 gwt=0 []
simple: set=1 get=1 [3] gwt=0 [] server=[3] local=1,1
simple: later=1 [3]
edit(Edit): len=4 get=4 [edit] after=0000 gwt=4 [edit]
edit: set=1 get=1 [2] gwt=4 [edit] server=[2] local=1,1
edit: later=1 [2]
number(Edit): len=1 get=1 [5] after=0000 gwt=1 [5]
number: set=1 get=1 [3] gwt=1 [5] server=[3] local=1,1
number: later=1 [3]
static(Static): len=6 get=6 [static] after=0000 gwt=6 [static]
static: set=0 get=3 [st2] gwt=3 [st2] server=[st2] local=3,3
static: later=3 [st2]
button(Button): len=6 get=6 [button] after=0000 gwt=6 [button]
button: set=0 get=3 [bt2] gwt=3 [bt2] server=[bt2] local=3,3
button: later=3 [bt2]
listbox(ListBox): len=0 get=0 [] after=0000 gwt=0 []
listbox: set=0 get=3 [lb2] gwt=3 [lb2] server=[lb2] local=3,3
listbox: later=3 [lb2]
emptylist(ComboBox): len=0 get=0 [] after=0000 gwt=0 []
emptylist: set=-1 get=0 [] gwt=0 [] server=[] local=0,0
emptylist: later=0 []
multiline(Edit): len=11 get=11 [multi
line] after=0000 gwt=11 [multi
line]
multiline: set=1 get=2 [m2] gwt=11 [multi
line] server=[m2] local=2,2
multiline: later=2 [m2]
ownerdraw(ComboBox): len=5 get=5 [owner] after=0000 gwt=0 []
ownerdraw: set=-1 get=5 [owner] gwt=0 [] server=[owner] local=5,5
ownerdraw: later=5 [owner]
dropdown.edit(Edit): len=1 get=1 [2] after=0000 gwt=0 []
dropdown.edit: set=1 get=1 [4] gwt=0 [] server=[4] local=1,1
dropdown.edit: later=1 [4]
edit.changed(Edit): len=7 get=7 [changed] after=0000 gwt=7 [created]
edit.changed: set=1 get=1 [2] gwt=7 [created] server=[2] local=1,1
edit.changed: later=1 [2]
server(XTServer): len=8 get=8 [XTServer] after=0000 gwt=8 [XTServer]
server: set=0 get=9 [XTServer2] gwt=9 [XTServer2] server=[XTServer2] local=9,9
server: later=9 [XTServer2]
find=1
find.edt1(Edit): len=6 get=6 [findme] after=0000 gwt=0 []
find.edt1: set=1 get=1 [2] gwt=0 [] server=[2] local=1,1
find.edt1: later=1 [2]
find.buffer=6
find.title(#32770): len=4 get=4 [Find] after=0000 gwt=4 [Find]
printers need=0
MEASURE_DONE
'''

# A drop-down list keeps the item it shows as its window text in Neo98, so
# GetWindowText of another process reads that; Windows' combo box never
# changes its window text (docs/KNOWN-GAPS.md).
KNOWN = {
    'dropdownlist(ComboBox): len=4 get=4 [beta] after=0000 gwt=0 []':
        'dropdownlist(ComboBox): len=4 get=4 [beta] after=0000 gwt=4 [beta]',
    'dropdownlist: set=-1 get=4 [beta] gwt=0 [] server=[beta] local=4,4':
        'dropdownlist: set=-1 get=4 [beta] gwt=4 [beta] server=[beta] local=4,4',
    'dropdownlist.missing(ComboBox): len=4 get=4 [beta] after=0000 gwt=0 []':
        'dropdownlist.missing(ComboBox): len=4 get=4 [beta] after=0000 gwt=4 [beta]',
    'dropdownlist.missing: set=-1 get=4 [beta] gwt=0 [] server=[beta] local=4,4':
        'dropdownlist.missing: set=-1 get=4 [beta] gwt=4 [beta] server=[beta] local=4,4',
    'ownerdraw(ComboBox): len=5 get=5 [owner] after=0000 gwt=0 []':
        'ownerdraw(ComboBox): len=5 get=5 [owner] after=0000 gwt=5 [owner]',
    'ownerdraw: set=-1 get=5 [owner] gwt=0 [] server=[owner] local=5,5':
        'ownerdraw: set=-1 get=5 [owner] gwt=5 [owner] server=[owner] local=5,5',
}


def main():
    out = neo98.output_directory('window-text')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = plain_fixture.drive_for(out)
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/window_text_fixture.c'), '-ffreestanding',
                    '-fno-builtin', '-nostartfiles', '-nostdlib', '-Wl,-e,_mainCRTStartup', '-mwindows',
                    '-march=pentium', '-mno-sse', '-mno-mmx', '-Wl,--major-subsystem-version,4', '-lkernel32',
                    '-luser32', '-lcomdlg32', '-lwinspool', '-o', str(drive / 'WINTEXT.EXE')], check=True)
    got, log = plain_fixture.run(out, binary, drive, 'C:\\WINTEXT.EXE', 'C:\\WINTEXT.TXT', 120)
    shutil.rmtree(drive, ignore_errors=True)
    want = EXPECTED.strip().splitlines()
    failed = 0
    for index, line in enumerate(want):
        mine = got[index] if index < len(got) else None
        target = KNOWN.get(line, line)
        okay = mine == target
        failed += not okay
        note = ' (not the same as Windows 98 SE: the window text of a drop-down list)' if line in KNOWN else ''
        print(f"{'ok  ' if okay else 'FAIL'} {line}{note}")
        if not okay:
            print(f'     Neo98: {mine}')
    if len(got) != len(want):
        print(f'FAIL Neo98 wrote {len(got)} lines, Windows {len(want)}')
        failed += 1
    if failed:
        print(f'window text host: {failed} checks fail; log: {out / "log.txt"}')
        return 1
    print(f'window text host: all {len(want)} lines as Windows 98 SE answers them ({len(KNOWN)} of them known gaps)')
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
