#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The safe mode of Windows 98 (docs/SAFE-MODE.md).

One run goes through three starts of Windows. The first is an ordinary one;
the menu's "Restart in safe mode" ends it. The second is the safe mode: the
original EXPLORER.EXE asks for SM_CLEANBOOT, shows its message and leaves the
StartUp folder alone, the desktop has 640 by 480 pixels with "Safe mode" in
every corner, nobody logs on and no program gets a socket. A restart from
Start (ExitWindowsEx) leads back to an ordinary start.

tools/safe_mode_fixture.c writes a line at every start, from the StartUp
folder (AUTORUN.EXE) and opened by the host's script.

    build/analysis-venv/bin/python tools/test_safe_mode_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if not _shutil.which('i686-w64-mingw32-gcc'):  # docs/BUILDING.md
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
import first_logon  # noqa: E402
import shell_fixture  # noqa: E402
import win98_c  # noqa: E402

LIBRARIES = ('kernel32', 'user32')


def corners(picture):
    """The pixels of white in the four corners of a PPM, over black ones two
    pixels further down and to the right."""
    data = picture.read_bytes()
    _, size, _, pixels = data.split(b'\n', 3)
    width, height = map(int, size.split())

    def at(x, y):
        return pixels[(y * width + x) * 3:(y * width + x) * 3 + 3]

    found = []
    for left, top in ((0, 0), (width - 80, 0), (0, height - 16), (width - 80, height - 16)):
        found.append(sum(at(x, y) == b'\xff' * 3 and at(x + 2, y + 2) == bytes(3)
                         for y in range(top, min(top + 16, height - 2)) for x in range(left, min(left + 80, width - 2))))
    return (width, height), found


def main():
    out = neo98.output_directory('safe-mode')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive, registry = first_logon.clone(out / 'session')
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    shell_fixture.build('safe_mode_fixture.c', drive / 'SAFE98.EXE', LIBRARIES)
    startup = drive / 'WINDOWS/Start Menu/Programs/StartUp'
    startup.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(drive / 'SAFE98.EXE', startup / 'AUTORUN.EXE')
    written = drive / 'SAFEMODE.TXT'
    # Explorer's message of the safe mode comes before its taskbar; Escape
    # closes it and does nothing on the desktop of an ordinary start.
    steps = (f'8:shot={out}/desktop.ppm;8.5:key=1b;11:key=1b;14:key=1b;14:wait=Shell_TrayWnd;'
             f'15:open={drive}/SAFE98.EXE;20:menu=reboot-safe')
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_INPUT=steps,
               NEO98_HOST_DEADLINE='90', NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'),
               NEO98_TEST_CAMERA='none', NEO98_KEYMAP='US')
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU'):
        env.pop(key, None)
    with (out / 'host.log').open('wb') as log:
        subprocess.run([str(binary), '-', str(ROOT / 'build/generated/notepad-fixedsys.fnt'), '--system-tree',
                        '--exe', 'C:\\WINDOWS\\EXPLORER.EXE', '--desktop', '800x600', '--drive-c', str(drive),
                        '--registry', str(registry), '--crash-report-dir', str(out / 'reports')], cwd=ROOT, env=env,
                       stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=360)
    text = (out / 'host.log').read_text(errors='replace')
    lines = written.read_text(errors='replace').splitlines() if written.is_file() else []
    size, found = corners(out / 'desktop.ppm') if (out / 'desktop.ppm').is_file() else (None, [])
    safe = text.split('restart reason=safe mode', 1)[-1].split('restart reason=exitwindows', 1)[0]
    print('\n'.join(lines), size, found, sep='\n')
    checks = {
        'the menu restarts in the safe mode, Start back out of it':
            [w for w in ('safe mode', 'exitwindows') if f'restart reason={w}' in text] == ['safe mode', 'exitwindows'],
        'the ordinary start before and after it runs the StartUp folder, the safe mode does not':
            [line.split()[:2] for line in lines] == [['autostart', 'clean=0'], ['opened', 'clean=0'],
                                                     ['opened', 'clean=1'], ['autostart', 'clean=0']],
        'the safe mode has 640 by 480 pixels, the size of the machine is back after it':
            [line.split()[2] for line in lines] == ['screen=800x600'] * 2 + ['screen=640x480', 'screen=800x600'],
        'only the safe mode has no network': [line.split()[3] for line in lines] ==
            ['sockets=1', 'sockets=1', 'sockets=0', 'sockets=1'],
        'nobody logs on to the safe mode': 'LOGON WNetLogonA' not in safe,
        '"Safe mode" stands in every corner of the desktop, white over black':
            size == (640, 480) and len(found) == 4 and min(found) > 20,
    }
    shutil.rmtree(out / 'session', ignore_errors=True)
    for name, passed in checks.items():
        print('ok  ' if passed else 'FAIL', name, flush=True)
    print(f'safe mode host: {sum(map(bool, checks.values()))} of {len(checks)} checks passed; log {out / "host.log"}')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    raise SystemExit(main())
