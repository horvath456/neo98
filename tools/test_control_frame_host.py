#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Controls subclassed to draw their own border keep it.

tools/control_frame_fixture.c subclasses a list box, a combo box, a push
button, two statics, a scroll bar and an edit with a scroll bar, each with a
frame, so that their procedure draws a red border after WM_NCPAINT, and
writes after each step (first paint, a popup over them and away, RDW_FRAME,
new content, the focus) whether the border is red at the left and top edge
and how many WM_NCPAINT the control got. EXPECTED is Windows 98 SE.

Neo98 painted the frame of these controls in its composition or in the
control's own paint, over the program's border, and sent no WM_NCPAINT; a
subclassed edit without scroll bars was the only one painted through
WM_NCPAINT. Now a subclassed list box, button and static with a frame are as
well (SubclassedControl, src/user.cpp).

Compared: every line. The combo box, the scroll bar and the edit with a
scroll bar paint their frame in their thread now as well: the scroll bars
are drawn at once where they change, without WM_NCPAINT, and the combo box
and the scroll bar control validate their client area alone on WM_PAINT. The
combo box takes its client edge into its client area, as Windows does, so
its own paint covers the red border; it still gets WM_NCPAINT, also for a
part that comes into view with no frame to show. Left as known: the scroll
bar's border after SetScrollPos. USER of Windows 98 and 95 draws the track
and thumb it redraws there in the control's window DC at the coordinates of
its client area, one border width up and left, over the top row of the
border (tools/frame_direct_fixture.c, sbctl.set); Neo98 draws them in
place, and the red row stays. The list box gets its
WM_NCPAINT for RDW_FRAME now: its WM_PAINT validated the frame as well, so
the message never went out. The button and the statics keep the border at a
change of their text now: DefWindowProc of WM_SETTEXT redraws a caption,
and these have none (they lost it before, and so at the step after).
Windows 95 OSR2 gives every line as Windows 98 SE (measured again under
QEMU; an earlier run whose screen was disturbed had given other numbers).

    build/analysis-venv/bin/python tools/test_control_frame_host.py [--no-build]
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
import win98_c  # noqa: E402

# Windows 98 SE: left red, top red, WM_NCPAINT.
EXPECTED = {
    'listbox.first': '1,1,1',
    'combo.first': '0,0,1',
    'button.first': '1,1,1',
    'static.first': '1,1,1',
    'bordered.first': '1,1,1',
    'scrollbar.first': '1,1,1',
    'memo.first': '1,1,1',
    'listbox.uncovered': '1,1,1',
    'combo.uncovered': '0,0,1',
    'button.uncovered': '1,1,1',
    'static.uncovered': '1,1,1',
    'bordered.uncovered': '1,1,1',
    'scrollbar.uncovered': '1,1,1',
    'memo.uncovered': '1,1,1',
    'listbox.redrawn': '1,1,1',
    'combo.redrawn': '0,0,1',
    'button.redrawn': '1,1,1',
    'static.redrawn': '1,1,1',
    'bordered.redrawn': '1,1,1',
    'scrollbar.redrawn': '1,1,1',
    'memo.redrawn': '1,1,1',
    'listbox.content': '1,1,0',
    'combo.content': '0,0,0',
    'button.content': '1,1,0',
    'static.content': '1,1,0',
    'bordered.content': '1,1,0',
    'scrollbar.content': '1,0,0',
    'memo.content': '1,1,0',
    'listbox.focus': '1,1,0',
    'combo.focus': '0,0,0',
    'button.focus': '1,1,0',
    'static.focus': '1,1,0',
    'bordered.focus': '1,1,0',
    'scrollbar.focus': '1,0,0',
    'memo.focus': '1,1,0',
}
# Not as in Windows (see above).
KNOWN = {'scrollbar.content', 'scrollbar.focus'}


def main():
    pristine = win98_c.use_pristine()
    out = neo98.output_directory('control-frame')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = out / 'c'
    subprocess.run(['cp', '-a', '--reflink=auto', f'{pristine}/.', str(drive)], check=True)
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/control_frame_fixture.c'), '-ffreestanding',
                    '-fno-builtin', '-nostartfiles', '-nostdlib', '-Wl,-e,_mainCRTStartup', '-mwindows',
                    '-march=pentium', '-mno-sse', '-mno-mmx', '-Wl,--major-subsystem-version,4',
                    '-lkernel32', '-luser32', '-lgdi32', '-o', str(drive / 'CTLFRM.EXE')], check=True)
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='90',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(key, None)
    with (out / 'log.txt').open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\CTLFRM.EXE', '--quiet',
                        '--desktop', '640x480', '--system-tree', str(drive), '--drive-c', str(drive),
                        '--registry', str(out / 'c.registry'), '--crash-report-dir', str(out / 'reports')],
                       cwd=out, env=env, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=240)
    written = win98_c.path('C:\\CTLFRM.TXT', drive)
    got = dict(line.split('=', 1) for line in (written.read_text(errors='replace').splitlines() if written else [])
               if '=' in line)
    shutil.rmtree(drive, ignore_errors=True)
    checks = {'the fixture ran to its end': got.get('done') == '1'}
    for key, value in EXPECTED.items():
        if key in KNOWN:
            print(f'known {key}: {got.get(key)} (Windows: {value})')
            continue
        checks[f'{key}: {got.get(key)} (Windows: {value})'] = got.get(key) == value
    for name, passed in checks.items():
        print('ok  ' if passed else 'FAIL', name, flush=True)
    if not all(checks.values()):
        print('    log:', out / 'log.txt')
    print(f'control frame host: {sum(checks.values())} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    raise SystemExit(main())
