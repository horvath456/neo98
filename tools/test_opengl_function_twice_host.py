#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""An OpenGL function a program asks for a second time works on.

A game that changes its resolution makes a new context and asks
wglGetProcAddress for the same functions again
(tools/opengl_function_twice_fixture.c).

    build/analysis-venv/bin/python tools/test_opengl_function_twice_host.py [--no-build] [--binary HOST]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
        _sys.exit(77)

import argparse
import shutil
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import plain_fixture  # noqa: E402


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--no-build', action='store_true')
    parser.add_argument('--binary', type=Path)
    args = parser.parse_args()
    binary = args.binary or (ROOT / 'build/native-app/neo98-host' if args.no_build
                             else build_host() if sys.platform == 'darwin'
                             else build_host(name='neo98-host-vulkan', vulkan=True))
    out = neo98.output_directory('opengl-function-twice')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    drive = plain_fixture.drive_for(out)
    plain_fixture.build('opengl_function_twice_fixture.c', drive / 'GLTWICE.EXE', ('kernel32', 'user32', 'gdi32', 'opengl32'))
    lines, log = plain_fixture.run(out, binary, drive, r'C:\GLTWICE.EXE', r'C:\GLTWICE.TXT', seconds=60)
    good = [line.strip() for line in lines] == [f'round {n} 1 84c1 84c0 84c1 84c0' for n in range(3)] + ['end']
    if not good:
        print(lines)
        print(log[-600:])
    print(f'OPENGL FUNCTION TWICE {"PASS" if good else "FAIL"}')
    return 0 if good else 1


if __name__ == '__main__':
    sys.exit(main())
