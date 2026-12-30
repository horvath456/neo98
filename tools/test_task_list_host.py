#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""TOOLHELP's task list from a 16-bit program.

tools/task_list_win16_fixture.asm walks TaskFirst and TaskNext, looks its own
task up with TaskFindHandle and asks TaskFirst with a TASKENTRY of 39 bytes.
EXPECTED is the line of the same program in Windows 95 OSR2 and Windows 98
SE under QEMU: the walk finds the program's task with its instance, its module
and its module name, TaskFindHandle gives the same entry, and a dwSize other
than 28h is refused. Windows lists other tasks beside it (MSGSRV32, the
shell's); a task is a process here and the list of a process has its own task
only, so that part of the line is not compared.

The port stopped such a program with "Win16 TOOLHELP ordinal 63 is not ported
yet".

    build/analysis-venv/bin/python tools/test_task_list_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if not _shutil.which('nasm'):  # this test builds its fixture with it; docs/BUILDING.md
        print('SKIP: needs nasm')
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
import win16_fixture  # noqa: E402
import win98_c  # noqa: E402

EXPECTED = 'tasks=others 1,found 1,instance 1,module 1,name 1,find 1,same 1,size39 0'


def main():
    pristine = win98_c.use_pristine()
    out = neo98.output_directory('task-list')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = out / 'c'
    subprocess.run([*__import__('test_support').CLONE, f'{pristine}/.', str(drive)], check=True)
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    # The stack of a program that reaches KERNEL32 through KRNL386 (the file
    # functions), as in the real Windows.
    win16_fixture.assemble(ROOT / 'tools/task_list_win16_fixture.asm', drive / 'TASKLIST.EXE', 'TASKLIST',
                           modules=('KERNEL', 'USER', 'TOOLHELP'), stack=0x2000)
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='30',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(key, None)
    with (out / 'host.log').open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\TASKLIST.EXE', '--quiet',
                        '--system-tree', str(drive), '--drive-c', str(drive), '--registry', str(out / 'c.registry'),
                        '--crash-report-dir', str(out / 'reports')], cwd=out, env=env, stdout=log,
                       stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=150)
    written = win98_c.path('C:\\TASKLIST.TXT', drive)
    got = written.read_text(errors='replace').strip() if written else ''
    (out / 'result.txt').write_text(got + '\n')
    shutil.rmtree(drive, ignore_errors=True)
    own = lambda line: line.split(',', 1)[1] if ',' in line else line
    checks = {
        f'the program wrote its line: {got!r}': bool(got),
        f'its own task as in Windows: {own(got)!r}': own(got) == own(EXPECTED),
        'no stop on a TOOLHELP ordinal': b'TOOLHELP ordinal' not in (out / 'host.log').read_bytes(),
    }
    for name, passed in checks.items():
        print('ok  ' if passed else 'FAIL', name)
    print(f'task list host: {sum(checks.values())} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    raise SystemExit(main())
