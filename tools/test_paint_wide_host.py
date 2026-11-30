#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Paint's line and shape tools with the widths 1 to 5, against Windows 98.

tools/paint_wide_fixture.c starts Paint maximized at 640x480, chooses Line,
Rectangle, Ellipse and Rounded rectangle and each width of the box below
the tools with the mouse (mouse_event), drags on the picture and reads the
picture's pixels from the screen. Paint draws a line with a pen of the width
directly and the outline of a shape the same way: GDI's wide line and its
ring of Ellipse and RoundRect (docs/GDI-COMPARE.md) where people meet them.
tools/paint_wide_windows98.txt is what the same program read in Windows 98
SE under QEMU (640x480, 256 colours); the rows are compared run by run.

Before, Neo98 drew wide lines with a stroker of its own, within a pixel of
Windows, and the rounded rectangle with that line around the fill.

    build/analysis-venv/bin/python tools/test_paint_wide_host.py [--no-build] [--keep]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if _sys.platform != 'linux':
        print('SKIP: this test requires the Linux host')
        _sys.exit(77)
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

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import plain_fixture  # noqa: E402

REFERENCE = ROOT / 'tools/paint_wide_windows98.txt'


# The picture of 320 x 240 in the canvas, 3 pixels from its corner. Paint's
# sizing handles around it are left out: Windows draws them navy (000080h),
# Neo98 black (KNOWN-GAPS.md).
LEFT, TOP, RIGHT, BOTTOM = 3, 3, 323, 243


def picture(lines):
    """The size and the rows of the picture (row -> its runs inside it)."""
    size, rows = None, {}
    for line in lines:
        m = re.match(r'picture origin=\S+ size=(\d+x\d+)', line)
        if m:
            size = m.group(1)
        m = re.match(r' (\d+):(.*)$', line)
        if m and size and TOP <= int(m.group(1)) < BOTTOM:
            runs = []
            for a, b, colour in re.findall(r'(\d+)-(\d+)=([0-9a-f]+)', m.group(2)):
                a, b = max(int(a), LEFT), min(int(b), RIGHT)
                if a < b:
                    runs.append(f'{a}-{b}={colour}')
            if runs:
                rows[int(m.group(1))] = ' '.join(runs)
    return size, rows


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--no-build', action='store_true')
    ap.add_argument('--keep', action='store_true')
    args = ap.parse_args()
    out = neo98.output_directory('paint-wide')
    out.mkdir(parents=True, exist_ok=True)
    binary = ROOT / 'build/native-app/neo98-host' if args.no_build else build_host()
    exe = out / 'PAINTW.EXE'
    subprocess.run(['i686-w64-mingw32-gcc', *plain_fixture.FLAGS, str(ROOT / 'tools/paint_wide_fixture.c'),
                    '-Wl,-e,_start', '-mwindows', '-Wl,--major-subsystem-version,4', '-lkernel32', '-luser32',
                    '-lgdi32', '-o', str(exe)], check=True)
    drive = plain_fixture.drive_for(out)
    shutil.copy(exe, drive / 'PAINTW.EXE')
    lines, log = plain_fixture.run(out, binary, drive, r'C:\PAINTW.EXE', r'C:\PAINTW.TXT', seconds=300,
                                   desktop='640x480')
    if args.keep:
        (out / 'neo98.txt').write_text('\n'.join(lines) + '\n')
    shutil.rmtree(drive, ignore_errors=True)
    want_size, want = picture(REFERENCE.read_text().splitlines())
    size, found = picture(lines)
    checks = {
        'Paint started, its tools and the picture found': 'tools=16 bottom=238' in lines and size is not None,
        f'the picture read as {want_size}': size == want_size,
    }
    differing = [y for y in sorted(set(want) | set(found)) if want.get(y) != found.get(y)]
    for y in differing[:12]:
        print(f'  row {y}:\n    windows {want.get(y)}\n    neo98   {found.get(y)}')
    checks[f'{len(want)} rows of the five widths as Windows 98 draws them'] = bool(found) and not differing
    for name, passed in checks.items():
        print('ok  ' if passed else 'FAIL', name)
    if not all(checks.values()) and 'MEASURE' not in log:
        print(log[-2000:])
    print(f'paint wide host: {sum(map(bool, checks.values()))} of {len(checks)} checks passed'
          + (f', {len(differing)} rows differ' if differing else ''))
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    sys.exit(main())
