#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Where an MS-DOS window opens and how large, what a size chosen in its
toolbar's box does, and USER's frame tracking, compared with Windows 98 SE.

tools/dos_window_fixture.c measures, with a DOS program of its own
(tools/dos_probe_fixture.asm), at 640 x 480 with a work area 452 high:

- track: a window of its own whose WM_SIZING moves the edge back to a
  multiple of 50 pixels, sized by the keys of Size and by the mouse: the
  rectangle each WM_SIZING is given;
- place: windows of its own created with CW_USEDEFAULT and MS-DOS windows
  started between them, in turn: where each opens;
- win: PIFs whose WIN group holds a size and a place, a window moved and
  sized before it closes: where and how large it opens, and the WIN group
  WINOLDAP leaves;
- box: sizes chosen in the toolbar's box with the mouse and the keys;
- cap: at 1024 x 768, the window of Auto as it opens with fresh PIFs of
  other cells and window sizes;
- more: the notifications of the box WINOLDAP takes, Auto chosen, a window
  asked to be larger than the screen, the place a window leaves in its PIF;
- lines: at 1024 x 768, a PIF of 50 lines;
- dossize: tools/dos_resize_fixture.c's keys of Size (the text area taken
  to no height shows the horizontal bar alone, made wider the vertical one);
- maxplace: the place a window keeps in a PIF of its own when it closes as
  it opened, maximized, and restored, and the window it opens again;
- rows: at 1024 x 768 PIFs of 25, 43 and 50 lines with Auto and the raster
  sizes 8 x 12 and 6 x 8, at 640 x 480 of 43 and 50 lines with Auto: the
  window as it opens, the rows and the answers to INT 2Fh AX=1600h and 160Ah
  the program finds (a PIF of 43 lines gives 50 rows), and the WIN group the
  window leaves in its PIF.

