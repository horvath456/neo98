#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""lstrcmpA and lstrcmpiA compare by the order of the system's locale.

KERNEL32 of Windows 98 answers CompareStringA of that locale less 2: small
letters before their capitals, letters by the alphabet and not by their code,
a hyphen only when nothing else differs. The port compared the bytes. The
SETUPAPI.DLL that DirectX 7 brings along keeps the names of an INF sorted with
lstrcmpA and looks them up with lstrcmpiA; with the bytes it found "CopyFiles"
where it looked for "copyfiles", took the section for empty, and the setup of
DirectX 7 ended with success without a single file copied (the demo of Deus
Ex, issue #89).

No string is error 87 and -2, a string that cannot be read error 87 and -1.
The answers are those of KERNEL32's code; the order of the characters is the
one of CompareStringA (tools/test_compare_locale_host.py).

    build/analysis-venv/bin/python tools/test_lstrcmp_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
        _sys.exit(77)

import shutil
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import plain_fixture  # noqa: E402

EXPECTED = {
    'same': '0 0', 'case': '-1 0', 'case_back': '1 0', 'capital_later_letter': '1 1',
    'underscore': '-1 -1', 'digits': '-1 -1', 'digit_letter': '-1 -1',
    'hyphen': '1 1', 'hyphen_back': '-1 -1', 'hyphen_other': '1 1',
    'umlaut': '1 1', 'umlaut_b': '-1 -1', 'umlaut_case': '1 0', 'sharp_s': '0 0',
    'shorter': '-1 -1', 'empty': '-1 -1', 'both_empty': '0 0',
    'null_left': '-2/87 -2/87', 'null_right': '-2/87 -2/87', 'null_both': '-2/87 -2/87',
    'no_page': '-1/87 -1/87', 'no_end': '-1/87 -1/87', 'no_end_but_other': '1 1',
}


def main():
    out = neo98.output_directory('lstrcmp')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = plain_fixture.drive_for(out)
    plain_fixture.build('lstrcmp_fixture.c', drive / 'LSTRCMP.EXE')
    lines, _ = plain_fixture.run(out, binary, drive, 'C:\\LSTRCMP.EXE', 'C:\\LSTRCMP.TXT', 60)
    shutil.rmtree(drive, ignore_errors=True)
    got = dict(line.split('=', 1) for line in lines if '=' in line)
    failed = 0
    for name, expected in EXPECTED.items():
        answer = got.get(name, '').strip()
        failed += answer != expected
        print('ok  ' if answer == expected else 'FAIL', f'{name}: {answer} (expected {expected})')
    failed += 'done' not in got
    print(f'200000 calls of lstrcmpiA took {got.get("time")} ms')
    print(f'lstrcmp host: {"passed" if not failed else str(failed) + " failed"}')
    if failed:
        print('    log:', out / 'log.txt')
    return 1 if failed else 0


if __name__ == '__main__':
    raise SystemExit(main())
