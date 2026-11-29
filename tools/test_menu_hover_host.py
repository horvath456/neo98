#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""A submenu of a menu bar opens when the pointer rests on its item.

My Computer opens; a click on View opens its menu, and the pointer comes to
rest on "Explorer Bar". USER sets a system timer on the popup window for the
delay of SPI_GETMENUSHOWDELAY and opens the submenu when it fires, without a
click (src/x86_menu_tracking.cpp). The check reads the gray face of the
submenu to the right of the View menu.

    build/analysis-venv/bin/python tools/test_menu_hover_host.py [--no-build]

Results in build/menu-hover-host/results.json.
"""
from __future__ import annotations

import json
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
from test_support import window_frame  # noqa: E402
win98_c.use_pristine()  # tests start from setup's C:, never the user's


def face_pixels(path, left, top):
    """Menu-gray pixels where the Explorer Bar submenu opens: x 216..356 and
    y 125..165 of My Computer's window at left, top."""
    data = Path(path).read_bytes()
    magic, size, depth, body = data.split(b'\n', 3)
    width = int(size.split()[0])
    return sum(body[(y * width + x) * 3:(y * width + x) * 3 + 3] == b'\xc0\xc0\xc0'
               for y in range(top + 125, top + 165) for x in range(left + 216, left + 356))


def main():
    out = neo98.output_directory('menu-hover-host')
    drive_c = out / 'drive-c'
    shutil.rmtree(drive_c, ignore_errors=True)
    subprocess.run(['cp', *(['-c'] if __import__('sys').platform == 'darwin' else ['--reflink=auto']), '-R', str(win98_c.FOLDER.resolve()), str(drive_c)], check=True)
    registry = out / 'session.registry'
    shutil.copyfile(win98_c.journal(win98_c.FOLDER), registry)
    shot = out / 'hover.ppm'
    shot.unlink(missing_ok=True)
    binary = ROOT / 'build/native-app/neo98-host'
    if '--no-build' not in sys.argv:
        binary = build_host()
    # View in the menu bar at 99,35 of My Computer's window; "Explorer Bar"
    # at 126,92. The window opens where USER places a window by default. No
    # click on the item: the pointer only rests there for two seconds.
    window = '@CabinetWClass|My Computer'
    steps = ['0:wait=Shell_TrayWnd', '0:idle=2000', '1:dblclick=37,20', '1:wait=CabinetWClass',
             '1:idle=3000', '1.5:tops=1', f'2:click=99,35{window}', '2:idle=1000', f'3:move=126,92{window}',
             f'3.5:move=127,93{window}', f'5.5:shot={shot}', '6:menu=quit']
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
               NEO98_HOST_INPUT=';'.join(steps))
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU'):
        env.pop(key, None)
    command = [str(binary), '-', str(ROOT / 'build/generated/notepad-fixedsys.fnt'),
               '--system-tree', '--exe', 'C:\\WINDOWS\\EXPLORER.EXE', '--quiet',
               '--drive-c', str(drive_c), '--registry', str(registry),
               '--crash-report-dir', str(out / 'reports')]
    log_path = out / 'host.log'
    with log_path.open('w') as log:
        result = subprocess.run(command, cwd=ROOT, env=env, stdout=log, stderr=subprocess.STDOUT,
                                stdin=subprocess.DEVNULL, timeout=600)
    shutil.rmtree(drive_c, ignore_errors=True)
    checks = {'screenshot written': shot.exists()}
    frame = window_frame(log_path.read_text(errors='replace'), 'My Computer', 'CabinetWClass')
    checks['My Computer is open'] = frame is not None
    face = face_pixels(shot, frame[0], frame[1]) if shot.exists() and frame else 0
    checks['submenu open without a click'] = face > 3000
    checks['host ended'] = result.returncode == 0
    (out / 'results.json').write_text(json.dumps({'face_pixels': face, 'steps': steps,
                                                  'checks': checks}, indent=2) + '\n')
    for name, okay in checks.items():
        print(f"{'ok  ' if okay else 'FAIL'} {name}")
    if not all(checks.values()):
        print(f'MENU HOVER FAIL: face={face}; see {log_path}')
        return 1
    print(f'MENU HOVER PASS: face={face}')
    return 0


if __name__ == '__main__':
    sys.exit(main())
