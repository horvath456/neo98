#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The colour of WS_BORDER, alone and with WS_EX_CLIENTEDGE or WS_EX_STATICEDGE.

Measured in Windows 98 SE and 95 OSR2 under QEMU with the same fixture, both
the same: tools/border_colour_fixture.c gives ten system colours a frame
could take a colour of their own and looks at the outermost pixels of
windows with these styles.

  - WS_BORDER is one pixel of COLOR_WINDOWFRAME, of a child as of a popup.
  - With WS_EX_CLIENTEDGE as well, that pixel is COLOR_3DFACE, outside the
    sunken client edge; so it is when the window sets the two styles in
    WM_NCCREATE, as the preview of the Appearance page does.
  - With WS_EX_STATICEDGE the static edge lies outside the border.
  - The controls of USER (an edit, a list box, a static, a button, a scroll
    bar) frame themselves alike; a static, which paints itself from its
    WM_PAINT, too.
  - A sizing frame is the window edge, then a ring of COLOR_ACTIVEBORDER (or
    COLOR_INACTIVEBORDER while the window is not active) as wide as the
    border width, then with a caption one pixel of COLOR_3DFACE; a dialog
    frame is the edge and COLOR_3DFACE. Each colour is the scheme's.

Neo98 drew every such border in a fixed grey, the static edge not at all;
the body of a frame stayed a fixed grey whatever the scheme, without the
border colours, and a static painted from its WM_PAINT got no frame. The
scroll bar control laid its bar over its whole window, under its frame,
where Windows lays it into its client area.

    build/analysis-venv/bin/python tools/test_border_colour_host.py [--no-build]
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
WORK = ROOT / 'build/border-colour'
WINDOWS98 = '''
border child border: client=58x58 window=60x60 left=WINDOWFRAME,APPWORKSPACE,APPWORKSPACE,APPWORKSPACE bottom=WINDOWFRAME,APPWORKSPACE,APPWORKSPACE,APPWORKSPACE
border child border clientedge: client=54x54 window=60x60 left=3DFACE,3DSHADOW,3DDKSHADOW,APPWORKSPACE bottom=3DFACE,3DHILIGHT,3DLIGHT,APPWORKSPACE
border child border clientedge in WM_NCCREATE: client=54x54 window=60x60 left=3DFACE,3DSHADOW,3DDKSHADOW,APPWORKSPACE bottom=3DFACE,3DHILIGHT,3DLIGHT,APPWORKSPACE
border child clientedge: client=56x56 window=60x60 left=3DSHADOW,3DDKSHADOW,APPWORKSPACE,APPWORKSPACE bottom=3DHILIGHT,3DLIGHT,APPWORKSPACE,APPWORKSPACE
border child border staticedge: client=56x56 window=60x60 left=3DSHADOW,WINDOWFRAME,APPWORKSPACE,APPWORKSPACE bottom=3DHILIGHT,WINDOWFRAME,APPWORKSPACE,APPWORKSPACE
border popup border: client=58x58 window=60x60 left=WINDOWFRAME,APPWORKSPACE,APPWORKSPACE,APPWORKSPACE bottom=WINDOWFRAME,APPWORKSPACE,APPWORKSPACE,APPWORKSPACE
border popup border clientedge: client=54x54 window=60x60 left=3DFACE,3DSHADOW,3DDKSHADOW,APPWORKSPACE bottom=3DFACE,3DHILIGHT,3DLIGHT,APPWORKSPACE
border control EDIT border clientedge: client=54x54 window=60x60 left=3DFACE,3DSHADOW,3DDKSHADOW,WINDOW bottom=3DFACE,3DHILIGHT,3DLIGHT,WINDOW
border control EDIT clientedge: client=56x56 window=60x60 left=3DSHADOW,3DDKSHADOW,WINDOW,WINDOW bottom=3DHILIGHT,3DLIGHT,WINDOW,WINDOW
border control EDIT border: client=60x60 window=60x60 left=WINDOWFRAME,WINDOW,WINDOW,WINDOW bottom=WINDOWFRAME,WINDOW,WINDOW,WINDOW
border control EDIT border clientedge vscroll: client=38x54 window=60x60 left=3DFACE,3DSHADOW,3DDKSHADOW,WINDOW bottom=3DFACE,3DHILIGHT,3DLIGHT,WINDOW
border control LISTBOX border clientedge: client=54x54 window=60x60 left=3DFACE,3DSHADOW,3DDKSHADOW,WINDOW bottom=3DFACE,3DHILIGHT,3DLIGHT,WINDOW
border control LISTBOX clientedge: client=56x56 window=60x60 left=3DSHADOW,3DDKSHADOW,WINDOW,WINDOW bottom=3DHILIGHT,3DLIGHT,WINDOW,WINDOW
border control STATIC border clientedge: client=54x54 window=60x60 left=3DFACE,3DSHADOW,3DDKSHADOW,3DFACE bottom=3DFACE,3DHILIGHT,3DLIGHT,3DFACE
border control STATIC border: client=58x58 window=60x60 left=WINDOWFRAME,3DFACE,3DFACE,3DFACE bottom=WINDOWFRAME,3DFACE,3DFACE,3DFACE
border control STATIC clientedge: client=56x56 window=60x60 left=3DSHADOW,3DDKSHADOW,3DFACE,3DFACE bottom=3DHILIGHT,3DLIGHT,3DFACE,3DFACE
border control STATIC sunken: client=58x58 window=60x60 left=3DSHADOW,3DFACE,3DFACE,3DFACE bottom=3DHILIGHT,3DFACE,3DFACE,3DFACE
border control BUTTON border clientedge: client=54x54 window=60x60 left=3DFACE,3DSHADOW,3DDKSHADOW,3DHILIGHT bottom=3DFACE,3DHILIGHT,3DLIGHT,3DDKSHADOW
border control SCROLLBAR border clientedge: client=54x54 window=60x60 left=3DFACE,3DSHADOW,3DDKSHADOW,3DLIGHT bottom=3DFACE,3DHILIGHT,3DLIGHT,3DDKSHADOW
frame sizing caption inactive border=1: left=3DLIGHT,3DHILIGHT,INACTIVEBORDER,3DFACE,APPWORKSPACE,APPWORKSPACE,APPWORKSPACE,APPWORKSPACE bottom=3DDKSHADOW,3DSHADOW,INACTIVEBORDER,3DFACE,APPWORKSPACE,APPWORKSPACE,APPWORKSPACE,APPWORKSPACE
frame sizing caption active border=1: left=3DLIGHT,3DHILIGHT,ACTIVEBORDER,3DFACE,APPWORKSPACE,APPWORKSPACE,APPWORKSPACE,APPWORKSPACE bottom=3DDKSHADOW,3DSHADOW,ACTIVEBORDER,3DFACE,APPWORKSPACE,APPWORKSPACE,APPWORKSPACE,APPWORKSPACE
frame sizing inactive border=1: left=3DLIGHT,3DHILIGHT,INACTIVEBORDER,APPWORKSPACE,APPWORKSPACE,APPWORKSPACE,APPWORKSPACE,APPWORKSPACE bottom=3DDKSHADOW,3DSHADOW,INACTIVEBORDER,APPWORKSPACE,APPWORKSPACE,APPWORKSPACE,APPWORKSPACE,APPWORKSPACE
frame sizing active border=1: left=3DLIGHT,3DHILIGHT,ACTIVEBORDER,APPWORKSPACE,APPWORKSPACE,APPWORKSPACE,APPWORKSPACE,APPWORKSPACE bottom=3DDKSHADOW,3DSHADOW,ACTIVEBORDER,APPWORKSPACE,APPWORKSPACE,APPWORKSPACE,APPWORKSPACE,APPWORKSPACE
frame dialog caption inactive border=1: left=3DLIGHT,3DHILIGHT,3DFACE,APPWORKSPACE,APPWORKSPACE,APPWORKSPACE,APPWORKSPACE,APPWORKSPACE bottom=3DDKSHADOW,3DSHADOW,3DFACE,APPWORKSPACE,APPWORKSPACE,APPWORKSPACE,APPWORKSPACE,APPWORKSPACE
frame dialog caption active border=1: left=3DLIGHT,3DHILIGHT,3DFACE,APPWORKSPACE,APPWORKSPACE,APPWORKSPACE,APPWORKSPACE,APPWORKSPACE bottom=3DDKSHADOW,3DSHADOW,3DFACE,APPWORKSPACE,APPWORKSPACE,APPWORKSPACE,APPWORKSPACE,APPWORKSPACE
frame dialog inactive border=1: left=3DLIGHT,3DHILIGHT,3DFACE,APPWORKSPACE,APPWORKSPACE,APPWORKSPACE,APPWORKSPACE,APPWORKSPACE bottom=3DDKSHADOW,3DSHADOW,3DFACE,APPWORKSPACE,APPWORKSPACE,APPWORKSPACE,APPWORKSPACE,APPWORKSPACE
frame dialog active border=1: left=3DLIGHT,3DHILIGHT,3DFACE,APPWORKSPACE,APPWORKSPACE,APPWORKSPACE,APPWORKSPACE,APPWORKSPACE bottom=3DDKSHADOW,3DSHADOW,3DFACE,APPWORKSPACE,APPWORKSPACE,APPWORKSPACE,APPWORKSPACE,APPWORKSPACE
'''

