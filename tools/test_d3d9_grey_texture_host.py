#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The grey texture formats of Direct3D 9: D3DFMT_L8, D3DFMT_A8L8, D3DFMT_A8 and
D3DFMT_L16.

tools/d3d9_grey_texture_fixture.c draws a dynamic and a managed texture of each
over a blue picture. ZDoom LE keeps its picture in a dynamic texture of
D3DFMT_L8; without the format its palette was never made, and it ended with a
page fault at its start. 3DMark03 makes a volume of D3DFMT_L16 and stops without
it. Each picture is made with software and with hardware
vertex processing: with the first the runtime clips itself and sends clipped
triangle fans, which the driver refused, and the device was lost with the first
picture. With the first it also puts vertices of different sizes in one buffer,
where the driver read the later ones from the wrong place. The test runs on the DirectX 9 copy of tools/dx9_tree.py, or on
--tree DIR.

    build/analysis-venv/bin/python tools/test_d3d9_grey_texture_host.py [--no-build] [--binary HOST] [--tree DIR]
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

# Red, green and blue as the texture has them, and over blue by its alpha.
WANTED = {'L8': (0x808080, 0x808080), 'A8L8': (0xc0c0c0, 0x3030ef), 'A8': (0x000000, 0x00009f),
          'L16': (0xa0a0a0, 0xa0a0a0)}


def near(pixel, wanted):
    return all(abs((pixel >> shift & 255) - (wanted >> shift & 255)) <= 1 for shift in (16, 8, 0))


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--no-build', action='store_true')
    parser.add_argument('--binary', type=Path)
    parser.add_argument('--tree', type=Path)
    args = parser.parse_args()
    tree = args.tree or dx9_tree.require_tree()
    out = neo98.output_directory('d3d9-grey-texture')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = args.binary or (ROOT / 'build/native-app/neo98-host' if args.no_build
                             else build_host() if sys.platform == 'darwin'
                             else build_host(name='neo98-host-vulkan', vulkan=True))
    drive = out / 'c'
    subprocess.run(['cp', *(['-c'] if sys.platform == 'darwin' else ['--reflink=auto']), '-R',
                    f'{tree.resolve()}/', str(drive)], check=True)
    plain_fixture.build('d3d9_grey_texture_fixture.c', drive / 'GREY.EXE', ('kernel32', 'user32'))
    lines, log = plain_fixture.run(out, binary, drive, r'C:\GREY.EXE', r'C:\GREY.TXT', seconds=60)
    failures = [] if lines[-1:] == ['end'] else [f'incomplete: {lines[-3:]} {log[-600:]}']
    for processing in ('software', 'hardware'):
        for name, pixels in WANTED.items():
            for pool in ('dynamic', 'managed'):
                for how, wanted in zip(('opaque', 'blended'), pixels):
                    start = f'{processing} {name} {pool} '
                    found = [line.split()[4] for line in lines if line.startswith(f'{start}{how} ')]
                    if len(found) != 1 or not near(int(found[0], 16), wanted):
                        failures.append(f'{start}{how}: {found or [line for line in lines if line.startswith(start)]}, '
                                        f'not {wanted:06x}')
        volume = [line.split()[2] for line in lines if line.startswith(f'{processing} volume ')]
        if processing == 'hardware' and (len(volume) != 1 or volume[0] == 'none' or not near(int(volume[0], 16), 0xc0c0c0)):
            failures.append(f'{processing} volume of L16: {volume}, not c0c0c0')
        clipped = [line.split()[2:] for line in lines if line.startswith(f'{processing} clipped ')]
        if clipped != [['0000ff', '00ff00']]:
            failures.append(f'{processing} clipped at the near plane: {clipped}, not blue and green')
        larger = [line.split()[2:] for line in lines if line.startswith(f'{processing} larger ')]
        if larger != [['ff0000', 'ff0000']]:
            failures.append(f'{processing} vertices of another size: {larger}, not red')
    for failure in failures:
        print('FAIL', failure)
    print(f'D3D9 GREY TEXTURES {"FAIL" if failures else "PASS"}: {", ".join(WANTED)}, dynamic and managed, opaque and '
          'blended, with software and hardware vertex processing')
    return 1 if failures else 0


if __name__ == '__main__':
    raise SystemExit(main())
