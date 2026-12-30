#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The size that fills the host's screen in full screen is a mode like any other.

On the Mac the host runs headless with NEO98_HOST_SCREEN=1470x956, a 13-inch
MacBook Air. In full screen its window covers the whole screen, up to the top
edge beside the camera housing (a window without a frame, not a Space of its
own, which macOS keeps below the menu bar), and out of the seamless view the
display driver offers 1470x956, the whole screen. On Linux the host runs in
an X server of the test's own (Xvfb) whose screen is 1470x956, and the driver
offers the whole screen: in full screen the menu bar and the status line make
way. tools/host_screen_mode_fixture.c finds the mode among the modes and
stores it with CDS_UPDATEREGISTRY:
- the change succeeds, the screen and the host's canvas are 1470x956 and the
  registry holds Resolution 1470,956 (before, the size of the host's screen
  was never stored, and choosing it in Display Properties did nothing);
- the same screen with larger pixels is offered as well: 980x636, one and a
  half points per pixel; 734x478, two points, is below 800x600 and is not;
- on the Mac, in full screen the picture fills the window with its
  proportions kept and nothing kept free at the top: SDL's dummy driver
  gives a window of 1024x768, and the canvas shows centred at 0,51 1024x665
  (tools/test_guest_screen_scale_native.cpp has the window of the Mac's
  screen filled exactly; the check is skipped on other hosts);
- started again on the same C: and registry, the desktop is 1470x956 from the
  start;
- on the Mac, with a notch of 32 points (NEO98_HOST_NOTCH), View > Keep full
  screen below the notch makes that desktop 1470x924 at once, the picture
  stays below the 32 points and the registry holds the new size; chosen again
  it goes back to 1470x956; a start with --below-notch has 1470x924 from the
  start and does not offer 1470x956.

    build/analysis-venv/bin/python tools/test_host_screen_mode.py [--no-build]

