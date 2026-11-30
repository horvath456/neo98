#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""A DIB section on a file mapping (CreateDIBSection with hSection).

DirectShow's video renderer makes its samples this way: a mapping of the
paging file and a DIB section on it. GDI32 maps a view of the section and
the bits are that view's bytes. Neo98 answered no bitmap (error 50) for
every section, and Windows Media Player and the filter graph of every
DirectShow program stopped with "An unknown error has occurred"
(80070000h, the error code 0 GetLastError left).

tools/dib_section_mapping_fixture.c creates sections at several offsets and
compares what GDI sees with what the program's own view holds, both ways,
then tries an odd offset, a mapping too small for the bits and a handle that
is no mapping. The answers are those Windows 98 SE gave under QEMU.

    build/analysis-venv/bin/python tools/test_dib_section_mapping_host.py [--no-build]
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

# What Windows 98 SE answered (tools/dib_section_mapping_fixture.c under QEMU).
EXPECTED = {
    'zero': '1,0,1,1,1,0,0,0', 'eight': '1,0,1,1,1,0,0,0', 'page': '1,0,1,1,1,0,0,0',
    'high': '1,0,1,1,1,0,0,0', 'odd': '0,0', 'small': '1,0', 'bad': '0,6',
}


def main():
    out = neo98.output_directory('dib-section-mapping')
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    got = shell_fixture.run_alone(out, binary, 'dib_section_mapping_fixture.c', 'DIBMAP.EXE', 'DIBMAP',
                      ('kernel32', 'user32', 'gdi32'))
    lines = dict(line.split('=', 1) for line in got if '=' in line)
    checks = {f'{name}: {lines.get(name)} (Windows 98: {value})': lines.get(name) == value
              for name, value in EXPECTED.items()}
    for name, passed in checks.items():
        print('ok  ' if passed else 'FAIL', name, flush=True)
    print(f'dib section mapping host: {sum(checks.values())} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    raise SystemExit(main())
