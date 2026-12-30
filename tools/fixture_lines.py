#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Run a measuring fixture of tools/ in the host and give back its lines.

A fixture of this kind is a small Win32 program, built as for the real
Windows under QEMU (no SSE, subsystem 4.0), that writes its lines to a file
of the drive and to COM1; the same program measures Windows 98 SE under
QEMU (tools/measure_original.py). The test keeps what Windows wrote and
compares.
"""
from __future__ import annotations

import os
import shutil
import subprocess
from pathlib import Path

import neo98
from native_app import ROOT, build_host
from test_support import CLONE
import win98_c

FLAGS = ['-Os', '-ffreestanding', '-fno-builtin', '-nostartfiles', '-nostdlib', '-Wl,-e,_mainCRTStartup', '-mwindows',
         '-march=pentium', '-mno-sse', '-mno-mmx', '-Wl,--major-subsystem-version,4']


def run(name: str, fixture: str, exe: str, output: str, *, arguments: str = '', libraries=('gdi32',),
        desktop: str = '800x600', deadline: int = 120, no_build: bool = False, prepare=None,
        keep: tuple = ()) -> tuple[list[str], Path]:
    """Build tools/FIXTURE into EXE on a copy of the pristine drive, run it
    with ARGUMENTS and answer the lines of the drive's file OUTPUT and the run
    folder. PREPARE(drive, journal) works on the copy before the start; the
    drive's paths in KEEP are copied into the run folder before the drive is
    removed."""
    pristine = win98_c.use_pristine()
    out = neo98.output_directory(name)
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if no_build else build_host()
    drive = out / 'c'
    subprocess.run([*CLONE, f'{pristine}/.', str(drive)], check=True)
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    journal = out / 'c.registry'
    if win98_c.journal(pristine).is_file():
        shutil.copy2(win98_c.journal(pristine), journal)
    Path(str(drive) + '.clock').unlink(missing_ok=True)
    subprocess.run(['i686-w64-mingw32-gcc', *FLAGS, str(ROOT / 'tools' / fixture), '-lkernel32', '-luser32',
                    *(f'-l{library}' for library in libraries), '-o', str(drive / exe)], check=True)
    if prepare:
        prepare(drive, journal)
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE=str(deadline),
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(key, None)
    command = f'C:\\{exe} {arguments}'.rstrip()
    try:
        with (out / 'host.txt').open('wb') as log:
            subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', f'C:\\{exe}', '--command',
                            command, '--quiet', '--desktop', desktop, '--system-tree', str(drive), '--drive-c',
                            str(drive), '--registry', str(journal), '--crash-report-dir', str(out / 'reports')],
                           cwd=out, env=env, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL,
                           timeout=deadline + 120)
        written = win98_c.path(output, drive)
        lines = written.read_text(errors='replace').splitlines() if written else []
        for item in keep:
            found = win98_c.path(item, drive)
            if found and found.is_dir():
                shutil.copytree(found, out / found.name.upper(), dirs_exist_ok=True)
            elif found:
                shutil.copy2(found, out / found.name.upper())
    finally:
        shutil.rmtree(drive, ignore_errors=True)
    (out / 'OUT.TXT').write_text('\n'.join(lines) + '\n')
    return lines, out


def report(name: str, checks: dict[str, bool], out: Path) -> int:
    for label, passed in checks.items():
        print('ok  ' if passed else 'FAIL', label, flush=True)
    print(f'{name}: {sum(checks.values())} of {len(checks)} checks passed; lines in {out}', flush=True)
    return 0 if all(checks.values()) else 1
