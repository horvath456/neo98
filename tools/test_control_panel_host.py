#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Start > Settings > Control Panel in the host with Explorer as the shell.

Explorer opens the folder through ShellExecuteEx, whose `ddeexec` sends
`[ViewFolder("", :<shared pidl>:<pid>, 1)]` over raw DDE to the "Folders"
service of SHDOC401. SHDOC401's DDEML callback keeps a list of
its conversations, which it fills on XTYP_CONNECT_CONFIRM and
searches on XTYP_EXECUTE. Before the fix the port sent
the notification with the class XCLASS_DATA (2072h) instead of
XCLASS_NOTIFICATION (8072h), the list stayed empty and every command was
refused with 0; the confirm handler then also needs DdeQueryConvInfo with the
Win32 CONVINFO (60h bytes, hwndPartner at 5Ch) for a conversation whose client
has no DDEML.

The host runs under SDL's dummy video driver with NEO98_HOST_INPUT (Start,
Settings, Control Panel, screenshot) and NEO98_HOST_MENU (quit). Checks:

- the DDE execute is answered with DDE_FACK (8000h),
- a CabinetWClass window is created,
- the screenshot shows a caption over the desktop where the folder opens,
- the 16-bit applets (Add New Hardware, Modems, Network) show their own
  icons.

    build/analysis-venv/bin/python tools/test_control_panel_host.py [--no-build]

