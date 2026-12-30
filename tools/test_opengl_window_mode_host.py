#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""An OpenGL window that covers the screen covers it in another mode too.

A program that makes a window of the size of the desktop, sets another mode and
never sizes the window (tools/opengl_window_mode_fixture.c) draws on the whole
screen. In a smaller mode USER leaves the window as it is, larger than the
screen, and its buffers have the screen's size; in a larger one USER gives the
window the size of the screen.

    build/analysis-venv/bin/python tools/test_opengl_window_mode_host.py [--no-build] [--binary HOST]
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


def near(pixels):
    """The colours of GetPixel (blue, green, red) without the steps of 16 bits."""
    return [''.join('1' if int(p[i:i + 2], 16) > 0xe0 else '0' if int(p[i:i + 2], 16) < 0x20 else '?' for i in (4, 2, 0))
            for p in pixels]


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--no-build', action='store_true')
    parser.add_argument('--binary', type=Path)
    args = parser.parse_args()
    binary = args.binary or (ROOT / 'build/native-app/neo98-host' if args.no_build
                             else build_host() if sys.platform == 'darwin'
                             else build_host(name='neo98-host-vulkan', vulkan=True))
    failed = False
    usual = list(plain_fixture.FLAGS)
    for depth in (16, 32):
        out = neo98.output_directory(f'opengl-window-mode-{depth}')
        shutil.rmtree(out, ignore_errors=True)
        out.mkdir(parents=True)
        drive = plain_fixture.drive_for(out)
        plain_fixture.FLAGS = [*usual, f'-DDEPTH={depth}']
        plain_fixture.build('opengl_window_mode_fixture.c', drive / 'GLMODE.EXE', ('kernel32', 'user32', 'gdi32', 'opengl32'))
        lines, log = plain_fixture.run(out, binary, drive, r'C:\GLMODE.EXE', r'C:\GLMODE.TXT', seconds=60)
        colours = ['100', '010', '001', '110']
        got = [line.split() for line in lines]
        want = [['change', '0'], [*'mode 0 0 800 600 on 640 480'.split(), *colours],
                [*'desktop 0 0 800 600 on 800 600'.split(), *colours],
                [*'large 0 0 1024 768 on 1024 768'.split(), *colours], [*'small 0 0 400 300 on 800 600'.split(), *colours], ['end']]
        got = [[*g[:8], *near(g[8:])] if g and g[0] in ('mode', 'large', 'desktop', 'small') else g for g in got]
        good = got == want
        failed |= not good
        print(f'{"PASS" if good else "FAIL"} {depth} bits: {lines if not good else "the quarters are where they belong"}')
        if not lines:
            print(log[-600:])
    print(f'OPENGL WINDOW MODE {"FAIL" if failed else "PASS"}')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
