#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""When a menu bar its owner draws gets WM_MEASUREITEM and WM_DRAWITEM.

tools/owner_bar_fixture.c: a window with three owner-drawn items on its menu
bar and a subclassed edit field counts WM_MEASUREITEM, WM_DRAWITEM,
WM_NCPAINT, WM_NCCALCSIZE and the field's WM_NCPAINT for each of a row of
steps (idle, paints of the client, the frame, the caption and the bar,
DrawMenuBar, texts, a key, HiliteMenuItem, a greyed item, the activation
going and coming, a popup over the bar and over the client, a move, a
resize, SetMenu), once alone and once under the WH_CBT, WH_CALLWNDPROC and
WH_GETMESSAGE hooks another process set out of
tools/owner_bar_hook_fixture.c; then Notepad with its menu bar turned into
owner-drawn items by that DLL, while it waits in front and while the
activation goes and comes. EXPECTED is Windows 98 SE under QEMU
(docs/FRAME-PAINT.md).

    build/analysis-venv/bin/python tools/test_owner_bar_host.py [--no-build]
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

FLAGS = ['-Os', '-ffreestanding', '-fno-builtin', '-nostdlib', '-march=pentium', '-mno-sse', '-mno-mmx',
         '-Wl,--major-subsystem-version,4']

# Windows 98 SE under QEMU, line for line ("m d n c e": WM_MEASUREITEM,
# WM_DRAWITEM, WM_NCPAINT, WM_NCCALCSIZE, the field's WM_NCPAINT; for the
# hooks and Notepad "calls draws measures ncpaints gets").
EXPECTED = [
    'first.create=3 6 1 1 0',
    'first.create.order=CMMMA1DDDPDDD',
    'first.create.ncpaint=1',
    'plain.idle=0 0 0 0 0',
    'plain.idle.reads=3',
    'plain.otherpaint=0 0 0 0 0',
    'plain.otherpaint.reads=5',
    'plain.client=0 0 0 0 1',
    'plain.frame=0 3 1 0 1',
    'plain.frame.order=PDDD',
    'plain.frame.ncpaint=1',
    'plain.caption=0 3 1 0 0',
    'plain.caption.order=PDDD',
    'plain.caption.ncpaint=0,2,360,21',
    'plain.bar=0 3 1 0 0',
    'plain.bar.order=PDDD',
    'plain.bar.ncpaint=0,25,360,40',
    'plain.drawmenubar=0 3 1 1 0',
    'plain.drawmenubar.order=CPDDD',
    'plain.drawmenubar.ncpaint=0,0,360,240',
    'plain.settext=0 0 0 0 0',
    'plain.edittext=0 0 0 0 0',
    'plain.type=0 0 0 0 0',
    'plain.hilite=0 1 0 0 0',
    'plain.hilite.order=D',
    'plain.unhilite=0 1 0 0 0',
    'plain.unhilite.order=D',
    'plain.gray=0 0 0 0 0',
    'plain.deact=0 3 0 0 0',
    'plain.deact.order=A0DDD',
    'plain.act=0 3 0 0 0',
    'plain.act.order=A1DDD',
    'plain.cover=0 0 0 0 0',
    'plain.uncover=0 3 1 0 0',
    'plain.uncover.order=PDDD',
    'plain.uncover.ncpaint=60,17,180,47',
    'plain.coverclient=0 0 0 0 0',
    'plain.uncoverclient=0 3 1 0 0',
    'plain.uncoverclient.order=PDDD',
    'plain.uncoverclient.ncpaint=60,190,180,220',
    'plain.move=0 0 0 0 0',
    'plain.narrow=0 3 1 1 0',
    'plain.narrow.order=CPDDD',
    'plain.narrow.ncpaint=0,0,360,240',
    'plain.widen=0 3 1 1 0',
    'plain.widen.order=CPDDD',
    'plain.widen.ncpaint=0,0,360,240',
    'plain.setmenu=2 2 1 1 0',
    'plain.setmenu.order=CMMPDD',
    'plain.setmenu.ncpaint=0,0,360,240',
    'hooks=1,1,1',
    'hook.loaded=1',
    'hook.idle=0 0 0 0 0',
    'hook.idle.reads=3',
    'hook.otherpaint=0 0 0 0 0',
    'hook.otherpaint.reads=5',
    'hook.client=0 0 0 0 1',
    'hook.frame=0 3 1 0 1',
    'hook.frame.order=PDDD',
    'hook.frame.ncpaint=1',
    'hook.caption=0 3 1 0 0',
    'hook.caption.order=PDDD',
    'hook.caption.ncpaint=0,2,360,21',
    'hook.bar=0 3 1 0 0',
    'hook.bar.order=PDDD',
    'hook.bar.ncpaint=0,25,360,40',
    'hook.drawmenubar=0 3 1 1 0',
    'hook.drawmenubar.order=CPDDD',
    'hook.drawmenubar.ncpaint=0,0,360,240',
    'hook.settext=0 0 0 0 0',
    'hook.edittext=0 0 0 0 0',
    'hook.type=0 0 0 0 0',
    'hook.hilite=0 1 0 0 0',
    'hook.hilite.order=D',
    'hook.unhilite=0 1 0 0 0',
    'hook.unhilite.order=D',
    'hook.gray=0 0 0 0 0',
    'hook.deact=0 3 0 0 0',
    'hook.deact.order=A0DDD',
    'hook.act=0 3 0 0 0',
    'hook.act.order=A1DDD',
    'hook.cover=0 0 0 0 0',
    'hook.uncover=0 3 1 0 0',
    'hook.uncover.order=PDDD',
    'hook.uncover.ncpaint=60,17,180,47',
    'hook.coverclient=0 0 0 0 0',
    'hook.uncoverclient=0 3 1 0 0',
    'hook.uncoverclient.order=PDDD',
    'hook.uncoverclient.ncpaint=60,190,180,220',
    'hook.move=0 0 0 0 0',
    'hook.narrow=0 3 1 1 0',
    'hook.narrow.order=CPDDD',
    'hook.narrow.ncpaint=0,0,360,240',
    'hook.widen=0 3 1 1 0',
    'hook.widen.order=CPDDD',
    'hook.widen.ncpaint=0,0,360,240',
    'hook.setmenu=2 2 1 1 0',
    'hook.setmenu.order=CMMPDD',
    'hook.setmenu.ncpaint=0,0,360,240',
    'hook.passed=186 37 2 14 36',
    'notepad=1,1',
    'notepad.idle=0 0 0 0 6',
    'notepad.otherpaint=0 0 0 0 4',
    'notepad.deact=11 4 0 0 0',
    'notepad.deact.order=A0DDDD',
    'notepad.act=22 4 0 2 4',
    'notepad.act.order=P(1)DDDDA1p',
    'done=1',
]

