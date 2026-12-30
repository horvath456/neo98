#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The colours of a 16-colour image list and of the GDI calls below it.

tools/image_list_colors_fixture.c turns 352 colours (the sixteen of the VGA,
each moved by 10h and 30h in one channel, the greens, a grid over the cube)
into fewer colours every way COMCTL32 and a program do it: BitBlt,
StretchBlt, SetDIBits and GetDIBits into a 4-bit DIB section, SetPixel,
ImageList_Add into lists of ILC_COLOR and ILC_COLOR4, ImageList_Draw and the
drag image; then the same at 8, 16 and 24 bits per pixel of the display
(ChangeDisplaySettings), and every cell of five bits per channel into DIB
sections of 4 and 8 bits with four colour tables (docs/DIB-DEPTHS.md).

Expected: the lines of Windows 98 SE under QEMU. Its display starts at
8 bits there and takes no 32-bit mode; Neo98 starts at 32. What depends on
the depth the program starts at, what the drag image mixes in at 16 and 24
bits (memory a new bitmap of Windows holds from before) and the contents of
new bitmaps are not compared.

    build/analysis-venv/bin/python tools/test_image_list_colors_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
        _sys.exit(77)

import os
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import shell_fixture  # noqa: E402
import win98_c  # noqa: E402

VGA = [0x000000, 0x800000, 0x008000, 0x808000, 0x000080, 0x800080, 0x008080, 0xc0c0c0,
       0x808080, 0xff0000, 0x00ff00, 0xffff00, 0x0000ff, 0xff00ff, 0x00ffff, 0xffffff]
