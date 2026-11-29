#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Mouse routing on retrieval and by hit test, in the host with Explorer as the shell.

Three hand checks in one session:

- Drag the grip between Quick Launch and the task buttons with the button
  held. The rebar takes the capture on the press and resizes its band
  on the moves; the task button moves right.
- Start, then a click on "Shut Down..." whose press and release reach the host
  together. The press goes to the menu band that holds the capture;
  the band hands it to the toolbar, which peeks for its own WM_LBUTTONDOWN
  and then takes the capture. USER routes the release only when a retrieval
  takes it, so it reaches the toolbar and the Shut Down dialog opens. Before,
  the filtered peek fixed the release on the band and nothing happened.
- A double click on the tray clock. TrayClockWClass and TrayNotifyWnd
  answer WM_NCHITTEST with HTTRANSPARENT, Shell_TrayWnd with HTCAPTION, so
  the point search of USER hands WM_NCLBUTTONDBLCLK to Shell_TrayWnd, and
  Explorer starts `rundll32 shell32.dll,Control_RunDLL timedate.cpl`
  (EXPLORER.EXE 4016DC, 40976C). Before, the router picked the clock by
  geometry and the double click was lost.

Windows 95's taskbar has no rebar: its task buttons stand in the tray
window itself and have no grip to drag, so there the first check is left
out; its Welcome box is called "Welcome" and stays in front of Date/Time
Properties (WS_EX_TOPMOST in its dialog template), its Shut Down dialog
stands lower and has No where Windows 98 has Cancel.

    build/analysis-venv/bin/python tools/test_mouse_routing_host.py [--no-build]

Results in build/mouse-routing-host/results.json.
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
from test_support import active_caption_pair, window_frame  # noqa: E402
import win98_c  # noqa: E402
win98_c.use_pristine()  # tests start from setup's C:, never the user's


def pixels(path):
    """The host writes binary PPM (P6): magic, size, depth, then RGB rows."""
    magic, size, depth, body = Path(path).read_bytes().split(b'\n', 3)
    return body, int(size.split()[0])


def at(image, x, y):
    body, width = image
    i = (y * width + x) * 3
    return body[i:i + 3].hex()


def black(image, left, right, top=582, bottom=592):
    return sum(at(image, x, y) == '000000' for x in range(left, right) for y in range(top, bottom))