# Compared in part: which columns (0-based) count, and why.
PART = {
    # How many messages a loop read (the idle ones of Windows are not
    # identified) and how many messages the hooks passed in all.
    '.reads': ((), 'messages read, docs/KNOWN-GAPS.md'),
    'hook.passed': ((1, 2), 'the draws and measures; the other messages differ'),
    'notepad.idle': ((1, 2, 3), 'the frame messages; the idle reads differ'),
    'notepad.otherpaint': ((1, 2, 3), 'the frame messages; the idle reads differ'),
    'notepad.deact': ((1, 2, 3), 'the frame messages'),
    'notepad.act': ((1, 2, 3), 'the frame messages'),
    # The edit field hears WM_NCPAINT when its parent is resized, and the
    # WM_NCPAINT of SetWindowPos carries 1 where Windows passes a region of
    # the window (docs/KNOWN-GAPS.md).
    'plain.narrow': ((0, 1, 2, 3), "not the field's WM_NCPAINT, docs/KNOWN-GAPS.md"),
    'plain.widen': ((0, 1, 2, 3), "not the field's WM_NCPAINT, docs/KNOWN-GAPS.md"),
    'hook.narrow': ((0, 1, 2, 3), "not the field's WM_NCPAINT, docs/KNOWN-GAPS.md"),
    'hook.widen': ((0, 1, 2, 3), "not the field's WM_NCPAINT, docs/KNOWN-GAPS.md"),
    '.drawmenubar.ncpaint': ((), 'the region of SetWindowPos, docs/KNOWN-GAPS.md'),
    '.narrow.ncpaint': ((), 'the region of SetWindowPos, docs/KNOWN-GAPS.md'),
    '.widen.ncpaint': ((), 'the region of SetWindowPos, docs/KNOWN-GAPS.md'),
    '.setmenu.ncpaint': ((), 'the region of SetWindowPos, docs/KNOWN-GAPS.md'),
    # The order without the regions: Windows passes 1 for the window that
    # comes to the top, Neo98 the region the other window covered.
    'notepad.act.order': ('order', 'without the regions of WM_NCPAINT, docs/KNOWN-GAPS.md'),
}


