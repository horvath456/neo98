#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""A Windows console program at the MS-DOS Prompt: ping, ipconfig, a compiler.

Windows 98 runs it in the DOS box: the box's screen and keyboard are its
console, `>`, `>>`, `<` and `|` of COMMAND.COM lead its standard handles into
files, and DOS waits for it and gets its exit code. A batch file starts
tools/dos_console_fixture.c in all these ways; keys are typed where it waits
for them. Then the screen of the box is read from the picture and the files
from drive C:. PING asks 127.0.0.1, which needs no network.

    build/analysis-venv/bin/python tools/test_dos_console_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    _missing = [_t for _t in ['i686-w64-mingw32-gcc'] if not _shutil.which(_t)]
    if _missing:
        print('SKIP: needs ' + ', '.join(_missing))
        _sys.exit(77)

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
from test_support import CLONE  # noqa: E402

BATCH = '''@echo off
cls
C:\\CONS info C:\\INFO1.TXT
C:\\CONS info C:\\INFO2.TXT <C:\\LINES.TXT >NUL
C:\\CONS say one >C:\\OUT.TXT
C:\\CONS say two >>C:\\OUT.TXT
echo three>>C:\\OUT.TXT
C:\\CONS copy <C:\\LINES.TXT >C:\\COPY.TXT
C:\\CONS say four | C:\\CONS copy >C:\\PIPE.TXT
C:\\CONS code 7
if errorlevel 7 if not errorlevel 8 echo seven>C:\\CODE.TXT
C:\\WINDOWS\\PING -n 2 127.0.0.1 >C:\\PING.TXT
echo before
C:\\CONS draw
echo after
C:\\CONS type >C:\\TYPED.TXT
C:\\CONS hold C:\\HOLD1.TXT
C:\\CONS hold C:\\HOLD2.TXT
:again
C:\\CONS wait
echo went on>>C:\\NOTASKED.TXT
goto again
'''
CTRL_C = ['keydown=a2', 'key=43', 'keyup=a2']
WHITE_ON_BLUE = (0, 0, 170)


def main():
    out = neo98.output_directory('dos-console')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = out / 'c'
    subprocess.run([*CLONE, f'{win98_c.use_pristine()}/.', str(drive)], check=True)
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/dos_console_fixture.c'), '-nostartfiles',
                    '-Wl,-e,_mainCRTStartup', '-mconsole', '-luser32', '-lkernel32',
                    '-o', str(drive / 'CONS.EXE')], check=True)
    (drive / 'CONSOLE.BAT').write_bytes(BATCH.replace('\n', '\r\n').encode())
    lines = b''.join(b'line %d of the file\r\n' % i for i in range(300))
    (drive / 'LINES.TXT').write_bytes(lines)
    # The batch file runs from the prompt, so a command typed ahead, while
    # the last program still waits, is read by COMMAND.COM after it.
    script, at = ['0:wait=tty'], 3.0
    for wait, keys in ((None, ['type=C:\\CONSOLE', 'key=0d']),
                       ('type', ['shot=screen.png', 'type=typed wrom', 'key=08', 'key=08', 'type=ong', 'key=0d', 'type=end', 'key=0d']),
                       ('hold C:\\HOLD1.TXT', CTRL_C + ['idle=700', 'type=n']),
                       ('hold C:\\HOLD2.TXT', ['menu=send-ctrl-break', 'idle=700', 'type=n']),
                       ('wait', CTRL_C + ['idle=700', 'type=y', 'idle=700', 'type=C:\\CONS type', 'key=0d']),
                       ('type', ['type=end', 'key=0d', 'type=echo ahead>C:\\AHEAD.TXT', 'key=0d', 'idle=700', 'type=exit', 'key=0d'])):
        if wait:
            script.append(f'{at:.1f}:wait=tty|{wait}')
            at += 0.3
        for key in keys:
            if key.startswith('idle='):
                at += int(key[5:]) / 1000
                continue
            script.append(f'{at:.1f}:{key}')
            at += 0.2
    script.append(f'{at + 3:.1f}:menu=quit')
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='90',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'),
               NEO98_KEYMAP='US', NEO98_HOST_INPUT=';'.join(script))
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_DOS_MODE', 'NEO98_DOS_MODE_COMMAND'):
        env.pop(key, None)
    with (out / 'host.txt').open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\WINDOWS\\COMMAND.COM', '--quiet',
                        '--desktop', '1024x768', '--system-tree', str(drive), '--drive-c', str(drive),
                        '--registry', str(out / 'c.registry'), '--crash-report-dir', str(out / 'reports')],
                       cwd=out, env=env, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=150)

    def text(name):
        path = win98_c.path(f'C:\\{name}.TXT', drive)
        return path.read_bytes() if path else None

    screen = None
    if (out / 'screen.png').is_file():
        from PIL import Image
        with Image.open(out / 'screen.png') as shot:
            screen = shot.convert('RGB')
    blue = [(x, y) for y in range(screen.height) for x in range(screen.width)
            if screen.getpixel((x, y)) == WHITE_ON_BLUE] if screen else []
    log = (out / 'host.txt').read_text(errors='replace')
    info1, info2 = (text(f'INFO{i}') or b'' for i in (1, 2))
    checks = {
        'three console handles': info1.startswith(b'types=2,2,2 consoles=1,1,1\r\n'),
        'the console is the screen of the box': b'size=80,25 window=0,0,79,24 attribute=7 column=0\r\n' in info1,
        'input from a file and output to NUL are no console': bool(re.match(rb'types=1,[02],2 consoles=0,0,1\r\n', info2)),
        '> and >> of DOS and Windows programs': text('OUT') == b'one\r\ntwo\r\nthree\r\n',
        'a file longer than a buffer through < and >': text('COPY') == lines,
        'a pipe': text('PIPE') == b'four\r\n',
        'the exit code is the error level': text('CODE') == b'seven\r\n',
        'PING answers into a file': (text('PING') or b'').count(b'Reply from 127.0.0.1: bytes=32') == 2,
        'the block of WriteConsoleOutput is on the screen': len(blue) > 100,
        'keys and Backspace in a line that is read': text('TYPED') == b'typed wrong\r\n',
        'Ctrl+C calls the handler': text('HOLD1') == b'event=0\r\n',
        'Break calls it with its own number': text('HOLD2') == b'event=1\r\n',
        'Ctrl+C ends a program without one, and the batch file with it': text('NOTASKED') is None and text('AHEAD') is not None,
        'what was typed while a program ran goes to the prompt': text('AHEAD') == b'ahead\r\n',
        'no fault box': 'FAULT BOX' not in log,
    }
    for label, passed in checks.items():
        print('ok  ' if passed else 'FAIL', label, flush=True)
    if not all(checks.values()):
        print('    log:', out / 'host.txt', {name: (text(name) or b'')[:80] for name in (
            'INFO1', 'INFO2', 'OUT', 'COPY', 'PIPE', 'CODE', 'PING', 'TYPED', 'HOLD1', 'HOLD2', 'AHEAD')}, len(blue))
    print(f'dos console host: {sum(checks.values())} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    sys.exit(main())
