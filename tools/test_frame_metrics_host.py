#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""SPI_SETNONCLIENTMETRICS gives the windows that are open their new frame.

After USER has taken the new sizes it gives every window of the system its
frame anew, the children after their parent, through SetWindowPos with
SWP_FRAMECHANGED: a window with a sizing border grows by the change of the
border on every side, and a window gets taller by the change of the caption
if it has one and by that of the menu bar if it has one, so its client area
keeps its size. Then the whole screen is painted again. The port only kept
the sizes: a window that was open stayed as it was laid out, with the old
caption and the old client area, and only a window made later had the new
frame.

tools/frame_metrics_fixture.c in sessions of neo98-kms over one private copy
of drive C::

  frames  with the sizing border 3 units wider, the caption 10 and the menu
          bar 6 pixels higher: the main window (sizing border, caption, menu
          bar) is 3 pixels wider on every side and 3 + 10 + 6 at the bottom,
          its child (sizing border, caption) 3 and 3 + 10, the popup with a
          fixed frame only 10 at the bottom; no client area changes its
          size; each window got WM_WINDOWPOSCHANGING, WM_NCCALCSIZE and
          WM_WINDOWPOSCHANGED with SWP_FRAMECHANGED once, was asked for its
          small icon again and got no WM_SIZE; without SPIF_SENDCHANGE
          there is no WM_SETTINGCHANGE. With the old sizes set again every
          rectangle is the old one.
          The box of the start of a drag (SM_CXDRAG, SM_CYDRAG) is 2 by 2
          pixels without DragWidth and DragHeight in the registry.
  log     the same windows and a fourth with both scroll bars, the scroll
          bars 4 pixels wider as well, with SPIF_UPDATEINIFILE |
          SPIF_SENDCHANGE: every message each window gets while the call
          runs, compared with what Windows 98 SE sent under QEMU (WINDOWS98):
          the frames top to bottom, each child after its parent, the window
          with a sizing border asked for WM_GETMINMAXINFO and told WM_SIZE
          when its client area changed (the scroll bars); then WM_SYNCPAINT to
          each top-level window, top to bottom, whose DefWindowProc sends it
          and its children WM_NCPAINT with 1 and WM_ERASEBKGND; last the
          WM_SETTINGCHANGE broadcast with SPI_SETNONCLIENTMETRICS and USER's
          section name 0, "Windows", to the top-level windows. WM_PAINT comes
          later, from the queue. Under QEMU Explorer's taskbar grew as well:
          it set the work area while the call ran (a WM_SETTINGCHANGE with
          SPI_SETWORKAREA first) and moved two windows into it after; those
          entries are taken out of the comparison, the test runs without
          Explorer.
  minset  SPI_SETMINIMIZEDMETRICS with SPIF_UPDATEINIFILE
  minget  a new session starts with these minimized metrics: USER reads
          MinWidth, MinHorzGap, MinVertGap and MinArrange of
          HKCU\\Control Panel\\Desktop\\WindowMetrics at its start

    build/analysis-venv/bin/python tools/test_frame_metrics_host.py [--no-build] [--keep] [--kms KMS]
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
WORK = ROOT / 'build/frame-metrics'
MESSAGES = {'WM_WINDOWPOSCHANGING': 1, 'WM_NCCALCSIZE': 1, 'WM_WINDOWPOSCHANGED': 1, 'SWP_FRAMECHANGED': 1,
            'WM_SIZE': 0, 'WM_SETICON 2': 1, 'WM_SETTINGCHANGE': 0, 'client wider': 0, 'client higher': 0,
            'back': 1}
# left, top, right, bottom: how far each side moved.
SIDES = {'main': (-3, -3, 3, 3 + 10 + 6), 'child': (-3, -3, 3, 3 + 10), 'popup': (0, 0, 0, 10)}
FRAMES = {'drag box': 202, 'set': 1, 'caption': 10, 'menu bar': 6, 'sizing border': 3, 'sizing border down': 3}
for _window, _sides in SIDES.items():
    FRAMES.update({f'{_window} {name}': value for name, value in zip(('left', 'top', 'right', 'bottom'), _sides)})
    FRAMES.update({f'{_window} {name}': value for name, value in MESSAGES.items()})
# The messages of the log mode while SPI_SETNONCLIENTMETRICS ran in Windows 98
# SE (tools/frame_metrics_fixture.c under QEMU, 640 by 480 pixels): a letter
# for the window (a main, b child, c popup, d scroll), the message in hex and
# what it carried. Explorer's work area (d1a:47, c1a:47, a1a:47 first) is
# left out.
WINDOWS98 = ('d46:13c:297,297,306,216 d24 d83:1 d47:13c:297,297,306,216 d3 d5:0:272,153 d80:2 '
             'c80:2 c46:13e:0,0,200,130 c83:1 c47:93e:520,60,200,130 c3 '
             'a46:13c:57,57,426,342 a24 a83:1 a47:93c:57,57,426,342 a3 a80:2 '
             'b46:13c:17,17,226,156 b24 b83:1 b47:93c:17,17,226,156 b3 b80:2 '
             'd88 d85:1 d14 c88 c85:1 c14 a88 a85:1 a14 b85:1 b14 '
             'd1a:42:Windows c1a:42:Windows a1a:42:Windows').split()
