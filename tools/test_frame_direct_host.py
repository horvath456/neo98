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
    'done': '1',
}


def main():
    pristine = win98_c.use_pristine()
    out = neo98.output_directory('frame-direct')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = out / 'c'
    subprocess.run(['cp', '-a', '--reflink=auto', f'{pristine}/.', str(drive)], check=True)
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
    got = dict(line.split('=', 1) for line in (written.read_text(errors='replace').splitlines() if written else [])
               if '=' in line)
    shutil.rmtree(drive, ignore_errors=True)
    if 'caption.after' in got:
        got['caption.after'] = re.sub(r'^(\d+,\d+),-?[1-9]\d*,', r'\1,window,', got['caption.after'])
    checks = {f'{key}: {got.get(key)} (Windows: {value})': got.get(key) == value for key, value in EXPECTED.items()}
    for name, passed in checks.items():
        print('ok  ' if passed else 'FAIL', name, flush=True)
    if not all(checks.values()):
        print('    log:', out / 'log.txt')
    print(f'frame direct host: {sum(checks.values())} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    raise SystemExit(main())
