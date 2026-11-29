#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The look of a menu bar item, and DrawMenuBarTemp.

What Windows 98 SE does, measured under QEMU with the same fixture
(docs/POPUP-MENUS.md, The menu bar):

  - A selected bar item, open or hilited with HiliteMenuItem, keeps the
    menu's colours and gets a sunken border of one pixel: COLOR_3DSHADOW
    on its top row and left column, COLOR_3DHILIGHT on its bottom row and
    right column. Its label moves one pixel right and down.
  - The label of an item begins the menu font's average character width
    into the item (6 pixels for MS Sans Serif 8, the underline of its
    mnemonic there, the letter one further).
  - Under a resting pointer the item of the bar is raised: COLOR_3DHILIGHT
    above and left, COLOR_3DSHADOW below and right; a greyed item too, and
    an item of a window that is not active.
  - The bar of a window that is not active is grey: every item drawn once
    in COLOR_3DSHADOW, a greyed one without the white copy of its etched
    label (USER marks the menu before it draws such a bar).
  - The label's top is the font's external leading below the item's top,
    plus half of what is left of the item after that leading, one border
    row and the font's height: Arial of 24 pixels (external leading 1)
    stands one row lower than (height - 1 - cell) / 2 would put it.
  - DrawMenuBarTemp lays the menu out for the caller's rectangle with the
    caller's font: an item is the rectangle's height less one, as wide as
    its label in that font and twice the font's average width. It fills the
    items' strip with COLOR_MENU, leaves the last row, and answers the
    rectangle's height.

The port drew a selected bar item in the highlight colours, its label two
pixels to the right, and laid DrawMenuBarTemp out with its own menu font;
later the bar of an inactive window as an active one, its greyed item
etched, and the label of a font with external leading one row too high.

tools/menu_bar_look_fixture.c in neo98-kms at 640 by 480.

    build/analysis-venv/bin/python tools/test_menu_bar_look_host.py [--no-build]
