#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The frame work USER does without WM_PAINT: WM_SYNCPAINT, a pressed
caption button and the menu bar.

tools/frame_direct_fixture.c, measured with the same program in Windows 95
OSR2 and Windows 98 SE, which answer alike:

- sync.cross: a popup of one thread moves off a window of another thread.
  USER posts the window WM_SYNCPAINT (88h), whose DefWindowProc sends
  WM_NCPAINT with the uncovered region and WM_ERASEBKGND; WM_PAINT comes
  after. sync.same: the window's own thread moves its popup; SetWindowPos
  sends WM_NCPAINT and WM_ERASEBKGND itself. Neo98 left both to BeginPaint:
  WM_PAINT first, then WM_NCPAINT and WM_ERASEBKGND inside it.
- caption: the close button pressed with mouse_event, the pointer moved off
  and let go. The window gets WM_NCLBUTTONDOWN with HTCLOSE, no WM_NCPAINT,
  and what it drew into its caption stays. Neo98 sent no WM_NCLBUTTONDOWN
  and three WM_NCPAINT for the whole frame (press, leave, release).
- menu: the menu bar clicked, the menu closed with Esc twice: no
  WM_NCPAINT (Neo98: two).
- scroll: the vertical bar of a window that paints over its caption. USER
  draws the bar at once, before any message is dispatched, when
  SetScrollPos redraws it and when EnableScrollBar changes its arrows, not
  when SetScrollPos is told not to redraw; a held arrow is pushed at every
  SB_LINEDOWN and as before at SB_ENDSCROLL; a dragged thumb is drawn at its
  new place after the SB_THUMBTRACK that reports it. The window gets no
  WM_NCPAINT for any of it and keeps its caption. Neo98 owed the window a
  WM_NCPAINT for its whole frame at each change and painted nothing until
  the window's thread painted (the held arrow was never seen pushed).
- sbctl: a SCROLLBAR control with WS_BORDER, first painted at its range of 0
  to 0: its arrows and the thumb at the start of the track, inside the
  border. Neo98 laid the bar under the border. Then SetScrollPos and
  SetScrollRange with redraw: the track and the thumb alone, drawn through
  the window DC at the coordinates of the client area, a pixel up and left
  over the border, until the next paint. Neo98 drew the whole bar in place.

Printed, not compared: the page of the track held above the thumb, and the
pattern of the track. On the display of Windows 98 and 95 under QEMU (Cirrus
at 16 bits per pixel) a pattern brush fills in one colour on the screen,
also a checkered brush of the program's own that fills a DIB section
checkered (display.pattern), and PatBlt with DSTINVERT changes nothing on
the screen (display.invert): the checkered track and USER's inverted page
cannot be seen there, and Neo98 keeps both.

    build/analysis-venv/bin/python tools/test_frame_direct_host.py [--no-build]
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
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import win98_c  # noqa: E402

