#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Solid brushes on a display of 16 bits per pixel: the dither of DIBENG.

tools/brush_dither_fixture.c puts the display at 800 by 600 pixels and 16
bits per pixel and fills with solid brushes on the screen, into a bitmap
compatible with it and into DIB sections of 5-5-5 and 5-6-5, and reads the
pixels back as stored. Measured with the same program in Windows 98 SE under
QEMU (Cirrus, 5-5-5 like the display of Neo98), and read out of DIBENG.DLL
of Windows 98 SE and 95 OSR2, which have the same tables:

  - a colour the layout shows exactly (each channel one of 0, 16, 24 ... 248,
    255, or for the six bits of green in 5-6-5 0, 8, 12 ... 252, 255) fills
    flat; any other is spread over the two neighbouring levels of each
    channel by a 4x4 ordered pattern (thresholds 0 6 1 7 / 4 2 5 3 /
    1 7 0 6 / 5 3 4 2), repeated over the 8x8 brush and turned to the brush
    origin, on the screen, its bitmaps and DIB sections alike;
  - a colour whose nearest pixel is black fills black (the check answers the
    nearest pixel for an inexact colour and nothing for an exact one, and
    black is nothing);
  - pens, SetPixel and GetNearestColor take the nearest colour;
  - USER keeps every system colour at the nearest one the display shows
    except COLOR_BACKGROUND, the two border colours, COLOR_APPWORKSPACE and
    COLOR_INFOBK, whose brushes dither (COLOR_3DLIGHT DFDFDF is E0E0E0).

QEMU's Cirrus blitter draws a pattern of 16 bits skewed on the screen: each
row's left half one row lower, and the first row's left half not at all.
The pictures of the screen are taken back to the pattern for the comparison;
the bitmaps and DIB sections, which DIBENG draws itself, are as measured.
WINDOWS98 holds the SHA-256 of each group of lines as Windows gave them, so
taken back; model() is DIBENG's rule, which gives the same lines, and names
the lines Neo98 has otherwise. Neo98 filled every brush flat before.

    build/analysis-venv/bin/python tools/test_brush_dither_host.py [--no-build]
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

import hashlib
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import win98_c  # noqa: E402

# Windows 98 SE under QEMU: the SHA-256 of each group of lines (normal(),
# sorted, one line each, '\n' after each) and how many there are.
WINDOWS98 = {
    'mode': (1, '740f584ec1b55a735f7ecd104d64d8e2d39e445f47fe55b9ba8836f1193df3d9'),
    'fill screen': (463, '3ab9678731baaeaea29e344240d7db26358402edbddd866d2046287abf977f26'),
    'fill bitmap': (67, '8ea83a90dfc411611a1dcbff5219996965554f0e40b1f84b98fe98e8319f5454'),
    'fill dib555': (67, '4d62584240b60340277589a9b1ec0eac17f8aec2631bd4cba663e76ca30c28fc'),
    'fill dib565': (67, '312d9853d190a7b15b4893d6acca50907d706443a34dbd063ddbc14bc5a92717'),
    'origin': (7, 'a88d299ce665f54701f5d78ad1e215b5c13e68f5d54afd099815963767c45b7e'),
    'pen': (15, '03d7444352085fe18817faff26a86550f22e37c19da464d3f6398d1a56fef083'),
    'setpixel': (15, '4709baae50e0bebc07fe088f580257c6de43703d358468b76ee3afbb6ea5ef29'),
    'nearest': (15, '725f94e89c5b160e2c13dd627dd549ccb70b13939fbcc957405377f2dd816624'),
    'syscolor': (29, '10128b1f51c6d60536759f8005217d3606cdd7e4ee73bce95d24aa64214ce395'),
}


def level(value: int, six: bool) -> int:
    if value == 255:
        return 63 if six else 31
    if value < (8 if six else 16):
        return 0
    return value // 4 - 1 if six else value // 8 - 1


def base(step: int, six: bool) -> int:
    if not step:
        return 0
    if step == (63 if six else 31):
        return 255
    return (step + 1) * (4 if six else 8)


def nearest(color: int, six: bool) -> int:
    """DIBENG 0270/02C4: the pixel of a colour."""
    def q(v, bias, shift):
        return 0 if v < bias else (v - bias) >> shift
    r, g, b = color & 255, (color >> 8) & 255, (color >> 16) & 255
    return (q(r, 4, 3) << (11 if six else 10)) | (q(g, 2 if six else 4, 2 if six else 3) << 5) | q(b, 4, 3)


def expand(pixel: int, six: bool) -> int:
    def e5(v):
        v &= 31
        return 0 if not v else 255 if v == 31 else (v + 1) * 8

    def e6(v):
        v &= 63
        return 0 if not v else 255 if v == 63 else (v + 1) * 4
    r = e5(pixel >> (11 if six else 10))
    g = e6(pixel >> 5) if six else e5(pixel >> 5)
    return r | (g << 8) | (e5(pixel) << 16)


THRESHOLD = (0, 6, 1, 7, 4, 2, 5, 3, 1, 7, 0, 6, 5, 3, 4, 2)


def pattern(color: int, six: bool, ox: int = 0, oy: int = 0) -> list[int]:
    """The 8x8 pixels of a solid brush, row by row, turned to the origin."""
    pixel = nearest(color, six)
    if expand(pixel, six) == color & 0xffffff or not pixel:
        return [pixel] * 64
    sixes = (False, six, False)
    steps, rests = [], []
    for c in range(3):
        v = (color >> (8 * c)) & 255
        steps.append(level(v, sixes[c]))
        rests.append((v - base(steps[c], sixes[c])) << (1 if sixes[c] else 0))
    tile = []
    for y in range(8):
        for x in range(8):
            t = THRESHOLD[(y & 3) * 4 + (x & 3)]
            r, g, b = (steps[c] + (rests[c] > t) for c in range(3))
            tile.append((r << (11 if six else 10)) | (g << 5) | b)
    return [tile[((y - oy) & 7) * 8 + ((x - ox) & 7)] for y in range(8) for x in range(8)]


