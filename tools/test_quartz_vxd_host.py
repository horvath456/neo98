#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
r"""\\.\QUARTZ.VXD: the ring buffers of DirectShow.

QUARTZ.DLL opens the VxD on Windows 95 and 98: control code 1 answers 2N
pages for a count of N whose second half is the first one again, code 2
frees them. Without the device QUARTZ took the way of Windows NT, two views
of one mapping side by side, which Windows 98 refuses; the graph of an MPEG
file did not run ("Unable to download an appropriate decompressor", then
80070487h). tools/quartz_vxd_fixture.c asks for rings of one and of four
pages, writes into each half and reads the other, frees them, and tries an
unknown code and a short output. The answers are those Windows 98 SE gave
under QEMU. The device exists on the Linux host only, where one block of
memory can be mapped twice.

    build/analysis-venv/bin/python tools/test_quartz_vxd_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if _sys.platform != 'linux':
        print('SKIP: the device exists on the Linux host')
        _sys.exit(77)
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

# What Windows 98 SE answered (tools/quartz_vxd_fixture.c under QEMU).
EXPECTED = {
    'open': '1', 'version': '0,0,0', 'ring1': '1,4,1,1,1,1,10000', 'ring4': '1,4,1,1,1,1,10000',
    'bad': '0,1', 'small': '1,61166',
}


def main():
    out = neo98.output_directory('quartz-vxd')
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    got = shell_fixture.run_alone(out, binary, 'quartz_vxd_fixture.c', 'QTZVXD.EXE', 'QTZVXD',
                      ('kernel32', 'user32'))
    lines = dict(line.split('=', 1) for line in got if '=' in line)
    checks = {f'{name}: {lines.get(name)} (Windows 98: {value})': lines.get(name) == value
              for name, value in EXPECTED.items()}
    for name, passed in checks.items():
        print('ok  ' if passed else 'FAIL', name, flush=True)
    print(f'quartz vxd host: {sum(checks.values())} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    raise SystemExit(main())
