#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Where the PIF of a DOS program is looked for, compared with Windows 95
and 98.

tools/dos_pif_search_fixture.c lies in C:\\MEAS\\START and runs with the
current folder C:\\MEAS\\CWD. It makes PIFs through PIFMGR that all name the
program, each with a title of its own, puts them into folders, starts the
program with WinExec, reads the title of its window (the PIF taken), takes
that PIF away and starts it again. EXPECTED is the order Windows 95 OSR2 and
Windows 98 SE took them in, measured with the same program in a virtual
machine (docs/DOS-WINDOW-START.md): the current folder, the program's folder,
WINDOWS\\PIF, the Windows folder, WINDOWS\\SYSTEM, the folders of PATH;
never beside the program that starts it, nor in C:\\. For COMMAND.COM, whose
folder is the Windows folder, the line of APPS.INF comes last.

The start by the name alone ("COMMAND.COM", found on PATH by WinExec) looks
in the current folder, WINDOWS\\PIF, WINDOWS\\SYSTEM and then the Windows
folder, never on PATH or beside the program. Not compared: the folder of
PATH (Windows' PATH has C:\\WINDOWS\\COMMAND, Neo98's C:\\WINDOWS\\SYSTEM).

    build/analysis-venv/bin/python tools/test_dos_pif_search_host.py [--no-build]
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

# Windows 95 OSR2 and Windows 98 SE.
EXPECTED = {
    'waitkey.0': '"PIF current"',
    'waitkey.1': '"PIF beside"',
    'waitkey.2': '"PIF pif"',
    'waitkey.3': '"PIF windows"',
    'waitkey.4': '"PIF system"',
    'command.0': '"PIF current"',
    'command.1': '"PIF windows"',
    'command.2': '"PIF pif"',
    'command.3': '"PIF system"',
    'command.4': '"MS-DOS Prompt"',
    # By its name alone, found on PATH by WinExec.
    'bare.0': '"PIF current"',
    'bare.1': '"PIF pif"',
    'bare.2': '"PIF system"',
    'bare.3': '"PIF windows"',
    'bare.4': '"MS-DOS Prompt"',
}


def main():
    out = neo98.output_directory('dos-pif-search')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    subprocess.run(['nasm', '-f', 'bin', str(ROOT / 'tools/dos_probe_fixture.asm'), '-o', str(out / 'DOSPROBE.COM')],
                   check=True)
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/dos_pif_search_fixture.c'),
                    '-ffreestanding', '-fno-builtin', '-nostartfiles', '-nostdlib', '-Wl,-e,_mainCRTStartup',
                    '-mwindows', '-luser32', '-lkernel32', '-lgdi32', '-o', str(out / 'PIFSRCH.EXE')], check=True)
    drive = out / 'c'
    subprocess.run([*__import__('test_support').CLONE, f'{win98_c.use_pristine()}/.', str(drive)], check=True)
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    (drive / 'MEAS' / 'START').mkdir(parents=True, exist_ok=True)
    (drive / 'MEAS' / 'CWD').mkdir(parents=True, exist_ok=True)
    shutil.copy(out / 'PIFSRCH.EXE', drive / 'MEAS' / 'START' / 'PIFSRCH.EXE')
    shutil.copy(out / 'DOSPROBE.COM', drive / 'DOSPROBE.COM')
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='600',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'), NEO98_KEYMAP='US')
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(key, None)
    log_path = out / 'log.txt'
    with log_path.open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\MEAS\\START\\PIFSRCH.EXE',
                        '--quiet', '--desktop', '800x600', '--system-tree', str(drive), '--drive-c', str(drive),
                        '--registry', str(out / 'c.registry'), '--crash-report-dir', str(out / 'reports')],
                       cwd=out, env=env, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=900)
    written = win98_c.path('C:\\PIFSRCH.TXT', drive)
    got = dict(line.split('=', 1) for line in (written.read_text(errors='replace').splitlines() if written else [])
               if '=' in line)
    checks = {}
    for key, value in EXPECTED.items():
        mine = got.get(key)
        label = f'{key}: as in Windows'
        checks[label if mine == value else f'{label}\n      got      {mine}\n      expected {value}'] = mine == value
    for name, passed in checks.items():
        print('ok  ' if passed else 'FAIL', name, flush=True)
    if not all(checks.values()):
        print('    log:', log_path)
    print(f'dos pif search host: {sum(checks.values())} of {len(checks)} checks passed')
    shutil.rmtree(drive, ignore_errors=True)
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    raise SystemExit(main())
