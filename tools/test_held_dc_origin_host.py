#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Andreas Horvath
"""The visible region of a DC has nothing to do with the program's origin.

USER sets it in device units. Neo98 sent the rectangles through the map mode
of the DC: when a window above changed while a program painted with the
viewport moved, the region came out moved as well. Shanghai II draws its
title at 10,14; with a box standing above it, the title went over the top
and left edge of the box and left a strip empty on the other sides.

tools/held_dc_origin_fixture.c holds a DC with an origin and a map mode of
its own while a window appears and moves above it, and paints an own DC that
keeps its map mode; it reads the pixels back from the screen.

    build/analysis-venv/bin/python tools/test_held_dc_origin_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if not _shutil.which('i686-w64-mingw32-gcc'):  # docs/BUILDING.md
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


def main():
    out = neo98.output_directory('held-dc-origin')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = plain_fixture.drive_for(out)
    plain_fixture.build('held_dc_origin_fixture.c', drive / 'HELDDC.EXE')
    lines, _ = plain_fixture.run(out, binary, drive, 'C:\\HELDDC.EXE', 'C:\\HELDDC.TXT', seconds=60)
    print('\n'.join(lines))
    shutil.rmtree(drive, ignore_errors=True)
    if 'ok end' not in lines or any(not line.startswith('ok ') for line in lines):
        print('held DC origin: failed; log in', out)
        return 1
    print('held DC origin: passed')
    return 0


if __name__ == '__main__':
    sys.exit(main())
