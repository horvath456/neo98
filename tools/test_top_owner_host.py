#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Which button of the taskbar is pressed when an owned window is
activated, by its top owner.

tools/top_owner_fixture.c under Explorer: the program's window A, then for
each case its windows, A activated, the case's window activated, and the
taskbar's buttons and selection (the pressed button). Windows 98 SE and 95
OSR2 under QEMU (the same program):
- a pop-up owned by a window of another thread, of another process, or
  given that owner with SetWindowLong(GWL_HWNDPARENT): the owner's button;
- a captioned window of the program under a bare pop-up of a library for
  3.10 (DLGOLD.DLL, tools/dialog_edge_old_dll.c): a button of its own,
  pressed; a captioned pop-up of that library under a bare pop-up of it:
  the same;
- a pop-up under an overlapped window of the library: the owner's button;
- a pop-up under an overlapped window of the library parked 100 pixels
  right of and below the screen: no button pressed (selection -1), and the
  parked window has none.
The fixture reads the window of the selected button from the item's
lParam (TCM_GETITEM into a view of an unnamed mapping, which Explorer's
process can write). USER decides a button by the look of a window of a
program for 3.x, and for a top owner without one goes on to its last active
pop-up. Neo98 gave only a window without an owner or with WS_EX_APPWINDOW a
button and named the top owner when it had one: the bare pop-up's button was
pressed, and the parked window's.

    build/analysis-venv/bin/python tools/test_top_owner_host.py [--no-build]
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
import plain_fixture  # noqa: E402
import shell_fixture  # noqa: E402


def main():
    out = neo98.output_directory('top-owner')
    out.mkdir(parents=True, exist_ok=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    library = out / 'DLGOLD.DLL'
    plain_fixture.build('dialog_edge_old_dll.c', library, ('kernel32',), (3, 10))
    got, log = shell_fixture.run(out, binary, 'top_owner_fixture.c', 'TOPOWNER.EXE', 'TOPOWNER', 300,
                                 extra=[(library, 'DLGOLD.DLL')])
    lines = dict(line.split('=', 1) for line in got if '=' in line)
    def who(name):
        value = lines.get(name, '')
        return value.rsplit(',', 1)[-1] if ',' in value else None
    # Windows 98 SE and 95 OSR2 under QEMU: whose button is selected after
    # each activation (A the program's window, O the owner, W the owned
    # window, N none).
    expected = {
        'thread.win': 'O', 'setowner.win': 'O', 'process.win': 'O', 'oldframe.win': 'O',
        'oldbare.win': 'W', 'oldlast.win': 'W', 'parked.win': 'N',
        'thread.owner': 'O', 'process.owner': 'O', 'oldframe.owner': 'O',
    }
    checks = {f'setup: the taskbar and the library: {lines.get("setup")}': lines.get('setup') == '1,1',
              f'the owner is given with SetWindowLong: {lines.get("setowner.owner")}': lines.get('setowner.owner') == '1'}
    for name, want in expected.items():
        checks[f'{name}: {want} ({lines.get(name)})'] = who(name) == want
    for name in [key for key in lines if key.endswith('.a') or key.endswith('.a2')]:
        checks[f'{name}: A ({lines.get(name)})'] = who(name) == 'A'
    checks['every case\'s window came in front'] = all(
        lines.get(f'{case}.win', '').split(',')[2:3] == ['1'] for case in
        ('thread', 'setowner', 'process', 'oldbare', 'oldframe', 'oldlast', 'parked'))
    checks['no fault box'] = 'FAULT BOX' not in log
    for name, passed in checks.items():
        print('ok  ' if passed else 'FAIL', name, flush=True)
    if not all(checks.values()):
        print('    result:', out / 'result.txt', ' log:', out / 'host.log')
    print(f'top owner host: {sum(map(bool, checks.values()))} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    raise SystemExit(main())
