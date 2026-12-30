#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""CreateProcess: a current directory without a drive is on the caller's drive.

SETUP.EXE of the Worms 2 CD starts \\autorun\\w2.exe with \\autorun\\ as the
directory. The port looked for it on C:, CreateProcess failed with 267, and
SETUP.EXE ended without a word. tools/child_directory_fixture.c does the same
from E:, with a relative name and with one on the caller's directory of drive
C:; the child writes the directory it got, and where C:X is for it: it has the
directories of the other drives from its caller.
Windows 11 starts a program this way: the same call from the root of a CD
drive, checked by hand. Not measured in Windows 98, nor was C:SYSTEM.

An application given by its bare name (lpApplicationName) is the one in the
current directory, and none where that has none; the folder of the caller comes
first only for the name in a command line. That is Microsoft's description of
CreateProcess, not measured in Windows 98. INSTMSIA.EXE, the setup of Windows
Installer 2.0, relies on it: Neo98 took the MSIEXEC.EXE beside the caller, the
installer registered itself in a temporary folder that was then deleted, and
the setup of .NET Framework 2.0 did not find it.

    build/analysis-venv/bin/python tools/test_child_directory_host.py [HOST] [--no-build]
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

IMPORTS = {'CreateProcessA': 40, 'WaitForSingleObject': 8, 'SetCurrentDirectoryA': 4, 'GetCurrentDirectoryA': 8,
           'GetFullPathNameA': 16, 'GetModuleFileNameA': 12, 'CreateFileA': 28, 'SetFilePointer': 16, 'WriteFile': 20,
           'CloseHandle': 4, 'GetLastError': 0, 'GetCommandLineA': 0, 'ExitProcess': 4}


def main():
    pristine = win98_c.use_pristine()
    out = neo98.output_directory('child-directory')
    shutil.rmtree(out, ignore_errors=True)
    (out / 'e/SUB').mkdir(parents=True)
    given = [a for a in sys.argv[1:] if not a.startswith('--')]
    binary = (Path(given[0]).resolve() if given else ROOT / 'build/native-app/neo98-host'
              if '--no-build' in sys.argv else build_host())
    env = neo98.tool_environment()
    (out / 'kernel32.def').write_text('LIBRARY KERNEL32.DLL\nEXPORTS\n' +
                                      ''.join(f'{name}@{size}\n' for name, size in IMPORTS.items()))
    subprocess.run(['llvm-dlltool', '-m', 'i386', '-k', '-d', str(out / 'kernel32.def'), '-l',
                    str(out / 'kernel32.lib')], env=env, check=True)
    subprocess.run(['clang', '--target=i686-pc-windows-msvc', '-O1', '-ffreestanding', '-fno-builtin',
                    '-fno-stack-protector', '-c', str(ROOT / 'tools/child_directory_fixture.c'), '-o',
                    str(out / 'fixture.obj')], env=env, check=True)
    subprocess.run(['lld-link', '/entry:mainCRTStartup', '/subsystem:windows,4.0', '/nodefaultlib', '/machine:x86',
                    '/timestamp:0', '/out:' + str(out / 'e/PARENT.EXE'), str(out / 'fixture.obj'),
                    str(out / 'kernel32.lib')], env=env, check=True)
    shutil.copyfile(out / 'e/PARENT.EXE', out / 'e/SUB/CHILD.EXE')
    shutil.copyfile(out / 'e/PARENT.EXE', out / 'e/CHILD.EXE')
    drive = out / 'c'
    subprocess.run(['cp', *(['-c'] if sys.platform == 'darwin' else ['--reflink=auto']), '-R',
                    str(pristine.resolve()), str(drive)], check=True)
    runtime = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='30',
                   NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        runtime.pop(key, None)
    with (out / 'log.txt').open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'E:\\PARENT.EXE', '--quiet',
                        '--system-tree', str(drive), '--drive-c', str(drive), '--drive-readonly', f'E={out / "e"}',
                        '--registry', str(out / 'c.registry'), '--crash-report-dir', str(out / 'reports')],
                       cwd=out, env=runtime, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=60)
    written = win98_c.path('C:\\CHILDDIR.TXT', drive)
    got = written.read_text().splitlines() if written else []
    shutil.rmtree(drive, ignore_errors=True)
    wanted = ['E:\\SUB', 'C:\\WINDOWS\\X'] * 2 + ['C:\\WINDOWS\\SYSTEM', 'C:\\WINDOWS\\SYSTEM\\X',
                                                  'E:\\SUB\\CHILD.EXE', 'E:\\CHILD.EXE', '!002']
    passed = [line.upper() for line in got] == wanted
    print(f'child directory host: {"PASS" if passed else "FAIL"} {got} (!nnn: CreateProcess failed with that error)')
    return 0 if passed else 1


if __name__ == '__main__':
    raise SystemExit(main())