EXPECTED holds the lines of Windows 98 SE (docs/DOS-WINDOW-START.md).
Windows 95 OSR2 answered the same for everything compared here but the
keys of Size of the MS-DOS window (its width stays). Not compared: the win
part (its PIFs are never written, as PIFMGR keeps nothing of a WIN group a
program writes), the box's Auto after a list the fixture left open, and
the 43 lines of "lines" ("rows" compares them: 50 rows in the cell chosen
for 43), and the windows of 43 and 50 lines with Auto at 640 x 480 (Windows
98 opened both 492 x 459 with 6 x 8, a choice not explained yet; only what
their program finds is compared).

    build/analysis-venv/bin/python tools/test_dos_window_host.py [--no-build] [part ...]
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
# The parts the test runs, each in a fresh session: the fixture's own
# windows of one part move USER's sequence of default places for the next,
# so where a window's place comes from that sequence only its size is
# compared ('size'); 'full' compares the place too.
PARTS = ('track', 'place', 'box', 'cap', 'more', 'lines', 'dossize', 'maxplace', 'rows')
# Windows 98 SE (tools/dos_window_fixture.c under QEMU at 640 x 480, the
# work area 452 high; cap and lines at 1024 x 768): the line, and what of it
# is compared.
EXPECTED = {
    'place.a': ('full', '0,0,480,321'),
    'place.dos1': ('full', '22,22,514,331 client 484x282 bars none box Auto'),
    'place.b': ('full', '44,44,524,365'),
    'place.dos2': ('full', '66,66,558,375 client 484x282 bars none box Auto'),
    'place.c': ('full', '88,88,568,409'),
    'place.d': ('full', '0,0,300,200'),
    'place.e': ('full', '22,22,502,343'),
    'place.dos3': ('full', '44,44,536,353 client 484x282 bars none box Auto'),
    'place.f': ('full', '66,66,546,387'),
    'place.dos1again': ('full', '88,88,580,397 client 484x282 bars none box Auto'),
    'box.open': ('size', '22,22,514,331 client 484x282 bars none box Auto'),
    'box.c46': ('size', '22,22,354,231 client 324x182 bars none box 4x6'),
    'box.c812': ('right', '-6,22,646,381 client 644x332 bars none box 8x12'),
    'box.c1018': ('full', '-6,-6,646,458 client 644x437 bars both box 10x18'),
    'box.c1216': ('full', '-6,-6,646,458 client 644x437 bars both box 12x16'),
    'box.c712': ('full', '-6,-6,566,353 client 564x332 bars none box 7x12'),
    'box.small': ('full', '-6,-6,294,194 client 292x173 bars both box 7x12'),
    'box.c812small': ('full', '-6,-6,294,194 client 292x173 bars both box 8x12'),
    'cap.none.open': ('size', '44,44,696,403 client 644x332 bars none box Auto'),
    'cap.fresh.open': ('size', '66,66,718,425 client 644x332 bars none box Auto'),
    'cap.c46.open': ('size', '88,88,740,447 client 644x332 bars none box Auto'),
    'cap.c1018.open': ('size', '110,110,762,469 client 644x332 bars none box Auto'),
    'cap.c1216.open': ('size', '132,132,784,491 client 644x332 bars none box Auto'),
    'cap.zero.open': ('size', '154,154,806,513 client 644x332 bars none box Auto'),
    'more.selchange': ('size', '88,88,580,397 client 484x282 bars none box 4x6'),
    'more.selendok': ('size', '88,88,580,397 client 484x282 bars none box 8x12'),
    'more.closeup': ('size', '74,88,646,447 client 564x332 bars none box 7x12'),
    'more.selendcancel': ('size', '74,88,646,447 client 564x332 bars none box 4x6'),
    'more.dblclk': ('size', '74,88,646,447 client 564x332 bars none box 10x18'),
    'more.autosized': ('size', '74,88,566,397 client 484x282 bars none box Auto'),
    'more.huge': ('full', '-6,-6,806,503 client 804x482 bars none box 10x18'),
    'more.big': ('full', '0,0,812,509 client 804x482 bars none box 10x18'),
    'more.keep0.after': ('text', 'size 967 vmm 428 win 3 0 80 25 400 200 412 259 22 0 1 -1 -1 -1 -1 40 30 452 289'),
    'more.keep0.again': ('full', '40,30,452,289 client 404x232 bars none box Auto'),
    'more.keep1.after': ('text', 'nofile'),
    'lines.l50.open': ('size', '110,110,762,569 client 644x432 bars none box Auto'),
    'rows.R25A.open': ('size', '110,110,762,469 client 644x332 grab 0,28,644,332 grabh 0,0 grabv 0,0 grabstyle 50000000 box "^Auto",fffe zoomed 0'),
    'rows.R25A.program': ('text', 'rows 25 cols 80 char 16 mode 3 font 25x16 1600 2564 160a 0 1034 3'),
    'rows.R25A.after': ('group', '38:3,0,80,25,640,300,652,359,22,0,1,-1,-1,-1,-1,110,110,762,469'),
    'rows.R25F.open': ('size', '132,132,784,491 client 644x332 grab 0,28,644,332 grabh 0,0 grabv 0,0 grabstyle 50000000 box "| 8|x|12",0 zoomed 0'),
    'rows.R25F.program': ('text', 'rows 25 cols 80 char 16 mode 3 font 25x16 1600 2564 160a 0 1034 3'),
    'rows.R25F.after': ('group', '38:3,0,80,25,640,300,652,359,22,0,1,-1,-1,-1,-1,132,132,784,491'),
    'rows.R25S.open': ('size', '154,154,646,413 client 484x232 grab 0,28,484,232 grabh 0,0 grabv 0,0 grabstyle 50000000 box "| 6|x| 8",18 zoomed 0'),
    'rows.R25S.program': ('text', 'rows 25 cols 80 char 16 mode 3 font 25x16 1600 2564 160a 0 1034 3'),
    'rows.R25S.after': ('group', '38:3,0,80,25,480,200,492,259,22,0,1,-1,-1,-1,-1,154,154,646,413'),
    'rows.R43A.open': ('size', '176,137,748,746 client 564x582 grab 0,28,564,582 grabh 0,100 grabv 0,515 grabstyle 50000000 box "^Auto",fffe zoomed 0'),
    'rows.R43A.program': ('text', 'rows 50 cols 80 char 8 mode 3 font 50x8 1600 2564 160a 0 1034 3'),
    'rows.R43A.after': ('group', '38:3,0,80,50,560,550,572,609,22,0,1,-1,-1,-1,-1,176,137,748,746'),
    'rows.R43F.open': ('size', '0,0,668,565 client 660x538 grab 0,28,660,538 grabh 0,100 grabv 0,599 grabstyle 50200000 box "| 8|x|12",0 zoomed 0'),
    'rows.R43F.program': ('text', 'rows 50 cols 80 char 8 mode 3 font 50x8 1600 2564 160a 0 1034 3'),
    'rows.R43F.after': ('group', '38:3,0,80,50,640,506,668,565,22,0,1,-1,-1,-1,-1,0,0,668,565'),
    'rows.R43S.open': ('size', '22,22,514,481 client 484x432 grab 0,28,484,432 grabh 0,100 grabv 0,515 grabstyle 50000000 box "| 6|x| 8",18 zoomed 0'),
    'rows.R43S.program': ('text', 'rows 50 cols 80 char 8 mode 3 font 50x8 1600 2564 160a 0 1034 3'),
    'rows.R43S.after': ('group', '38:3,0,80,50,480,400,492,459,22,0,1,-1,-1,-1,-1,22,22,514,481'),
    'rows.R50A.open': ('size', '44,44,696,503 client 644x432 grab 0,28,644,432 grabh 0,100 grabv 0,599 grabstyle 50000000 box "^Auto",fffe zoomed 0'),
    'rows.R50A.program': ('text', 'rows 50 cols 80 char 8 mode 3 font 50x8 1600 2564 160a 0 1034 3'),
    'rows.R50A.after': ('group', '38:3,0,80,50,640,400,652,459,22,0,1,-1,-1,-1,-1,44,44,696,503'),
    'rows.R50F.open': ('size', '66,66,734,631 client 660x538 grab 0,28,660,538 grabh 0,100 grabv 0,599 grabstyle 50200000 box "| 8|x|12",0 zoomed 0'),
    'rows.R50F.program': ('text', 'rows 50 cols 80 char 8 mode 3 font 50x8 1600 2564 160a 0 1034 3'),
    'rows.R50F.after': ('group', '38:3,0,80,50,640,506,668,565,22,0,1,-1,-1,-1,-1,66,66,734,631'),
    'rows.R50S.open': ('size', '88,88,580,547 client 484x432 grab 0,28,484,432 grabh 0,100 grabv 0,599 grabstyle 50000000 box "| 6|x| 8",18 zoomed 0'),
    'rows.R50S.program': ('text', 'rows 50 cols 80 char 8 mode 3 font 50x8 1600 2564 160a 0 1034 3'),
    'rows.R50S.after': ('group', '38:3,0,80,50,480,400,492,459,22,0,1,-1,-1,-1,-1,88,88,580,547'),
    'rows.R43V.program': ('text', 'rows 50 cols 80 char 8 mode 3 font 50x8 1600 2564 160a 0 1034 3'),
    'rows.R50V.program': ('text', 'rows 50 cols 80 char 8 mode 3 font 50x8 1600 2564 160a 0 1034 3'),
    'dossize.key.left': ('size', '160,0,492,234 client 324x207 bars none box Auto'),
    'dossize.key.bottom': ('size', '160,0,332,126 client 164x99 bars both box Auto'),
    'dossize.key.bottom2': ('size', '160,0,332,27 client 164x0 bars across box Auto'),
    'dossize.key.grow': ('size', '160,0,348,27 client 180x0 bars down box Auto'),
    'dossize.key.growdown': ('size', '160,0,332,159 client 164x132 bars none box Auto'),
    'maxplace.unmoved': ('text', 'size 967 vmm 428 win 3 0 80 25 480 250 492 309 22 0 1 -1 -1 -1 -1 0 0 492 309'),
    'maxplace.max': ('full', '-4,-4,648,405 client 644x382 bars none box Auto'),
    'maxplace.after': ('text', 'size 967 vmm 428 win 3 0 80 25 640 350 412 259 22 2 3 -1 -1 -4 -4 40 30 452 289'),
    'maxplace.again': ('full', '-4,-4,648,405 client 644x382 bars none box Auto'),
    'maxplace.restored': ('full', '40,30,452,289 client 404x232 bars none box Auto'),
    'maxplace.after2': ('text', 'size 967 vmm 428 win 3 0 80 25 400 200 412 259 22 0 1 -1 -1 -4 -4 40 30 452 289'),
    'maxplace.after3': ('text', 'size 967 vmm 428 win 3 0 80 25 400 200 412 259 22 0 1 -1 -1 -4 -4 40 30 452 289'),
}
# The right edges USER proposed in WM_SIZING (track): by the keys (Size,
# the right edge, Right, Right, Left) and by the mouse (the right edge
# taken and moved right by 20 five times, then to 90 from the start), the
# window answering each with a width of whole 50 pixels. Every proposal is
# the start moved by the whole way; the keys move it by 9 pixels.
TRACK_KEYS = [409, 418, 409]
TRACK_MOUSE = [420, 440, 460, 480, 500, 490]
TRACK_END = {'track.keys': '100,80,400,280', 'track.mouse': '100,80,450,280'}


