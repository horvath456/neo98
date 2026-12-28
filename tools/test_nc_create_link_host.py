#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Andreas Horvath
"""A new window joins the list of its parent after its WM_NCCREATE.

USER.EXE of Windows 98 SE sends WM_NCCREATE (segment 11, 154Fh) and links the
window (15B3h) only when the answer lets it live. A splitter window of MFC
counts on it: in WM_NCCREATE it takes WS_EX_CLIENTEDGE off its frame, the
frame gets a WM_SIZE and sizes the children it finds. Neo98 linked the window
first, so the frame sized the splitter before it had any columns, and Nero
BackItUp ended with a page fault at every start.

The HCBT_CREATEWND hook runs before WM_NCCREATE, so nobody finds the window
then either. Neo98 had it in the list during the hook, and another program
that looked for the window at that moment read the place and size it had
before the hook changed them.

tools/nc_create_link_fixture.c does the same and writes what it finds.

    build/analysis-venv/bin/python tools/test_nc_create_link_host.py [--no-build]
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
nccreate.top=none,children=0,parent=1,sized=0
create.top=self,children=1,parent=1,sized=0
one=1,children=1,top=self
nccreate.top=first,children=1,parent=1,sized=0
create.top=first,children=2,parent=1,sized=0
two=1,children=2,top=first
nccreate.top=first,children=2,parent=1,sized=0
three=0,children=2,top=first
top.before=1
top.nccreate=1
top.create=2
hook.top=first,children=2
nccreate.top=first,children=2,parent=1,sized=0
create.top=first,children=3,parent=1,sized=0
four=1,children=3,top=first
top.hook=2,found=0
top.nccreate=2
top.create=3
top.after=3,found=1,rect=21,32,64,86
done
'''


def main():
    pristine = win98_c.use_pristine()
    out = neo98.output_directory('nc-create-link')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = out / 'c'
    copy = ['-c'] if sys.platform == 'darwin' else ['--reflink=auto']
    subprocess.run(['cp', *copy, '-R', str(pristine.resolve()), str(drive)], check=True)
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/nc_create_link_fixture.c'), '-ffreestanding',
                    '-fno-builtin', '-nostartfiles', '-nostdlib', '-Wl,-e,_mainCRTStartup', '-mwindows',
                    '-march=pentium', '-mno-sse', '-mno-mmx', '-Wl,--major-subsystem-version,4',
                    '-lkernel32', '-luser32', '-o', str(drive / 'NCLINK.EXE')], check=True)
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='60',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(key, None)
    with (out / 'log.txt').open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\NCLINK.EXE', '--quiet',
                        '--system-tree', str(drive), '--drive-c', str(drive), '--registry', str(out / 'c.registry'),
                        '--crash-report-dir', str(out / 'reports')], cwd=out, env=env, stdout=log,
                       stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=180)
    written = win98_c.path('C:\\NCLINK.TXT', drive)
    got = written.read_text(errors='replace').splitlines() if written else []
    shutil.rmtree(drive, ignore_errors=True)
    want = EXPECTED.strip().splitlines()
    good = 0
    for i, line in enumerate(want):
        have = got[i] if i < len(got) else None
        good += have == line
        print('ok  ' if have == line else 'FAIL', line if have == line else f'{line}\n      got {have}', flush=True)
    if good != len(want):
        print('    log:', out / 'log.txt')
    print(f'nc create link host: {good} of {len(want)} checks passed')
    return 0 if good == len(want) and len(got) == len(want) else 1


if __name__ == '__main__':
    raise SystemExit(main())
