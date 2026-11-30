#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The character sets of the font enumeration and the Font dialog's Script list
against Windows 98 SE.

tools/font_script_fixture.c lists EnumFontFamiliesExA with DEFAULT_CHARSET and
other sets, with and without a face (a TrueType face once per character set
of its OS/2 code page ranges, Thai with an empty script), the Script list of
ChooseFontA for ten faces (Tahoma: eight scripts, Thai left out), and the size
of the monochrome bitmap DrawState hands an output procedure before and after
larger items (320 by 18, grown, never smaller). tools/font_script_windows98.txt
is what Windows 98 SE wrote (one boot under QEMU, 30 November 2026); every line
must be the same.

    build/analysis-venv/bin/python tools/test_font_script_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if _sys.platform != 'linux':
        print('SKIP: this test requires the Linux host')
        _sys.exit(77)
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
        _sys.exit(77)

import argparse
import difflib
import shutil
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import plain_fixture  # noqa: E402

REFERENCE = ROOT / 'tools/font_script_windows98.txt'


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--no-build', action='store_true')
    args = ap.parse_args()
    out = neo98.output_directory('font-script')
    out.mkdir(parents=True, exist_ok=True)
    binary = ROOT / 'build/native-app/neo98-host'
    if not args.no_build:
        binary = build_host()
    exe = out / 'FONTSCR.EXE'
    plain_fixture.build('font_script_fixture.c', exe, libraries=('kernel32', 'user32', 'gdi32', 'comdlg32'))
    drive = plain_fixture.drive_for(out)
    (drive / 'MEAS').mkdir(exist_ok=True)
    shutil.copy(exe, drive / 'MEAS' / 'FONTSCR.EXE')
    lines, log = plain_fixture.run(out, binary, drive, r'C:\MEAS\FONTSCR.EXE', r'C:\MEAS\FONTSCR.TXT', seconds=120)
    shutil.rmtree(drive, ignore_errors=True)
    want = REFERENCE.read_text().splitlines()
    sections = {'E': 'EnumFontFamiliesExA', 'D': 'the Script list of ChooseFontA', 'G': "DrawState's bitmap"}
    failed = 0

    def section(text, tag):
        found, inside = [], False
        for line in text:
            if line.startswith('== '):
                inside = line == f'== {tag}'
                continue
            if inside and line != 'done':
                found.append(line)
        return found

    for tag, name in sections.items():
        a, b = section(want, tag), section(lines, tag)
        same = a == b and bool(a)
        print(('ok  ' if same else 'FAIL'), f'{name}: {len(a)} lines as Windows 98 wrote them')
        if not same:
            failed += 1
            for line in list(difflib.unified_diff(a, b, 'windows98', 'neo98', lineterm='', n=1))[:20]:
                print('    ', line)
    if not lines:
        print(log[-2000:])
        failed += 1
    print(f'font script host: {len(sections) - failed} of {len(sections)} sections as Windows 98')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
