#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The MS-DOS window made larger and smaller, compared with Windows 98 SE and
Windows 95 OSR2.

tools/dos_resize_fixture.c starts a DOS program (tools/dos_probe_fixture.asm)
without a PIF (the font Auto) and with a PIF of the raster font 8 x 12, and
gives the window sizes by SetWindowPos: larger, smaller by steps, very small,
its size again, maximized and restored; then it sizes a window with the keys
of Size. Measured in the real Windows with the same program
(docs/DOS-WINDOW-START.md):

- WINOLDAP's window has WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN and
  WS_EX_ACCEPTFILES, a sizing frame of 4 pixels; the text lies in its child
  "ttyGrab" with a sunken edge (WS_EX_CLIENTEDGE) below the toolbar;
- every size asked of the window chooses the font Auto again for that area,
  and the window is then no larger than the text in it with the edge, the
  toolbar and the scroll bars it needs; a direction smaller than the text
  keeps the size asked and the text area shows a scroll bar for it.

The window's place is not compared (where USER puts a window of
CW_USEDEFAULT: tools/test_dos_window_host.py), nor the keys of Size beyond
the first edge: taking the bottom edge up, WINOLDAP of Windows 98 narrows
the window by a rule not found yet (docs/DOS-WINDOW-START.md).

The same fixture compares the size list of the Font page and of the
toolbar's box (PIFMGR's table: the OEM font's 8 x 12 first, then the
WOAFont's sizes, the TrueType ones after them, item data and text as
PIFMGR gives them) and the caption of programs started in different ways
(Windows 98 only).

    build/analysis-venv/bin/python tools/test_dos_resize_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    _missing = [_t for _t in ['i686-w64-mingw32-gcc', 'nasm'] if not _shutil.which(_t)]
    if _missing:  # the fixtures are built with them; docs/BUILDING.md
        print('SKIP: needs ' + ', '.join(_missing))
        _sys.exit(77)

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

