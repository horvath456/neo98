#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The type texts of SHGetFileInfoA, under Explorer and without a shell.

tools/shell_type_name_fixture.c asks SHGetFileInfoA for SHGFI_TYPENAME of
names with and without a registered type. SHELL32 of Windows 98 builds the
type of an extension without a type ("XYZ File", "File") from two texts it
loads into its shared data section once, when DefView first looks whether
an extension is to be hidden or the File Types page opens; under Explorer
the desktop's view has done so before any program runs, and the type comes
out. Without a shell nothing has loaded the texts and SHELL32 answers an
empty type for such a name, in every process (read in SHELL32.DLL 4.72.3110:
only those two ways load them). EXPECTED is the fixture under Explorer in
Windows 98 SE under QEMU (29 November 2026); Neo98 runs the original SHELL32
and its shared section, and answers the same under Explorer, and empty
types without the shell.

    build/analysis-venv/bin/python tools/test_shell_type_name_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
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

EXPECTED = r'''
C:\NOFILE.XYZ|80|410=1,type=XYZ File,name=
NOFILE.XYZ|80|410=1,type=XYZ File,name=
C:\NOFILE.xyz|80|410=1,type=XYZ File,name=
C:\NOFILE|80|410=1,type=File,name=
C:\NOFILE.TXT|80|410=1,type=Text Document,name=
C:\NODIR|10|410=1,type=File Folder,name=
C:\NOFILE.XYZ|80|610=1,type=XYZ File,name=Nofile.xyz
C:\WINDOWS\WIN.INI|0|400=1,type=Configuration Settings,name=
C:\SHTYPE.QQQ|0|600=1,type=QQQ File,name=Shtype.qqq
MEASURE_DONE
'''

# The names whose extension has no type: without a shell their type is empty.
UNTYPED = ('C:\\NOFILE.XYZ|', 'NOFILE.XYZ|', 'C:\\NOFILE.xyz|', 'C:\\NOFILE|', 'C:\\SHTYPE.QQQ|')


def without_shell(line):
    """The line SHELL32 writes when no view has loaded its texts."""
    if line.startswith(UNTYPED):
        head, tail = line.split(',type=', 1)
        return head + ',type=,' + tail.split(',', 1)[1]
    return line


def run(binary, out, pristine, explorer):
    drive = out / 'c'
    shutil.rmtree(drive, ignore_errors=True)
    subprocess.run([*__import__('test_support').CLONE, f'{pristine}/.', str(drive)], check=True)
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/shell_type_name_fixture.c'), '-ffreestanding',
                    '-fno-builtin', '-nostartfiles', '-nostdlib', '-Wl,-e,_mainCRTStartup', '-mwindows',
                    '-march=pentium', '-mno-sse', '-mno-mmx', '-Wl,--major-subsystem-version,4', '-lkernel32',
                    '-luser32', '-lshell32', '-o', str(drive / 'SHTYPE.EXE')], check=True)
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='150',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    for name in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(name, None)
    program = 'C:\\WINDOWS\\EXPLORER.EXE' if explorer else 'C:\\SHTYPE.EXE'
    if explorer:
        env['NEO98_HOST_INPUT'] = ';'.join(['0:wait=Shell_TrayWnd', '0:idle=1500', '1:guestopen=C:\\SHTYPE.EXE',
                                            f'2:waitfile={drive / "SHTYPE.END"}', '2:idle=500', '3:menu=quit'])
    with (out / 'log.txt').open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', program, '--quiet',
                        '--system-tree', str(drive), '--drive-c', str(drive), '--registry', str(out / 'c.registry'),
                        '--crash-report-dir', str(out / 'reports')], cwd=out, env=env, stdout=log,
                       stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=300)
    written = win98_c.path('C:\\SHTYPE.TXT', drive)
    got = written.read_bytes().decode('cp1252', errors='replace').replace('\r', '').splitlines() if written else []
    shutil.rmtree(drive, ignore_errors=True)
    return got


def main():
    pristine = win98_c.use_pristine()
    out = neo98.output_directory('shell-type-name')
    shutil.rmtree(out, ignore_errors=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    want = EXPECTED.strip().splitlines()
    failed = 0
    for explorer in (True, False):
        where = out / ('explorer' if explorer else 'alone')
        where.mkdir(parents=True)
        got = run(binary, where, pristine, explorer)
        expected = want if explorer else [without_shell(line) for line in want]
        label = 'under Explorer' if explorer else 'without a shell'
        for index, line in enumerate(expected):
            mine = got[index] if index < len(got) else None
            okay = mine == line
            failed += not okay
            print(f"{'ok  ' if okay else 'FAIL'} {label}: {line}")
            if not okay:
                print(f'     Neo98: {mine}')
        if len(got) != len(expected):
            print(f'FAIL {label}: Neo98 wrote {len(got)} lines, expected {len(expected)} (log: {where / "log.txt"})')
            failed += 1
    if failed:
        print(f'shell type name: {failed} checks fail')
        return 1
    print(f'shell type name: all {2 * len(want)} lines as Windows 98 SE answers them')
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
