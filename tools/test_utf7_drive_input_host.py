#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""UTF-7, GetDriveTypeA after SetFileApisToOEM and SendInput with
INPUT_HARDWARE as Windows 98 SE answers them.

tools/utf7_drive_input_fixture.c, run on a copy of drive C:, writes its
lines into C:\\MEAS\\UDI.TXT; under QEMU (tools/measure_original.py, 29
November 2026) Windows 98 SE wrote the lines below. Neo98 stopped the
program at each of the three before (UTF-7 and the OEM name were not ported,
INPUT_HARDWARE neither).

    build/analysis-venv/bin/python tools/test_utf7_drive_input_host.py [--no-build]
"""
import sys as _sys
from test_support import skip as _skip
if __name__ == '__main__':
    import shutil as _shutil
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

EXPECTED98 = r'''
utf7 mb2wc[0] n=12 err=0 w=4800690020004d006f006d0020002d003a262d0021000000 size=12
utf7 mb2wc[1] n=4 err=0 w=e5652c679e8a0000 size=4
utf7 mb2wc[2] n=5 err=0 w=4100622291032e000000 size=5
utf7 mb2wc[3] n=2 err=0 w=2b000000 size=2
utf7 mb2wc[4] n=4 err=0 w=6100620063000000 size=4
utf7 mb2wc[5] n=1 err=0 w=0000 size=1
utf7 mb2wc[6] n=6 err=0 w=61007e0062005c0063000000 size=6
utf7 mb2wc[7] n=4 err=0 w=e5652c679e8a0000 size=4
utf7 mb2wc[8] n=2 err=0 w=21000000 size=2
utf7 mb2wc[9] n=3 err=0 w=610078000000 size=3
utf7 mb2wc[10] n=2 err=0 w=61000000 size=2
utf7 mb2wc[11] n=6 err=0 w=61006200630080ffffff0000 size=6
utf7 mb2wc[12] n=1 err=0 w=0000 size=1
utf7 mb2wc flags1 n=0 err=1004
utf7 mb2wc count4 n=1 err=0 w=e565
utf7 mb2wc small n=0 err=122
utf7 wc2mb[0] n=20 err=0 b=4869204d6f6d202d2b4a6a6f2d2d2b4143452d00 size=20
utf7 wc2mb[1] n=11 err=0 b=2b5a65566e4c4971652d00 size=11
utf7 wc2mb[2] n=11 err=0 b=412b496d49446b512d2e00 size=11
utf7 wc2mb[3] n=3 err=0 b=2b2d00 size=3
utf7 wc2mb[4] n=16 err=0 b=612b4148342d622b4146772d630d0a00 size=16
utf7 wc2mb[5] n=7 err=0 b=2b494b772d7800 size=7
utf7 wc2mb[6] n=58 err=0 b=612b414345414967416a414351414a51416d41436f414f7741384144304150674241414673415851426541463841594142374148774166512d00 size=58
utf7 wc2mb[7] n=10 err=0 b=2b3241446341412d7800 size=10
utf7 wc2mb default n=0 err=87
utf7 wc2mb used n=0 err=87 used=7
utf7 wc2mb flags400 n=0 err=1004
utf7 wc2mb small n=0 err=122
utf7 wc2mb count2 n=8 err=0 b=2b5a65566e4c412d
drive made=1 ansi(e4)=1 root=3 meas=1 oem(84)=1 oem(e4)=1 oemroot=3 x=1
hardware ret=1 err=0
hardware queued hwnd=1 msg=405 w=0 l=340012
hardware got msg=405 w=0 l=340012
MEASURE_DONE
'''


def main():
    pristine = win98_c.use_pristine()
    if win98_c.kernel_version(pristine) < (4, 10):
        _skip('measured in Windows 98 SE; Windows 95 has neither SendInput nor INPUT_HARDWARE')
    out = neo98.output_directory('utf7-drive-input')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    program = out / 'UDI.EXE'
    # Built as for the real Windows under QEMU: no SSE, subsystem 4.0.
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/utf7_drive_input_fixture.c'), '-ffreestanding',
                    '-fno-builtin', '-nostartfiles', '-nostdlib', '-Wl,-e,_mainCRTStartup', '-mwindows',
                    '-march=pentium', '-mno-sse', '-mno-mmx', '-Wl,--major-subsystem-version,4',
                    '-lkernel32', '-luser32', '-lgdi32', '-ladvapi32', '-o', str(program)], check=True)
    drive = out / 'c'
    subprocess.run([*__import__('test_support').CLONE, f'{pristine}/.', str(drive)], check=True)
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    shutil.copyfile(program, drive / 'UDI.EXE')
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='60',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    for name in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(name, None)
    try:
        with (out / 'log.txt').open('wb') as log:
            subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\UDI.EXE', '--quiet',
                            '--system-tree', str(drive), '--drive-c', str(drive), '--registry',
                            str(out / 'c.registry'), '--crash-report-dir', str(out / 'reports')],
                           cwd=out, env=env, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL,
                           timeout=120)
        written = win98_c.path('C:\\MEAS\\UDI.TXT', drive)
        got = written.read_text(errors='replace').replace('\r', '').splitlines() if written else []
    finally:
        shutil.rmtree(drive, ignore_errors=True)
    expected = EXPECTED98.strip().splitlines()
    failed = 0
    for index, line in enumerate(expected):
        have = got[index] if index < len(got) else None
        okay = have == line
        failed += not okay
        print(f"{'ok  ' if okay else 'FAIL'} {line[:110]}")
        if not okay:
            print(f'     Neo98: {have}')
    if failed:
        print(f'UTF-7, drive type and hardware input: {failed} of {len(expected)} lines differ; logs in {out}')
        return 1
    print(f'UTF-7, drive type and hardware input: all {len(expected)} lines as Windows 98 SE answers them')
    return 0


if __name__ == '__main__':
    sys.exit(main())
