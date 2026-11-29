#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The taskbar presses the button of Phone Dialer after its first box.

tools/taskbar_button_fixture.c, under Explorer: a folder window first, then
Phone Dialer from the Run box. At its first start Phone Dialer shows its
window, owned by a hidden window of its own and with WS_EX_APPWINDOW, and
its Location Information box over it; the fixture fills in the area code
and clicks Close with the mouse. Windows 98 SE and 95 OSR2 (the same
program under QEMU, with screenshots): Phone Dialer is in front and its
button pressed. The test checks the same: the owners, the foreground, and
that the button drawn pressed (checkered) is the one the taskbar added for
Phone Dialer, after the folder's. (Under QEMU the display has 16 colours,
which the pixel reading does not take; the tab control's selection, the
sixth number, names the same button there.)

USER of Windows 98 tells the shell of an activation
(HSHELL_WINDOWACTIVATED) only when the activated window's owner at the top
is visible, so Phone Dialer's activation, whose owner is hidden, is told
nothing; its button is pressed because it was in front when the taskbar
added it. A box whose owner is visible presses its owner's button: the
fixture's own windows First and Owner, and a pop-up of Owner shown without
the activation while First is in front and then activated. Windows 98 SE
and 95 OSR2 press Owner's button (the same program under QEMU: the tab
control selects the button it selected while Owner was active, not
First's); Neo98 told the shell nothing for an owned window, and First's
button stayed pressed.

On Windows 95 the fixture first closes the Welcome box, which is topmost
there (as in the real Windows 95, measured under QEMU: it stays in front of a
window activated after it) and would cover Phone Dialer's box; the runs under
QEMU closed it with Esc.

    build/analysis-venv/bin/python tools/test_taskbar_button_host.py [--no-build]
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
import shell_fixture  # noqa: E402


def main():
    out = neo98.output_directory('taskbar-button')
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    got, log = shell_fixture.run(out, binary, 'taskbar_button_fixture.c', 'TASKBTN.EXE', 'TASKBTN', 300)
    lines = dict(line.split('=', 1) for line in got if '=' in line)
    def pressed(name):
        values = lines.get(name, '').split(',')
        if len(values) < 5:
            return False
        added, count, found, left, right = (int(v) for v in values[:5])
        # The checkered stretch lies in the button after the first one.
        return added == 1 and count >= 2 and found == 1 and left > right - left
    def owner_pressed():
        # The tab control of the task buttons selects the pressed one: after
        # the box's activation the one it selected while Owner was active,
        # not First's.
        values = {name: lines.get(name, '').split(',') for name in ('own.first', 'own.owner', 'own.box')}
        if any(len(v) < 6 for v in values.values()):
            return False
        if not all(v[1].isdigit() and v[5].isdigit() and int(v[5]) < int(v[1]) for v in values.values()):
            return False
        selected = {name: v[5] for name, v in values.items()}
        return selected['own.box'] == selected['own.owner'] != selected['own.first']
    def one_checkered():
        # And on the screen: one button checkered at each step, Owner's
        # (right of First's) while Owner and its box are active, First's
        # while First is. A 16-bit part of TAPI deleted the system brush of
        # COLOR_BTNFACE that Phone Dialer's box had drawn with; USER's
        # DrawCaptionTemp then filled a raised button with nothing, and it
        # kept the checkered face and the bold label of its pressed state
        # behind the new label.
        values = {name: lines.get(name, '').split(',') for name in ('own.first', 'own.owner', 'own.box')}
        if any(len(v) < 7 or not all(x.lstrip('-').isdigit() for x in v) for v in values.values()):
            return False
        left = {name: int(v[3]) for name, v in values.items()}
        return (all(int(v[6]) == 1 for v in values.values()) and
                left['own.first'] < left['own.owner'] == left['own.box'])
    checks = {
        f'the box is owned by Phone Dialer\'s window: {lines.get("box")}': lines.get('box', '').startswith('1,DialerClass,'),
        f'Phone Dialer\'s window is owned by its hidden window: {lines.get("dialer")}':
            lines.get('dialer', '').startswith('1,DialerDummyClass,'),
        f'the box is gone and Phone Dialer is in front: {lines.get("closed")}': lines.get('closed') == '1,1',
        f'Phone Dialer\'s button is pressed: {lines.get("button")}': pressed('button'),
        f'and six seconds later: {lines.get("later")}': pressed('later'),
        f'the box of Owner is in front: {lines.get("own.front")}': lines.get('own.front') == '1,1',
        f'Owner\'s button is pressed after the box\'s activation: {lines.get("own.box")} '
        f'(First {lines.get("own.first")}, Owner {lines.get("own.owner")})': owner_pressed(),
        f'one button checkered, Owner\'s, First\'s, Owner\'s: {lines.get("own.owner")} {lines.get("own.first")} '
        f'{lines.get("own.box")}': one_checkered(),
        'no fault box': 'FAULT BOX' not in log,
    }
    for name, passed in checks.items():
        print('ok  ' if passed else 'FAIL', name, flush=True)
    if not all(checks.values()):
        print('    result:', out / 'result.txt', ' log:', out / 'host.log')
    print(f'taskbar button host: {sum(map(bool, checks.values()))} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    raise SystemExit(main())
