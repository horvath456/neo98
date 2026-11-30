#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""PIFMGR.DLL loads in a 16-bit program, and its job of the first start runs.

At the first start after setup, RunOnce runs `RUNDLL.EXE
PIFMGR.DLL,InitPIFRegEntries`, which fills HKLM\\...\\MS-DOS
Emulation\\AppCompat from APPS.INF. PIFMGR's LibEntry first makes the picture
of its sheets with COMMCTRL's CreateMappedBitmap, then walks the property
hooks of the SHELL VxD through the entry `int 2Fh` AX=1684h BX=17h hands
out, which it calls without a test for 0:0. The port answered 0:0 for the
SHELL VxD and had no 16-bit CreateMappedBitmap, so PIFMGR stopped in the
port: at the first start of Explorer on setup's drive a fault box came up
and stayed (src/ne_loader.cpp, Application::Win16ShellVxdCall;
src/win16_shell.cpp; src/win16_user.cpp, Win16LoadBitmap).

tools/shell_vxd_win16_fixture.asm (SHVXD16.EXE) asks for the entry, calls
function 104h as PIFMGR does until ECX comes back 0, then loads PIFMGR and
counts the colours of its bitmap 100 through LoadBitmap and through
CreateMappedBitmap. The same program measured Windows 98 SE and 95 OSR2
under QEMU (tools/measure_original.py), which answered alike: the lines
below, the handles in ECX aside (addresses of the VxD's ring 0 there).

Then the job itself on a copy of setup's drive: RUNDLL ends with 0, no fault
box, and AppCompat has the entries of APPS.INF.

    build/analysis-venv/bin/python tools/test_shell_vxd_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    _missing = [_t for _t in ['nasm'] if not _shutil.which(_t)]
    if _missing:  # this test builds its fixture with it; docs/BUILDING.md
        print('SKIP: needs ' + ', '.join(_missing))
        _sys.exit(77)

import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import plain_fixture  # noqa: E402
import win16_fixture  # noqa: E402
import win98_c  # noqa: E402

# Windows 98 SE and 95 OSR2: the word at 0 of each answer of function 104h,
# carry 0, EAX 0, EDX 104h, nothing else in the first 14h bytes, no name.
GROUPS = ['05', '03', '02', '04', '0a', '01', '00']
# Bitmap 100 of PIFMGR (20 by 24): blue becomes the highlight (navy in the
# standard scheme) and magenta the window colour (white).
BITMAPS = ['loadbitmap 20x24 black 72 grey 62 light 0 white 0 blue 173 magenta 173 navy 0 other 0',
           'mapped 20x24 black 72 grey 62 light 0 white 173 blue 0 magenta 0 navy 173 other 0']


# Function 107h for the device IDs of the fixture, measured in Windows 98 SE
# (29 November 2026): the ID in the high word of EAX and the version of the
# VxD in its low word, 0 for VMM; carry clear, EDX still 107h.
VXD107 = ['vxd107.000c=carry 0 eax 000c040a edx 00000107', 'vxd107.000d=carry 0 eax 000d040a edx 00000107',
          'vxd107.0017=carry 0 eax 0017040a edx 00000107', 'vxd107.0001=carry 0 eax 00000000 edx 00000107',
          'vxd107.000a=carry 0 eax 000a0400 edx 00000107', 'vxd107.000e=carry 0 eax 000e040a edx 00000107',
          'vxd107.0026=carry 0 eax 0026040a edx 00000107', 'vxd107.0000=carry 0 eax 00000400 edx 00000107']


def job(binary, out):
    """RUNDLL PIFMGR.DLL,InitPIFRegEntries on a copy of setup's drive."""
    drive = plain_fixture.drive_for(out)
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='120',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(key, None)
    with (out / 'log.txt').open('wb') as log:
        result = subprocess.run(
            [str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\WINDOWS\\RUNDLL.EXE',
             '--command', 'RUNDLL.EXE PIFMGR.DLL,InitPIFRegEntries', '--quiet', '--system-tree', str(drive),
             '--drive-c', str(drive), '--registry', str(out / 'c.registry'),
             '--crash-report-dir', str(out / 'reports')],
            cwd=out, env=env, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=240)
    journal = (out / 'c.registry').read_bytes() if (out / 'c.registry').is_file() else b''
    shutil.rmtree(drive, ignore_errors=True)
    return result.returncode, (out / 'log.txt').read_text(errors='replace'), journal


def main():
    out = neo98.output_directory('shell-vxd')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    checks = {}

    def check(name, condition):
        checks[name] = bool(condition)

    first = out / 'fixture'
    first.mkdir()
    drive = plain_fixture.drive_for(first)
    win16_fixture.assemble(ROOT / 'tools/shell_vxd_win16_fixture.asm', drive / 'SHVXD16.EXE', 'SHVXD16',
                           neo98.tool_environment(), ('KERNEL', 'USER', 'GDI', 'COMMCTRL'), stack=0x2000)
    lines, log = plain_fixture.run(first, binary, drive, 'C:\\SHVXD16.EXE', 'C:\\SHVXD16.TXT', 60)
    shutil.rmtree(drive, ignore_errors=True)
    entry = next((line for line in lines if line.startswith('entry ')), '')
    check(f'int 2Fh 1684h/17h hands out an entry: {entry}', entry and entry != 'entry 0000:0000')
    calls = [re.match(r'call ecx=(\w+) carry=(\d) eax=(\w+) ecx=(\w+) edx=(\w+) head=(\w+) name=(.*)$', line)
             for line in lines if line.startswith('call ')]
    check(f'function 104h answers seven times, as in Windows: {len(calls)}',
          len(calls) == len(GROUPS) and all(calls))
    if len(calls) == len(GROUPS) and all(calls):
        sent = [int(m[1], 16) for m in calls]
        back = [int(m[4], 16) for m in calls]
        check('ECX: 0 at first, then what came back, nonzero until the seventh, then 0',
              sent[0] == 0 and sent[1:] == back[:-1] and all(back[:-1]) and back[-1] == 0)
        check('carry clear, EAX 0 and EDX 104h each time',
              all(m[2] == '0' and int(m[3], 16) == 0 and int(m[5], 16) == 0x104 for m in calls))
        heads = [m[6] for m in calls]
        check(f'the groups 5, 3, 2, 4, 0Ah, 1, 0 and nothing else in the first 14h bytes: {heads}',
              heads == [group + '0' * 38 for group in GROUPS])
        check('no library of property sheets (no name at 14h)', all(m[7] == '' for m in calls))
    for wanted in BITMAPS:
        name = wanted.split()[0]
        got = next((line for line in lines if line.startswith(name + ' ')), None)
        check(f'{name}: {wanted}' + ('' if got == wanted else f' (got {got})'), got == wanted)
    got107 = [line for line in lines if line.startswith('vxd107.')]
    check('function 107h answers the version of each VxD as Windows 98 SE does' +
          ('' if got107 == VXD107 else f' (got {got107})'), got107 == VXD107)
    check('the program ends', lines[-1:] == ['MEASURE_DONE'])
    check('no fault box in the program', 'FAULT BOX' not in log)

    second = out / 'job'
    second.mkdir()
    code, log, journal = job(binary, second)
    check(f'RUNDLL PIFMGR.DLL,InitPIFRegEntries ends with 0: {code}', code == 0)
    check('no fault box and no stop in the job', 'FAULT BOX' not in log and not (second / 'reports').exists())
    entries = journal.count(b'MS-DOS Emulation\\AppCompat\\')
    check(f'AppCompat gets the entries of APPS.INF ({entries} writes), among them ZEPHYR.EXE',
          entries > 100 and b'MS-DOS Emulation\\AppCompat\\ZEPHYR.EXE' in journal)

    for name, passed in checks.items():
        print('ok  ' if passed else 'FAIL', name, flush=True)
    if not all(checks.values()):
        print('    logs:', first / 'log.txt', second / 'log.txt')
    print(f'shell vxd host: {sum(map(bool, checks.values()))} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    raise SystemExit(main())
