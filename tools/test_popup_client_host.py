#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The window of a popup menu has a frame of its own.

tools/popup_client_fixture.c opens a popup menu with TrackPopupMenu and one
from a menu bar by the keyboard, and asks USER about the window of class
#32768 while it is open. Windows 98 SE under QEMU (the same fixture):

  - The window carries WS_BORDER and WS_CLIPSIBLINGS and the extended styles
    WS_EX_DLGMODALFRAME, WS_EX_TOPMOST, WS_EX_TOOLWINDOW and
    WS_EX_WINDOWEDGE (189h); its frame of three pixels is the non-client
    area: the client area is the window less three pixels on each side,
    ClientToScreen and the origin of GetDC are the window's corner plus
    (3,3), and a point on the frame answers HTBORDER to WM_NCHITTEST.
  - The labels of MS Sans Serif 8 in items of 17 rows stand one row below
    the item's top (the font's external leading, 0, and half of what is
    left after one border row and the font's height), their text at the
    check mark's width rounded by the border, 21 pixels into the item.

Neo98 drew the labels one row lower and one pixel further left; it places
them as Windows now. Known, and printed: Neo98 makes the window WS_POPUP
alone, its client area the whole window (ClientToScreen gives the window's
corner) and every point HTCLIENT. Given Windows' styles and frame, the popup
no longer slid in (tools/test_animation_host.py), so that waits.

    build/analysis-venv/bin/python tools/test_popup_client_host.py [--no-build]
"""
import sys as _sys
from test_support import skip as _skip
if _sys.platform != 'linux':
    _skip('this test requires the Linux host')
if __name__ == '__main__':
    import shutil as _shutil
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
        _sys.exit(77)
import argparse
import os
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT / 'tools'), str(ROOT)]
import native_app  # noqa: E402
import win98_c  # noqa: E402

BINARY = ROOT / 'build/native-app/neo98-kms'
WORK = ROOT / 'build/popup-client'
# Windows 98 SE, 640 by 480, Windows Standard: the window, its client area,
# where the client begins, the styles; the first item's rectangle (USER has
# none for a popup without a window), the DC's origin, the hit codes of a
# frame and a middle point, whether WindowFromPoint finds the menu there;
# the rows of ink of the three labels and their first column.
WINDOWS98 = '''
popup window=100,80,207,137 client=101,51 origin=103,83 style=94800000 ex=00000189
popup item=-1,-1,-1,-1 dc=103,83 hit=18,1 from=1,1
popup bands=6-14,23-31,40-48, left=25
bar window=304,241,411,298 client=101,51 origin=307,244 style=94800000 ex=00000189
bar item=-1,-1,-1,-1 dc=307,244 hit=18,1 from=1,1
bar bands=3-19,23-31,40-48, left=3
'''


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--no-build', action='store_true')
    parser.add_argument('--kms', type=Path, default=BINARY)
    args = parser.parse_args()
    if not native_app.native_x64():
        raise SystemExit('neo98-kms is a Linux x64 host.')
    if not args.no_build:
        native_app.build_kms_host(vulkan=False)
    shutil.rmtree(WORK, ignore_errors=True)
    WORK.mkdir(parents=True)
    drive = WORK / 'c'
    pristine = win98_c.use_pristine()
    subprocess.run(['cp', '-a', '--reflink=auto', str(pristine), str(drive)], check=True)
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    if win98_c.journal(pristine).is_file():
        shutil.copy2(win98_c.journal(pristine), win98_c.journal(drive))
    Path(str(drive) + '.clock').unlink(missing_ok=True)
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/popup_client_fixture.c'), '-ffreestanding',
                    '-fno-builtin', '-nostartfiles', '-nostdlib', '-Wl,-e,_mainCRTStartup', '-mwindows',
                    '-march=pentium', '-mno-sse', '-mno-mmx', '-Wl,--major-subsystem-version,4',
                    '-luser32', '-lkernel32', '-lgdi32', '-o', str(drive / 'POPCLI.EXE')], check=True)
    env = dict(os.environ, SDL_AUDIODRIVER='dummy', NEO98_KEYMAP='US', NEO98_KMS_OUTPUT='image:640x480')
    for variable in ('DISPLAY', 'WAYLAND_DISPLAY', 'NEO98_KMS_CARD', 'NEO98_HOST_INPUT'):
        env.pop(variable, None)
    try:
        result = subprocess.run([str(args.kms), '--drive-c', str(drive), '--desktop', '640x480', '--exe',
                                 'C:\\POPCLI.EXE', '--time-limit', '60'], cwd=ROOT, env=env, capture_output=True,
                                text=True, timeout=120)
        (WORK / 'log.txt').write_text(result.stdout + result.stderr)
        report = win98_c.path('C:\\POPCLI.TXT', drive)
        lines = report.read_text(errors='replace').splitlines() if report else []
    finally:
        shutil.rmtree(drive, ignore_errors=True)
        win98_c.journal(drive).unlink(missing_ok=True)
        Path(str(drive) + '.clock').unlink(missing_ok=True)
    (WORK / 'POPCLI.TXT').write_text('\n'.join(lines) + '\n')
    checks = {f'the host ran: {result.returncode}': result.returncode == 0 and 'done' in lines}
    for i, want in enumerate(WINDOWS98.strip().splitlines()):
        have = lines[i] if i < len(lines) else None
        if ' bands=' not in want:
            print(f'known {have} (Windows 98: {want})', flush=True)
            continue
        checks[f'{have} (Windows 98: {want})'] = have == want
    failed = [name for name, passed in checks.items() if not passed]
    for name, passed in checks.items():
        print(('ok  ' if passed else 'FAIL'), name, flush=True)
    print(f'Lines in {WORK}', flush=True)
    if failed:
        raise SystemExit(f'{len(failed)} of {len(checks)} checks failed')
    print(f'popup client host: all {len(checks)} checks passed', flush=True)


if __name__ == '__main__':
    main()
