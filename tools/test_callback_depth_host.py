#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Andreas Horvath
"""Window procedures stand in each other as deep as the stack allows.

Windows has no number of its own for it; a thread ends with a stack overflow
when its stack is full. Neo98 stopped a program at 32 levels, and the browser
window of Ulead Photo Explorer 7 (a dialog and a toolbar in the innermost of
three nested splitters) passes that while it is laid out: every start ended
with "Window callback nesting exceeded".

tools/callback_depth_fixture.c sizes fourteen windows in each other and sends
a message a hundred levels deep, by four ways. A second run sends it without
end and is stopped.

    build/analysis-venv/bin/python tools/test_callback_depth_host.py [--no-build]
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

EXPECTED = '''
panes.sized=14,deepest=28,inner=300x200
way0=101,bottom=1
way1=101,bottom=1
way2=101,bottom=1
way3=101,bottom=1
done
endless.lines=endless
endless.text=True
endless.signal=False
'''


def main():
    pristine = win98_c.use_pristine()
    out = neo98.output_directory('callback-depth')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = out / 'c'
    copy = ['-c'] if sys.platform == 'darwin' else ['--reflink=auto']
    subprocess.run(['cp', *copy, '-R', str(pristine.resolve()), str(drive)], check=True)
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/callback_depth_fixture.c'), '-ffreestanding',
                    '-fno-builtin', '-nostartfiles', '-nostdlib', '-Wl,-e,_mainCRTStartup', '-mwindows',
                    '-march=pentium', '-mno-sse', '-mno-mmx', '-Wl,--major-subsystem-version,4',
                    '-lkernel32', '-luser32', '-o', str(drive / 'DEPTH.EXE')], check=True)
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='60',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(key, None)

    def run(name, *arguments):
        """The lines the fixture wrote, the log of the host and its end."""
        log = out / f'{name}.txt'
        with log.open('wb') as stream:
            ended = subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\DEPTH.EXE', *arguments,
                                    '--quiet', '--system-tree', str(drive), '--drive-c', str(drive), '--registry',
                                    str(out / 'c.registry'), '--crash-report-dir', str(out / 'reports')], cwd=out, env=env,
                                   stdout=stream, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=180)
        written = win98_c.path('C:\\DEPTH.TXT', drive)
        return (written.read_text(errors='replace').splitlines() if written else [],
                log.read_text(errors='replace'), ended.returncode)

    got, _, _ = run('log')
    # Without end: the host stops the program with its text, before the stack
    # of the host is used up.
    env['NEO98_HOST_DEADLINE'] = '15'  # the stopped program leaves the host running
    lines, text, code = run('endless', '--command', 'C:\\DEPTH.EXE endless')
    got += [f'endless.lines={",".join(lines[-1:])}', f'endless.text={"Window callback nesting exceeded" in text}',
            f'endless.signal={code < 0}']
    shutil.rmtree(drive, ignore_errors=True)
    want = EXPECTED.strip().splitlines()
    good = 0
    for i, line in enumerate(want):
        have = got[i] if i < len(got) else None
        good += have == line
        print('ok  ' if have == line else 'FAIL', line if have == line else f'{line}\n      got {have}', flush=True)
    if good != len(want):
        print('    log:', out / 'log.txt')
    print(f'callback depth host: {good} of {len(want)} checks passed')
    return 0 if good == len(want) and len(got) == len(want) else 1


if __name__ == '__main__':
    raise SystemExit(main())
