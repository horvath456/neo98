#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The environment a program starts with, and the PATH of App Paths.

tools/path_environment_fixture.c writes every string of its environment,
where SearchPath finds programs of the COMMAND folder, and the PATH of a
copy of itself started by ShellExecute, WinExec and CreateProcess while
App Paths\\ENVPATH.EXE names Path=C:\\APPDIR. Windows 98 SE and 95 OSR2 under
QEMU, without anything in AUTOEXEC.BAT: TMP, TEMP, PROMPT, winbootdir,
PATH=C:\\WINDOWS;C:\\WINDOWS\\COMMAND, COMSPEC and windir, in that order;
ShellExecute (by the name and by the path) puts C:\\APPDIR in front of
PATH, WinExec and CreateProcess do not. Neo98's PATH was
C:\\WINDOWS;C:\\WINDOWS\\SYSTEM, so a program found no MEM.EXE, XCOPY.EXE or
any other program of the COMMAND folder by its name.

(COMSPEC is the SHELL= of CONFIG.SYS when it names one: the drive of the
measurement of Windows 95 names C:\\COMMAND.COM; that part is not checked
there.)

    build/analysis-venv/bin/python tools/test_path_environment_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
        _sys.exit(77)

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import plain_fixture  # noqa: E402
import win98_c  # noqa: E402

ENVIRONMENT = [
    'env=TMP=C:\\WINDOWS\\TEMP',
    'env=TEMP=C:\\WINDOWS\\TEMP',
    'env=PROMPT=$p$g',
    'env=winbootdir=C:\\WINDOWS',
    'env=PATH=C:\\WINDOWS;C:\\WINDOWS\\COMMAND',
    'env=COMSPEC=C:\\WINDOWS\\COMMAND.COM',
    'env=windir=C:\\WINDOWS',
]
SEARCH = [
    'search.MEM.EXE=C:\\WINDOWS\\COMMAND\\MEM.EXE',
    'search.XCOPY.EXE=C:\\WINDOWS\\COMMAND\\XCOPY.EXE',
    'search.USER.EXE=C:\\WINDOWS\\SYSTEM\\USER.EXE',
]
STARTS = [
    'apppath.shellexecute=C:\\APPDIR;C:\\WINDOWS;C:\\WINDOWS\\COMMAND',
    'apppath.shellpath=C:\\APPDIR;C:\\WINDOWS;C:\\WINDOWS\\COMMAND',
    'apppath.winexec=C:\\WINDOWS;C:\\WINDOWS\\COMMAND',
    'apppath.createprocess=C:\\WINDOWS;C:\\WINDOWS\\COMMAND',
]


def main():
    out = neo98.output_directory('path-environment')
    out.mkdir(parents=True, exist_ok=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = plain_fixture.drive_for(out)
    windows95 = win98_c.kernel_version(drive) < (4, 10)
    (drive / 'MEAS').mkdir(exist_ok=True)
    plain_fixture.build('path_environment_fixture.c', drive / 'MEAS' / 'ENVPATH.EXE',
                        ('kernel32', 'user32', 'advapi32', 'shell32'))
    got, log = plain_fixture.run(out, binary, drive, 'C:\\MEAS\\ENVPATH.EXE', 'C:\\ENVPATH\\RESULT.TXT', 180)
    environment = [line for line in got if line.startswith('env=')]
    wanted = [line for line in ENVIRONMENT if not (windows95 and line.startswith('env=COMSPEC='))]
    have = [line for line in environment if not (windows95 and line.startswith('env=COMSPEC='))]
    checks = {'the environment, in order\n      ' + '\n      '.join(environment): have == wanted}
    for line in SEARCH + STARTS:
        checks[line if line in got else f'{line}\n      got {next((g for g in got if g.split("=")[0] == line.split("=")[0]), None)}'] = line in got
    checks['no crash report'] = not any((out / 'reports').glob('*')) if (out / 'reports').is_dir() else True
    for name, passed in checks.items():
        print('ok  ' if passed else 'FAIL', name, flush=True)
    if not all(checks.values()):
        print('    result:', out / 'result.txt', ' log:', out / 'log.txt')
    print(f'path environment host: {sum(map(bool, checks.values()))} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    raise SystemExit(main())
