#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Texture matrices of Neo98's geometry against Direct3D's own.

tools/d3d_texture_matrix_fixture.c moves a texture by each row of the matrix
of its stage, with one to four coordinates per vertex. On the HAL device
Direct3D transforms the vertices, on the one with transform and lighting
Neo98 does; both show the same texel. A vertex that comes transformed keeps
its coordinates (Touhou drew its sprites out of the wrong parts of their
textures). The device with transform and lighting is of DirectX 7, so the
test runs on the DirectX 9 copy of tools/dx9_tree.py, or on --tree DIR.

    build/analysis-venv/bin/python tools/test_d3d_texture_matrix_host.py [--no-build] [--binary HOST] [--tree DIR]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
        _sys.exit(77)

import argparse
import re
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

# The row that moves the texture: the one of the value after the last
# coordinate of the vertex, which counts as one.
MOVED = {('1', '2'), ('2', '3'), ('3', '4')}


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--no-build', action='store_true')
    parser.add_argument('--binary', type=Path)
    parser.add_argument('--tree', type=Path)
    args = parser.parse_args()
    tree = args.tree or dx9_tree.require_tree()
    out = neo98.output_directory('d3d-texture-matrix')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = args.binary or (ROOT / 'build/native-app/neo98-host' if args.no_build
                             else build_host() if sys.platform == 'darwin'
                             else build_host(name='neo98-host-vulkan', vulkan=True))
    drive = out / 'c'
    subprocess.run(['cp', *(['-c'] if sys.platform == 'darwin' else ['--reflink=auto']), '-R',
                    f'{tree.resolve()}/', str(drive)], check=True)
    plain_fixture.build('d3d_texture_matrix_fixture.c', drive / 'TEXMAT.EXE', ('kernel32', 'user32', 'dxguid'))
    lines, log = plain_fixture.run(out, binary, drive, r'C:\TEXMAT.EXE', r'C:\TEXMAT.TXT', seconds=60)
    texels = {'RGB': {}, 'HAL': {}, 'TNL': {}}
    for line in lines:
        if match := re.fullmatch(r'(RGB|HAL|TNL) (world|transformed) coordinates (\d) row (\d): (.*)', line):
            texels[match[1]][match.groups()[1:4]] = match[5]
    failures = []
    if lines[-1:] != ['end'] or any(len(results) != 24 for results in texels.values()):
        failures.append(f'incomplete: {lines[-3:]} {log[-600:]}')
    for case, texel in texels['HAL'].items():
        wanted = 'texel 1,2' if case[0] == 'world' and case[1:] in MOVED else 'texel 0,0'
        for device in ('HAL', 'TNL') + (('RGB',) if case[1] == '2' else ()):   # the RGB device takes two coordinates
            if texels[device].get(case) != wanted:
                failures.append(f'{device} {case[0]} coordinates {case[1]} row {case[2]}: '
                                f'{texels[device].get(case)}, not {wanted}')
    for failure in failures:
        print('FAIL', failure)
    print(f'D3D TEXTURE MATRIX {"FAIL" if failures else "PASS"}: {len(texels["TNL"])} cases on three devices')
    return 1 if failures else 0


if __name__ == '__main__':
    raise SystemExit(main())
