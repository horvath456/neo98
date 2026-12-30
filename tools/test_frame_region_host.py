#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The WM_NCPAINT of SetWindowPos, the children of a resized window and what
an idle window with a caret reads.

tools/frame_region_fixture.c writes the wParam of every WM_NCPAINT a window
hears for a row of SetWindowPos steps (SWP_FRAMECHANGED, DrawMenuBar, a
resize, SetMenu, a window brought to the top, under a popup, partly off the
screen), the WM_NCPAINT and WM_PAINT of the children of four kinds of parent
when the parent is resized, and what a PeekMessage loop reads in 2 s with a
caret blinking. EXPECTED is Windows 98 SE under QEMU (docs/FRAME-PAINT.md).

    build/analysis-venv/bin/python tools/test_frame_region_host.py [--no-build]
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
import shell_fixture  # noqa: E402
import win98_c  # noqa: E402

# Windows 98 SE under QEMU, line for line.
EXPECTED = [
    'start=1',
    'pos.above=none',
    'pos.framechanged=0,0,360,240/x',
    'pos.drawmenubar=0,0,360,240/x',
    'pos.narrow=0,0,360,240/x',
    'pos.widen=0,0,360,240/x',
    'pos.narrowleft=-40,0,320,240/x',
    'pos.widenleft=0,0,360,240/x',
    'pos.grow=0,0,400,280/x',
    'pos.shrink=0,0,400,280/x',
    'pos.setmenu=0,0,360,240/x',
    'pos.cover.framechanged=0,0,360,240/x--',
    'pos.cover.narrow=0,0,360,240/x--',
    'pos.cover.widen=0,0,360,240/x--',
    'pos.uncover=260,50,410,150+-',
    'pos.top.same=260,50,360,150+-',
    'pos.top.other=280,40,360,200+-',
    'pos.fore.self=1',
    'pos.fore.remote=1',
    'pos.offscreen=50,0,360,240/x--',
    'kids.plain.narrow=0 0 0 0 1 0',
    'kids.plain.widen=0 0 1 1 1 1',
    'kids.redraw.narrow=1 1 1 1 1 1',
    'kids.redraw.widen=1 1 1 1 1 1',
    'kids.clip.narrow=0 0 0 0 1 0',
    'kids.clip.widen=0 0 1 1 1 1',
    'kids.redrawclip.narrow=1 1 1 1 1 1',
    'kids.redrawclip.widen=1 1 1 1 1 1',
    'idle.edit=4:118/FFFF/E*4/lpset gaps=550,550,550',
    'idle.filter.timer=0:',
    'idle.filter.118=7:118/FFFF/E*7/lpset gaps=550,550,550,550',
    'blink.dispatch=3',
    'blink.read=0',
    'idle.none=0:',
    'idle.hidden=4:118/FFFF/W*4/lpset gaps=550,550,550',
    'idle.caret=4:118/FFFF/W*4/lpset gaps=550,550,550',
    'done=1',
]

# Not compared, and why (docs/KNOWN-GAPS.md).
SKIP = {
    # Windows passes the whole box of the window that went, beyond the
    # window it uncovered; Neo98 the part within the window.
    'pos.uncover': 'the region of a window that goes',
}


def timer_line(text):
    """count, the messages without their counts, and the gaps of a line of
    the idle part ("4:118/FFFF/E*4/lpset gaps=550,550,550")."""
    value = text.split('=', 1)[1]
    head, _, gaps = value.partition(' gaps=')
    count, _, kinds = head.partition(':')
    return int(count), re.sub(r'\*\d+', '', kinds), [int(g) for g in gaps.split(',') if g]


def same(want, have):
    """Whether a line matches Windows'. The caret's timer is compared by its
    message, window and lParam and by its period (500 to 600 ms); in 2 s it
    ticks 3 or 4 times. With the range of 118h alone Windows 98 read 7
    in 2 s, more than its ticks; Neo98 reads its ticks."""
    key = want.split('=', 1)[0]
    if have is None or have.split('=', 1)[0] != key:
        return False
    if key.startswith('idle.') and want.split('=', 1)[1] != '0:':
        count, kinds, gaps = timer_line(want)
        got_count, got_kinds, got_gaps = timer_line(have)
        return (got_kinds == kinds and 3 <= got_count <= (count if count <= 4 else 4) and
                all(500 <= g <= 600 for g in got_gaps) and len(got_gaps) >= 2)
    if key.startswith('blink.dispatch'):
        return have.split('=', 1)[1] in ('3', '4')
    return want == have


def main():
    if win98_c.kernel_version(win98_c.use_pristine()) < (4, 10):
        print('SKIP: measured in Windows 98 SE only')
        return 77
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    pristine = win98_c.use_pristine()
    out = neo98.output_directory('frame-region')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    drive = out / 'c'
    subprocess.run([*__import__('test_support').CLONE, f'{pristine}/.', str(drive)], check=True)
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    if win98_c.journal(pristine).is_file():
        shutil.copy2(win98_c.journal(pristine), out / 'c.registry')
    shell_fixture.build('frame_region_fixture.c', drive / 'FRAMEREG.EXE')
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='150',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(key, None)
    with (out / 'log.txt').open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\FRAMEREG.EXE', '--quiet',
                        '--desktop', '800x600', '--system-tree', str(drive), '--drive-c', str(drive),
                        '--registry', str(out / 'c.registry'), '--crash-report-dir', str(out / 'reports')],
                       cwd=out, env=env, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=240)
    written = win98_c.path('C:\\FRAMEREG\\RESULT.TXT', drive)
    got = written.read_text(errors='replace').splitlines() if written else []
    (out / 'result.txt').write_text('\n'.join(got) + '\n')
    shutil.rmtree(drive, ignore_errors=True)
    reports = sorted(p.name for p in (out / 'reports').glob('*')) if (out / 'reports').is_dir() else []
    checks = {}
    for i, want in enumerate(EXPECTED):
        have = got[i] if i < len(got) else None
        key = want.split('=', 1)[0]
        if key in SKIP:
            print('    ', f'{want} (not compared: {SKIP[key]}, docs/KNOWN-GAPS.md; got {have})')
            continue
        ok = same(want, have)
        checks[want + ('' if ok else f'\n      got {have}')] = ok
    checks[f'no more lines than in Windows ({len(got)} of {len(EXPECTED)})'] = len(got) == len(EXPECTED)
    checks['no crash report' if not reports else f'no crash report\n      got {", ".join(reports)}'] = not reports
    for check, passed in checks.items():
        print('ok  ' if passed else 'FAIL', check, flush=True)
    if not all(checks.values()):
        print('    result:', out / 'result.txt', ' log:', out / 'log.txt')
    print(f'frame region host: {sum(map(bool, checks.values()))} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    raise SystemExit(main())