Results in build/host-screen-mode/results.json.
"""
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    _missing = [_t for _t in ['i686-w64-mingw32-gcc'] if not _shutil.which(_t)]
    if _missing:  # this test builds its fixture with them; docs/BUILDING.md
        print('SKIP: needs ' + ', '.join(_missing))
        _sys.exit(77)
import json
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
from test_support import skip  # noqa: E402
win98_c.use_pristine()  # tests start from setup's C:, never the user's

MAC = sys.platform == 'darwin'


def private_screen(width, height):
    """An X server of the test's own with one screen of this size; the Linux
    host reads its display from there as from a monitor."""
    read, write = os.pipe()
    server = subprocess.Popen(['Xvfb', '-displayfd', str(write), '-screen', '0', f'{width}x{height}x24',
                               '-nolisten', 'tcp'], pass_fds=(write,), stdin=subprocess.DEVNULL,
                              stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    os.close(write)
    number = b''
    while not number.endswith(b'\n'):
        chunk = os.read(read, 16)
        if not chunk:
            break
        number += chunk
    os.close(read)
    if not number.strip().isdigit():
        server.kill()
        server.wait()
        skip('Xvfb did not start')
    return server, f':{int(number)}'


def run(binary, out, name, steps, display=None, options=(), notch=0):
    env = dict(os.environ, SDL_AUDIODRIVER='dummy', NEO98_HOST_INPUT=';'.join(steps),
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    if MAC:
        env.update(SDL_VIDEODRIVER='dummy', NEO98_HOST_SCREEN='1470x956', NEO98_HOST_NOTCH=str(notch))
    else:
        # The screen is the X server's, not one NEO98_HOST_SCREEN names.
        env.update(SDL_VIDEODRIVER='x11', GDK_BACKEND='x11', DISPLAY=display)
        env.pop('NEO98_HOST_SCREEN', None)
        env.pop('WAYLAND_DISPLAY', None)
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU'):
        env.pop(key, None)
    command = [str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--system-tree', '--exe', 'C:\\HSMODE.EXE',
               '--quiet', '--drive-c', str(out / 'drive-c'), '--registry', str(out / 'registry'),
               '--crash-report-dir', str(out / 'reports'), *options]
    log_path = out / f'{name}.log'
    with log_path.open('w') as log:
        code = subprocess.run(command, cwd=ROOT, env=env, stdout=log, stderr=subprocess.STDOUT,
                              stdin=subprocess.DEVNULL, timeout=600).returncode
    return code, log_path.read_text(errors='replace')


def main():
    if not MAC and not shutil.which('Xvfb'):
        skip('needs Xvfb for a screen of its own size')
    out = neo98.output_directory('host-screen-mode')
    for name in ('drive-c', 'settings', 'reports'):
        shutil.rmtree(out / name, ignore_errors=True)
    (out / 'registry').unlink(missing_ok=True)
    subprocess.run(['cp', *(['-c'] if sys.platform == 'darwin' else ['--reflink=auto']), '-R',
                    str(win98_c.FOLDER.resolve()), str(out / 'drive-c')], check=True)
    subprocess.run(['i686-w64-mingw32-gcc', str(ROOT / 'tools/host_screen_mode_fixture.c'), '-O1', '-ffreestanding',
                    '-fno-builtin', '-nostdlib', '-nostartfiles', '-Wl,-e,_mainCRTStartup', '-mwindows',
                    '-luser32', '-lkernel32', '-o', str(out / 'drive-c/HSMODE.EXE')],
                   check=True, stdin=subprocess.DEVNULL)
    binary = ROOT / 'build/native-app/neo98-host'
    if '--no-build' not in sys.argv:
        binary = build_host()
    server, display = (None, None) if MAC else private_screen(1470, 956)
    try:
        first_code, first = run(binary, out, 'host-1', ['0:wait=|offered 1 scaled 1 small 0 stored 0 1470x956', '0:idle=500',
                                                        '1:menu=fullscreen', '2:idle=500', '3:menu=quit'], display)
        registry = (out / 'registry').read_bytes() if (out / 'registry').exists() else b''
        second_code, second = run(binary, out, 'host-2', ['0:wait=|screen 1470x956', '0:idle=500', '1:menu=quit'],
                                  display)
        notch_code, below, notch_registry, kept_code, kept = 0, '', b'', 0, ''
        if MAC:
            notch_code, below = run(binary, out, 'host-3',
                                    ['0:wait=|screen 1470x956', '0:idle=500', '1:menu=fullscreen', '2:idle=500',
                                     '3:menu=below-notch', '4:idle=500', '5:menu=below-notch', '6:idle=500',
                                     '7:menu=below-notch', '8:idle=500', '9:menu=quit'], notch=32)
            notch_registry = (out / 'registry').read_bytes()
            kept_code, kept = run(binary, out, 'host-4', ['0:wait=|offered 0 scaled 0 small 0 stored -2 1470x924',
                                                          '0:idle=500', '1:menu=fullscreen', '2:idle=500',
                                                          '3:menu=quit'],
                                  options=['--below-notch'], notch=32)
    finally:
        if server:
            server.terminate()
            server.wait()
    shutil.rmtree(out / 'drive-c', ignore_errors=True)
    view = re.search(r'^NEO98 HOST view scale=\d+ fullscreen=1 window=(\d+)x(\d+) guest=(-?\d+),(-?\d+),(\d+)x(\d+)$',
                     first, re.M)
    checks = {
        'the mode is offered and stored, the screen is 1470x956, 980x636 is offered and 734x478 is not':
            'input wait=|offered 1 scaled 1 small 0 stored 0 1470x956 reached' in first,
        "the host's canvas follows": re.search(r'^NEO98 HOST canvas 1470x956 ', first, re.M) is not None,
        'the registry holds Resolution 1470,956': b'1470,956' in registry,
        'in full screen the picture fills the window, centred, nothing kept free at the top':
            (view is not None and view.groups() == ('1024', '768', '0', '51', '1024', '665')) if MAC else None,
        'the first start ended': first_code == 0,
        'the restart has the desktop in 1470x956 from the start':
            'input wait=|screen 1470x956 reached' in second
            and re.search(r'^NEO98 HOST canvas 1470x956 ', second, re.M) is not None,
        'the restart ended': second_code == 0,
        'below the notch the desktop is 1470x924, back to 1470x956, and 1470x924 again':
            re.findall(r'^NEO98 HOST canvas (\d+x\d+) window=\S+ guest=(\S+)$', below, re.M)[-3:] ==
            [('1470x924', '0,78,1024x643'), ('1470x956', '0,51,1024x665'), ('1470x924', '0,78,1024x643')]
            if MAC else None,
        'the registry holds the size below the notch': b'1470,924' in notch_registry if MAC else None,
        'a start below the notch has that size and does not offer the whole screen':
            ('input wait=|offered 0 scaled 0 small 0 stored -2 1470x924 reached' in kept
             and re.search(r'^NEO98 HOST canvas 1470x924 ', kept, re.M) is not None
             and ' guest=0,78,1024x643' in kept) if MAC else None,
        'both ended': notch_code == 0 and kept_code == 0 if MAC else None,
    }
    (out / 'results.json').write_text(json.dumps({'checks': checks}, indent=2) + '\n')
    for name, okay in checks.items():
        print(f"{'skip' if okay is None else 'ok  ' if okay else 'FAIL'} {name}"
              + (' (the dummy window is the Mac\'s)' if okay is None else ''))
    if not all(okay is not False for okay in checks.values()):
        print(f'HOST SCREEN MODE FAIL; see {out}')
        return 1
    print('HOST SCREEN MODE PASS')
    return 0


if __name__ == '__main__':
    sys.exit(main())
