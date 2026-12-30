#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The drop-down list of a combo box is a child of the desktop.

USER makes the list of a CBS_DROPDOWN or CBS_DROPDOWNLIST combo box a window
with WS_CHILD whose parent is the desktop (GetParent answers the desktop
window, there is no owner) and WS_EX_TOOLWINDOW; when it drops, it is
topmost. A press on it activates nothing. MFC's AfxCancelModes depends on
it: before MFC dispatches a press, it closes the drop-down of the combo box
that has the focus unless the window pressed is that box or a WS_CHILD of
the desktop. The port made the list a popup owned by the top-level window,
so in WordPad (font size) and Imaging (zoom) the list closed before the
press reached it, nothing was chosen, and the press then activated the
hidden list, so the program lost the activation. FindWindowA("ComboLBox")
finds the open list, as FindWindowExA from the desktop does. Sent to the
list directly, WM_MOUSEACTIVATE answers MA_ACTIVATE, as DefWindowProc
does after asking the desktop; the port answered 0.

tools/combo_list_fixture.c, measured with the same program in Windows 98 SE
under QEMU (docs/CONTROLS.md): the list's style and relations, then a press
on an item of the open list through the mouse, with MFC's test before every
message it dispatches.

    build/analysis-venv/bin/python tools/test_combo_list_host.py [--no-build]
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

# What Windows 98 SE wrote (hexadecimal). The style is the high word; the
# parent 1 is the desktop, 2 the combo box, 3 the frame; the owner 0 none.
EXPECTED = {
    'dropdown.found': '1', 'dropdown.style': '44800000', 'dropdown.exstyle': '80', 'dropdown.parent': '1',
    'dropdown.owner': '0', 'dropdown.ischild_frame': '0', 'dropdown.ischild_combo': '0',
    'simple.found': '1', 'simple.style': '54000000', 'simple.exstyle': '200', 'simple.parent': '2',
    'simple.owner': '0', 'simple.ischild_frame': '1', 'simple.ischild_combo': '1',
    'dropped': '1', 'dropped.visible': '1', 'dropped.exstyle': '88', 'dropped.top': '1', 'dropped.active': '1',
    # FindWindowA is FindWindowExA from the desktop's first child, which the
    # open list is (dropped.top), so it finds that list.
    'dropped.findwindow': '1',
    # Sent to the list directly, WM_MOUSEACTIVATE answers MA_ACTIVATE (1),
    # in Windows 95 OSR2 as in 98 SE: DefWindowProc asks the parent first,
    # here the desktop, which answers 1. The list answered 0.
    'dropped.mouseactivate': '1',
    'click.cancelled': '0', 'click.selection': '3', 'click.selendok': '1', 'click.dropped': '0',
    'click.active': '1', 'click.foreground': '1',
}


def main():
    pristine = win98_c.use_pristine()
    out = neo98.output_directory('combo-list')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = out / 'c'
    subprocess.run([*__import__('test_support').CLONE, f'{pristine}/.', str(drive)], check=True)
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/combo_list_fixture.c'), '-ffreestanding',
                    '-fno-builtin', '-nostartfiles', '-nostdlib', '-Wl,-e,_mainCRTStartup', '-mwindows',
                    '-luser32', '-lkernel32', '-lgdi32', '-o', str(drive / 'COMBOLST.EXE')], check=True)
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='60',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(key, None)
    with (out / 'log.txt').open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\COMBOLST.EXE', '--quiet',
                        '--system-tree', str(drive), '--drive-c', str(drive), '--registry', str(out / 'c.registry'),
                        '--crash-report-dir', str(out / 'reports')], cwd=out, env=env, stdout=log,
                       stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=180)
    written = win98_c.path('C:\\COMBOLST.TXT', drive)
    lines = written.read_text(errors='replace').splitlines() if written else []
    got = dict(line.split('=', 1) for line in lines if '=' in line)
    shutil.rmtree(drive, ignore_errors=True)
    checks = {'the fixture ran to its end': got.get('done') == '1'}
    for name, expected in EXPECTED.items():
        checks[f'{name}: {got.get(name)} (Windows 98: {expected})'] = got.get(name) == expected
    for name, passed in checks.items():
        print('ok  ' if passed else 'FAIL', name, flush=True)
    if not all(checks.values()):
        print('    log:', out / 'log.txt')
    print(f'combo list host: {sum(map(bool, checks.values()))} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    raise SystemExit(main())