# ARW_TOPRIGHT | ARW_DOWN is 7.
MINIMIZED = {'get': 1, 'width': 200, 'horizontal gap': 7, 'vertical gap': 9, 'arrange': 7, 'minimized window': 200,
             'cell wider': 7, 'cell higher': 9}


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--no-build', action='store_true')
    parser.add_argument('--keep', action='store_true', help='keep the copy of the drive')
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
    if win98_c.journal(pristine).is_file():
        shutil.copy2(win98_c.journal(pristine), win98_c.journal(drive))
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/frame_metrics_fixture.c'), '-nostartfiles',
                    '-nostdlib', '-Wl,-e,_mainCRTStartup', '-mwindows', '-luser32', '-lgdi32', '-lkernel32',
                    '-o', str(drive / 'FRAMES.EXE')], check=True)
    logs = []

    def session(command):
        env = dict(os.environ, SDL_AUDIODRIVER='dummy', NEO98_KEYMAP='US', NEO98_KMS_OUTPUT='image:800x600')
        for variable in ('DISPLAY', 'WAYLAND_DISPLAY', 'NEO98_KMS_CARD', 'NEO98_HOST_INPUT'):
            env.pop(variable, None)
        written = win98_c.path('C:\\FRAMES.TXT', drive)
        if written:
            written.unlink()
        result = subprocess.run([str(args.kms), '--drive-c', str(drive), '--desktop', '800x600',
                                 '--exe', 'C:\\FRAMES.EXE', '--command', ('FRAMES.EXE ' + command).strip(),
                                 '--time-limit', '60'], cwd=ROOT, env=env, capture_output=True, text=True,
                                timeout=120)
        logs.append(f'---- {command}: {result.returncode}\n{result.stdout}{result.stderr}')
        written = win98_c.path('C:\\FRAMES.TXT', drive)
        found = {}
        for text in (written.read_text().splitlines() if written else ()):
            name, _, number = text.partition('=')
            try:
                found[name] = int(number)
            except ValueError:
                found[name] = number
        return found

    try:
        runs = {name: session(name) for name in ('', 'minset', 'minget', 'log')}
    finally:
        (WORK / 'log.txt').write_text('\n'.join(logs))
        if not args.keep:
            shutil.rmtree(drive, ignore_errors=True)
            win98_c.journal(drive).unlink(missing_ok=True)
            Path(str(drive) + '.clock').unlink(missing_ok=True)

    def differing(found, wanted):
        return {name: (found.get(name), value) for name, value in wanted.items() if found.get(name) != value}

    checks = {}
    frames = runs['']
    for group in ('drag box', 'set', 'caption', 'menu bar', 'sizing border', 'sizing border down'):
        checks[f'{group}: {frames.get(group)} (expected {FRAMES[group]})'] = frames.get(group) == FRAMES[group]
    for window in SIDES:
        wrong = differing(frames, {name: value for name, value in FRAMES.items() if name.startswith(window + ' ')})
        checks[f'the {window} window has its new frame, its client area and the messages: {wrong}'] = not wrong
    log = runs['log']
    sequence = ''.join(str(log.get(f'seq{n:02d}', '')) for n in range(99)).split('|')[0].split()
    checks[f'the messages while the call runs are those of Windows 98: {" ".join(sequence)}'] = sequence == WINDOWS98
    checks[f'the scroll bars are 4 pixels wider: {log.get("scroll bar")}'] = log.get('scroll bar') == 4
    wanted = {'scroll left': -3, 'scroll top': -3, 'scroll right': 3, 'scroll bottom': 13, 'scroll client wider': -4,
              'scroll client higher': -4, 'scroll WM_SIZE': 1}
    checks[f'the window with scroll bars: its frame and a client area narrower by the bars: '
           f'{differing(log, wanted)}'] = not differing(log, wanted)
    checks[f'minimized metrics, set: {differing(runs["minset"], dict(MINIMIZED, set=1))}'] = \
        not differing(runs['minset'], dict(MINIMIZED, set=1))
    checks[f'minimized metrics in a new session: {differing(runs["minget"], MINIMIZED)}'] = \
        not differing(runs['minget'], MINIMIZED)
    failed = [name for name, passed in checks.items() if not passed]
    for name, passed in checks.items():
        print(('ok  ' if passed else 'FAIL'), name, flush=True)
    print(f'Log in {WORK}', flush=True)
    if failed:
        raise SystemExit(f'{len(failed)} of {len(checks)} checks failed')
    print(f'frame metrics host: all {len(checks)} checks passed', flush=True)


if __name__ == '__main__':
    main()
