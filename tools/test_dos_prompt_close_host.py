#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Close of an MS-DOS Prompt at its prompt, after a batch file has run.

Windows 98's COMMAND.COM takes Close (INT 2Fh AX=168Fh) around each line it
reads: it enables it before, asks whether Close was chosen before and after
the line, and disables it once it runs the line. While it waits for the line
in INT 21h AH=0Ah it does not ask, so a Close there left the window at
"Closing - MS-DOS Prompt" until the next Enter. The line now ends, empty,
when the window is closed: what was typed on it does not run, COMMAND.COM
sees the Close, and the window goes at once, as in Windows 98
(tools/dosbox_pure_paste.inc, DBP_Neo98CloseLine).

The prompt has DOSKEY, loaded quietly before COMMAND.COM as AUTOEXEC.BAT
would (src/x86_dos_vm.cpp): the arrows bring back the lines typed before.

The run: the prompt goes to the host drive D:, runs a batch file there,
types a line that would write D:\\RAN.TXT without Enter and closes the
window.

    build/analysis-venv/bin/python tools/test_dos_prompt_close_host.py [--no-build]
"""
from __future__ import annotations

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


def main():
    out = neo98.output_directory('dos-prompt-close')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = out / 'c'
    subprocess.run([*__import__('test_support').CLONE, f'{win98_c.use_pristine()}/.', str(drive)], check=True)
    host = out / 'd'
    host.mkdir()
    (host / 'debug.bat').write_bytes(b'@echo This is the batch file\r\n')
    script = ';'.join(['0:wait=tty', '4:type=d:', '4.5:key=0d', '6:type=debug', '6.5:key=0d',
                       '8:type=echo SHOULD NOT RUN > D:\\RAN.TXT', '9:close=*', '20:menu=quit'])
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='60',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'),
               NEO98_KEYMAP='US', NEO98_HOST_INPUT=script)
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_DOS_MODE', 'NEO98_DOS_MODE_COMMAND'):
        env.pop(key, None)
    log_path = out / 'host.txt'
    with log_path.open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\WINDOWS\\COMMAND.COM',
                        '--quiet', '--desktop', '1024x768', '--system-tree', str(drive), '--drive-c', str(drive),
                        '--drive', f'D={host}', '--registry', str(out / 'c.registry'),
                        '--crash-report-dir', str(out / 'reports')],
                       cwd=out, env=env, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=120)
    text = log_path.read_text(errors='replace')
    lines = text.splitlines()
    close_at = next((i for i, line in enumerate(lines) if 'NEO98 HOST input close' in line), None)
    quit_at = next((i for i, line in enumerate(lines) if 'menu-script quit' in line), len(lines))
    ended = close_at is not None and any(re.search(r'DOSVM finished code=\d+ crashed=0 close=1', line)
                                         for line in lines[close_at:quit_at])
    checks = {
        'DOSKEY is loaded for the prompt': any(line.startswith('DOSVM prelude') and 'DOSKEY.COM >NUL' in line
                                               for line in lines),
        'the window was closed': close_at is not None,
        'the window goes before the end of the run (no "Closing - " left)': ended,
        'the line typed at the prompt did not run': not (host / 'RAN.TXT').exists(),
        'no fault box': 'FAULT BOX' not in text,
    }
    for label, passed in checks.items():
        print('ok  ' if passed else 'FAIL', label, flush=True)
    if not all(checks.values()):
        print('    log:', log_path)
    print(f'dos prompt close host: {sum(checks.values())} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    sys.exit(main())
