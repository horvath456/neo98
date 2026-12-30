#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Pointer trails in the seamless view of the native Wayland host.

A seamless window of Wayland may not put a window of its own anywhere on the
screen, so the host draws the pictures the trail leaves behind into the
pointer's own picture, around the hot spot (tools/host_seamless_wayland.h);
the X11 host shows them as windows of their own
(tools/test_seamless_trails_host.py). Neo98 keeps the trail by the driver's
rule: a move leaves the picture where the pointer was, up to the count less
one; every 55 ms tick that finds the pointer where it was takes the oldest
away.

tools/mouse_trails_fixture.c ("set 5") opens a grey window over the whole
screen and sets a trail of 5. The pointer walks across it with XTEST in the
X server Weston draws into: while it moves, the pointer's picture holds the
arrow and four more at the places it passed; resting, only the arrow. Runs
in tools/weston_session.py, which gives Weston's process and an X server
whose pointer is Weston's:

    xvfb-run -a -s "-screen 0 1280x1024x24" python3 tools/weston_session.py -- \\
        build/analysis-venv/bin/python tools/test_linux_wayland_trails.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import os as _os, shutil as _shutil, sys as _sys
    if _sys.platform != 'linux' or not _os.environ.get('WAYLAND_DISPLAY') or not _os.environ.get('DISPLAY') \
            or not _os.environ.get('NEO98_WESTON_PID'):
        print('SKIP: run this test in tools/weston_session.py (Weston in an X server)')
        _sys.exit(77)
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
        _sys.exit(77)

import os
import re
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
import ctypes  # noqa: E402
from linux_x11_test import X11, Attributes  # noqa: E402

Y, STEP, MOVES = 300, 14, 16
POSITIONS = [100 + STEP * i for i in range(MOVES)]


def view(path):
    """The pointer line of the seamless view's description."""
    try:
        text = path.read_text()
    except OSError:
        return None
    found = re.search(r'pointer width=(-?\d+) height=(-?\d+) hot_x=(-?\d+) hot_y=(-?\d+) trail=(\d+)', text)
    windows = len(re.findall(r'^window ', text, re.M))
    return dict(zip(('width', 'height', 'hot_x', 'hot_y', 'trail'), map(int, found.groups())),
                windows=windows) if found else None


def weston_window(x):
    """Weston's output: the largest mapped child of the root named Weston."""
    root, parent, children, n = ctypes.c_ulong(), ctypes.c_ulong(), ctypes.POINTER(ctypes.c_ulong)(), ctypes.c_uint()
    x.x.XQueryTree(x.display, x.root, ctypes.byref(root), ctypes.byref(parent), ctypes.byref(children),
                   ctypes.byref(n))
    entries = list(children[:n.value])
    x.x.XFree(children)
    found = []
    for window in entries:
        title = x.property(window, '_NET_WM_NAME') or x.property(window, 'WM_NAME')
        a = Attributes()
        if isinstance(title, bytes) and b'Weston' in title and \
                x.x.XGetWindowAttributes(x.display, window, ctypes.byref(a)) and a.map_state == 2:
            found.append(dict(id=window, x=a.x, y=a.y, width=a.width, height=a.height))
    return max(found, key=lambda w: w['width'] * w['height'], default=None)


def strip(x, window, top, width, height=1):
    """Rows of a window as RGB tuples, quickly (no file)."""
    image = x.x.XGetImage(x.display, window, 0, top, width, height, ctypes.c_ulong(-1).value, 2)
    if not image:
        raise RuntimeError('capture failed')
    im = image.contents
    raw = ctypes.string_at(im.data, im.stride * im.height)
    rows = [[(raw[y * im.stride + 4 * i + 2], raw[y * im.stride + 4 * i + 1], raw[y * im.stride + 4 * i])
             for i in range(im.width)] for y in range(im.height)]
    x.x.XDestroyImage(image)
    return rows