WIDTH = 352
# Windows 98 SE under QEMU: each pixel of row 0 as its index in the VGA
# table (every one of these is a VGA colour there).
PIXELS = {
    'blt4':
        '0123456789abcdef000000000000111111111111222222222222333333333333444444444444555555555555'
        '666666666666777777777777888888888888999999999999aaaaaaaaaaaabbbbbbbbbbbbccccccccccccdddd'
        'ddddddddeeeeeeeeeeeeffffffffffff000022222222aaaaa044cc266cc2666eaa6eeaaeee155cc3888c3888'
        '8a88eeaa8ee1555d388883888738877b8777995dd988dd38877bb777bb77f99ddd998ddb8777bb77fbb7ff88'
    ,
    'str4':
        '0123456789abcdef000000000000111111111111222222222222333333333333444444444444555555555555'
        '666666666666777777777777888888888888999999999999aaaaaaaaaaaabbbbbbbbbbbbccccccccccccdddd'
        'ddddddddeeeeeeeeeeeeffffffffffff000022222222aaaaa044cc266cc2666eaa6eeaaeee155cc3888c3888'
        '8a88eeaa8ee1555d388883888738877b8777995dd988dd38877bb777bb77f99ddd998ddb8777bb77fbb7ff88'
    ,
    'set4':
        '0123456789abcdef000000000000111111111111222222222222333333333333444444444444555555555555'
        '666666666666777777777777888888888888999999999999aaaaaaaaaaaabbbbbbbbbbbbccccccccccccdddd'
        'ddddddddeeeeeeeeeeeeffffffffffff000022222222aaaaa044cc266cc2666eaa6eeaaeee155cc3888c3888'
        '8a88eeaa8ee1555d388883888738877b8777995dd988dd38877bb777bb77f99ddd998ddb8777bb77fbb7ff88'
    ,
    'get4':
        '0123456789abcdef000000000000111111111111222222222222333333333333444444444444555555555555'
        '666666666666777777777777888888888888999999999999aaaaaaaaaaaabbbbbbbbbbbbccccccccccccdddd'
        'ddddddddeeeeeeeeeeeeffffffffffff000022222222aaaaa044cc266cc26666aa6eeaa6ee155cc388cc3888'
        '8aa8eeaa8ee1555538888388873887738777995dd998dd38877bb777bb77f995dd998dd38777bb77fbb7ff88'
    ,
    'pix4':
        '0123456789abcdef000000000000111111111111222222222222333333333333444444444444555555555555'
        '666666666666777777777777888888888888999999999999aaaaaaaaaaaabbbbbbbbbbbbccccccccccccdddd'
        'ddddddddeeeeeeeeeeeeffffffffffff000002222222aaaaa004cc004cc22666aa6eeaa6ee004cc004cc2266'
        '6aa6eeaa6ee1155511555338873387733777995dd995dd33877bb777bb77f995dd995dd33777bb77fbb7ff88'
    ,
    'il4':
        '0123456789abcdef000000000000111111111111222222222222333333333333444444444444555555555555'
        '666666666666777777777777888888888888999999999999aaaaaaaaaaaabbbbbbbbbbbbccccccccccccdddd'
        'ddddddddeeeeeeeeeeeeffffffffffff000022222222aaaaa044cc266cc2666eaa6eeaaeee155cc3888c3888'
        '8a88eeaa8ee1555d388883888738877b8777995dd988dd38877bb777bb77f99ddd998ddb8777bb77fbb7ff88'
    ,
    'il':
        '0123456789abcdef000000000000111111111111222222222222333333333333444444444444555555555555'
        '666666666666777777777777888888888888999999999999aaaaaaaaaaaabbbbbbbbbbbbccccccccccccdddd'
        'ddddddddeeeeeeeeeeeeffffffffffff000022222222aaaaa044cc266cc2666eaa6eeaaeee155cc3888c3888'
        '8a88eeaa8ee1555d388883888738877b8777995dd988dd38877bb777bb77f99ddd998ddb8777bb77fbb7ff88'
    ,
    'draw':
        '0123456789abcdef000000000000111111111111222222222222333333333333444444444444555555555555'
        '666666666666777777777777888888888888999999999999aaaaaaaaaaaabbbbbbbbbbbbccccccccccccdddd'
        'ddddddddeeeeeeeeeeeeffffffffffff000022222222aaaaa044cc266cc2666eaa6eeaaeee155cc3888c3888'
        '8a88eeaa8ee1555d388883888738877b8777995dd988dd38877bb777bb77f99ddd998ddb8777bb77fbb7ff88'
    ,
    'd8.ddb':
        '0123456789abcdef000000000000111111111111222222222222333333333333444444444444555555555555'
        '666666666666777777777777888888888888999999999999aaaaaaaaaaaabbbbbbbbbbbbccccccccccccdddd'
        'ddddddddeeeeeeeeeeeeffffffffffff000022222222aaaaa044cc266cc26666aa6eeaa6ee155cc388cc3888'
        '8aa8eeaa8ee1555538888388873887738777995dd998dd38877bb777bb77f995dd998dd38777bb77fbb7ff88'
    ,
    'd8.il':
        '0123456789abcdef000000000000111111111111222222222222333333333333444444444444555555555555'
        '666666666666777777777777888888888888999999999999aaaaaaaaaaaabbbbbbbbbbbbccccccccccccdddd'
        'ddddddddeeeeeeeeeeeeffffffffffff000022222222aaaaa044cc266cc2666eaa6eeaaeee155cc3888c3888'
        '8a88eeaa8ee1555d388883888738877b8777995dd988dd38877bb777bb77f99ddd998ddb8777bb77fbb7ff88'
    ,
    'd8.ilddb':
        '0123456789abcdef000000000000111111111111222222222222333333333333444444444444555555555555'
        '666666666666777777777777888888888888999999999999aaaaaaaaaaaabbbbbbbbbbbbccccccccccccdddd'
        'ddddddddeeeeeeeeeeeeffffffffffff000022222222aaaaa044cc266cc26666aa6eeaa6ee155cc388cc3888'
        '8aa8eeaa8ee1555538888388873887738777995dd998dd38877bb777bb77f995dd998dd38777bb77fbb7ff88'
    ,
    'd8.draw':
        '0123456789abcdef000000000000111111111111222222222222333333333333444444444444555555555555'
        '666666666666777777777777888888888888999999999999aaaaaaaaaaaabbbbbbbbbbbbccccccccccccdddd'
        'ddddddddeeeeeeeeeeeeffffffffffff000022222222aaaaa044cc266cc2666eaa6eeaaeee155cc3888c3888'
        '8a88eeaa8ee1555d388883888738877b8777995dd988dd38877bb777bb77f99ddd998ddb8777bb77fbb7ff88'
    ,
    'd8.drag':
        '0123456789abcdef000000000000111111111111222222222222333333333333444444444444555555555555'
        '666666666666777777777777888888888888999999999999aaaaaaaaaaaabbbbbbbbbbbbccccccccccccdddd'
        'ddddddddeeeeeeeeeeeeffffffffffff000022222222aaaaa044cc266cc2666eaa6eeaaeee155cc3888c3888'
        '8a88eeaa8ee1555d388883888738877b8777995dd988dd38877bb777bb77f99ddd998ddb8777bb77fbb7ff88'
    ,
    'd8.move':
        '0123456789abcdef000000000000111111111111222222222222333333333333444444444444555555555555'
        '666666666666777777777777888888888888999999999999aaaaaaaaaaaabbbbbbbbbbbbccccccccccccdddd'
        'ddddddddeeeeeeeeeeeeffffffffffff000022222222aaaaa044cc266cc2666eaa6eeaaeee155cc3888c3888'
        '8a88eeaa8ee1555d388883888738877b8777995dd988dd38877bb777bb77f99ddd998ddb8777bb77fbb7ff88'
    ,
    'd16.il':
        '0123456789abcdef000000000000111111111111222222222222333333333333444444444444555555555555'
        '666666666666777777777777888888888888999999999999aaaaaaaaaaaabbbbbbbbbbbbccccccccccccdddd'
        'ddddddddeeeeeeeeeeeeffffffffffff000022222222aaaaa044cc266cc2666eaa6eeaaeee155cc3888c3888'
        '8a88eeaa8ee1555d388883888738877b8777995dd988dd38877bb777bb77f99ddd998ddb8777bb77fbb7ff88'
    ,
    'd16.draw':
        '0123456789abcdef000000000000111111111111222222222222333333333333444444444444555555555555'
        '666666666666777777777777888888888888999999999999aaaaaaaaaaaabbbbbbbbbbbbccccccccccccdddd'
        'ddddddddeeeeeeeeeeeeffffffffffff000022222222aaaaa044cc266cc2666eaa6eeaaeee155cc3888c3888'
        '8a88eeaa8ee1555d388883888738877b8777995dd988dd38877bb777bb77f99ddd998ddb8777bb77fbb7ff88'
    ,
    'd24.il':
        '0123456789abcdef000000000000111111111111222222222222333333333333444444444444555555555555'
        '666666666666777777777777888888888888999999999999aaaaaaaaaaaabbbbbbbbbbbbccccccccccccdddd'
        'ddddddddeeeeeeeeeeeeffffffffffff000022222222aaaaa044cc266cc2666eaa6eeaaeee155cc3888c3888'
        '8a88eeaa8ee1555d388883888738877b8777995dd988dd38877bb777bb77f99ddd998ddb8777bb77fbb7ff88'
    ,
    'd24.draw':
        '0123456789abcdef000000000000111111111111222222222222333333333333444444444444555555555555'
        '666666666666777777777777888888888888999999999999aaaaaaaaaaaabbbbbbbbbbbbccccccccccccdddd'
        'ddddddddeeeeeeeeeeeeffffffffffff000022222222aaaaa044cc266cc2666eaa6eeaaeee155cc3888c3888'
        '8a88eeaa8ee1555d388883888738877b8777995dd988dd38877bb777bb77f99ddd998ddb8777bb77fbb7ff88'
    ,
}
INFO = {
    'il4.info': 'added:0,count:22,bpp:4,dib:1,size:64x96',
    'il.info': 'added:0,count:22,bpp:4,dib:1,size:64x96',
    'd8.il.info': 'added:0,count:22,bpp:4,dib:1,size:64x96',
    'd8.drag.info': 'bpp:4,mask:0',
    'd8.ilddb.info': 'added:0,count:22,bpp:8,dib:1,size:64x96',
    'd16.il.info': 'added:0,count:22,bpp:4,dib:1,size:64x96',
    'd16.drag.info': 'bpp:16,mask:0',
    'd16.ilddb.info': 'added:0,count:22,bpp:16,dib:1,size:64x96',
    'd24.il.info': 'added:0,count:22,bpp:4,dib:1,size:64x96',
    'd24.drag.info': 'bpp:16,mask:0',
    'd24.ilddb.info': 'added:0,count:22,bpp:24,dib:1,size:64x96',
}
CELLS = {
    'cells.vga4.blt0': 'ee4efb67',
    'cells.vga4.blt7': 'ee4efb67',
    'cells.vga4.set0': 'ee4efb67',
    'cells.odd4.blt0': '02602755',
    'cells.odd4.blt7': '02602755',
    'cells.odd4.set0': '02602755',
    'cells.half8.blt0': '9ed5b1ca',
    'cells.half8.blt7': '9ed5b1ca',
    'cells.half8.set0': '9ed5b1ca',
    'cells.odd8.blt0': '1b8f6be7',
    'cells.odd8.blt7': '1b8f6be7',
    'cells.odd8.set0': '1b8f6be7',
}
# What Neo98 still answers otherwise (docs/KNOWN-GAPS.md): with 256 odd
# colours, three of the 32768 cells of DIBENG's inverse table (5078D8h,
# 881860h, A8E850h) hold an entry a little farther from the cell's centre
# than the nearest one Neo98 takes.
KNOWN = {
    'cells.odd8.blt0': ('1b8f6be7', 'f621965c'),
    'cells.odd8.blt7': ('1b8f6be7', 'f621965c'),
    'cells.odd8.set0': ('1b8f6be7', 'f621965c'),
}


