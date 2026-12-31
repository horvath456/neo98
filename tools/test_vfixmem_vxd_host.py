#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
r"""\\.\VFIXMEM.VXD, the memory of Titanic: Adventure Out of Time (issue 167).

The game takes its memory from a VxD it carries in itself. Without the device
it showed "Out Of Memory: 0K available contiguous memory" and ended
(src/x86_memory.cpp, FixedMemoryVxdControl). tools/vfixmem_vxd_fixture.c asks
for the size, takes 1000 pages, writes and reads all of them, frees them, and
tries what the VxD refuses.

    build/analysis-venv/bin/python tools/test_vfixmem_vxd_host.py [--no-build]
"""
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

EXPECTED = ['opened=1', 'version=100', 'version bytes=4', 'asked=1', 'enough=1', 'allocated=1', 'state=1000', 'wrong=0',
            'freed=1', 'state after=10000', 'too much=1', 'address=0', 'short=1', 'unchanged=1234', 'lock=32',
            'unknown code=32', 'closed=1']


def main():
    out = neo98.output_directory('vfixmem-vxd')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = plain_fixture.drive_for(out)
    plain_fixture.build('vfixmem_vxd_fixture.c', drive / 'VFIXMEM.EXE')
    lines, _ = plain_fixture.run(out, binary, drive, 'C:\\VFIXMEM.EXE', 'C:\\VFIXMEM.TXT', seconds=60)
    failures = [f'{have!r}, not {want!r}' for have, want in zip(lines, EXPECTED) if have != want]
    if len(lines) != len(EXPECTED):
        failures.append(f'{len(lines)} lines, not {len(EXPECTED)}')
    for failure in failures:
        print('FAIL', failure)
    print(f'VFIXMEM VXD {"FAIL" if failures else "PASS"}')
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
