#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The queue of a process's first thread exists from the start.

tools/queue_start_fixture.c: a second thread shows a window, which takes the
foreground with the permission a started process has once; the first thread
then reads its messages for the first time and shows a window; then a third
thread, new to USER, shows one. Measured with the same program in Windows 98
SE under QEMU (WINDOWS98): the first thread's window is active in its thread
but not the foreground, the third thread's window comes to the front. The
first use of a thread's queue renews the start permission (User::
InitThreadInput, docs/ACTIVATION-QUEUES.md), but the first thread's queue is
there from the start. Neo98 set it up at the first message read and brought
the first thread's window to the front.

    build/analysis-venv/bin/python tools/test_queue_start_host.py [--no-build]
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
    'second foreground=1',
    'first foreground=0 active=1',
    'third foreground=1',
    'done',
]


def main():
    lines, out = fixture_lines.run('queue-start', 'queue_start_fixture.c', 'QSTART.EXE', 'C:\\QSTART\\OUT.TXT',
                                   deadline=60, no_build='--no-build' in sys.argv)
    have = [line for line in lines if line != 'MEASURE_DONE']
    checks = {}
    for i, want in enumerate(WINDOWS98):
        got = have[i] if i < len(have) else 'nothing'
        checks[want + ('' if got == want else f' (Neo98: {got})')] = got == want
    return fixture_lines.report('queue start host', checks, out)


if __name__ == '__main__':
    sys.exit(main())
