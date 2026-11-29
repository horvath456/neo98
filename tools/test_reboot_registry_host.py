#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The registry after a restart through ExitWindowsEx.

A restart of Windows keeps what the programs wrote into the registry. The
Linux host restarts by starting itself again (exec), and wrote the journal
of the registry only when it ended, in an atexit handler, which exec does
not run: everything written in the session was gone after the restart. It
writes the journal (and swaps a replaced hive, as Windows does at the end of
its session) before it starts again now, as the macOS host does.

tools/reboot_registry_fixture.c writes a value under HKEY_CURRENT_USER and
restarts with EWX_REBOOT; started again by the restarted host, it reads the
value back and switches Windows off.

    build/analysis-venv/bin/python tools/test_reboot_registry_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if _sys.platform != 'linux':
        print('SKIP: this test requires the Linux host')
        _sys.exit(77)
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
import shell_fixture  # noqa: E402
import win98_c  # noqa: E402


def main():
    pristine = win98_c.use_pristine()
    out = neo98.output_directory('reboot-registry')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = out / 'c'
    subprocess.run(['cp', '-a', '--reflink=auto', f'{pristine}/.', str(drive)], check=True)
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    if win98_c.journal(pristine).is_file():
        shutil.copy2(win98_c.journal(pristine), out / 'c.registry')
    shell_fixture.build('reboot_registry_fixture.c', drive / 'REBOOT.EXE', ('kernel32', 'user32', 'advapi32'))
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='120',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(key, None)
    with (out / 'log.txt').open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\REBOOT.EXE',
                        '--desktop', '800x600', '--system-tree', str(drive), '--drive-c', str(drive),
                        '--registry', str(out / 'c.registry'), '--crash-report-dir', str(out / 'reports')],
                       cwd=out, env=env, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=300)
    text = (out / 'log.txt').read_text(errors='replace')
    written = win98_c.path('C:\\REBOOT\\RESULT.TXT', drive)
    got = written.read_text(errors='replace').strip() if written else None
    shutil.rmtree(drive, ignore_errors=True)
    checks = {
        'the host restarted after EWX_REBOOT': 'restart reason=exitwindows' in text,
        f'the value written before the restart is there after it: {got}': got == 'value=written before the restart',
    }
    for name, passed in checks.items():
        print('ok  ' if passed else 'FAIL', name, flush=True)
    if not all(checks.values()):
        print('    log:', out / 'log.txt')
    print(f'reboot registry host: {sum(map(bool, checks.values()))} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    raise SystemExit(main())