Results in build/control-panel-host/results.json.
"""
from __future__ import annotations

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
from test_support import window_frame, active_caption_pair, welcome_off  # noqa: E402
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


def main():
    out = neo98.output_directory('control-panel-host')
    checks = {}

    def check(name, condition):
        checks[name] = bool(condition)

    drive_c = out / 'drive-c'
    shutil.rmtree(drive_c, ignore_errors=True)
    subprocess.run(['cp', *(['-c'] if __import__('sys').platform == 'darwin' else ['--reflink=auto']), '-R', str(win98_c.FOLDER.resolve()), str(drive_c)], check=True)
    shot = out / 'folder.ppm'
    shot.unlink(missing_ok=True)
    windows95 = win98_c.kernel_version() < (4, 10)
    binary = ROOT / 'build/native-app/neo98-host'
    if '--no-build' not in sys.argv:
        binary = build_host()
    # Wait for each window and a brief idle interval before using it. Explorer
    # can keep threads runnable after the window is ready. A longer idle wait
    # may use its whole limit of 240 seconds.
    # The Start menu item "Settings" is at y 389, its submenu opens to the
    # right with "Control Panel" first. "Log Off" stands above Shut Down, as
    # in Windows 98 SE with its network (SM_NETWORK), which puts the items
    # above it one row higher than without it.
    steps = ['0:wait=Shell_TrayWnd', '0:idle=500', '1:click=25,587', '1:idle=500',
             '2:move=95,389', '2.5:move=96,389', '2.5:idle=500', '5:move=200,389',
             '6:move=230,391', '6:idle=500', '7:down=230,391', '7.3:up=230,391',
             '8:wait=CabinetWClass', '8:idle=500', f'9:shot={shot}', '9.5:tops=1', '10:menu=quit']
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
               NEO98_HOST_INPUT=';'.join(steps))
    env.pop('NEO98_HOST_ATTACHED', None)
    registry = ['--no-registry-file']
    if windows95:
        # Setup's journal of Windows 95 (its network and time zone) and the
        # Welcome box off, which would cover the folder.
        shutil.copyfile(win98_c.journal(win98_c.FOLDER), out / 'session.registry')
        welcome_off(out / 'session.registry')
        registry = ['--registry', str(out / 'session.registry')]
    command = [str(binary), '-', str(ROOT / 'build/generated/notepad-fixedsys.fnt'),
               '--system-tree', '--exe', 'C:\\WINDOWS\\EXPLORER.EXE', '--quiet',
               '--drive-c', str(drive_c), *registry,
               '--crash-report-dir', str(out / 'reports')]
    log_path = out / 'host.log'
    with log_path.open('w') as log:
        result = subprocess.run(command, cwd=ROOT, env=env, stdout=log, stderr=subprocess.STDOUT,
                                stdin=subprocess.DEVNULL, timeout=300)
    text = log_path.read_text(errors='replace')
    answers = re.findall(r'DDEML frame execute command=\[ViewFolder\(.*?answer=([0-9a-f]+)', text)
    if not windows95:
        # Windows 95 has no SHDOC401: its Explorer opens the folder in its
        # own process, without DDE.
        check('ViewFolder sent over DDE', answers)
        check('ViewFolder answered with DDE_FACK', answers and all(int(a, 16) & 0x8000 for a in answers))
    check('folder window created', 'CreateWindow class=CabinetWClass' in text)
    # the network client of tools/network_setup.py names no provider
    # whose DLL is missing; MPRSERV would say so in a box at the start.
    check('no "Windows Networking" box at the start', 'MessageBox caption=Windows Networking' not in text)
    check('screenshot written', shot.exists())
    if shot.exists():
        image = pixels(shot)
        # The folder window opens where USER places a window by default (the
        # windows before it decide); the points below are those of a window
        # at 64,55, moved by where it is (the host's tops= listing). Win98
        # may use a solid or a gradient active caption.
        frame = window_frame(text, 'Control Panel', 'CabinetWClass') or (64, 55)
        dx, dy = frame[0] - 64, frame[1] - 55
        caption = [y for y in range(40 + dy, 120 + dy)
                   if active_caption_pair(at(image, 300 + dx, y), at(image, 400 + dx, y))]
        check('folder caption on the screen', caption)
        # the 16-bit applets show their own icons, not the generic
        # one of ten colours. SHELL32 names their file through Shl3216 index
        # 0Dh with the instance LoadLibrary16 answered  and takes
        # the icon from the NE resources; the icons sit on the large-icon
        # grid of the folder: Add New Hardware, Modems, Network.
        body, width = image
        def colours(cx, cy):
            return len({body[(y * width + x) * 3:(y * width + x) * 3 + 3]
                        for y in range(cy - 16, cy + 16) for x in range(cx - 16, cx + 16)})
        # Windows 95 opens the folder in a smaller window at the same place,
        # five icons to a row.
        applets = {'Add New Hardware': (182, 118), 'Modems': (332, 193), 'Network': (182, 268)} if windows95 \
            else {'Add New Hardware': (332, 188), 'Modems': (332, 338), 'Network': (257, 413)}
        applets = {name: (x + dx, y + dy) for name, (x, y) in applets.items()}
        counts = {name: colours(*place) for name, place in applets.items()}
        if windows95:
            # Windows 95's icons of these applets have sixteen colours, as
            # many as the generic one nearly: three different pictures tell
            # them apart, the generic icon would be the same three times.
            def picture(cx, cy):
                return b''.join(body[(y * width + cx - 16) * 3:(y * width + cx + 16) * 3]
                                for y in range(cy - 16, cy + 16))
            different = len({picture(*place) for place in applets.values()})
            checks[f'16-bit applet icons, {different} different pictures ' + json.dumps(counts)] = \
                different == len(applets) and all(n > 6 for n in counts.values())
        else:
            checks['16-bit applet icons ' + json.dumps(counts)] = all(n > 20 for n in counts.values())
    check('host ended', result.returncode == 0)
    report = {'log': str(log_path), 'exit_code': result.returncode, 'steps': steps,
              'answers': answers, 'checks': checks}
    (out / 'results.json').write_text(json.dumps(report, indent=2) + '\n')
    for name, okay in checks.items():
        print(f"{'ok  ' if okay else 'FAIL'} {name}")
    failed = [name for name, okay in checks.items() if not okay]
    if failed:
        print(f'CONTROL PANEL FAIL: {len(failed)} of {len(checks)} checks; see {log_path}')
        return 1
    print(f'CONTROL PANEL PASS: {len(checks)} checks; {out / "results.json"}')
    return 0


if __name__ == '__main__':
    sys.exit(main())
