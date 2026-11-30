#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Fonts in a DC of MM_ANISOTROPIC, as a print preview uses them.

tools/mapped_font_fixture.c sets a window's DC to MM_ANISOTROPIC with the
window extent of a printer (300 dots per inch, and a page of 2550 by 3300)
and viewport extents of several zooms, creates Times New Roman and Arial
with heights in those logical units, and writes GetTextMetrics (logical
units), the extent of a word, and the metrics of the same font in MM_TEXT.
MFC's print preview (WordPad's) draws the page this way. Measured with the
same program in Windows 98 SE under QEMU. Neo98 already answered the same
when WordPad's preview was looked into (docs/KNOWN-GAPS.md); the test keeps
it so.

WINDOWS98 holds Windows' lines.

    build/analysis-venv/bin/python tools/test_mapped_font_host.py [--no-build]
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

import fixture_lines  # noqa: E402

WINDOWS98 = [
    'font Times New Roman -42 window=300,300 viewport=96,96: tm=47,38,9,6,3,16 extent=209,47 device=48,38,10,6',
    'font Times New Roman -42 window=300,300 viewport=48,48: tm=50,38,13,6,0,19 extent=231,50 device=48,38,10,6',
    'font Times New Roman -42 window=300,300 viewport=64,64: tm=56,47,9,14,0,19 extent=220,56 device=48,38,10,6',
    'font Times New Roman -42 window=300,300 viewport=72,72: tm=50,42,8,8,0,17 extent=204,50 device=48,38,10,6',
    'font Times New Roman -42 window=300,300 viewport=120,120: tm=48,38,10,5,3,18 extent=198,48 device=48,38,10,6',
    'font Times New Roman -42 window=2550,3300 viewport=397,513: tm=51,39,13,6,0,19 extent=238,51 device=48,38,10,6',
    'font Times New Roman -42 window=2550,3300 viewport=529,684: tm=58,48,10,14,0,19 extent=227,58 device=48,38,10,6',
    'font Times New Roman -42 window=2550,3300 viewport=816,1056: tm=47,38,9,6,3,16 extent=209,47 device=48,38,10,6',
    'font Times New Roman -50 window=300,300 viewport=96,96: tm=59,47,13,9,3,19 extent=228,59 device=57,45,12,7',
    'font Times New Roman -50 window=300,300 viewport=48,48: tm=63,50,13,13,0,19 extent=263,63 device=57,45,12,7',
    'font Times New Roman -50 window=300,300 viewport=64,64: tm=66,52,14,14,0,19 extent=272,66 device=57,45,12,7',
    'font Times New Roman -50 window=300,300 viewport=72,72: tm=63,50,13,13,4,21 extent=258,63 device=57,45,12,7',
    'font Times New Roman -50 window=300,300 viewport=120,120: tm=55,43,13,5,3,20 extent=235,55 device=57,45,12,7',
    'font Times New Roman -50 window=2550,3300 viewport=397,513: tm=64,51,13,13,0,19 extent=270,64 device=57,45,12,7',
    'font Times New Roman -50 window=2550,3300 viewport=529,684: tm=58,48,10,10,0,19 extent=236,58 device=57,45,12,7',
    'font Times New Roman -50 window=2550,3300 viewport=816,1056: tm=59,47,13,9,3,19 extent=228,59 device=57,45,12,7',
    'font Times New Roman -83 window=300,300 viewport=96,96: tm=97,75,22,13,3,34 extent=409,97 device=94,74,20,11',
    'font Times New Roman -83 window=300,300 viewport=48,48: tm=94,75,19,13,6,31 extent=419,94 device=94,74,20,11',
    'font Times New Roman -83 window=300,300 viewport=64,64: tm=94,75,19,9,5,33 extent=413,94 device=94,74,20,11',
    'font Times New Roman -83 window=300,300 viewport=72,72: tm=92,71,21,8,4,33 extent=392,92 device=94,74,20,11',
    'font Times New Roman -83 window=300,300 viewport=120,120: tm=93,73,20,10,3,33 extent=398,93 device=94,74,20,11',
    'font Times New Roman -83 window=2550,3300 viewport=397,513: tm=96,77,19,13,6,32 extent=430,96 device=94,74,20,11',
    'font Times New Roman -83 window=2550,3300 viewport=529,684: tm=92,72,19,10,5,34 extent=381,92 device=94,74,20,11',
    'font Times New Roman -83 window=2550,3300 viewport=816,1056: tm=97,75,22,13,3,34 extent=409,97 device=94,74,20,11',
    'font Times New Roman 42 window=300,300 viewport=96,96: tm=38,31,6,6,0,13 extent=153,38 device=42,33,9,5',
    'font Times New Roman 42 window=300,300 viewport=48,48: tm=38,31,6,0,0,13 extent=188,38 device=42,33,9,5',
    'font Times New Roman 42 window=300,300 viewport=64,64: tm=38,28,9,5,0,14 extent=173,38 device=42,33,9,5',
    'font Times New Roman 42 window=300,300 viewport=72,72: tm=42,33,8,8,0,13 extent=175,42 device=42,33,9,5',
    'font Times New Roman 42 window=300,300 viewport=120,120: tm=43,33,10,5,3,15 extent=175,43 device=42,33,9,5',
    'font Times New Roman 42 window=2550,3300 viewport=397,513: tm=39,32,6,0,0,13 extent=193,39 device=42,33,9,5',
    'font Times New Roman 42 window=2550,3300 viewport=529,684: tm=39,29,10,5,0,14 extent=178,39 device=42,33,9,5',
    'font Times New Roman 42 window=2550,3300 viewport=816,1056: tm=38,31,6,6,0,13 extent=153,38 device=42,33,9,5',
    'font Arial -42 window=300,300 viewport=96,96: tm=50,41,9,9,0,19 extent=209,50 device=47,38,9,5',
    'font Arial -42 window=300,300 viewport=48,48: tm=44,38,6,0,0,19 extent=231,44 device=47,38,9,5',
    'font Arial -42 window=300,300 viewport=64,64: tm=56,42,14,14,0,19 extent=234,56 device=47,38,9,5',
    'font Arial -42 window=300,300 viewport=72,72: tm=54,42,13,13,0,17 extent=233,54 device=47,38,9,5',
    'font Arial -42 window=300,300 viewport=120,120: tm=48,38,10,5,3,20 extent=218,48 device=47,38,9,5',
    'font Arial -42 window=2550,3300 viewport=397,513: tm=45,39,6,0,0,19 extent=238,45 device=47,38,9,5',
    'font Arial -42 window=2550,3300 viewport=529,684: tm=58,43,14,14,0,19 extent=241,58 device=47,38,9,5',
    'font Arial -42 window=2550,3300 viewport=816,1056: tm=50,41,9,9,0,19 extent=209,50 device=47,38,9,5',
    'font Arial -50 window=300,300 viewport=96,96: tm=56,47,9,6,3,22 extent=253,56 device=57,46,11,7',
    'font Arial -50 window=300,300 viewport=48,48: tm=63,50,13,13,0,25 extent=244,63 device=57,46,11,7',
    'font Arial -50 window=300,300 viewport=64,64: tm=66,52,14,14,0,23 extent=272,66 device=57,46,11,7',
    'font Arial -50 window=300,300 viewport=72,72: tm=63,50,13,13,0,21 extent=263,63 device=57,46,11,7',
    'font Arial -50 window=300,300 viewport=120,120: tm=58,48,10,8,3,23 extent=260,58 device=57,46,11,7',
    'font Arial -50 window=2550,3300 viewport=397,513: tm=64,51,13,13,0,26 extent=251,64 device=57,46,11,7',
    'font Arial -50 window=2550,3300 viewport=529,684: tm=63,48,14,14,0,19 extent=270,63 device=57,46,11,7',
    'font Arial -50 window=2550,3300 viewport=816,1056: tm=56,47,9,6,3,22 extent=253,56 device=57,46,11,7',
    'font Arial -83 window=300,300 viewport=96,96: tm=100,81,19,16,3,38 extent=447,100 device=92,74,18,9',
    'font Arial -83 window=300,300 viewport=48,48: tm=100,81,19,19,0,38 extent=419,100 device=92,74,18,9',
    'font Arial -83 window=300,300 viewport=64,64: tm=98,80,19,14,5,38 extent=450,98 device=92,74,18,9',
    'font Arial -83 window=300,300 viewport=72,72: tm=96,79,17,13,4,38 extent=433,96 device=92,74,18,9',
    'font Arial -83 window=300,300 viewport=120,120: tm=95,78,18,13,3,38 extent=420,95 device=92,74,18,9',
    'font Arial -83 window=2550,3300 viewport=397,513: tm=103,84,19,19,0,39 extent=430,103 device=92,74,18,9',
    'font Arial -83 window=2550,3300 viewport=529,684: tm=92,72,19,10,5,39 extent=419,92 device=92,74,18,9',
    'font Arial -83 window=2550,3300 viewport=816,1056: tm=100,81,19,16,3,38 extent=447,100 device=92,74,18,9',
    'font Arial 42 window=300,300 viewport=96,96: tm=41,31,9,9,0,13 extent=175,41 device=42,34,8,5',
    'font Arial 42 window=300,300 viewport=48,48: tm=44,38,6,0,0,19 extent=231,44 device=42,34,8,5',
    'font Arial 42 window=300,300 viewport=64,64: tm=33,28,5,0,0,14 extent=173,33 device=42,34,8,5',
    'font Arial 42 window=300,300 viewport=72,72: tm=42,33,8,8,0,17 extent=163,42 device=42,34,8,5',
    'font Arial 42 window=300,300 viewport=120,120: tm=43,35,8,5,0,18 extent=190,43 device=42,34,8,5',
    'font Arial 42 window=2550,3300 viewport=397,513: tm=45,39,6,0,0,19 extent=238,45 device=42,34,8,5',
    'font Arial 42 window=2550,3300 viewport=529,684: tm=34,29,5,0,0,14 extent=178,34 device=42,34,8,5',
    'font Arial 42 window=2550,3300 viewport=816,1056: tm=41,31,9,9,0,13 extent=175,41 device=42,34,8,5',
]


def main():
    lines, out = fixture_lines.run('mapped-font', 'mapped_font_fixture.c', 'MAPFONT.EXE', 'C:\\MAPFONT\\OUT.TXT',
                                   deadline=60, no_build='--no-build' in sys.argv)
    have = [line for line in lines if line.startswith('font ')]
    checks = {}
    for i, want in enumerate(WINDOWS98):
        got = have[i] if i < len(have) else 'nothing'
        checks[want + ('' if got == want else f' (Neo98: {got})')] = got == want
    return fixture_lines.report('mapped font host', checks, out)


if __name__ == '__main__':
    sys.exit(main())
