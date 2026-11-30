#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""What SPI_GETSCREENSAVERRUNNING answers.

tools/saver_running_fixture.c asks SystemParametersInfoA for
SPI_GETSCREENSAVERRUNNING (72h) without a saver, around
SPI_SCREENSAVERRUNNING (61h, the action a saver calls to say it runs), and
while Flying Windows runs, started by DefWindowProc for SC_SCREENSAVE,
directly with /s and by USER after a minute without input. Measured with the
same program in Windows 98 SE under QEMU (WINDOWS98): every answer is TRUE
and 0; the flag of 61h comes back as its previous state, but 72h does not
read it. Neo98 answered 1 from the time 61h had set the flag.

    build/analysis-venv/bin/python tools/test_saver_running_host.py [--no-build]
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
    'start get=1,0',
    'set1 1 previous=0 get=1,0',
    'set0 1 previous=1 get=1,0',
    'syscommand saver=1 get=1,0',
    'syscommand ended=1 get=1,0',
    'direct saver=1 get=1,0',
    'direct ended=1 get=1,0',
    'idle saver=1 get=1,0',
    'idle ended=1 get=1,0',
    'done',
]


def main():
    lines, out = fixture_lines.run('saver-running', 'saver_running_fixture.c', 'SAVERUN.EXE', 'C:\\SAVERUN\\OUT.TXT',
                                   deadline=260, no_build='--no-build' in sys.argv)
    have = [line for line in lines if line != 'MEASURE_DONE']
    checks = {}
    for i, want in enumerate(WINDOWS98):
        got = have[i] if i < len(have) else 'nothing'
        checks[want + ('' if got == want else f' (Neo98: {got})')] = got == want
    return fixture_lines.report('saver running host', checks, out)


if __name__ == '__main__':
    sys.exit(main())