# Windows 95 and 98; the third field of caption.after is IsWindow, any
# number but 0 there.
EXPECTED = {
    'sync.cross': '88,85:r,14,0f',
    'sync.same': '85:r,14,0f',
    'caption.before': '1',
    'caption.after': '0,1,window,hit=20',
    'menu.after': '0,1,loops=1',
    'scroll.set': '0,1,1',
    'scroll.quiet': '0,0,0,1',
    'scroll.enable': '0,1,1,1',
    'done': '1',
}
# Windows 98 and 95 at 16 bits per pixel, the colours of the fixture: the
# rows of the bordered SCROLLBAR control first painted (d WINDOWFRAME, l
# 3DLIGHT, h 3DHILIGHT, f 3DFACE, s 3DSHADOW, k 3DDKSHADOW, t BTNTEXT).
SBCTL_FIRST = {
    0: 'dddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddd',
    1: 'dlllllllllllllllklllllllllllllllkhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlllllllllllllllkd',
    2: 'dlhhhhhhhhhhhhhsklhhhhhhhhhhhhhskhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhhhhhhhhhhhhhskd',
    3: 'dlhffffffffffffsklhffffffffffffskhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhffffffffffffskd',
    4: 'dlhffffffffffffsklhffffffffffffskhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhffffffffffffskd',
    5: 'dlhffffffffffffsklhffffffffffffskhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhffffffffffffskd',
    6: 'dlhfffffftfffffsklhffffffffffffskhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhfffftfffffffskd',
    7: 'dlhfffffttfffffsklhffffffffffffskhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhffffttffffffskd',
    8: 'dlhfffftttfffffsklhffffffffffffskhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhfffftttfffffskd',
    9: 'dlhfffttttfffffsklhffffffffffffskhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhffffttttffffskd',
    10: 'dlhfffftttfffffsklhffffffffffffskhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhfffftttfffffskd',
    11: 'dlhfffffttfffffsklhffffffffffffskhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhffffttffffffskd',
    12: 'dlhfffffftfffffsklhffffffffffffskhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhfffftfffffffskd',
    13: 'dlhffffffffffffsklhffffffffffffskhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhffffffffffffskd',
    14: 'dlhffffffffffffsklhffffffffffffskhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhffffffffffffskd',
    15: 'dlhffffffffffffsklhffffffffffffskhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhffffffffffffskd',
    16: 'dlhffffffffffffsklhffffffffffffskhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhffffffffffffskd',
    17: 'dlssssssssssssssklsssssssssssssskhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlsssssssssssssskd',
    18: 'dkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhkkkkkkkkkkkkkkkkd',
    19: 'dddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddd',
}

