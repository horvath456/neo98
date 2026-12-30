#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""How much a list box holds, and a string pointer that leads nowhere, as
Windows 98 SE answers them.

tools/listbox_limits_win16_fixture.asm (a list box of a 16-bit program) and
tools/listbox_limits_fixture.c (of a 32-bit one) write one line per
measurement; EXPECTED16 and EXPECTED32 are the same programs in Windows 98
SE under QEMU (the 16-bit one started the 32-bit one there, the lines came
over COM1).

- A list box holds 32736 items, in a 16-bit and in a 32-bit program, with
  strings or of a count only; one more answers LB_ERR (not LB_ERRSPACE), and
  a deleted item makes room again. Neo98 held 1024 items and answered
  LB_ERRSPACE.
- LB_SETCOUNT to 32767 answers LB_OKAY and makes 32736 items; more answers
  LB_ERR. LB_INITSTORAGE of an empty list answers the number of items asked
  for, LB_ERRSPACE for more than the list holds (Neo98: 1024).
- A process makes as many list boxes as it asks for (300 here); Neo98 had
  room for 64, and the 65th list box answered nothing.
- LB_ADDSTRING and LB_INSERTSTRING with a string pointer to memory that is
  not there (3039h) add an empty item, LB_FINDSTRING with it finds nothing;
  Neo98 ended the program ("Guest read violates page protection").

    build/analysis-venv/bin/python tools/test_listbox_limits_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    _missing = [_t for _t in ['nasm', 'i686-w64-mingw32-gcc'] if not _shutil.which(_t)]
    if _missing:  # this test builds its fixtures with them; docs/BUILDING.md
        print('SKIP: needs ' + ', '.join(_missing))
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
import win16_fixture  # noqa: E402
import win98_c  # noqa: E402

EXPECTED16 = r'''
list16.count=32736,answer=-1,getcount=32736,insert=-1,delete=32735,add=32735,count=32736
DONE16
'''

EXPECTED32 = r'''
list32.count=32736,answer=-1,getcount=32736,insert=-1,delete=32735,add=32735,count=32736
storage.few=100,many=-2,count=0
setcount 32767=0/32736 32768=-1/32736 40000=-1/32736 100=0/100
many.made=300,added=300
bad.add=0,count=1/0/0/00aaaaaa,insert=0,count=2/0/0/00aaaaaa,find=-1,null=2,count=3/0/0/00aaaaaa
bad.sorted=0,count=3/0/0/00aaaaaa
MEASURE_DONE
'''


def run(binary, out, pristine, program, written_name, deadline):
    """The lines one fixture writes in a run of its own on a copy of drive C:."""
    drive = out / 'c'
    shutil.rmtree(drive, ignore_errors=True)
    subprocess.run([*__import__('test_support').CLONE, f'{pristine}/.', str(drive)], check=True)
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    shutil.copyfile(out / program, drive / program)
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE=str(deadline),
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    for name in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(name, None)
    with (out / f'log-{program}.txt').open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', f'C:\\{program}', '--quiet',
                        '--system-tree', str(drive), '--drive-c', str(drive), '--registry', str(out / 'c.registry'),
                        '--crash-report-dir', str(out / 'reports')], cwd=out, env=env, stdout=log,
                       stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=deadline + 60)
    written = win98_c.path(f'C:\\{written_name}', drive)
    got = written.read_text(errors='replace').replace('\r', '').splitlines() if written else []
    shutil.rmtree(drive, ignore_errors=True)
    return got


def compare(expected, got):
    failed = 0
    for index, line in enumerate(expected):
        have = got[index] if index < len(got) else None
        okay = have == line
        failed += not okay
        print(f"{'ok  ' if okay else 'FAIL'} {line}")
        if not okay:
            print(f'     Neo98: {have}')
    return failed


def main():
    pristine = win98_c.use_pristine()
    out = neo98.output_directory('listbox-limits')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    win16_fixture.assemble(ROOT / 'tools/listbox_limits_win16_fixture.asm', out / 'LBLIM16.EXE', 'LBLIM16',
                           neo98.tool_environment(), modules=('KERNEL', 'USER'), stack=0x2000)
    # Built as for the real Windows under QEMU: no SSE, subsystem 4.0.
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/listbox_limits_fixture.c'), '-ffreestanding',
                    '-fno-builtin', '-nostartfiles', '-nostdlib', '-Wl,-e,_mainCRTStartup', '-mwindows',
                    '-march=pentium', '-mno-sse', '-mno-mmx', '-Wl,--major-subsystem-version,4',
                    '-lkernel32', '-luser32', '-lgdi32', '-o', str(out / 'LBLIM.EXE')], check=True)
    first = run(binary, out, pristine, 'LBLIM16.EXE', 'LBLIM16.TXT', 120)
    second = run(binary, out, pristine, 'LBLIM.EXE', 'LBLIM\\RESULT.TXT', 180)
    expected = EXPECTED16.strip().splitlines(), [l for l in EXPECTED32.strip().splitlines() if l != 'MEASURE_DONE']
    failed = compare(expected[0], first) + compare(expected[1], second)
    total = len(expected[0]) + len(expected[1])
    if failed:
        print(f'list box limits: {failed} of {total} lines differ; logs in {out}')
        return 1
    print(f'list box limits: all {total} lines as Windows 98 SE answers them')
    return 0


if __name__ == '__main__':
    sys.exit(main())
