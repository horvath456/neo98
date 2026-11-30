#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""DrawMenuBarTemp with the menu fonts of the High Contrast schemes.

tools/menu_temp_fixture.c draws the bar "Normal", a greyed "Disabled" and a
hilited "Selected", as the preview of the Appearance page has it, with
DrawMenuBarTemp into a DIB section for MS Sans Serif of 11 pixels bold (High
Contrast White), not bold (High Contrast Black) and Arial of 30 pixels (the
extra large schemes), in strips of several sizes, and writes the metrics and
extents of the font, the answer and how far down the menu colour reaches.
Measured with the same program in Windows 98 SE under QEMU:

  - the extent of a text in a raster font GDI makes bold itself has the
    overhang of one pixel more than its characters ("Normal" 40, not 39), and
    a menu item is that much wider: the second and third items of High
    Contrast White stood one and two pixels left of Windows', in the preview
    of the Appearance page as here;
  - the answer is the height of the bar, a row and the line under it, 39 for
    Arial of 30 pixels in strips of 33 and 38, not the strip's height.

WINDOWS98 holds the lines (the widths GetCharWidth32A gives are left out,
Windows 98 has no such function) and PICTURES the SHA-256 of each picture.

    build/analysis-venv/bin/python tools/test_menu_temp_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == "__main__":
    import shutil as _shutil, sys as _sys
    if _sys.platform != "linux":
        print("SKIP: this test requires the Linux host")
        _sys.exit(77)
    if not _shutil.which("i686-w64-mingw32-gcc"):  # the fixture is built with it; docs/BUILDING.md
        print("SKIP: needs i686-w64-mingw32-gcc")
        _sys.exit(77)

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import fixture_lines  # noqa: E402
import win98_c  # noqa: E402

WINDOWS98 = [
    'metrics white: height=13 ascent=11 ave=6 max=12 overhang=1 extent=Normal:40,Disabled:50,Selected:51',
    'temp white320x18 white 320x18 answer=18 filled=17',
    'temp white320x19 white 320x19 answer=19 filled=18',
    'metrics black: height=13 ascent=11 ave=5 max=11 overhang=0 extent=Normal:33,Disabled:41,Selected:42',
    'temp black320x18 black 320x18 answer=18 filled=17',
    'temp black320x19 black 320x19 answer=19 filled=18',
    'metrics xl: height=35 ascent=28 ave=13 max=81 overhang=0 extent=Normal:96,Disabled:117,Selected:115',
    'temp xl280x33 xl 280x33 answer=39 filled=114',
    'temp xl300x33 xl 300x33 answer=39 filled=76',
    'temp xl320x33 xl 320x33 answer=39 filled=76',
    'temp xl340x33 xl 340x33 answer=39 filled=76',
    'temp xl300x38 xl 300x38 answer=39 filled=76',
    'temp xl320x38 xl 320x38 answer=39 filled=76',
    'temp xl340x38 xl 340x38 answer=39 filled=76',
]
PICTURES = {
    'black320x18': ('320x18', 'b953d4d0302446db592355ee687df0fdf4c3a6e9630875fb1b3fb509b822dbd6'),
    'black320x19': ('320x19', '4fb9bdb74a8113b72a888dd7f1589dc21dfdb038b2a6ebecf66150bcd5a96a43'),
    'white320x18': ('320x18', '945559f0096024d7d121552c94d5b9365b6b11c403bc2f17dd09568c8b10e8d2'),
    'white320x19': ('320x19', '08f2eda3d7f715731b5e84a1944f391cd39b64b8074f37488d4eba5506702863'),
    'xl280x33': ('280x114', '98af77110e57f6aeb2ed5bd28f58a9da1d4b55566a3b551f94353e8d98c76e74'),
    'xl300x33': ('300x76', 'a2ca298c30989c6a244f9d84cd949f22b98d8d51177de7108a7f2dd753387705'),
    'xl300x38': ('300x76', 'a2ca298c30989c6a244f9d84cd949f22b98d8d51177de7108a7f2dd753387705'),
    'xl320x33': ('320x76', 'fd98200b406a856b1d951bbf715eff13ec598109ab1965ccfa75239896985e22'),
    'xl320x38': ('320x76', 'fd98200b406a856b1d951bbf715eff13ec598109ab1965ccfa75239896985e22'),
    'xl340x33': ('340x76', '8cdce8af23a87d4592efe06007b7e20ee30d0c693dd633d4f5b074a1fede3ccd'),
    'xl340x38': ('340x76', '8cdce8af23a87d4592efe06007b7e20ee30d0c693dd633d4f5b074a1fede3ccd'),
}


def main():
    if win98_c.kernel_version(win98_c.use_pristine()) < (4, 10):
        print('SKIP: USER32 of Windows 95 OSR2 exports no DrawMenuBarTemp; WINDOWS98 holds the lines of Windows 98 SE', flush=True)
        return 77
    lines, out = fixture_lines.run('menu-temp', 'menu_temp_fixture.c', 'MENUTMP.EXE', 'C:\\MENUTMP\\OUT.TXT',
                                   deadline=60, no_build='--no-build' in sys.argv, keep=('C:\\MENUTMP',))
    import hashlib
    import re
    from PIL import Image
    have = [re.sub(r' widths=.*$', '', line) for line in lines if line not in ('done', 'MEASURE_DONE')]
    checks = {}
    for i, want in enumerate(WINDOWS98):
        got = have[i] if i < len(have) else 'nothing'
        checks[want + ('' if got == want else f' (Neo98: {got})')] = got == want
    for name, (size, sha) in PICTURES.items():
        path = next((p for p in (out / 'MENUTMP').glob('*') if p.name.upper() == f'{name.upper()}.BMP'), None)
        got = None
        if path:
            image = Image.open(path).convert('RGB')
            got = (f'{image.width}x{image.height}', hashlib.sha256(image.tobytes()).hexdigest())
        checks[f'picture {name} {size}: ' + ('as Windows' if got == (size, sha) else f'{got}')] = got == (size, sha)
    return fixture_lines.report('menu temp host', checks, out)


if __name__ == '__main__':
    sys.exit(main())
