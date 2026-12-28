#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""A texture stage without its texture hands on the value so far.

tools/d3d_no_texture_fixture.c draws on the HAL device and on Direct3D's own
RGB device. Without a texture both leave the diffuse colour and alpha,
whatever the operation (Black & White: a black screen, when a missing texture
counted as an opaque white one). With a texture the RGB device computes the
operation, so its answer without one means something.

    build/analysis-venv/bin/python tools/test_d3d_no_texture_host.py [--no-build] [--binary HOST]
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
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import plain_fixture  # noqa: E402

DIFFUSE, ALPHA = 0x204060, 0x404040
STAGES = 'stages weight 204060 first ffc060 second ff8000 both 204060'


def near(a, b, limit=2):
    return all(abs((a >> shift & 255) - (b >> shift & 255)) <= limit for shift in (0, 8, 16))


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--no-build', action='store_true')
    parser.add_argument('--binary', type=Path)
    args = parser.parse_args()
    out = neo98.output_directory('d3d-no-texture')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = args.binary or (ROOT / 'build/native-app/neo98-host' if args.no_build
                             else build_host() if sys.platform == 'darwin'
                             else build_host(name='neo98-host-vulkan', vulkan=True))
    drive = plain_fixture.drive_for(out)
    plain_fixture.build('d3d_no_texture_fixture.c', drive / 'NOTEX.EXE', ('kernel32', 'user32', 'ddraw', 'dxguid'))
    lines, log = plain_fixture.run(out, binary, drive, r'C:\NOTEX.EXE', r'C:\NOTEX.TXT', seconds=60)
    draws = {'HAL': {}, 'RGB': {}}
    for line in lines:
        if match := re.fullmatch(r'(HAL|RGB) (\d+ \d+) textured (\w+) (\w+) without (\w+) (\w+)', line):
            draws[match[1]][match[2]] = [int(value, 16) for value in match.groups()[2:]]
    failures = []
    if lines[-1:] != ['end'] or not draws['RGB'] or draws['RGB'].keys() - draws['HAL'].keys():
        failures.append(f'incomplete: {lines[-3:]} {log[-600:]}')
    for device, results in draws.items():
        for name, (_, _, colour, alpha) in results.items():
            if not near(colour, DIFFUSE) or not near(alpha, ALPHA):
                failures.append(f'{device} operations {name}: {colour:06x} {alpha:06x} without a texture')
    if not any(not near(colour, DIFFUSE) and not near(alpha, ALPHA) for colour, alpha, *_ in draws['RGB'].values()):
        failures.append('the RGB device ignores the texture as well, its answer says nothing')
    if STAGES not in lines:
        failures.append(f'expected {STAGES}, got {[line for line in lines if line.startswith("stages")]}')
    for failure in failures:
        print('FAIL', failure)
    print(f'D3D NO TEXTURE {"FAIL" if failures else "PASS"}: {len(draws["HAL"])} operations on the HAL, '
          f'{len(draws["RGB"])} on the RGB device')
    return 1 if failures else 0


if __name__ == '__main__':
    raise SystemExit(main())
