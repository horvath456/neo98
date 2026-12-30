#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Pointer trails in the seamless view of the X11 host.

In the seamless view the host's own pointer shows the cursor, so the guest
draws no pointer and had no trail (docs/CONTROL-PANEL.md). Now Neo98 keeps
the trail where it does not draw the pointer, by the driver's rule (a move
leaves the picture where the pointer was, up to the count less one; every
55 ms tick that finds the pointer where it was takes the oldest away), and
the host shows each picture as a small window over everything, shaped to
the cursor's opaque pixels and transparent to the mouse.

tools/mouse_trails_fixture.c ("set 5") opens a window over the whole screen
and sets a trail of 5. The pointer walks across it with XTEST: while it
moves, the four places before the last show trail windows with the arrow
there; resting, the trail goes. Needs an X server (xvfb-run).

    build/analysis-venv/bin/python tools/test_seamless_trails_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import os as _os, shutil as _shutil, sys as _sys
    if _sys.platform != 'linux' or not _os.environ.get('DISPLAY') or _os.environ.get('WAYLAND_DISPLAY'):
        print('SKIP: needs an X11 display (xvfb-run)')
        _sys.exit(77)
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
        _sys.exit(77)

import os
import shutil
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import win98_c  # noqa: E402
from linux_x11_test import X11  # noqa: E402

Y, STEP, MOVES = 300, 14, 16
POSITIONS = [100 + STEP * i for i in range(MOVES)]


def main():
    out = neo98.output_directory('seamless-trails')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    pristine = win98_c.use_pristine()
    drive = out / 'c'
    subprocess.run([*__import__('test_support').CLONE, f'{pristine}/.', str(drive)], check=True)
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    if win98_c.journal(pristine).is_file():
        shutil.copy2(win98_c.journal(pristine), out / 'c.registry')
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/mouse_trails_fixture.c'), '-nostartfiles',
                    '-nostdlib', '-Wl,-e,_mainCRTStartup', '-mwindows', '-luser32', '-lkernel32', '-lgdi32',
                    '-ladvapi32', '-o', str(drive / 'TRAILS.EXE')], check=True)
    x = X11()
    env = dict(os.environ, SDL_AUDIODRIVER='dummy', NEO98_KEYMAP='US', NEO98_SETTINGS_DIR=str(out / 'settings'),
               NEO98_LOG_DIR=str(out / 'logs'), NEO98_LOG_TO_FILE='0')
    for key in ('SDL_VIDEODRIVER', 'NEO98_HOST_INPUT', 'NEO98_HOST_MENU', 'NEO98_HOST_ATTACHED'):
        env.pop(key, None)
    log = (out / 'log.txt').open('wb')
    process = subprocess.Popen([str(binary), '--drive-c', str(drive), '--registry', str(out / 'c.registry'),
                                '--exe', 'C:\\TRAILS.EXE', '--command', 'TRAILS.EXE set 5', '--seamless',
                                '--no-pause-unfocused', '--time-limit', '90'],
                               cwd=out, env=env, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL)
    checks = {}
    try:
        def trail_windows():
            return sorted((w for w in x.windows(process.pid) if w['title'] == 'Neo98 trail'), key=lambda w: w['x'])
        deadline = time.monotonic() + 60
        ready = False
        while time.monotonic() < deadline and process.poll() is None and not ready:
            ready = any(w['title'] == 'MouseTrails ready' for w in x.windows(process.pid))
            time.sleep(.2)
        checks['the fixture set a trail of 5 and shows its window in the seamless view'] = ready
        moving, resting = [], []
        if ready:
            x.xt.XTestFakeMotionEvent(x.display, -1, 40, Y, 0)
            x.x.XFlush(x.display)
            time.sleep(.5)
            for position in POSITIONS:
                x.xt.XTestFakeMotionEvent(x.display, -1, position, Y, 0)
                x.x.XFlush(x.display)
                time.sleep(.03)
            time.sleep(.03)
            moving = trail_windows()
            x.capture(x.root, out / 'moving.png')
            time.sleep(.8)
            resting = trail_windows()
        print('    moving:', [(w['x'], w['y'], w['width'], w['height']) for w in moving])
        print('    resting:', [(w['x'], w['y']) for w in resting])
        # The arrow's hot spot is its tip, at the window's top left.
        places = [w['x'] for w in moving if w['y'] == Y]
        checks['moving: four pictures behind the pointer, at places it passed'] = (
            len(moving) == 4 and all(p in POSITIONS[:-1] for p in places) and len(places) == 4)
        checks['moving: the newest picture right behind the pointer'] = bool(places) and max(places) >= POSITIONS[-3]
        if (out / 'moving.png').is_file() and places:
            from PIL import Image
            image = Image.open(out / 'moving.png').convert('RGB')
            checks['moving: each shows the arrow (its black tip)'] = all(
                image.getpixel((p, Y)) == (0, 0, 0) for p in places)
        checks['resting: the trail goes'] = ready and not resting
    finally:
        if process.poll() is None:
            process.terminate()
            try:
                process.wait(timeout=15)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait(timeout=10)
        log.close()
        shutil.rmtree(drive, ignore_errors=True)
    for name, passed in checks.items():
        print('ok  ' if passed else 'FAIL', name)
    print(f'seamless trails host: {sum(map(bool, checks.values()))} of {len(checks)} checks passed')
    return 0 if checks and all(checks.values()) else 1


if __name__ == '__main__':
    sys.exit(main())
