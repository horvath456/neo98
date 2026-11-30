#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The old entries of the 16-bit COMMCTRL and the messages of its list and
tree views: what Windows 98 SE answers and Neo98 does.

tools/commctrl_win16_fixture.asm writes one line per measurement; EXPECTED
is the same program in Windows 98 SE under QEMU (30 November 2026, run from
tools/win16_fixture_chain.asm): CreateToolbar (COMMCTRL.7), DrawStatusText
(5) into a memory context, ShowHideMenuCtl (3), the drag list (13 to 15),
and the list and tree view messages, LVM_SORTITEMS and TVM_SORTCHILDRENCB
with a compare procedure of the program among them. Before, each stopped the
run ("Win16 COMMCTRL ordinal 7 is not ported yet", "Win16 COMMCTRL list
view message 100a is not ported yet"). GAPS lists where Neo98 is not
Windows 98 SE, with the reason.

    build/analysis-venv/bin/python tools/test_commctrl_win16_host.py [--no-build]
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
toolbar=1
toolbar class=ToolbarWindow
toolbar count=3
toolbar client=392,26
toolbar id=1
toolbar checked=0
toolbar enabled=65535
status 0 black=72 white=709 grey=107 light=1512 other=0
status 100 black=72 white=816 grey=0 light=1512 other=0
status 200 black=72 white=707 grey=109 light=1512 other=0
menuctl before visible=1
menuctl 201=0,checked=0,visible=1
menuctl 201=0,checked=0,visible=1
menuctl 999=0,checked=0,visible=1
menuctl 0=1,checked=0,visible=1
drag count=5
drag message=1
drag make=1
drag itemheight=16
drag item 5,165=0
drag item 5,197=2
drag item 5,157=-1
drag item 200,165=-1
drag item 5,230=4
drag before=98
drag insert 1=165
drag insert 3=165
drag insert none=98
list=1
list count=3
list callbackmask=0,set=1,2
list stringwidth=18
list stringwidth null=0
list position 0=1,21,2
list position 1=1,64,2
list position 2=1,107,2
list setposition=1
list position 0=1,21,2
list position 1=1,40,80
list position 2=1,107,2
list arrange=1
list position 0=1,21,2
list position 1=1,107,2
list position 2=1,64,2
list viewrect=1,0,0,300,200
list origin=1,0,0
list countperpage=3
list spacing=43,43
list spacing small=96,14
list sort=1,called=1,sort=1234,order=alpha,mid,zeta,
list update=1
list redraw=1
list scroll=1
list isearch=0,71
list dragimage=1,count=1,6,2
list setcount=0
list count=3
tree=1
tree count=4
tree sort=1,called=1,sort=5678,order=alpha,mid,zeta,
tree dragimage=0,count=0
tree isearch=0,71
DONE16
'''

GAPS = {
    # The toolbar of CreateToolbar (no sizes, the buttons of Windows 3.1) is
    # 26 pixels high in Windows 98, 24 in Neo98.
    'toolbar client=392,26': 'toolbar client=392,24',
    # LBItemFromPt: the list's client area is one pixel lower on the screen
    # in Neo98 (the frame of the top-level STATIC with a menu); the items
    # answered are the same.
    'drag item 5,165=0': 'drag item 5,166=0',
    'drag item 5,197=2': 'drag item 5,198=2',
    'drag item 5,157=-1': 'drag item 5,158=-1',
    'drag item 200,165=-1': 'drag item 200,166=-1',
    'drag item 5,230=4': 'drag item 5,231=4',
    # DrawInsert, counted on the screen: in Windows the Welcome box covered
    # part of the strip (98 pixels before the arrow), and its arrow has 67
    # pixels there, Neo98's 35.
    'drag before=98': 'drag before=0',
    'drag insert 1=165': 'drag insert 1=35',
    'drag insert 3=165': 'drag insert 3=35',
    'drag insert none=98': 'drag insert none=0',
    # The list view has one layout, the rows of a report; Windows lays out the
    # icon view of this list (LVS_ICON): positions, LVM_SETITEMPOSITION,
    # LVM_ARRANGE, the view rectangle, the origin, the count per page, the
    # spacing and the drag image of an item.
    'list position 0=1,21,2': 'list position 0=1,2,22',
    'list position 1=1,64,2': 'list position 1=1,2,40',
    'list position 2=1,107,2': 'list position 2=1,2,58',
    'list setposition=1': 'list setposition=0',
    'list position 0=1,21,2': 'list position 0=1,2,22',
    'list position 1=1,40,80': 'list position 1=1,2,40',
    'list position 2=1,107,2': 'list position 2=1,2,58',
    'list arrange=1': 'list arrange=0',
    'list position 0=1,21,2': 'list position 0=1,2,22',
    'list position 1=1,107,2': 'list position 1=1,2,40',
    'list position 2=1,64,2': 'list position 2=1,2,58',
    'list viewrect=1,0,0,300,200': 'list viewrect=1,0,22,2,76',
    'list origin=1,0,0': 'list origin=0,21845,21845',
    'list countperpage=3': 'list countperpage=9',
    'list spacing=43,43': 'list spacing=75,75',
    'list spacing small=96,14': 'list spacing small=2,18',
    'list dragimage=1,count=1,6,2': 'list dragimage=0,count=0,0,0',
}


def main():
    pristine = win98_c.use_pristine()
    out = neo98.output_directory('commctrl-win16')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    got = lines.run(binary, out, pristine, 'commctrl_win16_fixture.asm', 'CCTL16.EXE',
                    ('KERNEL', 'USER', 'GDI', 'COMMCTRL'), 'CCTL16.TXT')
    expected = lines.expected_lines(EXPECTED.strip().splitlines())
    failed = lines.compare(expected, got, GAPS)
    if failed:
        print(f'commctrl win16: {failed} of {len(expected)} lines differ; logs in {out}')
        return 1
    print(f'commctrl win16: all {len(expected)} lines as Windows 98 SE answers them ({len(GAPS)} of them the known gaps)')
    return 0


if __name__ == '__main__':
    sys.exit(main())
