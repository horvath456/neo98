#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Machine > Send key in a Windows program, and Ctrl+Pause on the keyboard.

The items send the keys a Mac or a notebook does not have, or that the host
keeps (tools/host_send_key.h). Pause with Ctrl held is Break to Windows: the
key VK_CANCEL (3) with the scan code E0 46 (Application::RawKey). No character
follows: the tables of KEYBOARD.DRV have CANCEL only without Ctrl
(src/win98_keyboard_translate.h). For DOS programs see
tools/test_dos_break_host.py.

    build/analysis-venv/bin/python tools/test_send_keys_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    _missing = [_t for _t in ['i686-w64-mingw32-gcc'] if not _shutil.which(_t)]
    if _missing:
        print('SKIP: needs ' + ', '.join(_missing))
        _sys.exit(77)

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
from test_support import CLONE  # noqa: E402

BREAK = ['d11/1d', 'd3/146', 'u3/146', 'u11/1d']
STEPS = [
    ('Send key > Ctrl+Break', ['menu=send-ctrl-break'], BREAK),
    ('Ctrl held and Pause pressed', ['keydown=a2', 'key=13', 'keyup=a2'], BREAK),
    ('Send key > Pause', ['menu=send-pause'], ['d13/45', 'u13/45']),
    ('Send key > Insert', ['menu=send-insert'], ['d2d/152', 'u2d/152']),
    ('Send key > Scroll Lock', ['menu=send-scroll-lock'], ['d91/46', 'u91/46']),
    ('Send key > F11', ['menu=send-f11'], ['d7a/57', 'u7a/57']),
    ('Send key > F12', ['menu=send-f12'], ['d7b/58', 'u7b/58']),
]


def main():
    out = neo98.output_directory('send-keys')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = out / 'c'
    subprocess.run([*CLONE, f'{win98_c.use_pristine()}/.', str(drive)], check=True)
    subprocess.run(['i686-w64-mingw32-gcc', str(ROOT / 'tools/send_keys_fixture.c'), '-nostartfiles',
                    '-Wl,-e,_mainCRTStartup', '-mwindows', '-luser32', '-lkernel32',
                    '-o', str(drive / 'SENDKEYS.EXE')], check=True)
    script, at = ['0:wait=SendKeys'], 1.0
    for _, keys, _ in STEPS:
        for key in keys:
            script.append(f'{at:.1f}:{key}')
            at += 0.3
        script.append(f'{at:.1f}:key=20')               # a space ends the part of each step
        at += 0.3
    script += [f'{at:.1f}:key=1b', f'{at + 2:.1f}:menu=quit']
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='60',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'),
               NEO98_KEYMAP='US', NEO98_HOST_INPUT=';'.join(script))
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU'):
        env.pop(key, None)
    with (out / 'host.txt').open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\SENDKEYS.EXE', '--quiet',
                        '--desktop', '1024x768', '--system-tree', str(drive), '--drive-c', str(drive),
                        '--registry', str(out / 'c.registry'), '--crash-report-dir', str(out / 'reports')],
                       cwd=out, env=env, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=120)
    path = win98_c.path('C:\\KEYS.TXT', drive)
    parts, part = [], []
    for line in path.read_text().splitlines() if path else []:
        if line == 'd20/39':
            parts.append(part)
            part = []
        elif line not in ('c20', 'u20/39'):
            part.append(line)
    good = 0
    for number, (label, _, expected) in enumerate(STEPS):
        found = parts[number] if number < len(parts) else None
        good += found == expected
        print('ok  ' if found == expected else 'FAIL', label, '' if found == expected else f'({found}, not {expected})', flush=True)
    if good != len(STEPS):
        print('    log:', out / 'host.txt')
    print(f'send keys host: {good} of {len(STEPS)} checks passed')
    return 0 if good == len(STEPS) else 1


if __name__ == '__main__':
    sys.exit(main())
