#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""A window behind another one comes to the front when it is activated.

tools/explorer_raise_fixture.c, under Explorer, measured with the same
program in Windows 98 SE and 95 OSR2 under QEMU (both answer alike):

- Owned windows: SetWindowPos(A, HWND_TOP) of a window whose two hidden
  pop-ups stand right above it brings A in front of the window B made last.
  USER checks the request before its owner pass, which then moves A's
  group, each window behind the one before it. Neo98 checked every window of
  the group against the order before the move: the pop-ups and A followed
  each other already, so only the first pop-up moved and A stayed behind B.
- Explorer: a click on the caption, on the empty part of the file list, on an
  item and on the folder tree of an Exploring window behind a folder window
  (another thread of Explorer) brings it to the front. DefView answers
  WM_MOUSEACTIVATE with MA_NOACTIVATE for the list, which takes the
  foreground through SetFocus; USER's foreground switch activates the
  window of the caller's queue then without SetFocus's flag 8 and so brings
  it to the front. Neo98 passed the flag on, which keeps the window in its
  place, and its tooltips (owned, hidden, right above it) hit the first
  fault: the window was active but stayed behind.

    build/analysis-venv/bin/python tools/test_explorer_raise_host.py [--no-build]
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

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import shell_fixture  # noqa: E402

# Windows 98 SE and Windows 95 OSR2 under QEMU, line for line.
EXPECTED = [
    'owned.before=1,1,1',
    'owned.after=1,1,1',
    'windows=1,1,1',
    'parts=1,1,2',
    'click.start=0,0,1',
    'click.caption=1,1,0',
    'probe.empty=3',
    'click.empty=1,1,0',
    'probe.item=3',
    'click.item=1,1,0',
    'selected=1',
    'click.tree=1,1,0',
    'done=1',
]


def main():
    out = neo98.output_directory('explorer-raise')
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    got, log = shell_fixture.run(out, binary, 'explorer_raise_fixture.c', 'RAISE.EXE', 'RAISE')
    checks = {}
    for i, line in enumerate(EXPECTED):
        have = got[i] if i < len(got) else None
        checks[line if have == line else f'{line}\n      got {have}'] = have == line
    checks[f'no more lines than in Windows ({len(got)} of {len(EXPECTED)})'] = len(got) == len(EXPECTED)
    checks['no fault box'] = 'FAULT BOX' not in log
    for name, passed in checks.items():
        print('ok  ' if passed else 'FAIL', name, flush=True)
    if not all(checks.values()):
        print('    result:', out / 'result.txt', ' log:', out / 'host.log')
    print(f'explorer raise host: {sum(map(bool, checks.values()))} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    raise SystemExit(main())
