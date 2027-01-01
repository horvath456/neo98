#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Bitmaps in a Windows metafile, recorded and played back.

tools/metafile_bitmap_fixture.c records a picture in a metafile in each way
a program or an OLE server puts one there (BitBlt and StretchBlt from a
bitmap of the display, StretchDIBits of DIBs of 4 to 32 bits, 5-6-5
bitfields too, SetDIBitsToDevice), lists the records and plays the metafile
into a window at its size and stretched in MM_ANISOTROPIC, as OLE's cache
draws the presentation of an embedded object. Measured with the same program
in Windows 98 SE under QEMU at 16 bits per pixel:

  - BitBlt is META_DIBBITBLT, StretchBlt META_DIBSTRETCHBLT, both with the
    bitmap as a DIB of 24 bits; StretchDIBits is META_STRETCHDIB and
    SetDIBitsToDevice META_SETDIBTODEV with the DIB as given, a DWORD more
    after the bits of 32; a DIB of BI_BITFIELDS is not recorded;
  - all play back, also stretched; SetDIBitsToDevice draws unscaled at the
    point the mapping gives its origin.

Neo98 recorded StretchBlt alone and stopped the program on BitBlt ("no
metafile record"), played none of the three other records, refused a DIB
of 16 bits, and drew no DIB at all into a DC whose mapping scales
(StretchDIBits and SetDIBitsToDevice failed). (Paint's own presentation, a
META_DIBSTRETCHBLT of 24 bits, already played: tools/test_ole_picture_host.py.)
The run at 32 bits per pixel (Windows under QEMU has no such mode) must give
the same lines.

    build/analysis-venv/bin/python tools/test_metafile_bitmap_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == "__main__":
    import shutil as _shutil, sys as _sys
    if not _shutil.which("i686-w64-mingw32-gcc"):  # the fixture is built with it; docs/BUILDING.md
        print("SKIP: needs i686-w64-mingw32-gcc")
        _sys.exit(77)

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import fixture_lines  # noqa: E402

WINDOWS98 = [
    'record 0940 127: 0020 00cc 0000 0000 0008 0008 000a 000a 0028 0000 0008 0000 0008 0000 0001 0018 0000 0000 0000 0000 0000 0000 0000 0000 0000 0000',
    'record 0b41 129: 0020 00cc 0008 0008 0000 0000 0008 0008 000a 001e 0028 0000 0008 0000 0008 0000 0001 0018 0000 0000 0000 0000 0000 0000 0000 0000',
    'record 0f43 54: 0020 00cc 0000 0008 0008 0000 0000 0008 0008 000a 0032 0028 0000 0008 0000 0008 0000 0001 0004 0000 0000 0000 0000 0000 0000 0000',
    'record 0f43 70: 0020 00cc 0000 0008 0008 0000 0000 0008 0008 000a 0046 0028 0000 0008 0000 0008 0000 0001 0008 0000 0000 0000 0000 0000 0000 0000',
    'record 0f43 98: 0020 00cc 0000 0008 0008 0000 0000 0008 0008 000a 005a 0028 0000 0008 0000 0008 0000 0001 0010 0000 0000 0000 0000 0000 0000 0000',
    'record 0f43 130: 0020 00cc 0000 0008 0008 0000 0000 0008 0008 000a 0082 0028 0000 0008 0000 0008 0000 0001 0018 0000 0000 0000 0000 0000 0000 0000',
    'record 0f43 164: 0020 00cc 0000 0008 0008 0000 0000 0008 0008 000a 0096 0028 0000 0008 0000 0008 0000 0001 0020 0000 0000 0000 0000 0000 0000 0000',
    'record 0d33 68: 0000 0008 0000 0000 0000 0008 0008 000a 00aa 0028 0000 0008 0000 0008 0000 0001 0008 0000 0000 0000 0000 0000 0000 0000 0000 0002',
    'record 0d33 128: 0000 0008 0000 0000 0000 0008 0008 000a 00be 0028 0000 0008 0000 0008 0000 0001 0018 0000 0000 0000 0000 0000 0000 0000 0000 0000',
    'record 0000 3:',
    'play plain bitblt top=0000ff bottom=ff0000',
    'play plain stretchblt top=0000ff bottom=ff0000',
    'play plain stretchdib4 top=0000ff bottom=ff0000',
    'play plain stretchdib8 top=0000ff bottom=ff0000',
    'play plain stretchdib16 top=0000ff bottom=ff0000',
    'play plain stretchdib565 top=ffffff bottom=ffffff',
    'play plain stretchdib24 top=0000ff bottom=ff0000',
    'play plain stretchdib32 top=0000ff bottom=ff0000',
    'play plain setdib8 top=0000ff bottom=ff0000',
    'play plain setdib24 top=0000ff bottom=ff0000',
    'play stretched bitblt top=0000ff bottom=ff0000',
    'play stretched stretchblt top=0000ff bottom=ff0000',
    'play stretched stretchdib4 top=0000ff bottom=ff0000',
    'play stretched stretchdib8 top=0000ff bottom=ff0000',
    'play stretched stretchdib16 top=0000ff bottom=ff0000',
    'play stretched stretchdib565 top=ffffff bottom=ffffff',
    'play stretched stretchdib24 top=0000ff bottom=ff0000',
    'play stretched stretchdib32 top=0000ff bottom=ff0000',
    'play stretched setdib8 top=ffffff bottom=ffffff',
    'play stretched setdib24 top=ffffff bottom=ffffff',
]
# Not measured in Windows: a height below zero on a page whose y points up.
UPWARD = 'upward 1 top=0000ff bottom=ff0000'


def main():
    lines, out = fixture_lines.run('metafile-bitmap', 'metafile_bitmap_fixture.c', 'MFBITS.EXE',
                                   'C:\\MFBITS\\OUT.TXT', deadline=90, no_build='--no-build' in sys.argv)
    runs, depth = {}, None
    for line in lines:
        if line.startswith('depth '):
            depth = line.split()[1]
            runs[depth] = []
        elif depth and line not in ('done', 'MEASURE_DONE'):
            runs[depth].append(line)
    checks = {}
    for depth in ('16', '32'):
        have = runs.get(depth, [])
        upward = [line for line in have if line.startswith('upward ')]
        have = [line for line in have if line not in upward]
        checks[f'{depth} bits per pixel: an upright picture on a page whose y points up {upward}'] = upward == [UPWARD]
        wrong = [f'{want} (Neo98: {got})' for want, got in zip(WINDOWS98, have + ['nothing'] * len(WINDOWS98))
                 if want != got]
        for line in wrong[:4]:
            print(f'  {depth} bits: {line}', flush=True)
        checks[f'{depth} bits per pixel: {len(WINDOWS98) - len(wrong)} of {len(WINDOWS98)} lines as in Windows 98 SE'] \
            = not wrong and len(have) == len(WINDOWS98)
    return fixture_lines.report('metafile bitmap host', checks, out)


if __name__ == '__main__':
    sys.exit(main())
