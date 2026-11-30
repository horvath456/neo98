#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The values of the user's locale stay what the session read first.

tools/locale_cache_fixture.c writes sDecimal and sList into
HKCU\\Control Panel\\International itself and reads the separators and
GetNumberFormatA in its own process, in a process it starts, after
WM_SETTINGCHANGE and WM_WININICHANGE, then sets the thousands separator with
SetLocaleInfoA. EXPECTED is the same program in Windows 98 SE under QEMU
(29 November 2026): KERNEL32 keeps the values it read for the session, and
only SetLocaleInfoA changes them (docs/LOCALES.md). Neo98 read the registry
for every answer.

    build/analysis-venv/bin/python tools/test_locale_cache_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
        _sys.exit(77)

import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import plain_fixture  # noqa: E402
import win98_c  # noqa: E402

EXPECTED = '''
loc.first decimal=[.]
loc.regwrite decimal=[.] list=[,] thousand=[,] number=[1,234.50]
loc.child decimal=[.] list=[,] number=[1,234.50]
loc.settingchange decimal=[.] list=[,] thousand=[,] number=[1,234.50]
loc.child2 decimal=[.] list=[,] number=[1,234.50]
loc.wininichange decimal=[.] list=[,] thousand=[,] number=[1,234.50]
loc.set=1
loc.setlocale decimal=[.] list=[,] thousand=[;] number=[1;234.50]
loc.child3 decimal=[.] list=[,] number=[1;234.50]
loc.reg.sThousand=[;]
loc.set2=1
loc.setdecimal decimal=[.] list=[,] thousand=[;] number=[1;234.50]
loc.restored decimal=[.] list=[,] thousand=[,] number=[1,234.50]
MEASURE_DONE
'''


def main():
    pristine = win98_c.use_pristine()
    if win98_c.kernel_version(pristine)[:2] != (4, 10):
        print('SKIP: the lines are measured in Windows 98 SE')
        return 77
    out = neo98.output_directory('locale-cache')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = plain_fixture.drive_for(out)
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/locale_cache_fixture.c'), '-ffreestanding',
                    '-fno-builtin', '-nostartfiles', '-nostdlib', '-Wl,-e,_mainCRTStartup', '-mwindows',
                    '-march=pentium', '-mno-sse', '-mno-mmx', '-Wl,--major-subsystem-version,4', '-lkernel32',
                    '-luser32', '-ladvapi32', '-o', str(drive / 'LOCCACHE.EXE')], check=True)
    got, log = plain_fixture.run(out, binary, drive, 'C:\\LOCCACHE.EXE', 'C:\\LOCCACHE.TXT', 90)
    shutil.rmtree(drive, ignore_errors=True)
    want = EXPECTED.strip().splitlines()
    failed = 0
    for index, line in enumerate(want):
        mine = got[index] if index < len(got) else None
        okay = mine == line
        failed += not okay
        print(f"{'ok  ' if okay else 'FAIL'} {line}")
        if not okay:
            print(f'     Neo98: {mine}')
    if len(got) != len(want):
        print(f'FAIL Neo98 wrote {len(got)} lines, Windows {len(want)}')
        failed += 1
    if failed:
        print(f'locale cache host: {failed} checks fail; log: {out / "log.txt"}')
        return 1
    print(f'locale cache host: all {len(want)} lines as Windows 98 SE answers them')
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