# None left: the scroll bar control drew its bar over its whole window,
# under its frame, where Windows draws it in its client area.
KNOWN = set()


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
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/border_colour_fixture.c'), '-nostartfiles',
                    '-nostdlib', '-Wl,-e,_mainCRTStartup', '-mwindows', '-luser32', '-lkernel32', '-lgdi32',
                    '-o', str(drive / 'BORDERS.EXE')], check=True)
    env = dict(os.environ, SDL_AUDIODRIVER='dummy', NEO98_KMS_OUTPUT='image:640x480')
    for variable in ('DISPLAY', 'WAYLAND_DISPLAY', 'NEO98_KMS_CARD', 'NEO98_HOST_INPUT'):
        env.pop(variable, None)
    try:
        result = subprocess.run([str(args.kms), '--drive-c', str(drive), '--desktop', '640x480', '--exe',
                                 'C:\\BORDERS.EXE', '--time-limit', '60'], cwd=ROOT, env=env, capture_output=True,
                                text=True, timeout=120)
        (WORK / 'log.txt').write_text(result.stdout + result.stderr)
        report = win98_c.path('C:\\BORDERS.TXT', drive)
        lines = report.read_text(errors='replace').splitlines() if report else []
    finally:
        shutil.rmtree(drive, ignore_errors=True)
        win98_c.journal(drive).unlink(missing_ok=True)
        Path(str(drive) + '.clock').unlink(missing_ok=True)
    (WORK / 'BORDERS.TXT').write_text('\n'.join(lines) + '\n')
    got = {line.split(':')[0]: line for line in lines if line.startswith(('border ', 'frame '))}
    checks = {f'the host ran: {result.returncode}': result.returncode == 0 and 'done' in lines}
    for want in WINDOWS98.strip().splitlines():
        case = want.split(':')[0]
        if case in KNOWN:
            print(f'known {got.get(case)} (Windows 98: {want.split(": ", 1)[1]})', flush=True)
            continue
        checks[f'{got.get(case)} (Windows 98: {want.split(": ", 1)[1]})'] = got.get(case) == want
    failed = [name for name, passed in checks.items() if not passed]
    for name, passed in checks.items():
        print(('ok  ' if passed else 'FAIL'), name, flush=True)
    print(f'Lines in {WORK}', flush=True)
    if failed:
        raise SystemExit(f'{len(failed)} of {len(checks)} checks failed')
    print(f'border colour host: all {len(checks)} checks passed', flush=True)


if __name__ == '__main__':
    main()
