#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""No taskbar button is left behind by a full-screen DirectDraw window.

tools/ddraw_taskbar_fixture.c, under Explorer, does what DxDiag's DirectDraw
test does in full-screen mode: a window without a style and without a size,
owned by the program's captioned window, taken by DirectDraw for the
exclusive full-screen level at 640 x 480, then the mode restored, the level
left and the window destroyed. DirectDraw shows the window and makes it
cover the screen, so USER's full-screen state changes and USER tells the
shell of the activation with the full-screen flag. USER names the window by
its rule for activations: the owned window of a program for 4.0 has no
button of its own, so the owner is named. Neo98 named the test window
itself, Explorer's taskbar added a button for it, and the button stayed
after the window was destroyed: an empty button next to DxDiag's after its
DirectDraw test. A second window is hidden while it still covers the screen,
as DxDiag's goes: the full-screen state ends with the window hidden, and
USER names none then (Neo98 named the hidden window, with the same button
left behind).

    build/analysis-venv/bin/python tools/test_ddraw_taskbar_host.py [--no-build]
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
    out = neo98.output_directory('ddraw-taskbar')
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    # The fixture links DDRAW.DLL; shell_fixture.run builds it with these.
    original = shell_fixture.build
    shell_fixture.build = lambda source, target: original(source, target, ('kernel32', 'user32', 'gdi32', 'ddraw'))
    try:
        got, log = shell_fixture.run(out, binary, 'ddraw_taskbar_fixture.c', 'DDTASK.EXE', 'DDTASK', 120)
    finally:
        shell_fixture.build = original
    lines = dict(line.split('=', 1) for line in got if '=' in line)
    def field(name, index):
        values = lines.get(name, '').split(',')
        return values[index] if len(values) > index else ''
    start = field('start', 0)
    checks = {
        f'the taskbar has buttons: {lines.get("start")}': start.isdigit() and int(start) >= 1,
        f'DirectDraw took the window for the full screen: {lines.get("exclusive")}':
            field('exclusive', 8) == '00000000' and field('exclusive', 3) == '1',
        f'no button for the owned test window while it covers the screen: {lines.get("exclusive")}':
            field('exclusive', 0) == start,
        f'none after the mode is restored: {lines.get("restored")}': field('restored', 0) == start,
        f'none after the window is destroyed: {lines.get("destroyed")}': field('destroyed', 0) == start,
        f'none for a window hidden while it covers the screen: {lines.get("hidden")}':
            field('hidden', 0) == start and field('hidden', 1) == '0',
        f'none after that window is destroyed: {lines.get("gone")}': field('gone', 0) == start,
        'no fault box': 'FAULT BOX' not in log,
    }
    for name, passed in checks.items():
        print('ok  ' if passed else 'FAIL', name, flush=True)
    if not all(checks.values()):
        print('    result:', out / 'result.txt', ' log:', out / 'host.log')
    print(f'ddraw taskbar host: {sum(map(bool, checks.values()))} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    raise SystemExit(main())
