#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Restart in MS-DOS mode, compared with Windows 98 SE.

tools/dos_mode_fixture.c chooses "Restart in MS-DOS mode" in the Shut Down
dialog (SHELL32's), twice: DOSSTART.BAT of the Windows folder runs
tools/dos_mode_fixture.asm (C:\\MEAS\\DOSMODE.COM), `ver` and `set`, and asks
for `exit` the first time and `win` the second; both bring Windows back.
Measured in Windows 98 SE under QEMU (docs/DOS-WINDOW-START.md, "Restart in
MS-DOS mode"): the DOS version, Windows' answers to INT 2Fh AX=1600h and
160Ah (none there), the screen DOSSTART.BAT finds, the current folder,
`ver`, the environment, and that Windows comes back.

Windows ends for MS-DOS mode, so the program does not outlive it: the host
starts again with "Exit To Dos.pif" alone, its script types `exit` and `win`
at the prompt as the measuring machine did, and the host starts Windows
again each time, which starts the program again.

    build/analysis-venv/bin/python tools/test_dos_mode_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    _missing = [_t for _t in ['i686-w64-mingw32-gcc', 'nasm'] if not _shutil.which(_t)]
    if _missing:  # the fixtures are built with them; docs/BUILDING.md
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

# Windows 98 SE (tools/dos_mode_fixture.c under QEMU): the lines of the
# fixture, as they were. Not compared: BLASTER, which Neo98's machine has for
# its Sound Blaster and the measuring machine, without one, did not; the bytes
# of "Exit To Dos.pif" (docs/KNOWN-GAPS.md); the phase each start found.
EXPECTED = {
    'mode.p1.shutdown': ['dialog 1 button "Restart in &MS-DOS mode"'],
    'mode.p1.back': ['1'],
    'mode.p1.ver': ['Windows 98 [Version 4.10.2222]'],
    'mode.p1.set': ['TMP=C:\\WINDOWS\\TEMP', 'TEMP=C:\\WINDOWS\\TEMP', 'PROMPT=$p$g', 'winbootdir=C:\\WINDOWS', 'PATH=C:\\WINDOWS;C:\\WINDOWS\\COMMAND', 'COMSPEC=C:\\WINDOWS\\COMMAND.COM', 'CMDLINE=C:\\MEAS\\DOSMODE.COM 1'],
    'mode.p2.shutdown': ['dialog 1 button "Restart in &MS-DOS mode"'],
    'mode.p2.back': ['1'],
    'mode.p2.ver': ['Windows 98 [Version 4.10.2222]'],
    'mode.p2.set': ['TMP=C:\\WINDOWS\\TEMP', 'TEMP=C:\\WINDOWS\\TEMP', 'PROMPT=$p$g', 'winbootdir=C:\\WINDOWS', 'PATH=C:\\WINDOWS;C:\\WINDOWS\\COMMAND', 'COMSPEC=C:\\WINDOWS\\COMMAND.COM', 'CMDLINE=C:\\MEAS\\DOSMODE.COM 2'],
    'mode.p1.version': ['7.10 7.10 0 10'],
    'mode.p1.video': ['3 25x80 0,0'],
    'mode.p1.windows': ['1600 160A 0000 0000'],
    'mode.p1.dir': ['C:\\'],
    'mode.p1.screen.00': [''],
    'mode.p1.env': ['TMP=C:\\WINDOWS\\TEMP', 'TEMP=C:\\WINDOWS\\TEMP', 'PROMPT=$p$g', 'winbootdir=C:\\WINDOWS', 'PATH=C:\\WINDOWS;C:\\WINDOWS\\COMMAND', 'COMSPEC=C:\\WINDOWS\\COMMAND.COM', 'CMDLINE=C:\\MEAS\\DOSMODE.COM 1'],
    'mode.p3.version': ['7.10 7.10 0 10'],
    'mode.p3.video': ['3 25x80 0,0'],
    'mode.p3.windows': ['1600 160A 0000 0000'],
    'mode.p3.dir': ['C:\\'],
    'mode.p3.screen.00': [''],
    'mode.p3.env': ['TMP=C:\\WINDOWS\\TEMP', 'TEMP=C:\\WINDOWS\\TEMP', 'PROMPT=$p$g', 'winbootdir=C:\\WINDOWS', 'PATH=C:\\WINDOWS;C:\\WINDOWS\\COMMAND', 'COMSPEC=C:\\WINDOWS\\COMMAND.COM', 'CMDLINE=C:\\MEAS\\DOSMODE.COM 3'],
    'mode.p2.version': ['7.10 7.10 0 10'],
    'mode.p2.video': ['3 25x80 0,0'],
    'mode.p2.windows': ['1600 160A 0000 0000'],
    'mode.p2.dir': ['C:\\'],
    'mode.p2.screen.00': [''],
    'mode.p2.env': ['TMP=C:\\WINDOWS\\TEMP', 'TEMP=C:\\WINDOWS\\TEMP', 'PROMPT=$p$g', 'winbootdir=C:\\WINDOWS', 'PATH=C:\\WINDOWS;C:\\WINDOWS\\COMMAND', 'COMSPEC=C:\\WINDOWS\\COMMAND.COM', 'CMDLINE=C:\\MEAS\\DOSMODE.COM 2'],
    'mode.p4.version': ['7.10 7.10 0 10'],
    'mode.p4.video': ['3 25x80 0,0'],
    'mode.p4.windows': ['1600 160A 0000 0000'],
    'mode.p4.dir': ['C:\\'],
    'mode.p4.screen.00': [''],
    'mode.p4.env': ['TMP=C:\\WINDOWS\\TEMP', 'TEMP=C:\\WINDOWS\\TEMP', 'PROMPT=$p$g', 'winbootdir=C:\\WINDOWS', 'PATH=C:\\WINDOWS;C:\\WINDOWS\\COMMAND', 'COMSPEC=C:\\WINDOWS\\COMMAND.COM', 'CMDLINE=C:\\MEAS\\DOSMODE.COM 4'],
}


def main():
    out = neo98.output_directory('dos-mode')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    subprocess.run(['nasm', '-f', 'bin', str(ROOT / 'tools/dos_mode_fixture.asm'), '-o', str(out / 'DOSMODE.COM')],
                   check=True)
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/dos_mode_fixture.c'),
                    '-ffreestanding', '-fno-builtin', '-nostartfiles', '-nostdlib', '-Wl,-e,_mainCRTStartup',
                    '-mwindows', '-luser32', '-lkernel32', '-o', str(out / 'DOSMODE.EXE')], check=True)
    drive = out / 'c'
    subprocess.run([*__import__('test_support').CLONE, f'{win98_c.use_pristine()}/.', str(drive)], check=True)
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    (drive / 'MEAS').mkdir(exist_ok=True)
    for name in ('DOSMODE.EXE', 'DOSMODE.COM'):
        shutil.copy(out / name, drive / 'MEAS' / name)
    # In each start in MS-DOS mode: the DOS window, DOSSTART.BAT's lines, then
    # the command. The wait for the second window comes well after the first
    # command, when that machine has gone.
    steps = ['0:wait=tty', '15:type=exit', '15.5:key=0d', '25:wait=tty', '40:type=win', '40.5:key=0d']
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='600',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'), NEO98_KEYMAP='US',
               NEO98_HOST_INPUT=';'.join(steps), NEO98_HOST_INPUT_ONCE='1')
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_DOS_MODE', 'NEO98_DOS_MODE_COMMAND'):
        env.pop(key, None)
    log_path = out / 'log.txt'
    with log_path.open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\MEAS\\DOSMODE.EXE',
                        '--quiet', '--desktop', '640x480', '--system-tree', str(drive), '--drive-c', str(drive),
                        '--registry', str(out / 'c.registry'), '--crash-report-dir', str(out / 'reports')],
                       cwd=out, env=env, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=900)
    written = win98_c.path('C:\\MEAS\\DOSMODE.TXT', drive)
    lines = written.read_text(errors='replace').splitlines() if written else []
    got = {}
    for line in lines:
        if '=' in line:
            key, value = line.split('=', 1)
            if not value.startswith('BLASTER='):
                got.setdefault(key, []).append(value)
    checks = {}

    def check(label, mine, value):
        checks[label if mine == value else f'{label}\n      got      {mine}\n      expected {value}'] = mine == value

    check('the fixture ran to its end', got.get('done'), ['1'])
    host = log_path.read_text(errors='replace')
    check('Windows ended twice for MS-DOS mode, and the host started "Exit To Dos.pif" alone',
          sum(line.lower().endswith('\\exit to dos.pif') for line in host.splitlines()
              if line.startswith('NEO98 HOST MS-DOS mode: ')), 2)
    check('both times Windows started again when MS-DOS mode ended',
          host.count('NEO98 HOST MS-DOS mode ends; Windows starts again'), 2)
    for key, value in EXPECTED.items():
        check(f'{key}: as in Windows 98', got.get(key), value)
    for label, passed in checks.items():
        print('ok  ' if passed else 'FAIL', label, flush=True)
    if not all(checks.values()):
        print('    log:', log_path)
    print(f'dos mode host: {sum(checks.values())} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    sys.exit(main())