# After SetScrollPos(50) with redraw at the range of 0 to 0, after
# SetScrollRange(0, 100) with redraw and after SetScrollPos(50) with redraw:
# USER draws the track and the thumb at once through the window DC but at
# the coordinates of the client area, a pixel up and left, over the top and
# left rows of the border, and leaves the arrows (Windows 98 SE, 95 OSR2 the
# same). The track's pattern is not compared: a pixel of track (h) in
# Windows may be either colour of the pattern (f or h).
SBCTL_SET = {
    0: 'ddddddddddddddddlllllllllllllllkhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhdddddddddddddddddd',
    1: 'dllllllllllllllllhhhhhhhhhhhhhskhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlllllllllllllllkd',
    2: 'dlhhhhhhhhhhhhhslhffffffffffffskhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhhhhhhhhhhhhhskd',
    3: 'dlhffffffffffffslhffffffffffffskhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhffffffffffffskd',
    4: 'dlhffffffffffffslhffffffffffffskhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhffffffffffffskd',
    5: 'dlhffffffffffffslhffffffffffffskhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhffffffffffffskd',
    6: 'dlhfffffftfffffslhffffffffffffskhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhfffftfffffffskd',
    7: 'dlhfffffttfffffslhffffffffffffskhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhffffttffffffskd',
    8: 'dlhfffftttfffffslhffffffffffffskhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhfffftttfffffskd',
    9: 'dlhfffttttfffffslhffffffffffffskhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhffffttttffffskd',
    10: 'dlhfffftttfffffslhffffffffffffskhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhfffftttfffffskd',
    11: 'dlhfffffttfffffslhffffffffffffskhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhffffttffffffskd',
    12: 'dlhfffffftfffffslhffffffffffffskhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhfffftfffffffskd',
    13: 'dlhffffffffffffslhffffffffffffskhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhffffffffffffskd',
    14: 'dlhffffffffffffslhffffffffffffskhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhffffffffffffskd',
    15: 'dlhffffffffffffslhffffffffffffskhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhffffffffffffskd',
    16: 'dlhffffffffffffslsssssssssssssskhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhffffffffffffskd',
    17: 'dlsssssssssssssskkkkkkkkkkkkkkkkhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlsssssssssssssskd',
    18: 'dkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhkkkkkkkkkkkkkkkkd',
    19: 'dddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddd',
}
SBCTL_RANGE = {
    0: 'ddddddddddddddddlllllllllllllllkhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhdddddddddddddddddd',
    1: 'dllllllllllllllllhhhhhhhhhhhhhskhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlllllllllllllllkd',
    2: 'dlhhhhhhhhhhhhhslhffffffffffffskhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhhhhhhhhhhhhhskd',
    3: 'dlhffffffffffffslhffffffffffffskhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhffffffffffffskd',
    4: 'dlhffffffffffffslhffffffffffffskhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhffffffffffffskd',
    5: 'dlhffffffffffffslhffffffffffffskhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhffffffffffffskd',
    6: 'dlhfffffftfffffslhffffffffffffskhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhfffftfffffffskd',
    7: 'dlhfffffttfffffslhffffffffffffskhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhffffttffffffskd',
    8: 'dlhfffftttfffffslhffffffffffffskhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhfffftttfffffskd',
    9: 'dlhfffttttfffffslhffffffffffffskhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhffffttttffffskd',
    10: 'dlhfffftttfffffslhffffffffffffskhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhfffftttfffffskd',
    11: 'dlhfffffttfffffslhffffffffffffskhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhffffttffffffskd',
    12: 'dlhfffffftfffffslhffffffffffffskhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhfffftfffffffskd',
    13: 'dlhffffffffffffslhffffffffffffskhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhffffffffffffskd',
    14: 'dlhffffffffffffslhffffffffffffskhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhffffffffffffskd',
    15: 'dlhffffffffffffslhffffffffffffskhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhffffffffffffskd',
    16: 'dlhffffffffffffslsssssssssssssskhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhffffffffffffskd',
    17: 'dlsssssssssssssskkkkkkkkkkkkkkkkhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlsssssssssssssskd',
    18: 'dkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhkkkkkkkkkkkkkkkkd',
    19: 'dddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddd',
}
SBCTL_RANGE50 = {
    0: 'ddddddddddddddddhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlllllllllllllllkhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhdddddddddddddddddd',
    1: 'dlllllllllllllllhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhhhhhhhhhhhhhskhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlllllllllllllllkd',
    2: 'dlhhhhhhhhhhhhhshhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhffffffffffffskhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhhhhhhhhhhhhhskd',
    3: 'dlhffffffffffffshhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhffffffffffffskhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhffffffffffffskd',
    4: 'dlhffffffffffffshhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhffffffffffffskhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhffffffffffffskd',
    5: 'dlhffffffffffffshhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhffffffffffffskhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhffffffffffffskd',
    6: 'dlhfffffftfffffshhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhffffffffffffskhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhfffftfffffffskd',
    7: 'dlhfffffttfffffshhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhffffffffffffskhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhffffttffffffskd',
    8: 'dlhfffftttfffffshhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhffffffffffffskhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhfffftttfffffskd',
    9: 'dlhfffttttfffffshhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhffffffffffffskhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhffffttttffffskd',
    10: 'dlhfffftttfffffshhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhffffffffffffskhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhfffftttfffffskd',
    11: 'dlhfffffttfffffshhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhffffffffffffskhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhffffttffffffskd',
    12: 'dlhfffffftfffffshhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhffffffffffffskhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhfffftfffffffskd',
    13: 'dlhffffffffffffshhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhffffffffffffskhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhffffffffffffskd',
    14: 'dlhffffffffffffshhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhffffffffffffskhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhffffffffffffskd',
    15: 'dlhffffffffffffshhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhffffffffffffskhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhffffffffffffskd',
    16: 'dlhffffffffffffshhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlsssssssssssssskhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlhffffffffffffskd',
    17: 'dlsssssssssssssshhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhkkkkkkkkkkkkkkkkhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhlsssssssssssssskd',
    18: 'dkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhkkkkkkkkkkkkkkkkd',
    19: 'dddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddd',
}


