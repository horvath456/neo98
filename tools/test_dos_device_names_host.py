#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The names of devices in COMMAND.COM: IF EXIST C:\\GAMES\\NUL, by which a
batch file asks whether a directory is there, and COPY CON.

Windows' COMMAND.COM searches with the long-name functions (INT 21h AX=714Eh),
which found and opened files and directories only: IF EXIST with NUL was never
true, COPY CON answered "File not found - con", and COPY to a device made a
file of that name (tools/dosbox_pure_files.inc).

    build/analysis-venv/bin/python tools/test_dos_device_names_host.py [--no-build]
"""
from __future__ import annotations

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

BATCH = '''@echo off
if exist C:\\WINDOWS\\NUL copy C:\\MARK.TXT C:\\THERE.TXT
if exist C:\\NOWHERE\\NUL copy C:\\MARK.TXT C:\\NOWHERE.TXT
if not exist C:\\NOWHERE\\NUL copy C:\\MARK.TXT C:\\NOTTHERE.TXT
if exist C:\\WINDOWS\\*.QQQ copy C:\\MARK.TXT C:\\WILD.TXT
copy con C:\\TYPED.TXT
copy C:\\MARK.TXT NUL
copy C:\\MARK.TXT C:\\END.TXT
exit
'''


def main():
    out = neo98.output_directory('dos-device-names')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = out / 'c'
    subprocess.run([*CLONE, f'{win98_c.use_pristine()}/.', str(drive)], check=True)
    (drive / 'NAMES.BAT').write_bytes(BATCH.replace('\n', '\r\n').encode())
    (drive / 'MARK.TXT').write_bytes(b'mark\r\n')
    # Ctrl+Z and Enter end what COPY CON reads.
    script = ['0:wait=tty', '6:type=one line', '6.3:key=0d', '6.6:keydown=a2', '6.9:key=5a', '7.2:keyup=a2', '7.5:key=0d',
              '9:shot=names.png', '10:menu=quit']
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='60',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'),
               NEO98_KEYMAP='US', NEO98_HOST_INPUT=';'.join(script))
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_DOS_MODE', 'NEO98_DOS_MODE_COMMAND'):
        env.pop(key, None)
    with (out / 'host.txt').open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\NAMES.BAT', '--quiet',
                        '--desktop', '1024x768', '--system-tree', str(drive), '--drive-c', str(drive),
                        '--registry', str(out / 'c.registry'), '--crash-report-dir', str(out / 'reports')],
                       cwd=out, env=env, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=120)
    there = {}
    for name in ('THERE', 'NOWHERE', 'NOTTHERE', 'WILD', 'TYPED', 'END'):
        path = win98_c.path(f'C:\\{name}.TXT', drive)
        there[name] = path.read_bytes() if path else None
    checks = {
        'IF EXIST finds NUL in a directory that is there': there['THERE'] is not None,
        'and not in one that is not': there['NOWHERE'] is None and there['NOTTHERE'] is not None,
        'a pattern without a match finds no device': there['WILD'] is None,
        'COPY CON writes what is typed': (there['TYPED'] or b'').startswith(b'one line\r\n'),
        'COPY to NUL makes no file of that name': not [p for p in drive.iterdir() if p.name.upper() in ('NUL', 'CON')],
        'the batch file ran to its end': there['END'] is not None,
    }
    for label, passed in checks.items():
        print('ok  ' if passed else 'FAIL', label, flush=True)
    if not all(checks.values()):
        print('    log:', out / 'host.txt', there)
    print(f'dos device names host: {sum(checks.values())} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    sys.exit(main())