DESKTOP = (640, 480)
# The window after each step at 640 x 480 with a work area 452 high: its
# size, client area, text area ("ttyGrab", window rectangle), scroll bars of
# the text area, styles (measured with WS_VISIBLE and WS_CLIPSIBLINGS).
EXPECTED98 = {
    'size.auto.open': '492x309 client 484x282 text 484x254 bars none style 16cf0000 ex 110',
    'size.auto.larger': '572x359 client 564x332 text 564x304 bars none style 16cf0000 ex 110',
    'size.auto.wider': '492x309 client 484x282 text 484x254 bars none style 16cf0000 ex 110',
    'size.auto.w90': '412x259 client 404x232 text 404x204 bars none style 16cf0000 ex 110',
    'size.auto.w75': '332x209 client 324x182 text 324x154 bars none style 16cf0000 ex 110',
    'size.auto.w66': '252x184 client 244x157 text 244x129 bars none style 16cf0000 ex 110',
    'size.auto.w50': '188x154 client 180x127 text 180x99 bars down style 16cf0000 ex 110',
    'size.auto.narrow': '172x159 client 164x132 text 164x104 bars none style 16cf0000 ex 110',
    'size.auto.short': '492x154 client 484x127 text 484x99 bars both style 16cf0000 ex 110',
    'size.auto.tiny': '160x100 client 152x73 text 152x45 bars both style 16cf0000 ex 110',
    'size.auto.again': '492x309 client 484x282 text 484x254 bars none style 16cf0000 ex 110',
    'size.auto.larger2': '652x409 client 644x382 text 644x354 bars none style 16cf0000 ex 110',
    'size.auto.max': '652x409 client 644x382 text 644x354 bars none style 17cf0000 ex 110',
    'size.auto.restored': '652x409 client 644x382 text 644x354 bars none style 16cf0000 ex 110',
    'size.fixed.open': '492x349 client 484x322 text 484x294 bars both style 16cf0000 ex 110',
    'size.fixed.larger': '612x375 client 604x348 text 604x320 bars across style 16cf0000 ex 110',
    'size.fixed.wider': '612x349 client 604x322 text 604x294 bars both style 16cf0000 ex 110',
    'size.fixed.w90': '442x314 client 434x287 text 434x259 bars both style 16cf0000 ex 110',
    'size.fixed.w75': '369x261 client 361x234 text 361x206 bars both style 16cf0000 ex 110',
    'size.fixed.w66': '328x232 client 320x205 text 320x177 bars both style 16cf0000 ex 110',
    'size.fixed.w50': '246x174 client 238x147 text 238x119 bars both style 16cf0000 ex 110',
    'size.fixed.narrow': '246x349 client 238x322 text 238x294 bars both style 16cf0000 ex 110',
    'size.fixed.short': '492x174 client 484x147 text 484x119 bars both style 16cf0000 ex 110',
    'size.fixed.tiny': '160x100 client 152x73 text 152x45 bars both style 16cf0000 ex 110',
    'size.fixed.again': '492x349 client 484x322 text 484x294 bars both style 16cf0000 ex 110',
    'size.fixed.larger2': '652x359 client 644x332 text 644x304 bars none style 16cf0000 ex 110',
    'size.fixed.max': '652x359 client 644x332 text 644x304 bars none style 17cf0000 ex 110',
    'size.fixed.restored': '652x359 client 644x332 text 644x304 bars none style 16cf0000 ex 110',
    'key.open': '492x309 client 484x282 text 484x254 bars none style 16cf0000 ex 110',
    'key.left': '332x234 client 324x207 text 324x179 bars none style 16cf0000 ex 110',
}
EXPECTED95 = {
    'size.auto.open': '492x259 client 484x232 text 484x204 bars none style 16cf0000 ex 110',
    'size.auto.larger': '492x259 client 484x232 text 484x204 bars none style 16cf0000 ex 110',
    'size.auto.wider': '492x259 client 484x232 text 484x204 bars none style 16cf0000 ex 110',
    'size.auto.w90': '332x209 client 324x182 text 324x154 bars none style 16cf0000 ex 110',
    'size.auto.w75': '348x194 client 340x167 text 340x139 bars down style 16cf0000 ex 110',
    'size.auto.w66': '328x172 client 320x145 text 320x117 bars both style 16cf0000 ex 110',
    'size.auto.w50': '246x129 client 238x102 text 238x74 bars both style 16cf0000 ex 110',
    'size.auto.narrow': '246x259 client 238x232 text 238x204 bars both style 16cf0000 ex 110',
    'size.auto.short': '492x129 client 484x102 text 484x74 bars both style 16cf0000 ex 110',
    'size.auto.tiny': '160x100 client 152x73 text 152x45 bars both style 16cf0000 ex 110',
    'size.auto.again': '492x259 client 484x232 text 484x204 bars none style 16cf0000 ex 110',
    'size.auto.larger2': '572x409 client 564x382 text 564x354 bars none style 16cf0000 ex 110',
    'size.auto.max': '648x459 client 640x432 text 644x404 bars none style 17cf0000 ex 110',
    'size.auto.restored': '572x409 client 564x382 text 564x354 bars none style 16cf0000 ex 110',
    'size.fixed.open': '492x349 client 484x322 text 484x294 bars both style 16cf0000 ex 110',
    'size.fixed.larger': '612x375 client 604x348 text 604x320 bars across style 16cf0000 ex 110',
    'size.fixed.wider': '612x349 client 604x322 text 604x294 bars both style 16cf0000 ex 110',
    'size.fixed.w90': '442x314 client 434x287 text 434x259 bars both style 16cf0000 ex 110',
    'size.fixed.w75': '369x261 client 361x234 text 361x206 bars both style 16cf0000 ex 110',
    'size.fixed.w66': '328x232 client 320x205 text 320x177 bars both style 16cf0000 ex 110',
    'size.fixed.w50': '246x174 client 238x147 text 238x119 bars both style 16cf0000 ex 110',
    'size.fixed.narrow': '246x349 client 238x322 text 238x294 bars both style 16cf0000 ex 110',
    'size.fixed.short': '492x174 client 484x147 text 484x119 bars both style 16cf0000 ex 110',
    'size.fixed.tiny': '160x100 client 152x73 text 152x45 bars both style 16cf0000 ex 110',
    'size.fixed.again': '492x349 client 484x322 text 484x294 bars both style 16cf0000 ex 110',
    'size.fixed.larger2': '652x359 client 644x332 text 644x304 bars none style 16cf0000 ex 110',
    'size.fixed.max': '652x359 client 644x332 text 644x304 bars none style 17cf0000 ex 110',
    'size.fixed.restored': '652x359 client 644x332 text 644x304 bars none style 16cf0000 ex 110',
    'key.open': '492x259 client 484x232 text 484x204 bars none style 16cf0000 ex 110',
    'key.left': '332x209 client 324x182 text 324x154 bars none style 16cf0000 ex 110',
}


