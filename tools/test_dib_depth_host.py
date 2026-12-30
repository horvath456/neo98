#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""GetDIBits into 8, 4 and 1 bit from a true-colour bitmap; Paint's
256-colour and 16-colour bitmaps.

Paint saves a picture of fewer colours with GetDIBits: first with a null
pixel buffer, for the colour table, then for the pixels. Windows 98 makes
up the table of the depth and maps every pixel into it; the port answered
error 50 for 8 and 4 bits, and Paint reported "There is not enough memory or
resources to complete operation" and wrote no file.

tools/dib_depth_fixture.c, measured with the same program in Windows 98 SE
under QEMU: a 16x16 DIB section of 24 bits and a bitmap of the display
with 256 colours spread over the cube, each turned into 8, 4 and 1 bit.
The measurement gave these rules, which the expected values below follow
(every one of the 256 colours agreed):

- 8 bits: the table is a cube of eight reds and greens (0, 32, 64, 96, 128,
  160, 192, 255) and four blues (0, 64, 128, 255), entry r/32*32 + g/32*4 +
  b/64; a pixel is the entry of the cell its colour falls into.
- 4 bits: the sixteen VGA colours; a pixel is the nearest of them to its
  colour cut to five bits per channel, the later one on a tie.
- 1 bit: black and white, white when ((blue + red) / 2 + green) / 2 >= 127.
- biClrUsed stays zero.
- From a DIB section of 8 bits into 4: the VGA colours, each entry's nearest
  at full precision, the earlier one on a tie; into 1 bit white when red +
  green + blue >= 383. From one of 4 bits into 8: its own sixteen entries
  first and its indices unchanged (Windows 98 leaves whatever its buffer held
  in the rest of the table; Neo98 zeros).

Then Paint itself saves its empty picture with a line as a 256-colour and a
16-colour bitmap through its Save As box.

    build/analysis-venv/bin/python tools/test_dib_depth_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
        _sys.exit(77)

import os
import re
import shutil
import struct
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import win98_c  # noqa: E402

FIXED = [(0, 0, 0), (255, 255, 255), (255, 0, 0), (0, 255, 0), (0, 0, 255), (255, 255, 0), (0, 255, 255),
         (255, 0, 255), (128, 0, 0), (0, 128, 0), (0, 0, 128), (128, 128, 0), (0, 128, 128), (128, 0, 128),
         (128, 128, 128), (192, 192, 192), (192, 220, 192), (166, 202, 240), (255, 251, 240), (160, 160, 164),
         (64, 64, 64), (32, 32, 32), (224, 224, 224), (96, 96, 96)]
EIGHT, FOUR = (0, 32, 64, 96, 128, 160, 192, 255), (0, 64, 128, 255)
VGA = [(0, 0, 0), (128, 0, 0), (0, 128, 0), (128, 128, 0), (0, 0, 128), (128, 0, 128), (0, 128, 128),
       (192, 192, 192), (128, 128, 128), (255, 0, 0), (0, 255, 0), (255, 255, 0), (0, 0, 255), (255, 0, 255),
       (0, 255, 255), (255, 255, 255)]


def colour(i):
    return FIXED[i] if i < len(FIXED) else ((i * 37 + 11) & 255, (i * 91 + 13) & 255, (i * 53 + 101) & 255)


def cube(c):
    return (c[0] >> 5) * 32 + (c[1] >> 5) * 4 + (c[2] >> 6)


def vga(c):
    q = [v & 0xf8 for v in c]
    best, nearest = 0, None
    for i, p in enumerate(VGA):
        d = sum((q[k] - p[k]) ** 2 for k in range(3))
        if nearest is None or d <= nearest:
            best, nearest = i, d
    return best


