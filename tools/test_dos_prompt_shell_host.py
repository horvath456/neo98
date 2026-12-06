#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The MS-DOS Prompt runs Windows' COMMAND.COM and sees a drive that came later.

The MS-DOS Prompt's PIF names C:\\WINDOWS\\COMMAND.COM, and the DOS machine runs
that file, as in MS-DOS mode: its answers are Windows 98's ("Bad command or
file name", "Invalid drive specification", `ver`), not those of the
machine's own shell ("Illegal command", "Drive D does not exist! You must
mount it first"). And a drive that comes while the window is open (a folder
of the Mac's Finder mounted as D:, here the host's menu) is there in it, as
in a DOS box of Windows 98; before, only DOS machines started after it had it.

Typed at the prompt: `ver` into a file, a test for a file of D: before D:
is there and after the host mounted it, and the copy of that file.

    build/analysis-venv/bin/python tools/test_dos_prompt_shell_host.py [--no-build]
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

MARKER = 'marker of the folder mounted later'


def read(drive, name):
    path = win98_c.path(name, drive)
    return path.read_text(errors='replace').strip() if path else None


def main():
    out = neo98.output_directory('dos-prompt-shell')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = out / 'c'
    subprocess.run(['cp', '-a', '--reflink=auto', f'{win98_c.use_pristine()}/.', str(drive)], check=True)
    later = out / 'later'
    later.mkdir()
    (later / 'MARKER.TXT').write_text(MARKER + '\r\n')

    def typed(at, text):
        return [f'{at}:type={text}', f'{at + 0.5}:key=0d']
    steps = ['0:wait=tty',
             *typed(3, 'ver > C:\\VER.TXT'),
             *typed(4.5, 'if exist D:\\MARKER.TXT echo before> C:\\BEFORE.TXT'),
             f'6:menu=drive-d={later}',
             *typed(9, 'if exist D:\\MARKER.TXT echo after> C:\\AFTER.TXT'),
             *typed(10.5, 'type D:\\MARKER.TXT > C:\\COPY.TXT'),
             '13:menu=quit']
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='90',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'), NEO98_KEYMAP='US',
               NEO98_HOST_INPUT=';'.join(steps))
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_DOS_MODE', 'NEO98_DOS_MODE_COMMAND'):
        env.pop(key, None)
    log_path = out / 'log.txt'
    with log_path.open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON',
                        '--exe', 'C:\\WINDOWS\\Start Menu\\Programs\\MS-DOS Prompt.pif', '--quiet',
                        '--desktop', '800x600', '--system-tree', str(drive), '--drive-c', str(drive),
                        '--registry', str(out / 'c.registry'), '--crash-report-dir', str(out / 'reports')],
                       cwd=out, env=env, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=180)
    host = log_path.read_text(errors='replace')
    checks = {
        'the prompt runs C:\\WINDOWS\\COMMAND.COM': 'DOSVM start command="C:\\WINDOWS\\COMMAND.COM"' in host,
        "`ver` answers Windows 98's version": read(drive, 'C:\\VER.TXT') == 'Windows 98 [Version 4.10.2222]',
        # COMMAND.COM makes the file of the redirection before IF decides:
        # it is there, empty, when the condition did not hold.
        'D: is not there before the host mounts it': read(drive, 'C:\\BEFORE.TXT') in (None, ''),
        'the host hands the running machine the new drive': 'DOSVM drives changed' in host,
        'D: is there in the open window after': read(drive, 'C:\\AFTER.TXT') == 'after',
        'a file of D: reads in the open window': read(drive, 'C:\\COPY.TXT') == MARKER,
    }
    for label, passed in checks.items():
        print('ok  ' if passed else 'FAIL', label, flush=True)
    if not all(checks.values()):
        print('    log:', log_path)
        print('    ver:', read(drive, 'C:\\VER.TXT'), '| after:', read(drive, 'C:\\AFTER.TXT'),
              '| copy:', read(drive, 'C:\\COPY.TXT'))
    print(f'dos prompt shell host: {sum(checks.values())} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    sys.exit(main())
