#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""A fixture that runs under Explorer, for the host tests.

`run()` builds tools/NAME_fixture.c as for the real Windows under QEMU (no
SSE, subsystem 4.0), puts it on a copy of the drive after its first logon
(tools/first_logon.py), names it in WIN.INI's run= so Explorer starts it
with the desktop, and starts neo98-host with Explorer as the shell. The
host waits for the taskbar and then for C:\\FOLDER\\DONE.TXT, which the
fixture writes at its end, and quits. The answer is the fixture's
C:\\FOLDER\\RESULT.TXT as lines, and the host's log.
"""
from __future__ import annotations

import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
sys.path.insert(0, str(ROOT))

import first_logon  # noqa: E402
import win98_c  # noqa: E402


def build(source: str, target: Path, libraries=('kernel32', 'user32', 'gdi32', 'shell32')):
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools' / source), '-ffreestanding', '-fno-builtin',
                    '-nostartfiles', '-nostdlib', '-Wl,-e,_mainCRTStartup', '-mwindows', '-march=pentium',
                    '-mno-sse', '-mno-mmx', '-Wl,--major-subsystem-version,4',
                    *[f'-l{name}' for name in libraries], '-o', str(target)], check=True)


def run(out: Path, binary: Path, source: str, exe: str, folder: str, seconds: int = 240, desktop: str = '800x600',
        extra=(), env_extra=None):
    """Lines of C:\\FOLDER\\RESULT.TXT and the host's log. extra: files
    (host path, name in C:\\) put beside the fixture; env_extra: more
    variables of the host's environment."""
    out.mkdir(parents=True, exist_ok=True)
    drive, registry = first_logon.clone(out / 'session')
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    build(source, drive / exe)
    for source_file, name in extra:
        shutil.copyfile(source_file, drive / name)
    # WIN.INI of the session, or setup's when the first logon left it as it
    # was (the drive holds only what the logon wrote).
    ini = win98_c.path('C:\\WINDOWS\\WIN.INI', drive)
    if ini is None:
        windows = win98_c.path('C:\\WINDOWS', drive) or drive / 'WINDOWS'
        windows.mkdir(parents=True, exist_ok=True)
        ini = windows / 'WIN.INI'
        shutil.copyfile(win98_c.path('C:\\WINDOWS\\WIN.INI', win98_c.FOLDER), ini)
    text = ini.read_bytes().decode('latin-1')
    text = re.sub(r'(?im)^run=.*\r?\n', '', text)
    text = re.sub(r'(?i)\[windows\]\r?\n', lambda m: m.group(0) + f'run=C:\\{exe}\r\n', text, count=1)
    ini.write_bytes(text.encode('latin-1'))
    steps = ['0:wait=Shell_TrayWnd', f'0:waitfile={drive / folder / "DONE.TXT"}', '1:menu=quit']
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_INPUT=';'.join(steps),
               NEO98_HOST_DEADLINE=str(seconds), NEO98_SETTINGS_DIR=str(out / 'settings'),
               NEO98_LOG_DIR=str(out / 'logs'), NEO98_TEST_CAMERA='none', NEO98_KEYMAP='US', **(env_extra or {}))
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU'):
        env.pop(key, None)
    with (out / 'host.log').open('w') as log:
        subprocess.run([str(binary), '-', str(ROOT / 'build/generated/notepad-fixedsys.fnt'), '--system-tree',
                        '--exe', 'C:\\WINDOWS\\EXPLORER.EXE', '--desktop', desktop, '--drive-c', str(drive),
                        '--registry', str(registry), '--crash-report-dir', str(out / 'reports')], cwd=ROOT, env=env,
                       stdout=log, stderr=subprocess.STDOUT, timeout=seconds + 120)
    written = win98_c.path(f'C:\\{folder}\\RESULT.TXT', drive)
    lines = written.read_text(errors='replace').splitlines() if written else []
    (out / 'result.txt').write_text('\n'.join(lines) + '\n')
    return lines, (out / 'host.log').read_text(errors='replace')


def run_alone(out: Path, binary: Path, source: str, exe: str, folder: str, libraries) -> list[str]:
    """Lines of C:\\FOLDER\\RESULT.TXT of a fixture started alone, without
    Explorer: from a read-only E: drive, on an empty drive C: over the
    pristine Windows folder."""
    out.mkdir(parents=True, exist_ok=True)
    build(source, out / exe, libraries)
    drive = out / 'fixture-c'
    drive.mkdir(exist_ok=True)
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    # The drive outlives the run: a result of the run before must not stand
    # in for one this run did not write.
    stale = win98_c.path(f'C:\\{folder}\\RESULT.TXT', drive)
    if stale:
        stale.unlink()
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_INPUT='',
               NEO98_HOST_DEADLINE='30', NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    env.pop('NEO98_HOST_MENU', None)
    result = subprocess.run([str(binary), '-', str(ROOT / 'build/generated/notepad-fixedsys.fnt'),
                             '--system-tree', str(win98_c.use_pristine()), '--exe', f'E:\\{exe}',
                             '--drive-readonly', f'E={out}', '--drive-c', str(drive),
                             '--no-registry-file', '--quiet'], cwd=ROOT, env=env,
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=60)
    (out / 'host.log').write_text(result.stdout)
    written = win98_c.path(f'C:\\{folder}\\RESULT.TXT', drive)
    return written.read_text(errors='replace').splitlines() if written else []
