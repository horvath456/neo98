#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""NDPHLPR.VXD, the helper of .NET on Windows 98 (src/x86_ndphlpr.cpp).

tools/ndphlpr_fixture.c does what the runtime of .NET 2.0 does with it: asks
for its version, stops a thread that makes no calls, reads its registers and
sends it elsewhere, with the flags GetThreadContext refuses (4001003Fh). It
also goes on after an exception with registers of the x87. No .NET is needed;
tools/test_dotnet_host.py runs the real one.

The answers were read in the code of the VxD that comes with .NET 2.0; they
were not measured in Windows 98 SE.

    build/analysis-venv/bin/python tools/test_ndphlpr_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
        _sys.exit(77)

import shutil
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import plain_fixture  # noqa: E402

EXPECTED = [
    'device=2', 'device=0', 'query=0', 'version=40', 'query, 3 bytes out=57', 'query, 8 bytes in=57', 'left alone=5',
    'other code=57', 'get=0', 'in the loop=1', 'ebx=12345678', 'get with x87=0', 'st0 low=0', 'st0 high=c0000000',
    'st0 exponent=3fff', 'set=0', 'own field=0', 'turned=1', f'stored={300:x}', 'exit code=7', 'ended thread=57',
    'no such thread=57', 'waiting thread=0', 'has a stack=1', 'short buffer=57', 'two buffers=57', 'waiter ends=0',
    'own registers=0', 'top after the exception=7', f'x87 of the handler={250:x}', 'closed=1']


def main():
    out = neo98.output_directory('ndphlpr')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = plain_fixture.drive_for(out)
    plain_fixture.build('ndphlpr_fixture.c', drive / 'NDPHLPR.EXE')
    lines, log = plain_fixture.run(out, binary, drive, 'C:\\NDPHLPR.EXE', 'C:\\NDPHLPR.TXT', seconds=30)
    failures = [f'{have!r}, not {want!r}' for have, want in zip(lines, EXPECTED) if have != want]
    if len(lines) != len(EXPECTED):
        failures.append(f'{len(lines)} lines, not {len(EXPECTED)}: {log[-600:]}')
    for failure in failures:
        print('FAIL', failure)
    print(f'NDPHLPR {"FAIL" if failures else "PASS"}: {len(EXPECTED)} answers')
    return 1 if failures else 0


if __name__ == '__main__':
    raise SystemExit(main())