def main():
    pristine = win98_c.use_pristine()
    out = neo98.output_directory('frame-direct')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = out / 'c'
    subprocess.run([*__import__('test_support').CLONE, f'{pristine}/.', str(drive)], check=True)
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    # Built as for the real Windows under QEMU: no SSE, subsystem 4.0.
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/frame_direct_fixture.c'), '-ffreestanding',
                    '-fno-builtin', '-nostartfiles', '-nostdlib', '-Wl,-e,_mainCRTStartup', '-mwindows',
                    '-march=pentium', '-mno-sse', '-mno-mmx', '-Wl,--major-subsystem-version,4',
                    '-lkernel32', '-luser32', '-lgdi32', '-o', str(drive / 'FRMDIR.EXE')], check=True)
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='120',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(key, None)
    with (out / 'log.txt').open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\FRMDIR.EXE', '--quiet',
                        '--desktop', '640x480', '--system-tree', str(drive), '--drive-c', str(drive),
                        '--registry', str(out / 'c.registry'), '--crash-report-dir', str(out / 'reports')],
                       cwd=out, env=env, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=240)
    written = win98_c.path('C:\\FRMDIR.TXT', drive)
    lines = written.read_text(errors='replace').splitlines() if written else []
    (out / 'FRMDIR.TXT').write_text('\n'.join(lines) + '\n')
    got = dict(line.split('=', 1) for line in lines if '=' in line)
    shutil.rmtree(drive, ignore_errors=True)
    if 'caption.after' in got:
        got['caption.after'] = re.sub(r'^(\d+,\d+),-?[1-9]\d*,', r'\1,window,', got['caption.after'])
    checks = {f'{key}: {got.get(key)} (Windows: {value})': got.get(key) == value for key, value in EXPECTED.items()}
    def trace(key, pattern):
        # ncpaint,trace,as before at the end,caption still red
        fields = (got.get(key) or '').split(',')
        return len(fields) == 4 and fields[0] == '0' and re.fullmatch(pattern, fields[1]) is not None \
            and fields[2:] == ['1', '1']
    checks[f'scroll.arrow: {got.get("scroll.arrow")} (Windows: 0,1111...,1,1)'] = trace('scroll.arrow', r'11+')
    checks[f'scroll.thumb: {got.get("scroll.thumb")} (Windows: 0,00111,1,1)'] = trace('scroll.thumb', r'0011+')
    for key in ('scroll.page', 'scroll.page.standard'):
        print(f'not compared {key}: {got.get(key)} (Windows under QEMU: 0,00000000000,00000000000,1,1; '
              f'its display inverts nothing)', flush=True)
    # The control's rows: the border, the left arrow and the thumb, and the
    # right arrow, as Windows draws them; the track between them only as a
    # track (its pattern is not compared, see above).
    for y, want in SBCTL_FIRST.items():
        have = got.get(f'sbctl.first.y{y:02d}') or ''
        if y in (0, 19):  # the border
            same = have == want
        else:
            same = len(have) == len(want) and have[:33] == want[:33] and have[103:] == want[103:] and \
                not set(have[33:103]) - set('fh')
        checks[f'sbctl.first.y{y:02d}: {have} (Windows: {want})'] = same
    for step, rows in (('set', SBCTL_SET), ('range', SBCTL_RANGE), ('range50', SBCTL_RANGE50)):
        for y, want in rows.items():
            have = got.get(f'sbctl.{step}.y{y:02d}') or ''
            same = len(have) == len(want) and all(a == b or (b == 'h' and a in 'fh') for a, b in zip(have, want))
            checks[f'sbctl.{step}.y{y:02d}: {have} (Windows: {want})'] = same
    for name, passed in checks.items():
        print('ok  ' if passed else 'FAIL', name, flush=True)
    if not all(checks.values()):
        print('    log:', out / 'log.txt')
    print(f'frame direct host: {sum(checks.values())} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    raise SystemExit(main())
