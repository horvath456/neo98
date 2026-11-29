#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""A popup menu: its frame, the arrow of an owner-drawn submenu item, the owner's colours, WM_CANCELMODE.

What Windows 98 SE and 95 OSR2 do, measured under QEMU with the same menu
(docs/POPUP-MENUS.md):

  - The frame of a popup is three pixels on each side: a raised edge of two
    (COLOR_3DLIGHT and COLOR_3DHILIGHT, COLOR_3DSHADOW and
    COLOR_3DDKSHADOW) and one of COLOR_3DFACE inside it. The items begin
    three pixels in, and the window is six pixels larger than the items.
  - After WM_DRAWITEM of an owner-drawn item with a submenu USER draws the
    submenu's arrow over what the owner drew: seven rows, four columns, its
    first column ten pixels from the item's right edge, its top one row
    above the item's middle; white for the selected item and black
    otherwise, for a greyed owner-drawn item too. A text item's arrow sits
    at the same place.
  - USER puts COLOR_MENUTEXT and COLOR_MENU into the DC of WM_DRAWITEM for
    every popup item, selected and greyed ones too.
  - WM_CANCELMODE sent to the owner while the menu is open ends it:
    TrackPopupMenu answers 0 after WM_EXITMENULOOP.

The port drew no arrow after an owner-drawn item, gave popups a frame of
two, and put the highlight and the grey colours into the owner's DC.

tools/menu_owner_arrow_fixture.c in neo98-kms, the screen as PNG.

    build/analysis-venv/bin/python tools/test_menu_owner_arrow_host.py [--no-build]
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
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT / 'tools'), str(ROOT)]
import native_app  # noqa: E402
import win98_c  # noqa: E402
from PIL import Image  # noqa: E402

BINARY = ROOT / 'build/native-app/neo98-kms'
WORK = ROOT / 'build/menu-owner-arrow'
LEFT, TOP = 200, 150     # where TrackPopupMenu puts the popup
FRAME = 3                # the client begins this far in
ITEM_WIDTH = 151         # 120 asked for, as USER widens it
OWNER, TEXT_ROW = 22, 17  # the heights of an owner-drawn and of a text item
# the arrow, rows from its top: the columns it covers from its first
ARROW = [1, 2, 3, 4, 3, 2, 1]


