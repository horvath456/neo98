#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The extended styles of dialogs and windows by the version of their module.

tools/dialog_edge_fixture.c makes the same dialogs and windows with its own
instance (a module for 4.0) and with that of DLGOLD.DLL
(tools/dialog_edge_old_dll.c, a library for 3.10). Windows 98 SE and 95
OSR2 under QEMU answer every line alike (EXPECTED):
- DS_CONTEXTHELP gives WS_EX_CONTEXTHELP only to a dialog of a module for
  4.0 (USER asks GetExpWinVer of the dialog's instance, not of the
  program). Neo98 asked the program's version: the Location box of Phone
  Dialer, a box of TAPIUI.DLL in a 16-bit program, lacked it.
- WS_EX_WINDOWEDGE: always with WS_EX_DLGMODALFRAME, never with
  WS_EX_STATICEDGE, for a sizing frame or a dialog frame, and for a caption
  only in a window of a module for 4.0; an overlapped window of a module
  for 4.0 gets it afterwards in any case. Neo98 gave it to every captioned
  window: Phone Dialer's window, an overlapped dialog of a program for 3.10,
  had it, and so had a pop-up with WS_EX_STATICEDGE.
- SetWindowLong(GWL_EXSTYLE) sets WS_EX_WINDOWEDGE by the same rule again.
- SetWindowLong(GWL_STYLE) does too, with the new style, before
  WM_STYLECHANGED (WM_STYLECHANGING still sees the old extended style): a
  pop-up that gets a caption (for 4.0), a sizing or a dialog frame gets the
  edge, an overlapped window that becomes a bare pop-up loses it (measured
  in Windows 98 SE). Neo98 left the extended style as it was.
- The WH_CBT hook sees the edge of the rule, before the overlapped window's.

    build/analysis-venv/bin/python tools/test_dialog_edge_host.py [--no-build]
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
import win98_c  # noqa: E402

# Windows 98 SE and Windows 95 OSR2 under QEMU, line for line; the lines of
# restyle (SetWindowLong(GWL_STYLE)) measured in Windows 98 SE.
EXPECTED = """
old=1
new.box=00010501
new.boxmenu=00010501
new.boxplain=00010500
new.main=00010100,app=00050100
new.overlapped=00000100,cbt=00000100
new.overlappedstatic=00020100,cbt=00020000
new.overlappedbare=00000100,cbt=00000000
new.popupcaption=00000100,cbt=00000100
new.popupcaptionstatic=00020000,cbt=00020000
new.popupframe=00000100,cbt=00000100
new.popupthick=00000100,cbt=00000100
new.popupborder=00000000,cbt=00000000
new.popupmodal=00000101,cbt=00000101
old.box=00010101
old.boxmenu=00010101
old.boxplain=00010000
old.main=00010000,app=00050000
old.overlapped=00000100,cbt=00000100
old.overlappedstatic=00020000,cbt=00020000
old.overlappedbare=00000000,cbt=00000000
old.popupcaption=00000000,cbt=00000000
old.popupcaptionstatic=00020000,cbt=00020000
old.popupframe=00000100,cbt=00000100
old.popupthick=00000100,cbt=00000100
old.popupborder=00000000,cbt=00000000
old.popupmodal=00000101,cbt=00000101
reset.new=00000100,00000100,00020000
reset.old=00000100,00000100,00020000
new.restyle.overlapped-popup=00000100,00000000,changing=00000100,changed=00000000
new.restyle.popup-caption=00000000,00000100,changing=00000000,changed=00000100
new.restyle.popup-thick=00000000,00000100,changing=00000000,changed=00000100
new.restyle.popup-frame=00000000,00000100,changing=00000000,changed=00000100
new.restyle.popup-border=00000000,00000000,changing=00000000,changed=00000000
new.restyle.caption-popup=00000100,00000000,changing=00000100,changed=00000000
new.restyle.thick-border=00000100,00000000,changing=00000100,changed=00000000
new.restyle.frame-caption=00000100,00000100,changing=00000100,changed=00000100
new.restyle.static-thick=00020000,00020000,changing=00020000,changed=00020000
new.restyle.modal-popup=00000101,00000101,changing=00000101,changed=00000101
new.restyle.overlapped-same=00000100,00000100,changing=00000100,changed=00000100
old.restyle.overlapped-popup=00000100,00000000,changing=-,changed=-
old.restyle.popup-caption=00000000,00000000,changing=-,changed=-
old.restyle.popup-thick=00000000,00000100,changing=-,changed=-
old.restyle.popup-frame=00000000,00000100,changing=-,changed=-
old.restyle.popup-border=00000000,00000000,changing=-,changed=-
old.restyle.caption-popup=00000000,00000000,changing=-,changed=-
old.restyle.thick-border=00000100,00000000,changing=-,changed=-
old.restyle.frame-caption=00000100,00000000,changing=-,changed=-
old.restyle.static-thick=00020000,00020000,changing=-,changed=-
old.restyle.modal-popup=00000101,00000101,changing=-,changed=-
old.restyle.overlapped-same=00000100,00000100,changing=-,changed=-
done
""".strip().splitlines()


def main():
    out = neo98.output_directory('dialog-edge')
    out.mkdir(parents=True, exist_ok=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = plain_fixture.drive_for(out)
    (drive / 'DLGEDGE').mkdir(exist_ok=True)
    plain_fixture.build('dialog_edge_old_dll.c', drive / 'DLGEDGE' / 'DLGOLD.DLL', ('kernel32',), (3, 10))
    plain_fixture.build('dialog_edge_fixture.c', drive / 'DLGEDGE' / 'DLGEDGE.EXE')
    got, log = plain_fixture.run(out, binary, drive, 'C:\\DLGEDGE\\DLGEDGE.EXE', 'C:\\DLGEDGE\\RESULT.TXT')
    expected = EXPECTED
    if win98_c.kernel_version(drive) < (4, 10):
        # The restyle cases were measured in Windows 98 SE only.
        expected = [line for line in EXPECTED if '.restyle.' not in line]
        got = [line for line in got if '.restyle.' not in line]
    checks = {}
    for i, line in enumerate(expected):
        have = got[i] if i < len(got) else None
        checks[line if have == line else f'{line}\n      got {have}'] = have == line
    checks[f'no more lines than in Windows ({len(got)} of {len(expected)})'] = len(got) == len(expected)
    for name, passed in checks.items():
        print('ok  ' if passed else 'FAIL', name, flush=True)
    if not all(checks.values()):
        print('    result:', out / 'result.txt', ' log:', out / 'log.txt')
    print(f'dialog edge host: {sum(map(bool, checks.values()))} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    raise SystemExit(main())