def main():
    out = neo98.output_directory('wayland-trails')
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
    origin = weston_window(x)
    if not origin:
        raise SystemExit('no window of Weston in the X server')
    dump = out / 'view.txt'
    env = dict(os.environ, SDL_VIDEODRIVER='wayland', GDK_BACKEND='wayland', GDK_SCALE='1', GDK_DPI_SCALE='1',
               SDL_AUDIODRIVER='dummy', NEO98_KEYMAP='US', NEO98_SETTINGS_DIR=str(out / 'settings'),
               NEO98_LOG_DIR=str(out / 'logs'), NEO98_LOG_TO_FILE='0', NEO98_SEAMLESS_DUMP=str(dump))
    for key in ('NEO98_HOST_INPUT', 'NEO98_HOST_MENU', 'NEO98_HOST_ATTACHED', 'NEO98_SETTINGS_FILE'):
        env.pop(key, None)
    log = (out / 'log.txt').open('wb')
    process = subprocess.Popen([str(binary), '--drive-c', str(drive), '--registry', str(out / 'c.registry'),
                                '--exe', 'C:\\TRAILS.EXE', '--command', 'TRAILS.EXE set 5', '--seamless',
                                '--no-pause-unfocused', '--time-limit', '90'],
                               cwd=out, env=env, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL)
    checks = {}

    def move(position):
        x.xt.XTestFakeMotionEvent(x.display, -1, origin['x'] + position, origin['y'] + Y, 0)
        x.x.XFlush(x.display)

    def tips(row, places):
        """Which places show the arrow's black tip in a row of Weston's window."""
        return [p for p in places if row[p] == (0, 0, 0)]

    try:
        deadline = time.monotonic() + 60
        ready = False
        while time.monotonic() < deadline and process.poll() is None and not ready:
            shown = view(dump)
            ready = (drive / 'TRAILS.TXT').is_file() and 'set r=1' in (drive / 'TRAILS.TXT').read_text() \
                and bool(shown) and shown['windows'] >= 1
            time.sleep(.2)
        time.sleep(1)
        checks['the fixture set a trail of 5 and shows its window in the seamless view'] = ready
        checks['the native Wayland host made no X11 window'] = not x.windows(process.pid)
        moving, resting, pictures, rest = [], None, [], None
        if ready:
            # Weston 10 takes the first position it hears of as its corner and
            # counts from there: begin in the corner.
            x.xt.XTestFakeMotionEvent(x.display, -1, origin['x'], origin['y'], 0)
            x.x.XFlush(x.display)
            time.sleep(.3)
            move(40)
            time.sleep(.5)
            for i, position in enumerate(POSITIONS):
                move(position)
                time.sleep(.03)
                if i >= MOVES - 4:
                    moving.append(view(dump))
                    pictures.append(strip(x, origin['id'], Y, origin['width'])[0])
            time.sleep(.8)
            resting = view(dump)
            rest = strip(x, origin['id'], Y, origin['width'])[0]
            x.capture(origin['id'], out / 'resting.png')
        print('    moving:', moving)
        print('    resting:', resting)
        widest = max(moving, key=lambda v: v['trail'] if v else -1, default=None)
        checks['moving: four pictures behind the pointer in its picture'] = bool(widest) and widest['trail'] == 4
        # The arrow is 32 pixels wide; four moves of STEP lie left of its hot spot.
        checks['moving: the picture reaches back over the places passed'] = bool(widest) and \
            widest['hot_x'] >= 4 * STEP and widest['width'] >= 4 * STEP + 32 - 1
        shown = [tips(row, POSITIONS) for row in pictures]
        print('    arrows while moving:', shown)
        # The compositor moves the pointer's picture with every move; the
        # picture with the trail one move later. Either way five arrows
        # stand at places the pointer passed, one apart.
        checks['moving: five arrows on the screen, at places the pointer passed'] = any(
            len(found) == 5 and all(b - a == STEP for a, b in zip(found, found[1:])) for found in shown)
        checks['resting: the trail goes'] = bool(resting) and resting['trail'] == 0 and \
            resting['width'] == 32 and resting['hot_x'] == 0
        if rest:
            print('    arrows at rest:', tips(rest, POSITIONS))
            checks['resting: only the arrow on the screen'] = tips(rest, POSITIONS) == [POSITIONS[-1]]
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
    print(f'wayland trails host: {sum(map(bool, checks.values()))} of {len(checks)} checks passed')
    return 0 if checks and all(checks.values()) else 1


if __name__ == '__main__':
    sys.exit(main())