def part(key: str):
    for name, rule in PART.items():
        if key == name or (name.startswith('.') and key.endswith(name)):
            return rule
    return None


def build(out: Path):
    shell_fixture.build('owner_bar_fixture.c', out / 'OWNBAR.EXE')
    subprocess.run(['i686-w64-mingw32-gcc', *FLAGS, '-shared', str(ROOT / 'tools/owner_bar_hook_fixture.c'),
                    '-nostartfiles', '-Wl,-e,_DllMain@12', '-lkernel32', '-luser32', '-lgdi32',
                    '-o', str(out / 'OWNBARHK.DLL')], check=True)


def run(binary: Path, out: Path) -> list[str]:
    pristine = win98_c.use_pristine()
    drive = out / 'c'
    shutil.rmtree(drive, ignore_errors=True)
    subprocess.run(['cp', '-a', '--reflink=auto', f'{pristine}/.', str(drive)], check=True)
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    if win98_c.journal(pristine).is_file():
        shutil.copy2(win98_c.journal(pristine), out / 'c.registry')
    folder = drive / 'OWNBAR'
    folder.mkdir(exist_ok=True)
    for name in ('OWNBAR.EXE', 'OWNBARHK.DLL'):
        shutil.copy(out / name, folder / name)
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='200',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(key, None)
    with (out / 'log.txt').open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\OWNBAR\\OWNBAR.EXE', '--quiet',
                        '--desktop', '800x600', '--system-tree', str(drive), '--drive-c', str(drive),
                        '--registry', str(out / 'c.registry'), '--crash-report-dir', str(out / 'reports')],
                       cwd=out, env=env, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=300)
    written = win98_c.path('C:\\OWNBAR\\RESULT.TXT', drive)
    got = written.read_text(errors='replace').splitlines() if written else []
    (out / 'result.txt').write_text('\n'.join(got) + '\n')
    shutil.rmtree(drive, ignore_errors=True)
    return got


def main():
    if win98_c.kernel_version(win98_c.use_pristine()) < (4, 10):
        print('SKIP: measured in Windows 98 SE only')
        return 77
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    out = neo98.output_directory('owner-bar')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    build(out)
    got = run(binary, out)
    reports = sorted(p.name for p in (out / 'reports').glob('*')) if (out / 'reports').is_dir() else []
    checks = {}
    have = dict(line.split('=', 1) for line in got if '=' in line)
    for want in EXPECTED:
        key, value = want.split('=', 1)
        rule = part(key)
        seen = have.get(key)
        if rule is None:
            checks[want + ('' if seen == value else f'\n      got {seen}')] = seen == value
            continue
        columns, why = rule
        if columns == 'order':
            plain = lambda text: re.sub(r'P\([^)]*\)', 'P', text or '')
            same = plain(seen) == plain(value)
            checks[f'{want} ({why})' + ('' if same else f'\n      got {seen}')] = same
            continue
        if not columns:
            print('    ', f'{want} (not compared: {why}; got {seen})')
            continue
        a, b = value.split(), (seen or '').split()
        same = len(b) == len(a) and all(a[c] == b[c] for c in columns)
        checks[f'{want} ({why})' + ('' if same else f'\n      got {seen}')] = same
    extra = sorted(set(have) - {w.split('=', 1)[0] for w in EXPECTED})
    checks['no lines Windows does not write' + (f'\n      got {", ".join(extra)}' if extra else '')] = not extra
    checks['no crash report' if not reports else f'no crash report\n      got {", ".join(reports)}'] = not reports
    for check, passed in checks.items():
        print('ok  ' if passed else 'FAIL', check, flush=True)
    if not all(checks.values()):
        print('    result:', out / 'result.txt', ' log:', out / 'log.txt')
    print(f'owner bar host: {sum(map(bool, checks.values()))} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    raise SystemExit(main())