def parse(line):
    """A window line of the fixture: rectangle, client, scroll bars, the box."""
    if line is None:
        return None
    m = re.match(r'(-?\d+),(-?\d+),(-?\d+),(-?\d+)(?: client (\d+)x(\d+))?', line)
    if not m:
        return None
    left, top, right, bottom = (int(v) for v in m.groups()[:4])
    out = {'left': left, 'top': top, 'width': right - left, 'height': bottom - top}
    if m.group(5):
        out['client'] = f'{m.group(5)}x{m.group(6)}'
    style = re.search(r'grabstyle ([0-9a-f]+)', line)
    bars = re.search(r' bars (\w+)', line)
    if style:
        out['bars'] = {0: 'none', 0x100000: 'across', 0x200000: 'down', 0x300000: 'both'}[int(style.group(1), 16) & 0x300000]
    elif bars:
        out['bars'] = bars.group(1)
    box = re.search(r'box "([^"]*)"', line)
    named = re.search(r' box (\S+)', line)
    if box:
        text = box.group(1).replace('|', '').replace('^', '').replace('\x01', '').replace(' ', '')
        out['box'] = text
    elif named:
        out['box'] = named.group(1)
    return out


def compared(mode, line):
    """The part of a line that is compared."""
    if mode == 'text':
        return line
    if mode == 'group':  # a WIN group without the place the window had
        return line.split(',')[:15] if line else None
    w = parse(line)
    if w is None:
        return None
    if mode == 'height':
        return {'height': w['height']}
    if mode == 'size':
        w.pop('left'), w.pop('top')
    if mode == 'right':
        w.pop('top')
    return w


