#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""USER timers of destroyed windows and ended threads free their slots.

tools/timer_slots_fixture.c: sixty threads each make a window with four
timers and a timer of the thread, destroy the window (or leave it to the
end of the thread) and end. As on Windows 98, SetTimer then gives as many
timers as at the start, and a later thread receives no WM_TIMER of an
earlier one. Neo98 kept such timers until their own thread read messages
again, which an ended thread never does: Explorer ran out of timers after a
few folder windows and its tray clock stopped (docs/USER-TIMERS.md).

    python3 tools/test_timer_slots_host.py [--cpu ENGINE]

Uses the existing host (build it first).
"""
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    _missing = [_t for _t in ['i686-w64-mingw32-gcc'] if not _shutil.which(_t)]
    if _missing:  # this test builds its fixture with them; docs/BUILDING.md
        print('SKIP: needs ' + ', '.join(_missing))
        _sys.exit(77)
from pathlib import Path
import argparse
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
sys.path.insert(0, str(ROOT))
import native_app  # noqa: E402
import neo98  # noqa: E402


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--cpu', choices=native_app.ENGINE_NAMES, default=native_app.test_engines()[0])
    args = parser.parse_args()
    out = ROOT / 'build/timer-slots' / args.cpu
    out.mkdir(parents=True, exist_ok=True)
    env = neo98.tool_environment()
    exe = out / 'TSLOTS.EXE'
    subprocess.run(['i686-w64-mingw32-gcc', str(ROOT / 'tools/timer_slots_fixture.c'), '-O1', '-nostartfiles',
                    '-Wl,-e,_mainCRTStartup', '-mwindows', '-luser32', '-lkernel32', '-o', str(exe)],
                   env=env, check=True)
    import win98_c
    source = win98_c.use_pristine()
    drive = out / 'drive-c'
    if drive.exists():
        shutil.rmtree(drive)
    subprocess.run(['cp', '-R', *(['-c'] if sys.platform == 'darwin' else ['--reflink=auto']), str(source),
                    str(drive)], check=True)
    env.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_CPU=args.cpu,
               NEO98_HOST_INPUT='', NEO98_HOST_MENU='60:quit', NEO98_HOST_DEADLINE='90',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    run = subprocess.run([str(ROOT / 'build/native-app/neo98-host'), '-',
                          str(ROOT / 'build/generated/notepad-fixedsys.fnt'),
                          '--exe', 'E:\\TSLOTS.EXE', '--drive-readonly', 'E=' + str(out),
                          '--system-tree', str(drive), '--drive-c', str(drive), '--no-registry-file', '--quiet'],
                         env=env, capture_output=True, text=True)
    log = run.stdout + run.stderr
    (out / 'host.log').write_text(log)
    shutil.rmtree(drive, ignore_errors=True)
    lines = [line for line in log.splitlines() if 'TIMER SLOTS' in line]
    assert run.returncode == 0, log[-3000:]
    assert 'TIMER SLOTS PASS' in log, '\n'.join(lines) or log[-3000:]
    print('TIMER SLOTS PASS (' + args.cpu + '): ' + lines[0].split('TIMER SLOTS ', 1)[1])


if __name__ == '__main__':
    main()
