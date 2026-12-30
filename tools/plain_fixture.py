#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""A fixture that runs alone, without Explorer, for the host tests.

`build()` builds a tools/*.c file as for the real Windows under QEMU (no SSE,
subsystem 4.0; a library with the subsystem it names). `run()` copies the
pristine drive C: (tools/win98_c.py) into the test's folder, puts the files
on it, starts neo98-host with the program and answers the lines of its
result file and the host's log.
"""
from __future__ import annotations

import os
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
sys.path.insert(0, str(ROOT))

import win98_c  # noqa: E402

FLAGS = ['-Os', '-ffreestanding', '-fno-builtin', '-nostartfiles', '-nostdlib', '-march=pentium', '-mno-sse',
         '-mno-mmx']


def build(source: str, target: Path, libraries=('kernel32', 'user32', 'gdi32'), library_version=None):
    """An EXE, or with library_version (major, minor) a DLL expecting it."""
    if library_version:
        major, minor = library_version
        link = ['-shared', '-Wl,-e,_DllMainCRTStartup@12',
                f'-Wl,--major-subsystem-version,{major},--minor-subsystem-version,{minor},'
                f'--major-os-version,{major},--minor-os-version,{minor}']
    else:
        link = ['-Wl,-e,_mainCRTStartup', '-mwindows', '-Wl,--major-subsystem-version,4']
    subprocess.run(['i686-w64-mingw32-gcc', *FLAGS, str(ROOT / 'tools' / source), *link,
                    *[f'-l{name}' for name in libraries], '-o', str(target)], check=True)


def drive_for(out: Path) -> Path:
    """A fresh copy of the pristine drive C: in the test's folder."""
    pristine = win98_c.use_pristine()
    drive = out / 'c'
    shutil.rmtree(drive, ignore_errors=True)
    copy = ['cp', '-c', '-R', '-p'] if sys.platform == 'darwin' else [*__import__('test_support').CLONE]
    subprocess.run([*copy, str(pristine.resolve()), str(drive)], check=True)
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    if win98_c.journal(pristine).is_file():
        shutil.copy2(win98_c.journal(pristine), out / 'c.registry')
    return drive


def run(out: Path, binary: Path, drive: Path, program: str, result: str, seconds: int = 120,
        desktop: str = '800x600', env_extra=None):
    """Runs C:\\PROGRAM; the lines of C:\\RESULT and the host's log."""
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE=str(seconds),
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'), **(env_extra or {}))
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(key, None)
    with (out / 'log.txt').open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', program, '--quiet',
                        '--desktop', desktop, '--system-tree', str(drive), '--drive-c', str(drive),
                        '--registry', str(out / 'c.registry'), '--crash-report-dir', str(out / 'reports')],
                       cwd=out, env=env, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL,
                       timeout=seconds + 120)
    written = win98_c.path(result, drive)
    lines = written.read_text(errors='replace').splitlines() if written else []
    (out / 'result.txt').write_text('\n'.join(lines) + '\n')
    return lines, (out / 'log.txt').read_text(errors='replace')