def mono(c):
    return int(((c[2] + c[0]) // 2 + c[1]) // 2 >= 127)


def vga_full(c):
    best, nearest = 0, None
    for i, p in enumerate(VGA):
        d = sum((c[k] - p[k]) ** 2 for k in range(3))
        if nearest is None or d < nearest:
            best, nearest = i, d
    return best


def four_index(i):
    """The entry of pixel i of the fixture's 4-bit section."""
    byte = i // 2
    value = ((byte * 2) & 15) << 4 | ((byte * 2 + 1) & 15) if byte < 128 else 0
    return value >> 4 if i % 2 == 0 else value & 15


def palette_bits(source, depth):
    """The fixture's 8-bit section (entry i has colour(i)) and 4-bit section
    (entry e has colour(e * 15 + 7)) into another depth: 8 to 4 bits the
    nearest VGA colour at full precision, the earlier on a tie; 4 to 8 bits the
    same indices; into 1 bit white when red + green + blue >= 383."""
    stride = (16 * depth + 31) // 32 * 4
    out = bytearray(stride * 16)
    for i in range(256):
        x, row = i % 16, i // 16
        index = i if source == 'pal8' else four_index(i)
        c = colour(index) if source == 'pal8' else colour(index * 15 + 7)
        if depth == 8:
            out[row * stride + x] = index
        elif depth == 4:
            out[row * stride + x // 2] |= vga_full(c) << (4 if x % 2 == 0 else 0)
        else:
            out[row * stride + x // 8] |= int(sum(c) >= 383) << (7 - x % 8)
    return bytes(out)


def palette_table(source, depth):
    if source == 'pal4' and depth == 8:
        entries = [colour(e * 15 + 7) for e in range(16)] + [(0, 0, 0)] * 240
        return b''.join(bytes((b, g, r, 0)) for r, g, b in entries)
    return table(depth)


def table(depth):
    if depth == 8:
        entries = [(EIGHT[(i >> 5) & 7], EIGHT[(i >> 2) & 7], FOUR[i & 3]) for i in range(256)]
    elif depth == 4:
        entries = VGA
    else:
        entries = [(0, 0, 0), (255, 255, 255)]
    return b''.join(bytes((b, g, r, 0)) for r, g, b in entries)


def bits(depth):
    stride = (16 * depth + 31) // 32 * 4
    out = bytearray(stride * 16)
    for i in range(256):
        x, row, c = i % 16, i // 16, colour(i)
        if depth == 8:
            out[row * stride + x] = cube(c)
        elif depth == 4:
            out[row * stride + x // 2] |= vga(c) << (4 if x % 2 == 0 else 0)
        else:
            out[row * stride + x // 8] |= mono(c) << (7 - x % 8)
    return bytes(out)


def runs(text):
    values = {}
    for line in text.splitlines():
        m = re.match(r'([a-z0-9.]+)\.(\d+)=([0-9a-f]+)$', line.strip())
        if m and m.group(1).split('.')[-1] in ('table', 'after', 'bits'):
            values.setdefault(m.group(1), {})[int(m.group(2))] = m.group(3)
    return {k: bytes.fromhex(''.join(v[i] for i in sorted(v))) for k, v in values.items()}


def host(binary, out, drive, exe, env):
    with (out / 'log.txt').open('ab') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', exe, '--quiet',
                        '--system-tree', str(drive), '--drive-c', str(drive), '--registry', str(out / 'c.registry'),
                        '--crash-report-dir', str(out / 'reports')], cwd=out, env=env, stdout=log,
                       stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=240)


def main():
    pristine = win98_c.use_pristine()
    out = neo98.output_directory('dib-depth')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = out / 'c'
    subprocess.run([*__import__('test_support').CLONE, f'{pristine}/.', str(drive)], check=True)
    if win98_c.journal(pristine).is_file():
        shutil.copyfile(win98_c.journal(pristine), out / 'c.registry')
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/dib_depth_fixture.c'), '-ffreestanding',
                    '-fno-builtin', '-nostartfiles', '-nostdlib', '-Wl,-e,_mainCRTStartup', '-mwindows',
                    '-luser32', '-lkernel32', '-lgdi32', '-o', str(drive / 'DIBDEPTH.EXE')], check=True)
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='60',
               NEO98_KEYMAP='US', NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(key, None)
    host(binary, out, drive, 'C:\\DIBDEPTH.EXE', env)
    written = win98_c.path('C:\\DIBDEPTH.TXT', drive)
    text = written.read_text(errors='replace') if written else ''
    got = dict(line.split('=', 1) for line in text.splitlines() if '=' in line)
    data = runs(text)
    checks = {'the fixture ran to its end': got.get('done') == '1'}
    for source in ('section', 'ddb'):
        for depth in (8, 4, 1):
            name = f'{source}.{depth}'
            checks[f'{name}: lines {got.get(name + ".lines")}, biClrUsed {got.get(name + ".used")}'] = \
                got.get(name + '.lines') == '10' and got.get(name + '.query') == '10' and got.get(name + '.used') == '0'
            checks[f'{name}: the table of the depth'] = data.get(name + '.table') == table(depth) and \
                data.get(name + '.after') == table(depth)
            checks[f'{name}: every pixel mapped as Windows 98 does'] = data.get(name + '.bits') == bits(depth)
    for source, depths in (('pal8', (4, 1)), ('pal4', (8, 1))):
        for depth in depths:
            name = f'{source}.{depth}'
            checks[f'{name}: lines {got.get(name + ".lines")}, biClrUsed {got.get(name + ".used")}'] = \
                got.get(name + '.lines') == '10' and got.get(name + '.used') == '0'
            checks[f'{name}: the table'] = data.get(name + '.table') == palette_table(source, depth)
            checks[f'{name}: every pixel mapped as Windows 98 does'] = \
                data.get(name + '.bits') == palette_bits(source, depth)

    # Paint: File, Save As, "Save as type" one place up (from 24 bits to 256
    # colours, then from 256 to 16 colours), a name, Enter, and Yes to the
    # warning that colours may be lost.
    steps = ['1:wait=|untitled - Paint']
    t = 3.0
    for name in ('P256', 'P16'):
        steps += [f'{t}:keydown=a4', f'{t + 0.1}:key=46', f'{t + 0.2}:keyup=a4', f'{t + 0.5}:key=41',
                  f'{t + 1}:wait=|Save As', f'{t + 2}:keydown=a4', f'{t + 2.1}:key=54', f'{t + 2.2}:keyup=a4',
                  f'{t + 2.5}:key=26']
        steps += [f'{t + 3.5}:keydown=a4', f'{t + 3.6}:key=4e', f'{t + 3.7}:keyup=a4', f'{t + 4}:type=C:\\{name}',
                  f'{t + 5}:key=0d', f'{t + 7}:key=0d', f'{t + 7.5}:waitfile={drive}/{name}.bmp']
        t += 11
    env['NEO98_HOST_INPUT'] = ';'.join(steps) + f';{t + 2}:menu=quit'
    env['NEO98_HOST_DEADLINE'] = str(int(t + 60))
    host(binary, out, drive, 'C:\\Program Files\\Accessories\\MSPAINT.EXE', env)
    for name, depth in (('P256', 8), ('P16', 4)):
        path = win98_c.path(f'C:\\{name}.bmp', drive)
        header = path.read_bytes()[:54 + (4 << depth)] if path else b''
        count = struct.unpack_from('<H', header, 28)[0] if len(header) >= 54 else 0
        checks[f'Paint saved {name}.bmp with {count} bits per pixel'] = count == depth
        checks[f'{name}.bmp has the table of {depth} bits'] = header[54:54 + (4 << depth)] == table(depth)
    shutil.rmtree(drive, ignore_errors=True)
    for name, passed in checks.items():
        print('ok  ' if passed else 'FAIL', name, flush=True)
    if not all(checks.values()):
        print('    log:', out / 'log.txt')
    print(f'dib depth host: {sum(map(bool, checks.values()))} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    raise SystemExit(main())
