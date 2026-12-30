#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Ctrl+Break in a DOS window: the key itself (Ctrl and Pause), Machine >
Send key > Ctrl+Break, and Ctrl+C where DOS looks for it.

The keyboard sends E0 46, INT 9 empties the BIOS buffer, sets bit 7 of
0040:0071 and calls INT 1Bh. A program that took that vector (Borland's
environment, QBasic) knows it from there; for any other DOS has it and treats
it as Ctrl+C: "^C" and INT 23h at the next call that reads or writes
characters, whose handler goes on with IRET or RETF or ends the program with
the carry and RETF; without a handler the program ends (tools/dosbox_pure_files.inc,
DBP_Neo98CtrlC). Before, the key was Num Lock to DOS and nothing happened.

At the MS-DOS Prompt Windows' COMMAND.COM has INT 23h: Ctrl+C drops the line
that is typed, and in a batch file it asks whether to end it.

A Windows program gets VK_CANCEL (test_send_keys_host.py).

    build/analysis-venv/bin/python tools/test_dos_break_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    _missing = [_t for _t in ['nasm'] if not _shutil.which(_t)]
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

BREAK = ['menu=send-ctrl-break']
HELD = ['keydown=a2', 'key=13', 'keyup=a2']         # Ctrl held, Pause pressed
CTRL_C = ['keydown=a2', 'key=43', 'keyup=a2']
# What the program notes, and the keys each of its steps gets.
STEPS = [
    ('hook', '0000 80', BREAK, 'Break calls INT 1Bh, leaves a zero in the buffer and sets 0040:0071'),
    ('L', '0100', HELD, 'a program that only writes ends (Ctrl and Pause)'),
    ('R', '0100', BREAK, 'INT 23h that answers carry and RETF ends the program'),
    ('C', '0078', BREAK + ['key=58'], 'INT 23h that answers RETF without carry begins the call again'),
    ('I', '0078', CTRL_C + ['key=58'], 'INT 23h that answers IRET begins the call again (Ctrl+C)'),
    ('K', '0100', CTRL_C, 'Ctrl+C ends a line of function 0Ah'),
    ('F', '0100', BREAK, 'Break ends a line of function 3Fh'),
]


# At the prompt: a line that is dropped, a batch file that never ends, one that
# waits at PAUSE; `Y` answers COMMAND.COM's question in English.
PROMPT = ['type=C:\\LONG.BAT', 'key=0d', 'idle=1500', 'type=echo no>C:\\DROPPED.TXT', *CTRL_C, 'type=C:\\ENDLESS.BAT', 'key=0d', 'idle=1500', *BREAK, 'idle=600', 'type=y', 'idle=600',
          'type=C:\\PAUSED.BAT', 'key=0d', 'idle=1500', *CTRL_C, 'idle=600', 'type=y', 'idle=600', 'type=echo yes>C:\\AFTER.TXT', 'key=0d']


def main():
    out = neo98.output_directory('dos-break')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = out / 'c'
    subprocess.run([*CLONE, f'{win98_c.use_pristine()}/.', str(drive)], check=True)
    subprocess.run(['nasm', '-f', 'bin', '-o', str(drive / 'BREAK.COM'),
                    str(ROOT / 'tools/dos_break_fixture.asm')], check=True)
    (drive / 'ENDLESS.BAT').write_bytes(b'@echo off\r\n:again\r\necho again\r\ngoto again\r\n')
    # 259 bytes of a batch file are left for COMMAND.COM to read, which answers
    # AX=0103h: that is no character of function 01h.
    rest = b'echo yes>C:\\LONG.TXT\r\n'
    (drive / 'LONG.BAT').write_bytes(b'@echo off\r\nver | find "9" >NUL\r\n' + rest + b'rem ' + b'x' * (259 - len(rest) - 6) + b'\r\n')
    (drive / 'PAUSED.BAT').write_bytes(b'@echo off\r\npause\r\necho no>C:\\PAUSED.TXT\r\n')

    def run(name, program, steps):
        script, at = ['0:wait=tty'], 4.0
        for keys in steps:
            for key in keys:
                if key.startswith('idle='):
                    at += int(key[5:]) / 1000
                    continue
                script.append(f'{at:.1f}:{key}')
                at += 0.3
            at += 1.2
        script += [f'{at:.1f}:shot={name}.png', f'{at + 1:.1f}:menu=quit']
        env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='90',
                   NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / f'logs-{name}'),
                   NEO98_KEYMAP='US', NEO98_HOST_INPUT=';'.join(script))
        for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_DOS_MODE', 'NEO98_DOS_MODE_COMMAND'):
            env.pop(key, None)
        log_path = out / f'{name}.txt'
        with log_path.open('wb') as log:
            subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', program, '--quiet',
                            '--desktop', '1024x768', '--system-tree', str(drive), '--drive-c', str(drive),
                            '--registry', str(out / 'c.registry'), '--crash-report-dir', str(out / 'reports')],
                           cwd=out, env=env, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=180)
        return log_path

    log_path = run('break', 'C:\\BREAK.COM', [keys for _, _, keys, _ in STEPS])
    prompt_log = run('prompt', 'C:\\WINDOWS\\COMMAND.COM', [PROMPT])
    path = win98_c.path('C:\\BREAK.TXT', drive)
    noted = dict(line.split(' ', 1) for line in path.read_text().splitlines()) if path else {}
    good = 0
    for name, expected, _, label in STEPS:
        passed = noted.get(name) == expected
        good += passed
        print('ok  ' if passed else 'FAIL', label, '' if passed else f'({noted.get(name)}, not {expected})', flush=True)
    there = {name: win98_c.path(f'C:\\{name}.TXT', drive) is not None for name in ('DROPPED', 'PAUSED', 'AFTER', 'LONG')}
    checks = {'the prompt goes on after Ctrl+C and Break': there['AFTER'],
              'Ctrl+C drops the line at the prompt': there['AFTER'] and not there['DROPPED'],
              'Ctrl+C ends a batch file that waits at PAUSE': there['AFTER'] and not there['PAUSED'],
              'a read of 259 bytes is no Ctrl+C': there['LONG'],
              'no fault box': all('FAULT BOX' not in p.read_text(errors='replace') for p in (log_path, prompt_log))}
    for label, passed in checks.items():
        good += passed
        print('ok  ' if passed else 'FAIL', label, flush=True)
    total = len(STEPS) + len(checks)
    if good != total:
        print('    logs:', log_path, prompt_log, noted, there)
    print(f'dos break host: {good} of {total} checks passed')
    return 0 if good == total else 1


if __name__ == '__main__':
    sys.exit(main())
