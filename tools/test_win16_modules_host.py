#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""What SimTower and the setup toolkit it comes with ask of KERNEL, GDI, USER.

The setup (Microsoft's 16-bit setup toolkit, in many programs of 1993 to
1996) and the game stopped in Neo98 one after the other for these reasons,
which tools/modules_win16_fixture.asm asks for one by one:

  start      SETUP.EXE makes the folder it unpacked into the current
             directory through DOS (INT 21h, 3Bh) and starts _MSTEST.EXE
             there by its bare name. WinExec looked in the directory of
             before: "Insufficient memory or disk space"
  other      it waits while GetModuleHandle finds the program it started.
             KRNL386 has one list of modules for all tasks; a program found
             only its own, and SETUP deleted the files of the running setup
  library    LoadLibrary starts the libraries the new one imports before it
             (they may import each other). They were loaded and never started:
             "Out Of Memory"
  resources  the game has 320 resources, there was room for 64, and it asks
             for its palettes by a type that has its name in the name table
             of the file only
  dib        WinG hands out the bits of CreateDIBSection (GDI.489) and the
             game steps through them 64 KB at a time with __AHSHIFT, but
             there was one selector for all of them
  topmost    the game shows its tools and hints with SetWindowPos,
             HWND_TOPMOST and SWP_SHOWWINDOW. The word FFFFh was taken for a
             window, from the program and from its answer to
             WM_WINDOWPOSCHANGING, and nothing was shown
  descriptor the game's copy loops make their own code segment one of 32 bits
             with DPMI 000Ch and run on in it. On the Mac the emulated
             processor kept the old size, and the game never left the loop

    build/analysis-venv/bin/python tools/test_win16_modules_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if not _shutil.which('nasm'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs nasm')
        _sys.exit(77)

import shutil
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import plain_fixture  # noqa: E402
import win16_fixture  # noqa: E402

EXPECTED = '''
start|1|M16\\SUB
kid|M16\\SUB
other|1,1|0,0
library|1|inner 1|outer 1
resources|200|clut 1024|picture 48
dib|offset 0|limits 255999,59391|pixels 0000ff,0000ff|deleted 0
topmost|18|0|18
descriptor|1,1|1,2
done
MEASURE_DONE
'''


def name_table():
    """RT_NAMETABLE: type and number of a resource and the names of both."""
    table = b''
    for kind, number, kind_name, name in ((5000, 1000, b'CLUT', b''), (10, 777, b'', b'PICTURE')):
        names = kind_name + b'\0' + name + b'\0'
        table += struct.pack('<3H', 6 + len(names), 0x8000 | kind, 0x8000 | number) + names
    return table + struct.pack('<H', 0)


def files(folder: Path):
    """The programs and libraries of the fixture in `folder`."""
    source = ROOT / 'tools/modules_win16_fixture.asm'
    environment = neo98.tool_environment()
    resources = [(10, number, bytes(16)) for number in range(1, 201)]
    resources += [(10, 777, bytes(48)), (5000, 1000, bytes(1024)), (15, 1, name_table())]
    (folder / 'SUB').mkdir(parents=True)
    win16_fixture.assemble(source, folder / 'MODS16.EXE', 'MODS16', environment, ('KERNEL', 'USER', 'GDI'),
                           resources=resources, stack=0x2000)
    win16_fixture.assemble(source, folder / 'SUB/KID16.EXE', 'KID16', environment, stack=0x2000, define='KID')
    for name, other in (('OUTER', 'INNER16'), ('INNER', 'OUTER16')):
        win16_fixture.assemble(source, folder / f'{name}16.DLL', f'{name}16', environment, ('KERNEL', 'USER', other),
                               library=True, define=name, exports=(('ANSWER', 3),))


def main():
    out = neo98.output_directory('win16-modules')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = plain_fixture.drive_for(out)
    files(drive / 'M16')
    got, _ = plain_fixture.run(out, binary, drive, 'C:\\M16\\MODS16.EXE', 'C:\\M16\\RESULT.TXT', 120)
    shutil.rmtree(drive, ignore_errors=True)
    want = EXPECTED.strip().splitlines()
    failed = len(got) != len(want)
    for index, line in enumerate(want):
        mine = got[index] if index < len(got) else None
        print('ok  ' if mine == line else 'FAIL', line)
        if mine != line:
            print('     Neo98:', mine)
            failed = True
    if failed:
        print(f'win16 modules host: failed; log: {out / "log.txt"}')
        return 1
    print(f'win16 modules host: all {len(want)} lines as expected')
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
