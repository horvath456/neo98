#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The erase SetWindowPos sends at once, and the children it reaches.

tools/sync_erase_fixture.c shows a window whose WM_PAINT fills its client
grey with a child whose background comes from WM_ERASEBKGND alone, and later
moves a window that covered both away. Measured with the same program in
Windows 98 SE under QEMU: the frame and erase that USER sends at the end of
SetWindowPos (WM_SYNCPAINT, DoSyncPaint) reach a child only through a parent
with WS_CLIPCHILDREN; under one without it the child is erased by its own
BeginPaint, after the parent painted over it, and stays white. Neo98 erased
every child at once, and the parent's paint covered it: the Contents tree
of Windows Help (HTML Help), a child of a tab control without
WS_CLIPCHILDREN, was grey with white boxes behind its items.

    build/analysis-venv/bin/python tools/test_sync_erase_host.py [--no-build]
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

WINDOWS98 = [
    'show noclip: pE | pP[0] cE cP[0] pixel=ffffff',
    'uncover noclip: pE | pP[0] cE cP[0] pixel=ffffff',
    'show clip: pE cE | pP[0] cP[0] pixel=ffffff',
    'uncover clip: pE cE | pP[0] cP[0] pixel=ffffff',
]


def main():
    lines, out = fixture_lines.run('sync-erase', 'sync_erase_fixture.c', 'SYNCER.EXE', 'C:\\SYNCER\\OUT.TXT',
                                   deadline=60, no_build='--no-build' in sys.argv)
    checks = {f'{want} (Neo98: {have})': have == want
              for want, have in zip(WINDOWS98, lines + [''] * len(WINDOWS98))}
    checks[f'the program ran to its end: {"done" in lines}'] = 'done' in lines
    return fixture_lines.report('sync erase host', checks, out)


if __name__ == '__main__':
    sys.exit(main())
