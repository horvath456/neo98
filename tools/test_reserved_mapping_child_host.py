#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""A child process inherits a named mapping whose pages are not all committed.

Office 97's Find Fast starts its second process with a named SEC_RESERVE
mapping of 3.25 MB. CreateProcess read all of it, stopped at the first page
that nobody had committed, and Find Fast ended with an error at every start
of Windows.

    build/analysis-venv/bin/python tools/test_reserved_mapping_child_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
        _sys.exit(77)
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT), str(ROOT / 'tools')]
import neo98  # noqa: E402
import shell_fixture  # noqa: E402
from native_app import build_host  # noqa: E402

EXPECTED = {'parent': '1,1,1', 'child': '1,42'}


def main():
    out = neo98.output_directory('reserved-mapping-child')
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    got = shell_fixture.run_alone(out, binary, 'reserved_mapping_child_fixture.c', 'RESMAP.EXE', 'RESMAP', ('kernel32', 'user32'))
    lines = dict(line.split('=', 1) for line in got if '=' in line)
    failed = 0
    for name, value in EXPECTED.items():
        passed = lines.get(name) == value
        failed += not passed
        print('ok  ' if passed else 'FAIL', f'{name}: {lines.get(name)} (expected {value})', flush=True)
    return 1 if failed else 0


if __name__ == '__main__':
    raise SystemExit(main())
