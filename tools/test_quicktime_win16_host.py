#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""What QuickTime 2.1 for Windows (16 bits) asks of KERNEL, USER and TOOLHELP.

Its setup and its player stopped in Neo98 one after the other for these
reasons (issue #108), which tools/quicktime_win16_fixture.asm asks for one by
one:

  modules    the timer callback of QTIM.DLL tests the handle GetModuleHandle
             gave it for TIMER with VERR and does nothing without one, so a
             movie opened and never moved. KRNL386 has no such module: it
             answers the code segment of the caller for TIMER, and 1 for MSDOS
  driver     QTIM.DLL calls SetPaletteTranslate of the display driver itself
             before it draws a frame
  refuse     a component whose LibMain answers zero is left out; the port ended
             the whole program
  stack      SwitchStackTo and SwitchStackBack were missing
  hooks      the setup's own hook and that of QTNOTIFY.EXE see the same
             message; the second one got the record of the first as if it were
             one of 32 bits, and the setup ended with a page fault
  exit       QTNOTIFY.EXE asks TOOLHELP for notifications and ends through
             DOS (INT 21h, 4Ch); that end counted as a crash

The answers for TIMER and MSDOS are those of the code of KRNL386.EXE in
Windows 98 SE.

    build/analysis-venv/bin/python tools/test_quicktime_win16_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if not _shutil.which('nasm'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs nasm')
        _sys.exit(77)

import shutil
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import plain_fixture  # noqa: E402
import win16_fixture  # noqa: E402

EXPECTED = '''
modules|1|1|0
driver|1|1
refuse|1
stack|1,1|1,1
hooks|1|1|1
exit|1|0
done
MEASURE_DONE
'''


def files(folder: Path):
    """The programs and the library of the fixture in `folder`."""
    source = ROOT / 'tools/quicktime_win16_fixture.asm'
    environment = neo98.tool_environment()
    folder.mkdir(parents=True)
    win16_fixture.assemble(source, folder / 'QT16.EXE', 'QT16', environment, stack=0x2000)
    win16_fixture.assemble(source, folder / 'QTKID16.EXE', 'QTKID16', environment, ('KERNEL', 'USER', 'TOOLHELP'),
                           stack=0x2000, define='KID')
    win16_fixture.assemble(source, folder / 'REFUSE16.DLL', 'REFUSE16', environment, library=True, define='REFUSE')


def main():
    out = neo98.output_directory('quicktime-win16')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = plain_fixture.drive_for(out)
    files(drive / 'QT16')
    got, log = plain_fixture.run(out, binary, drive, 'C:\\QT16\\QT16.EXE', 'C:\\QT16\\RESULT.TXT', 120)
    shutil.rmtree(drive, ignore_errors=True)
    want = EXPECTED.strip().splitlines()
    failed = len(got) != len(want)
    for index, line in enumerate(want):
        mine = got[index] if index < len(got) else None
        print('ok  ' if mine == line else 'FAIL', line)
        if mine != line:
            print('     Neo98:', mine)
            failed = True
    quiet = 'FAULT BOX' not in log and 'CRASHREPORT' not in log
    print('ok  ' if quiet else 'FAIL', 'no program ended with a fault')
    if failed or not quiet:
        print(f'quicktime win16 host: failed; log: {out / "log.txt"}')
        return 1
    print(f'quicktime win16 host: all {len(want)} lines as expected')
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