# The size list of the Font page of the running window's sheet and the box
# of its toolbar, every item: its data, the length and the text of its string
# (a tab shows as "|"; Auto begins with a byte 01h).
FONT98 = [
    'fffe,5,"\x01Auto"',
    '40040,8,"| 2|x| 4"',
    '50048,8,"| 3|x| 5"',
    '8,8,"| 4|x| 6"',
    '70058,8,"| 4|x| 7"',
    '80060,8,"| 5|x| 8"',
    '90068,8,"| 5|x| 9"',
    '10,8,"| 5|x|12"',
    '18,8,"| 6|x| 8"',
    'a0070,8,"| 6|x|10"',
    'b0078,8,"| 7|x|11"',
    '20,8,"| 7|x|12"',
    '38,8,"| 8|x| 8"',
    '0,8,"| 8|x|12"',
    'd0088,8,"| 8|x|13"',
    'e0090,8,"| 8|x|14"',
    'f0098,8,"| 9|x|15"',
    '1000a0,8,"|10|x|16"',
    '28,8,"|10|x|18"',
    '1200a8,8,"|11|x|18"',
    '30,8,"|12|x|16"',
    '1400b0,8,"|12|x|20"',
    '1600b8,8,"|13|x|22"',
]
FONT95 = [
    'fffe,5,"\x01Auto"',
    '8,8,"| 4|x| 6"',
    '10,8,"| 5|x|12"',
    '18,8,"| 6|x| 8"',
    'd0048,8,"| 6|x|12"',
    '20,8,"| 7|x|12"',
    'e0050,8,"| 7|x|14"',
    'f0058,8,"| 7|x|15"',
    '38,8,"| 8|x| 8"',
    '0,8,"| 8|x|12"',
    '100060,8,"| 8|x|16"',
    '28,8,"|10|x|18"',
    '140070,8,"|10|x|20"',
    '30,8,"|12|x|16"',
    '160078,8,"|12|x|22"',
]
# The caption of a program as it runs: started by WinExec with and without
# parameters, with a PIF of its own (its title the program's name, a title
# of its own, parameters, memory settings, the environment's size, "Close
# on exit"), without one, its PIF started, ShellExecute, CreateProcess, the
# name alone in the current folder. "" where no window came.
TITLE98 = {
    'setpif.args': '"SETPIF"',
    'setpif.none': '"SETPIF"',
    'setpif.two': '"SETPIF"',
    'ownt.args': '"Own Title"',
    'ownt.none': '"Own Title"',
    'parms.none': '"PARMS"',
    'parms.args': '"PARMS"',
    'long.args': '"LONGNAME"',
    'nopif.args': '"NOPIF"',
    'nopif.none': '"NOPIF"',
    'pif.none': '""',
    'pif.args': '""',
    'shell.args': '"SETPIF"',
    'shellpif.args': '""',
    'process.args': '"SETPIF"',
    'process.none': '"SETPIF"',
    'bare.args': '"SETPIF"',
    'bare.none': '""',
    'conv.args': '"TCONV"',
    'conv.none': '"TCONV"',
    'xms.args': '"TXMS"',
    'xms.none': '"TXMS"',
    'env.args': '"TENV - TENV"',
    'env.none': '"TENV - TENV"',
    'close.args': '"TCLOSE"',
    'close.none': '"TCLOSE"',
    'all.args': '"TALL - TALL"',
    'all.none': '"TALL - TALL"',
}


