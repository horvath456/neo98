#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Timer procedures run while a menu is tracked; where a submenu opens.

USER's menu loop dispatches the messages of the thread while a popup menu
is tracked: a WM_TIMER of a timer with a procedure (SetTimer's TIMERPROC)
calls that procedure. The port's loop sent every message to the window
instead, so a program's timer callbacks stopped as long as a menu was open
(an animation, a clock, a program that ends its own menu from a timer).

tools/menu_place_fixture.c tracks a popup menu with a submenu three times
(near the right edge, near the bottom right corner, in the middle of the
screen); a timer callback presses Down, Down and Right to open the submenu,
records the rectangles of both menu windows and ends the menu (EndMenu, or
Escape twice on Windows 95, whose USER32 has no EndMenu). Without the
callbacks the first TrackPopupMenu never returns.

Where the submenu goes, as Windows 98 SE placed it (the same fixture under
QEMU, docs/MENU-LOOP.md), with f the frame of a popup: in the middle its
client lies against the parent's client (left = parent right - 2f) and its
first item level with "New" (top = parent top + one item); near the right
edge it opens left of the parent (right = parent left + f); near the bottom
it ends level with the bottom of "New" (bottom = parent top + 2 items + 2f).
Before, it opened below "New", over the parent.

Last the fixture holds Notepad's Search menu open; in a picture of it the
text after the tab, F3, starts 9 empty columns after "Find Next", as in
Windows 98 (it was 4).

    build/analysis-venv/bin/python tools/test_menu_place_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
        _sys.exit(77)

import json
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


def accelerator_gap(path, got):
    """The empty columns between "Find Next" and "F3" in the picture."""
    try:
        data = path.read_bytes()
        # P6, width, height, maximum, then one whitespace byte and the pixels.
        fields, at = [], 0
        while len(fields) < 4:
            while data[at:at + 1].isspace():
                at += 1
            end = at
            while not data[end:end + 1].isspace():
                end += 1
            fields.append(data[at:end])
            at = end
        width, height = int(fields[1]), int(fields[2])
        pixels = data[at + 1:at + 1 + width * height * 3]
        left, top, right, bottom = (int(got['accel.menu0.' + side]) for side in ('left', 'top', 'right', 'bottom'))
    except (OSError, KeyError, ValueError, IndexError):
        return {'a picture of the open Search menu': False}

    def dark(x, y):
        o = (y * width + x) * 3
        return sum(pixels[o:o + 3]) < 200
    rows = [y for y in range(top + 3, bottom - 3) if any(dark(x, y) for x in range(left + 3, right - 3))]
    # The second band of text rows is "Find Next  F3".
    bands, start = [], None
    for y in range(top, bottom + 1):
        inside = y in rows
        if inside and start is None:
            start = y
        if not inside and start is not None:
            bands.append((start, y))
            start = None
    # The underline of a mnemonic is a band of its own below the text.
    bands = [band for band in bands if band[1] - band[0] >= 5]
    if len(bands) < 2:
        return {'the open Search menu has two lines of text': False}
    y0, y1 = bands[1]
    columns = [x for x in range(left + 3, right - 3) if any(dark(x, y) for y in range(y0, y1))]
    gaps = [b - a - 1 for a, b in zip(columns, columns[1:])]
    gap = max(gaps) if gaps else 0
    return {f'the text after the tab starts {gap} empty columns after "Find Next" (Windows 98: 9)': gap == 9}


def main():
    pristine = win98_c.use_pristine()
    out = neo98.output_directory('menu-place')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = out / 'c'
    subprocess.run([*__import__('test_support').CLONE, f'{pristine}/.', str(drive)], check=True)
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/menu_place_fixture.c'), '-ffreestanding',
                    '-fno-builtin', '-nostartfiles', '-nostdlib', '-Wl,-e,_mainCRTStartup', '-mwindows',
                    '-luser32', '-lkernel32', '-lgdi32', '-o', str(drive / 'MENUPLAC.EXE')], check=True)
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='90',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'),
               NEO98_HOST_INPUT=f'1:waitfile={drive}/MENUOPEN.TXT;1.5:shot={out}/menu.ppm;40:menu=quit')
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU'):
        env.pop(key, None)
    with (out / 'log.txt').open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\MENUPLAC.EXE', '--quiet',
                        '--system-tree', str(drive), '--drive-c', str(drive), '--registry', str(out / 'c.registry'),
                        '--crash-report-dir', str(out / 'reports')], cwd=out, env=env, stdout=log,
                       stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=180)
    written = win98_c.path('C:\\MENUPLAC.TXT', drive)
    lines = written.read_text(errors='replace').splitlines() if written else []
    got = dict(line.split('=', 1) for line in lines if '=' in line)
    shutil.rmtree(drive, ignore_errors=True)
    (out / 'results.json').write_text(json.dumps(got, indent=2) + '\n')
    checks = {'every TrackPopupMenu returned (the timer ran inside the menu loop)': got.get('end.done') == '1'}
    for case in ('right', 'corner', 'middle'):
        checks[f'{case}: the keys of the timer opened the submenu ({got.get(case + ".menus")} menus)'] = \
            got.get(case + '.menus') == '2'
    rect = {}
    for case in ('right', 'corner', 'middle'):
        # menu0 is the submenu (in front), menu1 the parent.
        rect[case] = [[int(got.get(f'{case}.menu{n}.{side}', '-99999')) for side in ('left', 'top', 'right', 'bottom')]
                      for n in (0, 1)]
    sub, parent = rect['middle']
    frame = (parent[2] - sub[0]) // 2
    item = (parent[3] - parent[1] - 2 * frame) // 3
    checks[f'middle: the client against the parent\'s (frame {frame})'] = frame in (2, 3) and sub[0] == parent[2] - 2 * frame
    checks[f'middle: the first item level with "New" (top {sub[1]})'] = sub[1] == parent[1] + item
    sub, parent = rect['right']
    checks[f'right: left of the parent (right {sub[2]}, parent left {parent[0]})'] = sub[2] == parent[0] + frame
    checks[f'right: the first item level with "New" (top {sub[1]})'] = sub[1] == parent[1] + item
    sub, parent = rect['corner']
    checks[f'corner: left of the parent (right {sub[2]})'] = sub[2] == parent[0] + frame
    checks[f'corner: ends level with "New" (bottom {sub[3]})'] = sub[3] == parent[1] + 2 * item + 2 * frame
    checks.update(accelerator_gap(out / 'menu.ppm', got))
    for name, passed in checks.items():
        print('ok  ' if passed else 'FAIL', name, flush=True)
    if not all(checks.values()):
        print('    log:', out / 'log.txt')
    print(f'menu place host: {sum(map(bool, checks.values()))} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    raise SystemExit(main())
