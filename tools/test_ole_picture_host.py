#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""An embedded Paint picture drawn from OLE's cache.

tools/ole_picture_fixture.c embeds a bitmap file (red over blue) with
OleCreateFromFile, Paint its server, and draws the object with OleDraw at
twice its size before it runs, while it runs and after it closed, as WordPad
draws an object that is not active; while Paint runs it asks for the
presentation (IDataObject::GetData, CF_METAFILEPICT) and lists the records.
Measured with the same program in Windows 98 SE under QEMU, at 256 colours
(the fixture sets 8 bits per pixel, where Paint uses a palette):

  - the picture shows at every step, red over blue;
  - Paint's presentation is a metafile of MM_ANISOTROPIC: its window extent
    and origin, a palette selected and realised, and the bitmap as one
    META_DIBSTRETCHBLT (0b41) of a DIB of 24 bits.

Neo98 draws the picture as Windows does. The handle of the metafile GetData
answers was made by Paint's process; in Windows 9x GDI's handles serve
every process, and GetMetaFileBitsEx of the client reads Paint's metafile.
Neo98 refused it (error 6, a metafile handle was valid only in the process
that made it) and listed no record.

WINDOWS98 holds Windows' lines.

    build/analysis-venv/bin/python tools/test_ole_picture_host.py [--no-build]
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
    'create 00000000',
    'draw created 00000000 top=ff0000 bottom=0000ff',
    'run 00000000',
    'picture 8 1693,847 size=7408 error=0',
    'record 0103 4',
    'record 020c 5',
    'record 020b 5',
    'record 00f7 517',
    'record 0234 4',
    'record 0035 3',
    'record 0b41 3105',
    'record 00f7 45',
    'record 0234 4',
    'record 0000 3',
    'draw running 00000000 top=ff0000 bottom=0000ff',
    'draw closed 00000000 top=ff0000 bottom=0000ff',
]


def main():
    lines, out = fixture_lines.run('ole-picture', 'ole_picture_fixture.c', 'OLEPIC.EXE', 'C:\\OLEPIC\\OUT.TXT',
                                   libraries=('gdi32', 'ole32', 'uuid'), deadline=90,
                                   no_build='--no-build' in sys.argv)
    have = [line for line in lines if line and line not in ('done', 'MEASURE_DONE')]
    checks = {}
    for want in WINDOWS98:
        got = want if want in have else next((line for line in have if line.split()[:2] == want.split()[:2]),
                                             'nothing')
        checks[want + ('' if got == want else f' (Neo98: {got})')] = got == want
    records = [line for line in have if line.startswith('record')]
    want = [line for line in WINDOWS98 if line.startswith('record')]
    checks['the records in the order of Windows' + ('' if records == want else f' (Neo98: {records})')] = \
        records == want
    return fixture_lines.report('ole picture host', checks, out)


if __name__ == '__main__':
    sys.exit(main())