"""
import sys as _sys
from test_support import skip as _skip
if _sys.platform != 'linux':
    _skip('this test requires the Linux host')
if __name__ == '__main__':
    import shutil as _shutil
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
        _sys.exit(77)
import argparse
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT / 'tools'), str(ROOT)]
import native_app  # noqa: E402
import win98_c  # noqa: E402

BINARY = ROOT / 'build/native-app/neo98-kms'
WORK = ROOT / 'build/menu-bar-look'

# The fixture's lines as Windows 98 SE wrote them (the rectangles are the
# items relative to the window, at 640 by 480 with Windows Standard).
WINDOWS98 = '''
item plain 0 rect=4,23,32,41 edge=MMMM inside=M ink=6,4,21,14 colours=T
item plain 1 rect=32,23,62,41 edge=MMMM inside=M ink=6,4,23,14 colours=T
item plain 2 rect=62,23,115,41 edge=MMMM inside=M ink=7,4,47,13 colours=GH
item hilite 0 rect=4,23,32,41 edge=MMMM inside=M ink=6,4,21,14 colours=T
item hilite 1 rect=32,23,62,41 edge=SSHH inside=M ink=7,5,24,15 colours=T
item hilite 2 rect=62,23,115,41 edge=MMMM inside=M ink=7,4,47,13 colours=GH
item open 0 rect=4,23,32,41 edge=SSHH inside=M ink=7,5,22,15 colours=T
item open 1 rect=32,23,62,41 edge=MMMM inside=M ink=6,4,23,14 colours=T
item open 2 rect=62,23,115,41 edge=MMMM inside=M ink=7,4,47,13 colours=GH
item click 0 rect=4,23,32,41 edge=SSHH inside=M ink=7,5,22,15 colours=T
item click 1 rect=32,23,62,41 edge=MMMM inside=M ink=6,4,23,14 colours=T
item click 2 rect=62,23,115,41 edge=MMMM inside=M ink=7,4,47,13 colours=GH
item hot 0 rect=4,23,32,41 edge=MMMM inside=M ink=6,4,21,14 colours=T
item hot 1 rect=32,23,62,41 edge=HHSS inside=M ink=6,4,23,14 colours=T
item hot 2 rect=62,23,115,41 edge=MMMM inside=M ink=7,4,47,13 colours=GH
item left 0 rect=4,23,32,41 edge=MMMM inside=M ink=6,4,21,14 colours=T
item left 1 rect=32,23,62,41 edge=MMMM inside=M ink=6,4,23,14 colours=T
item left 2 rect=62,23,115,41 edge=MMMM inside=M ink=7,4,47,13 colours=GH
item hotgrey 0 rect=4,23,32,41 edge=MMMM inside=M ink=6,4,21,14 colours=T
item hotgrey 1 rect=32,23,62,41 edge=MMMM inside=M ink=6,4,23,14 colours=T
item hotgrey 2 rect=62,23,115,41 edge=HHSS inside=M ink=7,4,47,13 colours=GH
item inactive 0 rect=4,23,32,41 edge=MMMM inside=M ink=6,4,21,14 colours=G
item inactive 1 rect=32,23,62,41 edge=HHSS inside=M ink=6,4,23,14 colours=G
item inactive 2 rect=62,23,115,41 edge=MMMM inside=M ink=7,4,46,12 colours=G
item inactivegrey 0 rect=4,23,32,41 edge=MMMM inside=M ink=6,4,21,14 colours=G
item inactivegrey 1 rect=32,23,62,41 edge=MMMM inside=M ink=6,4,23,14 colours=G
item inactivegrey 2 rect=62,23,115,41 edge=HHSS inside=M ink=7,4,46,12 colours=G
item alt 0 rect=4,23,32,41 edge=SSHH inside=M ink=7,5,22,15 colours=T
item alt 1 rect=32,23,62,41 edge=MMMM inside=M ink=6,4,23,14 colours=T
item alt 2 rect=62,23,115,41 edge=MMMM inside=M ink=7,4,47,13 colours=GH
item after 0 rect=4,23,32,41 edge=MMMM inside=M ink=6,4,21,14 colours=T
item after 1 rect=32,23,62,41 edge=MMMM inside=M ink=6,4,23,14 colours=T
item after 2 rect=62,23,115,41 edge=MMMM inside=M ink=7,4,47,13 colours=GH
temp 0 answer=20 filled=19 shadow=28,56 light=18:28,57 ink=6,4,21,14
temp 1 answer=40 filled=39 shadow=67,135 light=38:67,136 ink=14,10,51,28
wrap 100 20 0 answer=20 filled=38
wrap 60 20 0 answer=20 filled=57
wrap 150 40 1 answer=40 filled=117
wrap 100 40 1 answer=40 filled=117
'''


def parse(lines):
    items, temps = {}, {}
    for line in lines:
        m = re.match(r'item (\w+) (\d) rect=([-\d,]+) edge=(\w+) inside=(\w) ink=([-\d,]+) colours=(\S+)', line)
        if m:
            items[(m.group(1), int(m.group(2)))] = (m.group(3), m.group(4), m.group(5), m.group(6), m.group(7))
            continue
        m = re.match(r'temp (\d) (.*)', line)
        if m:
            temps[int(m.group(1))] = m.group(2)
        m = re.match(r'(wrap \d+ \d+ \d) (.*)', line)
        if m:
            temps[m.group(1)] = m.group(2)
    return items, temps


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--no-build', action='store_true')
    parser.add_argument('--kms', type=Path, default=BINARY)
    args = parser.parse_args()
    if not native_app.native_x64():
        raise SystemExit('neo98-kms is a Linux x64 host.')
    if not args.no_build:
        native_app.build_kms_host(vulkan=False)
    shutil.rmtree(WORK, ignore_errors=True)
    WORK.mkdir(parents=True)
    drive = WORK / 'c'
    pristine = win98_c.use_pristine()
    subprocess.run(['cp', '-a', '--reflink=auto', str(pristine), str(drive)], check=True)
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    if win98_c.journal(pristine).is_file():
        shutil.copy2(win98_c.journal(pristine), win98_c.journal(drive))
    Path(str(drive) + '.clock').unlink(missing_ok=True)
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/menu_bar_look_fixture.c'), '-nostartfiles',
                    '-nostdlib', '-Wl,-e,_mainCRTStartup', '-mwindows', '-Wl,--major-subsystem-version,4',
                    '-Wl,--minor-subsystem-version,0', '-luser32', '-lkernel32', '-lgdi32',
                    '-o', str(drive / 'BARLOOK.EXE')], check=True)
    env = dict(os.environ, SDL_AUDIODRIVER='dummy', NEO98_KEYMAP='US', NEO98_KMS_OUTPUT='image:640x480')
    for variable in ('DISPLAY', 'WAYLAND_DISPLAY', 'NEO98_KMS_CARD', 'NEO98_HOST_INPUT'):
        env.pop(variable, None)
    try:
        result = subprocess.run([str(args.kms), '--drive-c', str(drive), '--desktop', '640x480', '--exe',
                                 'C:\\BARLOOK.EXE', '--time-limit', '90'], cwd=ROOT, env=env, capture_output=True,
                                text=True, timeout=150)
        (WORK / 'log.txt').write_text(result.stdout + result.stderr)
        report = win98_c.path('C:\\BARLOOK.TXT', drive)
        lines = report.read_text(errors='replace').splitlines() if report else []
    finally:
        shutil.rmtree(drive, ignore_errors=True)
        win98_c.journal(drive).unlink(missing_ok=True)
        Path(str(drive) + '.clock').unlink(missing_ok=True)
    (WORK / 'BARLOOK.TXT').write_text('\n'.join(lines) + '\n')
    got_items, got_temps = parse(lines)
    want_items, want_temps = parse(WINDOWS98.strip().splitlines())

    def same(state, *indices):
        return all(got_items.get((state, i)) == want_items[(state, i)] for i in indices)

    def show(state, index):
        return f'{got_items.get((state, index))} (Windows 98: {want_items[(state, index)]})'

    checks = {
        f'the host ran: {result.returncode}': result.returncode == 0 and 'done' in lines,
        f'nothing selected, every item flat, the labels six pixels in: {show("plain", 0)}':
            same('plain', 0, 1, 2),
        f'HiliteMenuItem sinks Edit, its label one pixel right and down: {show("hilite", 1)}':
            same('hilite', 0, 1, 2),
        f'Alt+F: File sunken while its menu is open: {show("open", 0)}': same('open', 0, 1, 2),
        f'a click on File: the same: {show("click", 0)}': same('click', 0, 1, 2),
        f'the pointer resting over Edit raises it: {show("hot", 1)}': same('hot', 0, 1, 2),
        f'and it is flat again once the pointer has left: {show("left", 1)}': same('left', 0, 1, 2),
        f'the pointer resting over the greyed item raises it as well: {show("hotgrey", 2)}':
            same('hotgrey', 0, 1, 2),
        f'the bar of a window that is not active is grey, the hot item raised: {show("inactive", 1)}':
            same('inactive', 0, 1, 2),
        f'and its greyed item one grey, without the white copy: {show("inactivegrey", 2)}':
            same('inactivegrey', 0, 1, 2),
        f'Alt alone: {show("alt", 0)}': same('alt', 0, 1, 2),
        f'after the menu mode: {show("after", 0)}': same('after', 0, 1, 2),
        f'DrawMenuBarTemp with the menu font: {got_temps.get(0)} (Windows 98: {want_temps[0]})':
            got_temps.get(0) == want_temps[0],
        f'and with Arial of 24 pixels, its label one row lower for the external leading: {got_temps.get(1)} '
        f'(Windows 98: {want_temps[1]})': got_temps.get(1) == want_temps[1],
    }
    # A strip too narrow for the items in one row: every row filled and
    # drawn, below the strip too, the answer still the strip's height.
    for key in [k for k in want_temps if isinstance(k, str)]:
        checks[f'DrawMenuBarTemp into a {key[5:]} strip: {got_temps.get(key)} (Windows 98: {want_temps[key]})'] = \
            got_temps.get(key) == want_temps[key]
    failed = [name for name, passed in checks.items() if not passed]
    for name, passed in checks.items():
        print(('ok  ' if passed else 'FAIL'), name, flush=True)
    print(f'Lines in {WORK}', flush=True)
    if failed:
        raise SystemExit(f'{len(failed)} of {len(checks)} checks failed')
    print(f'menu bar look host: all {len(checks)} checks passed', flush=True)


if __name__ == '__main__':
    main()
