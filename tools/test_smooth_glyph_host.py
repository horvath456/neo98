#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Smoothed text, pixel by pixel.

tools/smooth_glyph_fixture.c switches "Smooth edges of screen fonts" on for
the session at 16 bits per pixel, draws "Agw Smooth" black on white on the
screen in Arial, Times New Roman and Courier New at 8, 9 and 18 pixels, and
writes each row in sixteenths of black, then the glyphs at 8 pixels as
GetGlyphOutline gives them (GGO_GRAY4_BITMAP and GGO_BITMAP). Measured with
the same program in Windows 98 SE under QEMU:

  - at 8 pixels the gasp tables of the three faces ask for smoothing without
    grid-fitting: the glyphs are scaled from the outline alone, the font
    program does not run, and each glyph advances by its unhinted width.
    Neo98 drew them hinted, and the rows at 8 pixels differed;
  - at 18 pixels the glyphs are hinted and smoothed, and at 9 pixels not
    smoothed; both were already as Windows.

WINDOWS98 holds the rows at 8 pixels; the other rows and the glyph lines are
compared through REST, the SHA-256 of Windows' lines. KNOWN are the three
pixels still different, in Arial where two glyphs overlap: Neo98 blends
them one after the other, Windows combines the two grey levels in a way not
yet worked out (taking the darker of the two fixes one pixel and breaks
another).

    build/analysis-venv/bin/python tools/test_smooth_glyph_host.py [--no-build]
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

import hashlib
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import fixture_lines  # noqa: E402
import win98_c  # noqa: E402

WINDOWS98 = [
    'text Arial 8 04: 000084000000000000008684000000000000000046400',
    'text Arial 8 05: 000486004444040040066048444044004400440666440',
    'text Arial 8 06: 0008080486f8066460048640686868048684868686868',
    'text Arial 8 07: 00084848008648864000068664080648006a006446408',
    'text Arial 8 08: 00664488008486880006400864080648008a008446408',
    'text Arial 8 09: 0080008488f0f46600048686640806448684868486408',
    'text Arial 8 10: 000000040080000000000000000000000000000000000',
    'text Arial 8 11: 000000048840000000000000000000000000000000000',
    'text Times New Roman 8 04: 00004000000000000000066400000000000000004400',
    'text Times New Roman 8 05: 00006600000000000000640600000000000000044400',
    'text Times New Roman 8 06: 00006800046644440400680464646404600460664664',
    'text Times New Roman 8 07: 00040840644446464000048644460880488048444446',
    'text Times New Roman 8 08: 00064680466008484000400f44460880088008444446',
    'text Times New Roman 8 09: 006604f4686406464000664666684846444644466668',
    'text Times New Roman 8 10: 00000000600600000000000000000000000000000000',
    'text Times New Roman 8 11: 00000000466400000000000000000000000000000000',
    'text Courier New 8 03: 0004400000000000000000046600000000000000000400044000',
    'text Courier New 8 04: 0004440044446406400000040606446004440044404864006440',
    'text Courier New 8 05: 0004040400604044000000064406060444060440600400006040',
    'text Courier New 8 06: 0006460600400666000000000406040460004600040400004040',
    'text Courier New 8 07: 0064064066600806000000464608460606460064600444046064',
    'text Courier New 8 08: 0000000000400000000000000000000000000000000000000000',
    'text Courier New 8 09: 0000000044400000000000000000000000000000000000000000',
]
# The 111 other lines (rows at 9 and 18 pixels, the glyphs, the state line).
REST = (111, '81b4ac16a6a19bbfbfdbab5bf6a409f0ed1a75d0bd354e560dbc6da71c2fad9e')
# Row label -> the columns allowed to differ.
KNOWN = {'text Arial 8 07': {39}, 'text Arial 8 08': {39}, 'text Arial 8 09': {7}}


def main():
    if win98_c.kernel_version(win98_c.use_pristine()) < (4, 10):
        print('SKIP: Windows 95 OSR2 draws no grey levels (tools/test_font_smoothing_host.py); WINDOWS98 holds the lines of Windows 98 SE', flush=True)
        return 77
    lines, out = fixture_lines.run('smooth-glyph', 'smooth_glyph_fixture.c', 'SMGLYPH.EXE', 'C:\\SMGLYPH\\OUT.TXT',
                                   deadline=60, no_build='--no-build' in sys.argv)
    lines = [line for line in lines if line and line not in ('done', 'MEASURE_DONE')]
    eight = {line.split(':')[0]: line for line in lines if re.match(r'text [A-Za-z ]+ 8 ', line)}
    rest = [line for line in lines if not re.match(r'text [A-Za-z ]+ 8 ', line)]
    checks = {}
    for want in WINDOWS98:
        label, row = want.split(': ')
        got = eight.get(label, ': nothing').split(': ')[1]
        columns = {i for i in range(max(len(row), len(got))) if row[i:i + 1] != got[i:i + 1]}
        known = KNOWN.get(label, set())
        if columns and columns <= known:
            checks[f'{label}: as Windows but known column(s) {sorted(columns)} (Neo98: {got})'] = True
        else:
            checks[want + ('' if not columns else f' (Neo98: {got})')] = not columns
    digest = (len(rest), hashlib.sha256('\n'.join(rest).encode()).hexdigest())
    checks[f'the {REST[0]} other lines (9 and 18 pixels, glyphs): '
           + ('as Windows' if digest == REST else f'{digest}')] = digest == REST
    return fixture_lines.report('smooth glyph host', checks, out)


if __name__ == '__main__':
    sys.exit(main())
