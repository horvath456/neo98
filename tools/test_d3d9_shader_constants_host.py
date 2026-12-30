#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The inputs of a Direct3D 9 vertex shader that brings constants along.

tools/d3d9_shader_constants_fixture.c draws a square with vertex shaders that
have their constants (def, defi, defb) before, between and after the
declarations of their inputs (dcl), of shader model 1.1 and 2.0. The driver
stopped looking for inputs at the first constant: a shader that began with one
got none, and all it drew was a point. 3DMark03 drew the shadows of two statues
that way, and no statues. The test runs on the DirectX 9 copy of
tools/dx9_tree.py, or on --tree DIR.

    build/analysis-venv/bin/python tools/test_d3d9_shader_constants_host.py [--no-build] [--binary HOST] [--tree DIR]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
        _sys.exit(77)

import argparse
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import dx9_tree  # noqa: E402
import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import plain_fixture  # noqa: E402

# The white square times the constant, and the blue beside it.
WANTED = (0xff8000, 0x0000ff)


def near(pixel, wanted):
    return all(abs((pixel >> shift & 255) - (wanted >> shift & 255)) <= 1 for shift in (16, 8, 0))


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--no-build', action='store_true')
    parser.add_argument('--binary', type=Path)
    parser.add_argument('--tree', type=Path)
    args = parser.parse_args()
    tree = args.tree or dx9_tree.require_tree()
    out = neo98.output_directory('d3d9-shader-constants')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = args.binary or (ROOT / 'build/native-app/neo98-host' if args.no_build
                             else build_host() if sys.platform == 'darwin'
                             else build_host(name='neo98-host-vulkan', vulkan=True))
    drive = out / 'c'
    subprocess.run(['cp', *(['-c'] if sys.platform == 'darwin' else ['--reflink=auto']), '-R',
                    f'{tree.resolve()}/', str(drive)], check=True)
    plain_fixture.build('d3d9_shader_constants_fixture.c', drive / 'CONSTANT.EXE', ('kernel32', 'user32'))
    lines, log = plain_fixture.run(out, binary, drive, r'C:\CONSTANT.EXE', r'C:\CONSTANT.TXT', seconds=60)
    failures = [] if lines[-1:] == ['end'] else [f'incomplete: {lines[-3:]} {log[-600:]}']
    for version in ('vs_1_1', 'vs_2_0'):
        for place in ('before', 'between', 'after'):
            found = [line.split()[2:] for line in lines if line.startswith(f'{version} {place} ')]
            if len(found) != 1 or not all(near(int(pixel, 16), wanted) for pixel, wanted in zip(found[0], WANTED)):
                failures.append(f'{version}, constants {place} the inputs: {found}, not {WANTED[0]:06x} {WANTED[1]:06x}')
    for failure in failures:
        print('FAIL', failure)
    print(f'D3D9 SHADER CONSTANTS {"FAIL" if failures else "PASS"}: before, between and after the inputs, '
          'in vertex shaders 1.1 and 2.0')
    return 1 if failures else 0


if __name__ == '__main__':
    raise SystemExit(main())
