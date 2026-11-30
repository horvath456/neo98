#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Typing ahead of a busy program loses keys, not the program.

Notepad runs on a copy of the kept first logon, and 400 characters arrive
in one step of the host's script: 1,600 input packets (each key goes down
and up, shifted letters with the Shift key around them) before Notepad
reads the first. The input queue of a process holds 256 packets; what
comes on top is lost, as in the system queue of Windows when a program
reads it too slowly. The process was ended with "Native input queue
capacity exceeded". The check: Notepad is still there, holds the start of
the text, and closes when asked.

    build/analysis-venv/bin/python tools/test_input_burst_host.py [--no-build]

Results in build/input-burst-host/results.json.
"""
from __future__ import annotations

import json
import os
from pathlib import Path
import subprocess
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import first_logon  # noqa: E402
import win98_c  # noqa: E402

TEXT = ('Typing ahead of the program. ' * 14)[:400]


def main():
    win98_c.use_pristine()
    out = neo98.output_directory('input-burst-host')
    drive, registry = first_logon.clone(out / 'session')
    binary = ROOT / 'build/native-app/neo98-host'
    if '--no-build' not in sys.argv:
        binary = build_host()
    shot = out / 'typed.ppm'
    shot.unlink(missing_ok=True)
    steps = ['0:wait=Shell_TrayWnd', '0:idle=300', '0:guestopen=C:\\WINDOWS\\NOTEPAD.EXE', '0:wait=Notepad',
             '0:idle=300', f'0:type={TEXT}', '0:idle=300', f'0:shot={shot}', '0:wait=Notepad|Untitled - Notepad',
             '0:close=Untitled - Notepad', '0:wait=#32770|Notepad', '0:type=n', '0:idle=300', '0:menu=quit']
    env = dict(neo98.tool_environment(), SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
               NEO98_HOST_INPUT=';'.join(steps), NEO98_HOST_DEADLINE='300',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU'):
        env.pop(key, None)
    command = [str(binary), '-', str(ROOT / 'build/generated/notepad-fixedsys.fnt'),
               '--system-tree', str(win98_c.FOLDER), '--drive-c', str(drive), '--registry', str(registry),
               '--desktop', '800x600', '--exe', 'C:\\WINDOWS\\EXPLORER.EXE', '--quiet',
               '--crash-report-dir', str(out / 'reports')]
    log_path = out / 'host.log'
    with log_path.open('w') as log:
        result = subprocess.run(command, cwd=ROOT, env=env, stdout=log, stderr=subprocess.STDOUT,
                                stdin=subprocess.DEVNULL, timeout=600)
    text = log_path.read_text(errors='replace')
    checks = {
        'Notepad started': 'input wait=Notepad reached' in text,
        'the process was not ended': 'input queue capacity' not in text and 'CRASHREPORT' not in text,
        'Notepad is still there after the burst': 'input wait=Notepad|Untitled - Notepad reached' in text,
        'it asks to save the typed text': 'input wait=#32770|Notepad reached' in text,
        'screenshot written': shot.exists(),
        'host ended': result.returncode == 0,
    }
    (out / 'results.json').write_text(json.dumps({'checks': checks}, indent=2) + '\n')
    for name, okay in checks.items():
        print(f"{'ok  ' if okay else 'FAIL'} {name}")
    if not all(checks.values()):
        print(f'INPUT BURST FAIL: see {log_path}')
        return 1
    print(f'INPUT BURST PASS: {shot}')
    return 0


if __name__ == '__main__':
    sys.exit(main())