def pixels_of(rest: list[str]) -> list[int]:
    """The 64 pixels of a fill line: 4x4 that repeat, or the 8x8 after
    'differs'."""
    if 'differs' in rest:
        rows = rest[rest.index('differs') + 1:]
        return [int(v, 16) for row in rows for v in row.split(',')]
    return [int(rest[(y % 4) * 4 + x % 4], 16) for y in range(8) for x in range(8)]


def unskew(p: list[int]) -> list[int]:
    """QEMU's screen back to the pattern: row r's left half is row r+1's."""
    rows = [p[y * 8:y * 8 + 8] for y in range(8)]
    out = []
    for y in range(8):
        below = rows[y + 1] if y < 7 else rows[4]
        out += below[:4] + rows[y][4:]
    return out


def normal(lines: list[str], skewed: bool) -> dict[str, list[str]]:
    """The lines by group, the screen's patterns in full (8x8, hex)."""
    groups: dict[str, list[str]] = {}
    for line in lines:
        parts = line.split()
        if not parts:
            continue
        kind = parts[0]
        if kind == 'fill':
            p = pixels_of(parts[3:])
            if parts[1] == 'screen' and skewed:
                p = unskew(p)
            groups.setdefault(f'fill {parts[1]}', []).append(
                f'{parts[1]} {parts[2]} ' + ' '.join(f'{v:04x}' for v in p))
        elif kind == 'origin':
            p = pixels_of(parts[5:])
            if skewed:
                p = unskew(p)
            groups.setdefault('origin', []).append(f'{parts[3]} {parts[4]} ' + ' '.join(f'{v:04x}' for v in p))
        elif kind == 'syscolor':
            p = pixels_of(parts[3:])
            if skewed:
                p = unskew(p)
            groups.setdefault('syscolor', []).append(f'{parts[1]} {parts[2]} ' + ' '.join(f'{v:04x}' for v in p))
        elif kind in ('mode', 'pen', 'setpixel', 'nearest'):
            groups.setdefault(kind, []).append(' '.join(parts[1:]))
    return groups


def digest(group: list[str]) -> str:
    return hashlib.sha256(''.join(line + '\n' for line in sorted(group)).encode()).hexdigest()


def model(group: str, line: str) -> str | None:
    """What DIBENG's rule gives for a line of a fill group, or None."""
    parts = line.split()
    if group.startswith('fill '):
        surface, color = parts[0], int(parts[1], 16)
        return f'{surface} {parts[1]} ' + ' '.join(f'{v:04x}' for v in pattern(color, surface == 'dib565'))
    if group == 'origin':
        # The brush origin; the place of the window does not count.
        ox, oy = (int(v) for v in parts[0].split(','))
        return f'{parts[0]} {parts[1]} ' + ' '.join(f'{v:04x}' for v in pattern(int(parts[1], 16), False, ox, oy))
    return None


def main():
    pristine = win98_c.use_pristine()
    out = neo98.output_directory('brush-dither')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = out / 'c'
    subprocess.run(['cp', '-a', '--reflink=auto', f'{pristine}/.', str(drive)], check=True)
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    if win98_c.journal(pristine).is_file():
        shutil.copy2(win98_c.journal(pristine), out / 'c.registry')
    Path(str(drive) + '.clock').unlink(missing_ok=True)
    # Built as for the real Windows under QEMU: no SSE, subsystem 4.0.
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/brush_dither_fixture.c'), '-ffreestanding',
                    '-fno-builtin', '-nostartfiles', '-nostdlib', '-Wl,-e,_mainCRTStartup', '-mwindows',
                    '-march=pentium', '-mno-sse', '-mno-mmx', '-Wl,--major-subsystem-version,4',
                    '-lkernel32', '-luser32', '-lgdi32', '-o', str(drive / 'DITHER.EXE')], check=True)
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='150',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(key, None)
    try:
        with (out / 'host.txt').open('wb') as log:
            subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\DITHER.EXE',
                            '--command', 'C:\\DITHER.EXE', '--quiet', '--desktop', '800x600',
                            '--system-tree', str(drive), '--drive-c', str(drive), '--registry',
                            str(out / 'c.registry'), '--crash-report-dir', str(out / 'reports')], cwd=out, env=env,
                           stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=300)
        written = win98_c.path('C:\\DITHER\\OUT.TXT', drive)
        lines = written.read_text(errors='replace').splitlines() if written else []
    finally:
        shutil.rmtree(drive, ignore_errors=True)
    (out / 'OUT.TXT').write_text('\n'.join(lines) + '\n')
    groups = normal(lines, False)
    checks = {f'the program ran to its end: {"done" in lines}': 'done' in lines}
    for name, (count, want) in WINDOWS98.items():
        have = groups.get(name, [])
        wrong = [line for line in have if model(name, line) not in (None, line)]
        for line in wrong[:3]:
            print(f'  {name}: {line}\n  {" " * len(name)}  DIBENG: {model(name, line)}', flush=True)
        checks[f'{name}: {len(have)} lines as Windows 98 SE gave them ({count}), {len(wrong)} other than DIBENG\'s '
               f'rule'] = len(have) == count and digest(have) == want and not wrong
    for name, passed in checks.items():
        print('ok  ' if passed else 'FAIL', name, flush=True)
    print(f'Lines in {out}', flush=True)
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    sys.exit(main())