def main():
    out = neo98.output_directory('mouse-routing-host')
    checks = {}

    def check(name, condition):
        checks[name] = bool(condition)

    drive_c = out / 'drive-c'
    shutil.rmtree(drive_c, ignore_errors=True)
    subprocess.run(['cp', *(['-c'] if __import__('sys').platform == 'darwin' else ['--reflink=auto']), '-R', str(win98_c.FOLDER.resolve()), str(drive_c)], check=True)
    shots = {name: out / f'{name}.ppm' for name in ('before', 'band', 'dialog', 'clock')}
    for path in shots.values():
        path.unlink(missing_ok=True)
    binary = ROOT / 'build/native-app/neo98-host'
    if '--no-build' not in sys.argv:
        binary = build_host()
    # Explorer needs up to a minute on the first start of a fresh C:, and a
    # busy machine a few seconds more before the tray takes a drag. The
    # grip of the task band stands at x 145, "Shut Down..." at 95,557, the
    # clock at 757,587, Cancel of the Shut Down dialog at 423,310.
    # The script waits for the guest, not for the clock (NEO98_HOST_INPUT of
    # tools/neo98_host.cpp), so a loaded machine only makes it slower.
    # Welcome and timedate.cpl have periodic timers. Wait for a short idle
    # interval; their visible windows and the screenshots remain the oracle.
    band = win98_c.kernel_version(drive_c) >= (4, 10)
    # A row of the Shut Down dialog's caption beside its title, and its
    # button that closes it without shutting down.
    shut_down_y, cancel = (166, (423, 310)) if band else (207, (436, 372))
    welcome = '|Welcome to Windows 98' if band else '|Welcome'
    # The release over the grip shows the band's sizing arrows (USER asks
    # the window under the pointer with WM_SETCURSOR for the release), whose
    # left half reaches into the place the button left; the pointer goes to
    # the desktop before the picture of the band.
    drag = ['2:move=145,587', '2.5:down=145,587', '3:move=160,587', '3.5:move=200,587',
            '4:move=250,587', '4.5:up=250,587', '4.5:idle=1000', '5:move=600,480', '5:idle=200'] if band else []
    steps = ['0:wait=Shell_TrayWnd', f'0:wait={welcome}', '0:idle=200',
             f'1:shot={shots["before"]}', *drag, f'6:shot={shots["band"]}',
             '7:click=25,587', '7:idle=500', '10:move=95,557', '10:idle=500', '10.5:click=95,557',
             '10.5:wait=#32770|Shut Down Windows', '10.5:idle=1000', f'14:shot={shots["dialog"]}',
             f'15:move={cancel[0]},{cancel[1]}', f'15.5:click={cancel[0]},{cancel[1]}', '15.5:idle=1000',
             '18:dblclick=757,587', '18:wait=#32770|Date/Time Properties', '18:idle=200',
             f'20:shot={shots["clock"]}', '20.5:tops=1', '21:menu=quit']
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
               NEO98_HOST_INPUT=';'.join(steps))
    env.pop('NEO98_HOST_ATTACHED', None)
    command = [str(binary), '-', str(ROOT / 'build/generated/notepad-fixedsys.fnt'),
               '--system-tree', '--exe', 'C:\\WINDOWS\\EXPLORER.EXE', '--quiet',
               '--drive-c', str(drive_c), '--no-registry-file',
               '--crash-report-dir', str(out / 'reports')]
    log_path = out / 'host.log'
    with log_path.open('w') as log:
        result = subprocess.run(command, cwd=ROOT, env=env, stdout=log, stderr=subprocess.STDOUT,
                                stdin=subprocess.DEVNULL, timeout=300)
    text = log_path.read_text(errors='replace')
    check('every scripted wait reached', 'timed out after' not in text)
    present = all(path.exists() for path in shots.values())
    check('screenshots written', present)
    if present:
        before, after = pixels(shots['before']), pixels(shots['band'])
        # The caption "Welcome to Windows 98" of the task button: before the
        # drag it starts at x 170, after it right of the grip at 250.
        if band:
            check('task button text before the drag', black(before, 165, 245) > 0)
            check('band drag moves the task button',
                  black(after, 165, 245) == 0 and black(after, 280, 400) > 0)
        dialog = pixels(shots['dialog'])
        check('fast click opens Shut Down',
              active_caption_pair(at(dialog, 245, shut_down_y), at(dialog, 300, shut_down_y)))
        # Date/Time Properties opens where the window of RUNDLL32 lies, which
        # asks for the default place; the caption is 12 below its top.
        clock = pixels(shots['clock'])
        frame = window_frame(text, 'Date/Time Properties', '#32770') or (64, 55)
        check('clock double click shows Date/Time',
              active_caption_pair(at(clock, frame[0] + 236, frame[1] + 12),
                                  at(clock, frame[0] + 336, frame[1] + 12)))
    check('Explorer starts timedate.cpl', 'Control_RunDLL timedate.cpl' in text)
    check('host ended', result.returncode == 0)
    report = {'log': str(log_path), 'exit_code': result.returncode, 'steps': steps, 'checks': checks}
    (out / 'results.json').write_text(json.dumps(report, indent=2) + '\n')
    for name, okay in checks.items():
        print(f"{'ok  ' if okay else 'FAIL'} {name}")
    failed = [name for name, okay in checks.items() if not okay]
    if failed:
        print(f'MOUSE ROUTING FAIL: {len(failed)} of {len(checks)} checks; see {log_path}')
        return 1
    print(f'MOUSE ROUTING PASS: {len(checks)} checks; {out / "results.json"}')
    return 0


if __name__ == '__main__':
    sys.exit(main())