def run(out, binary, part):
    drive = out / f'c-{part}'
    shutil.rmtree(drive, ignore_errors=True)
    subprocess.run([*__import__('test_support').CLONE, f'{win98_c.use_pristine()}/.', str(drive)], check=True)
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    for name in ('DOSWIN.EXE', 'DOSPROBE.COM', 'DOSSIZE.EXE'):
        shutil.copy(out / name, drive / name)
    (drive / 'DOSWIN.ONE').write_text(part)  # the part of the fixture to run
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='900',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'), NEO98_KEYMAP='US')
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(key, None)
    log_path = out / f'log-{part}.txt'
    with log_path.open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\DOSWIN.EXE',
                        '--quiet', '--desktop', f'{DESKTOP[0]}x{DESKTOP[1]}', '--system-tree', str(drive),
                        '--drive-c', str(drive), '--registry', str(out / f'c-{part}.registry'),
                        '--crash-report-dir', str(out / 'reports')],
                       cwd=out, env=env, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=1500)
    written = win98_c.path('C:\\DOSWIN.TXT', drive)
    got = dict(line.split('=', 1) for line in (written.read_text(errors='replace').splitlines() if written else [])
               if '=' in line)
    shutil.rmtree(drive, ignore_errors=True)
    return got, log_path


def main():
    parts = [a for a in sys.argv[1:] if a in PARTS] or list(PARTS)
    out = neo98.output_directory('dos-window')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    subprocess.run(['nasm', '-f', 'bin', str(ROOT / 'tools/dos_probe_fixture.asm'), '-o', str(out / 'DOSPROBE.COM')],
                   check=True)
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/dos_window_fixture.c'),
                    '-ffreestanding', '-fno-builtin', '-nostartfiles', '-nostdlib', '-Wl,-e,_mainCRTStartup',
                    '-mwindows', '-luser32', '-lkernel32', '-lgdi32', '-o', str(out / 'DOSWIN.EXE')], check=True)
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/dos_resize_fixture.c'),
                    '-ffreestanding', '-fno-builtin', '-nostartfiles', '-nostdlib', '-Wl,-e,_mainCRTStartup',
                    '-mwindows', '-luser32', '-lkernel32', '-lgdi32', '-lshell32', '-o', str(out / 'DOSSIZE.EXE')],
                   check=True)
    checks = {}
    logs = []

    def check(label, mine, value):
        checks[label if mine == value else f'{label}\n      got      {mine}\n      expected {value}'] = mine == value

    for part in parts:
        got, log = run(out, binary, part)
        logs.append(log)
        check(f'{part}: the fixture ran to its end', got.get('done'), '1')
        for key, (mode, value) in EXPECTED.items():
            if key.startswith(part + '.'):
                check(f'{key}: as in Windows 98', compared(mode, got.get(key)), compared(mode, value))
        if part == 'track':
            # The fixture numbers the proposals of the keys and of the mouse
            # in one sequence; Windows sends some twice and one with the
            # rectangle unchanged when an edge is taken, so those go.
            proposals = sorted((int(k[len('track.in'):]), int(v.split(',')[2])) for k, v in got.items()
                               if k.startswith('track.in'))
            moved = []
            for _, right in proposals:
                if right != 400 and (not moved or moved[-1] != right):
                    moved.append(right)
            check('track: the right edges the keys and the mouse proposed', moved, TRACK_KEYS + TRACK_MOUSE)
            for key, value in TRACK_END.items():
                check(f'{key}: as in Windows 98', got.get(key), value)
    for label, passed in checks.items():
        print('ok  ' if passed else 'FAIL', label, flush=True)
    if not all(checks.values()):
        print('    logs:', ' '.join(str(p) for p in logs))
    print(f'dos window host: {sum(checks.values())} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    sys.exit(main())
