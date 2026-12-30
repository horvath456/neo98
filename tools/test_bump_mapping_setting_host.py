#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""HKLM\\Software\\NEO98\\BumpMapping = "0" takes bump mapping from the card.

tools/bump_mapping_setting_fixture.c reads the operations and the texture
formats of the HAL device, once as they are and once with the value set. Only
the two bump operations and the formats of bump maps may go: the demo of
Descent 3 draws with a bump map it never loaded when a card offers them, and
faults (docs/DIRECTX-VERSIONS.md).

    build/analysis-venv/bin/python tools/test_bump_mapping_setting_host.py [--no-build] [--binary HOST]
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

BUMP = 0x200000 | 0x400000  # D3DTEXOPCAPS_BUMPENVMAP, BUMPENVMAPLUMINANCE


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--no-build', action='store_true')
    parser.add_argument('--binary', type=Path)
    args = parser.parse_args()
    binary = args.binary or (ROOT / 'build/native-app/neo98-host' if args.no_build
                             else build_host() if sys.platform == 'darwin'
                             else build_host(name='neo98-host-vulkan', vulkan=True))
    seen = {}
    for name in ('WITH', 'NONE'):
        out = neo98.output_directory(f'bump-mapping-setting-{name.lower()}')
        shutil.rmtree(out, ignore_errors=True)
        out.mkdir(parents=True)
        drive = plain_fixture.drive_for(out)
        plain_fixture.build('bump_mapping_setting_fixture.c', drive / f'{name}.EXE',
                            ('kernel32', 'user32', 'advapi32', 'ddraw', 'dxguid'))
        lines, log = plain_fixture.run(out, binary, drive, rf'C:\{name}.EXE', r'C:\BUMP.TXT', seconds=60)
        match = re.fullmatch(r'operations (\w+) formats (\d+) bump (\d+)', lines[0]) if len(lines) == 2 else None
        if not match or lines[1] != 'end':
            print('FAIL', name, lines, log[-600:])
            return 1
        seen[name] = int(match[1], 16), int(match[2]), int(match[3])
    (operations, formats, bumps), without = seen['WITH'], seen['NONE']
    good = (operations & BUMP) == BUMP and bumps and without == (operations & ~BUMP, formats - bumps, 0)
    print(f'BUMP MAPPING SETTING {"PASS" if good else "FAIL"}: '
          + ', '.join(f'{name} operations {o:08x} formats {f} bump maps {b}' for name, (o, f, b) in seen.items()))
    return 0 if good else 1


if __name__ == '__main__':
    raise SystemExit(main())