def state(line):
    """The compared form of a line of the fixture."""
    m = re.match(r'(-?\d+),(-?\d+),(-?\d+),(-?\d+) client (\d+)x(\d+) grab (-?\d+),(-?\d+),(-?\d+),(-?\d+) '
                 r'style ([0-9a-f]+) ex ([0-9a-f]+) .* grabstyle ([0-9a-f]+)', line or '')
    if not m:
        return None
    g = m.groups()
    width, height = int(g[2]) - int(g[0]), int(g[3]) - int(g[1])
    text = f'{int(g[8]) - int(g[6])}x{int(g[9]) - int(g[7])}'
    bars = {0: 'none', 0x100000: 'across', 0x200000: 'down', 0x300000: 'both'}[int(g[12], 16) & 0x300000]
    return f'{width}x{height} client {g[4]}x{g[5]} text {text} bars {bars} style {g[10]} ex {g[11]}'


def run(out, binary, part):
    drive = out / f'c-{part}'
    shutil.rmtree(drive, ignore_errors=True)
    subprocess.run([*__import__('test_support').CLONE, f'{win98_c.use_pristine()}/.', str(drive)], check=True)
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    for name in ('DOSSIZE.EXE', 'DOSPROBE.COM'):
        shutil.copy(out / name, drive / name)
    (drive / 'DOSSIZE.ONE').write_text(part)  # the part of the fixture to run
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='900',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'), NEO98_KEYMAP='US')
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(key, None)
    log_path = out / f'log-{part}.txt'
    with log_path.open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\DOSSIZE.EXE',
                        '--quiet', '--desktop', f'{DESKTOP[0]}x{DESKTOP[1]}', '--system-tree', str(drive),
                        '--drive-c', str(drive), '--registry', str(out / f'c-{part}.registry'),
                        '--crash-report-dir', str(out / 'reports')],
                       cwd=out, env=env, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=1200)
    written = win98_c.path('C:\\DOSSIZE.TXT', drive)
    got = dict(line.split('=', 1) for line in (written.read_text(errors='replace').splitlines() if written else [])
               if '=' in line)
    shutil.rmtree(drive, ignore_errors=True)
    return got, log_path


def main():
    out = neo98.output_directory('dos-resize')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    subprocess.run(['nasm', '-f', 'bin', str(ROOT / 'tools/dos_probe_fixture.asm'), '-o', str(out / 'DOSPROBE.COM')],
                   check=True)
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/dos_resize_fixture.c'),
                    '-ffreestanding', '-fno-builtin', '-nostartfiles', '-nostdlib', '-Wl,-e,_mainCRTStartup',
                    '-mwindows', '-luser32', '-lkernel32', '-lgdi32', '-lshell32', '-o', str(out / 'DOSSIZE.EXE')],
                   check=True)
    windows95 = win98_c.kernel_version(win98_c.use_pristine()) < (4, 10)
    name = 'Windows 95' if windows95 else 'Windows 98'
    checks = {}
    logs = []
    def check(label, mine, value):
        checks[label if mine == value else f'{label}\n      got      {mine}\n      expected {value}'] = mine == value

    for part in ('size', 'key'):
        got, log = run(out, binary, part)
        logs.append(log)
        for key, value in (EXPECTED95 if windows95 else EXPECTED98).items():
            if key.startswith(part + '.'):
                check(f'{key}: as in {name}', state(got.get(key)), value)
    got, log = run(out, binary, 'font')
    logs.append(log)
    font = FONT95 if windows95 else FONT98
    for where in ('list', 'box'):
        count = got.get(f'font.{where}.count', '').split(',')[0]
        check(f'font.{where}: {len(font)} sizes with Auto, as in {name}', count, str(len(font)))
        items = [got.get(f'font.{where}.item{i}') for i in range(len(font))]
        check(f'font.{where}: the data, the length and the text of every item as in {name}', items, font)
    if not windows95:
        got, log = run(out, binary, 'title')
        logs.append(log)
        for key, value in TITLE98.items():
            check(f'title.{key}: as in {name}', got.get(f'title.{key}.title'), value)
    for label, passed in checks.items():
        print('ok  ' if passed else 'FAIL', label, flush=True)
    if not all(checks.values()):
        print('    logs:', ' '.join(str(p) for p in logs))
    print(f'dos resize host: {sum(checks.values())} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    sys.exit(main())