def arrow_pixels(item_top, item_height):
    """The screen pixels of the arrow of the item whose client top is item_top."""
    left = LEFT + FRAME + ITEM_WIDTH - 10
    top = TOP + FRAME + item_top + (item_height - 9) // 2
    return [(left + column, top + row) for row, width in enumerate(ARROW) for column in range(width)]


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
    if win98_c.journal(pristine).is_file():
        shutil.copy2(win98_c.journal(pristine), win98_c.journal(drive))
    Path(str(drive) + '.clock').unlink(missing_ok=True)
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/menu_owner_arrow_fixture.c'), '-nostartfiles',
                    '-nostdlib', '-Wl,-e,_mainCRTStartup', '-mwindows', '-luser32', '-lkernel32', '-lgdi32',
                    '-o', str(drive / 'MENUARROW.EXE')], check=True)
    steps = ['0:wait=|MenuArrow ready', '0:idle=300', '0:move=639,479', '0:key=4d', '0:wait=#32768', '0:idle=300',
             f'0.3:shot={WORK / "unselected.png"}', '0.3:key=28', '0.3:idle=300', f'0.6:shot={WORK / "selected.png"}',
             '0.6:key=1b', '0.6:wait=|MenuArrow closed', '0.6:idle=300', '0.6:key=43',
             '0.6:wait=|MenuArrow cancel returned=0 exitloops=1', '0.6:idle=300', f'0.9:shot={WORK / "cancelled.png"}',
             '0.9:key=47', '0.9:wait=#32768', '0.9:idle=300', f'1.2:shot={WORK / "colours.png"}', '1.2:key=1b',
             '1.2:wait=|MenuArrow closed', '1.2:key=51']
    env = dict(os.environ, SDL_AUDIODRIVER='dummy', NEO98_KEYMAP='US', NEO98_KMS_OUTPUT='image:640x480',
               NEO98_HOST_INPUT=';'.join(steps))
    for variable in ('DISPLAY', 'WAYLAND_DISPLAY', 'NEO98_KMS_CARD'):
        env.pop(variable, None)
    try:
        result = subprocess.run([str(args.kms), '--drive-c', str(drive), '--desktop', '640x480', '--exe',
                                 'C:\\MENUARROW.EXE', '--time-limit', '60'], cwd=ROOT, env=env, capture_output=True,
                                text=True, timeout=120)
        log = result.stdout + result.stderr
        (WORK / 'log.txt').write_text(log)
        report = win98_c.path('C:\\MENUARROW.TXT', drive)
        lines = report.read_text(errors='replace').splitlines() if report else []
    finally:
        shutil.rmtree(drive, ignore_errors=True)
        win98_c.journal(drive).unlink(missing_ok=True)
        Path(str(drive) + '.clock').unlink(missing_ok=True)

    def picture(name):
        path = WORK / f'{name}.png'
        return Image.open(path).convert('RGB') if path.is_file() else None

    unselected, selected, cancelled, colours = (picture(n) for n in ('unselected', 'selected', 'cancelled', 'colours'))

    def colour_of(image, pixels):
        return sorted({image.getpixel(p) for p in pixels}) if image else []

    owner_arrow = arrow_pixels(0, OWNER)
    text_arrow = arrow_pixels(OWNER + TEXT_ROW, TEXT_ROW)
    grey_arrow = arrow_pixels(OWNER + 2 * TEXT_ROW, OWNER)
    draws = [line for line in lines if line.startswith('draw ')]
    selected_draw = [line for line in draws if 'item=1 state=1 ' in line]
    grey_draw = [line for line in draws if 'item=2 state=6 ' in line]
    middle = TOP + 20
    frame = [colours.getpixel((LEFT + x, middle)) for x in range(4)] if colours else []
    right = [colours.getpixel((LEFT + FRAME + ITEM_WIDTH + x, middle)) for x in range(3)] if colours else []
    stops = [line for line in log.splitlines() if 'timed out' in line or 'CRASHREPORT' in line]
    checks = {
        f'the host ran without a stop or a missed wait: {result.returncode} {stops[:2]}':
            result.returncode == 0 and not stops,
        f'the arrow of the owner-drawn submenu item is black: {colour_of(unselected, owner_arrow)}':
            colour_of(unselected, owner_arrow) == [(0, 0, 0)],
        f'and white when the item is selected: {colour_of(selected, owner_arrow)}':
            colour_of(selected, owner_arrow) == [(255, 255, 255)],
        f'the pixels around it are the owner\'s teal: {colour_of(unselected, [(p[0] - 1, p[1]) for p in owner_arrow[:1]])}':
            colour_of(unselected, [(owner_arrow[0][0] - 1, owner_arrow[0][1]), (owner_arrow[0][0], owner_arrow[0][1] - 1)])
            == [(0, 128, 128)],
        f'the greyed owner-drawn item\'s arrow is black as well: {colour_of(unselected, grey_arrow)}':
            colour_of(unselected, grey_arrow) == [(0, 0, 0)],
        f'the text item\'s arrow sits at the same place: {colour_of(unselected, text_arrow)}':
            colour_of(unselected, text_arrow) == [(0, 0, 0)],
        f'USER puts the menu\'s colours into the DC of a selected owner-drawn item: {selected_draw[:1]}':
            bool(selected_draw) and 'text=000000 back=c0c0c0' in selected_draw[0],
        f'and of a greyed one: {grey_draw[:1]}':
            bool(grey_draw) and 'text=000000 back=c0c0c0' in grey_draw[0],
        f'the frame is the raised edge and one pixel of COLOR_3DFACE, the items begin three in: {frame} {right}':
            frame == [(255, 0, 0), (255, 255, 255), (0, 0, 255), (0, 128, 128)]
            and right == [(0, 0, 255), (128, 128, 128), (0, 0, 0)],
        f'WM_CANCELMODE sent to the owner ends the menu: {[l for l in lines if "cancel" in l]}':
            any('MenuArrow cancel returned=0 exitloops=1' in line for line in lines),
        'and nothing of the menu stays on the screen':
            cancelled is not None and cancelled.getpixel((LEFT + 20, TOP + 10)) == (255, 255, 255),
    }
    failed = [name for name, passed in checks.items() if not passed]
    for name, passed in checks.items():
        print(('ok  ' if passed else 'FAIL'), name, flush=True)
    print(f'Pictures and log in {WORK}', flush=True)
    if failed:
        raise SystemExit(f'{len(failed)} of {len(checks)} checks failed')
    print(f'menu owner arrow host: all {len(checks)} checks passed', flush=True)


if __name__ == '__main__':
    main()
