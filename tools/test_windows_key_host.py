#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Windows key + R from keybd_event opens the Run box, also while the
program in front reads no messages.

tools/windows_key_fixture.c, under Explorer, presses the left Windows key
and R with keybd_event: once with no window of its own, and once with its
own window in front while its thread waits in Sleep. Windows 98 SE and 95
OSR2 (the same program under QEMU) open Explorer's Run box both times: USER
hands its hot keys to the keyboard's VxD, which looks at every key as it
happens. Neo98 looked only when the queue with the focus read the key, and
Explorer's activation of the Run box then waited for the sleeping program's
answer to WM_NCACTIVATE (docs/ACTIVATION-QUEUES.md).

    build/analysis-venv/bin/python tools/test_windows_key_host.py [--no-build]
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
EXPECTED = ['desktop=1', 'desktop.closed=1', 'front=1', 'window=1', 'window.closed=1', 'done=1']


def main():
    out = neo98.output_directory('windows-key')
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    got, log = shell_fixture.run(out, binary, 'windows_key_fixture.c', 'WINKEY.EXE', 'WINKEY')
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
    print(f'windows key host: {sum(map(bool, checks.values()))} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    raise SystemExit(main())