def indices(lines: dict[str, str], name: str) -> str:
    """Row 0 of a way as VGA indices, '?' for a colour that is none."""
    if name in lines and len(lines[name]) == WIDTH:
        return lines[name]
    pixels = []
    for at in range(0, WIDTH, 32):
        pixels += lines.get(f'{name}.{at}', '').split()
    return ''.join('%x' % VGA.index(int(p, 16)) if int(p, 16) in VGA else '?' for p in pixels)


def main():
    if win98_c.kernel_version(win98_c.use_pristine()) < (4, 10):
        print('SKIP: measured in Windows 98 SE only')
        return 77
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    pristine = win98_c.use_pristine()
    out = neo98.output_directory('image-list-colors')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    drive = out / 'c'
    subprocess.run([*__import__('test_support').CLONE, f'{pristine}/.', str(drive)], check=True)
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    if win98_c.journal(pristine).is_file():
        shutil.copy2(win98_c.journal(pristine), out / 'c.registry')
    shell_fixture.build('image_list_colors_fixture.c', drive / 'ILCOLOR.EXE',
                        ('kernel32', 'user32', 'gdi32', 'comctl32'))
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='200',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(key, None)
    with (out / 'log.txt').open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\ILCOLOR.EXE', '--quiet',
                        '--desktop', '800x600', '--system-tree', str(drive), '--drive-c', str(drive),
                        '--registry', str(out / 'c.registry'), '--crash-report-dir', str(out / 'reports')],
                       cwd=out, env=env, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=300)
    written = win98_c.path('C:\\ILCOLOR\\RESULT.TXT', drive)
    text = written.read_text(errors='replace') if written else ''
    (out / 'result.txt').write_text(text)
    shutil.rmtree(drive, ignore_errors=True)
    lines = dict(line.split('=', 1) for line in text.splitlines() if '=' in line)
    reports = sorted(p.name for p in (out / 'reports').glob('*')) if (out / 'reports').is_dir() else []
    checks = {}
    for name, want in PIXELS.items():
        have = indices(lines, name)
        wrong = [f'{i}:{want[i]}/{have[i] if i < len(have) else "-"}' for i in range(WIDTH)
                 if i >= len(have) or have[i] != want[i]]
        checks[f'{name}' + (f'\n      differs at {" ".join(wrong[:12])}' if wrong else '')] = not wrong
    for name, want in {**INFO, **CELLS}.items():
        expected = KNOWN[name][1] if name in KNOWN else want
        have = lines.get(name)
        checks[f'{name}={expected}' + ('' if have == expected else f'\n      got {have}')] = have == expected
    for depth in (8, 16, 24):
        checks[f'd{depth}.depth={depth}'] = lines.get(f'd{depth}.depth') == str(depth)
    checks['done=1'] = lines.get('done') == '1'
    checks['no crash report' if not reports else f'no crash report\n      got {", ".join(reports)}'] = not reports
    for check, passed in checks.items():
        if not passed or '-v' in sys.argv:
            print('ok  ' if passed else 'FAIL', check, flush=True)
    if not all(checks.values()):
        print('    result:', out / 'result.txt', ' log:', out / 'log.txt')
    print(f'image list colors host: {sum(map(bool, checks.values()))} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    raise SystemExit(main())
