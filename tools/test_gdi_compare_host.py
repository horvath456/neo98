#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""GDI's geometry and records against Windows 98 SE, item by item.

tools/gdi_compare_fixture.c draws and records the same things in Neo98 that
it drew in Windows 98 SE under QEMU (one boot, 29 November 2026, 640 by 480
at 8 bits per pixel): the rectangles of elliptic, round-rect, polygon and
path regions, the pixels of Ellipse, RoundRect, Pie, Chord and Arc with thin
and wide pens, WidenPath's points and the pixels of StrokePath, the words of
a metafile per drawing call, EnumFontsA and EnumFontFamiliesA, GrayString
and DrawState with an output procedure, and SetMagicColors.
tools/gdi_compare_windows98.txt holds one digest per item of what Windows
wrote (the first 16 hex digits of the SHA-256 of the item's lines).

An item that differs fails the test unless KNOWN names it (by pattern,
with the reason; docs/GDI-COMPARE.md). SKIP names the cases the fixture
leaves out because Neo98 stops on them.

    build/analysis-venv/bin/python tools/test_gdi_compare_host.py [--no-build]
        [--windows FILE]   make tools/gdi_compare_windows98.txt from the
                           fixture's C:\\MEAS\\GDICMP.TXT of a Windows run
        [--keep]           leave build/gdi-compare/neo98.txt for a look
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
import collections
import fnmatch
import hashlib
import re
import shutil
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import plain_fixture  # noqa: E402

REFERENCE = ROOT / 'tools/gdi_compare_windows98.txt'

# Cases of the fixture that stop Neo98 (C:\MEAS\SKIP.TXT).
SKIP = []

# Items that may differ from Windows 98, by pattern, with the reason
# (docs/GDI-COMPARE.md). A known item that matches is reported, not failed:
# one pattern covers cases of which some come out the same.
WIDEN = 'WidenPath and wide pens: Windows widens in 28.4 fixed point with its own pen polygons ' \
        '(GDI.EXE segments 33, 36 and 32), Neo98 with an outline of its own'
GARBAGE = 'bytes Windows copies from beyond its own buffer'
MONO = "the intermediate bitmap: Windows draws through USER's monochrome 320 by 18 bitmap, " \
       'Neo98 through a colour bitmap of the item\'s size'
KNOWN = {
    'rr 5x5 -6,6': 'a negative corner width with a corner higher than the rectangle: Windows makes the corner lower',
    'rr 6x6 -6,6': 'the same',
    'rr 3x2 -6,6': 'the same',
    'rr 2x5 -6,6': 'the same',
    'widen *': WIDEN, 'widen-pen* *': WIDEN, 'widenrgn *': WIDEN, 'miter? f?': WIDEN,
    'stroke *': WIDEN, 'strokefill *': WIDEN, 'direct *': WIDEN, 'stroke-pen* *': WIDEN, 'direct-pen* *': WIDEN,
    'RoundRect-w? *': WIDEN, 'Pie-w? *': WIDEN, 'Ellipse-in? *': WIDEN,
    'M5 brush-pattern': GARBAGE + ' (the padding of the DIB rows)',
    'M6 brush-dib': GARBAGE + ' (16 bytes after the packed DIB)',
    'M7 font': GARBAGE + ' (after the face name)',
    'M8 font-variants': GARBAGE + ' (after the face name)',
    'M48 bitblt': GARBAGE + ' (the padding of the DIB rows)',
    'M49 stretchblt': GARBAGE + ' (the padding of the DIB rows)',
    'M9 fillrgn': "META_CREATEREGION carries Windows' object counter and " + GARBAGE,
    'M11 invertrgn': 'the same', 'M12 paintrgn': 'the same', 'M13 selectcliprgn': 'the same',
    'M14 selectobject-rgn': 'the same',
    'EnumFontFamiliesExA default': 'DEFAULT_CHARSET lists a TrueType face once per character set it covers',
    'GrayString?': MONO, 'GrayString?-pixels': MONO,
    'DrawState1': MONO, 'DrawState2': MONO, 'DrawState3': MONO, 'DrawState4': MONO, 'DrawState6': MONO,
    'DrawState8': MONO, 'DrawState10': MONO, 'DrawState1-pixels': MONO, 'DrawState2-pixels': MONO,
    'DrawState3-pixels': MONO, 'DrawState4-pixels': MONO, 'DrawState6-pixels': MONO,
    'DrawState8-pixels': MONO, 'DrawState10-pixels': MONO,
    'magic *': 'the run starts at 32 bits per pixel and switches to 8; the display of Windows 98 under '
               'QEMU was at 8 bits from the start, its system palette another',
    'system before': 'the same', 'display *': 'the same',
}

END = re.compile(r'( n=| box=| path n=| bytes=| empty| none| failed| = | gray\(| state\(| err=| at \d|$)')


def items(text: str) -> collections.OrderedDict:
    """Item name -> its lines: a line without a leading space opens an item,
    the indented lines after it belong to it."""
    out = collections.OrderedDict()
    key = None
    for line in text.splitlines():
        if line.startswith('== '):
            key = None
            continue
        # Windows 98 leaves what was in the buffer as the full name and the
        # style of a raster face in EnumFontFamiliesA.
        if " t=1 " in line and " full='" in line:
            line = re.sub(r" full='.*' style='.*'$", ' full=? style=?', line)
        if not line.startswith(' '):
            key = line[:END.search(line).start()]
            out[key] = [line]
        elif key is not None:
            out[key].append(line)
    return out


def digest(lines) -> str:
    return hashlib.sha256('\n'.join(lines).encode('latin-1', 'replace')).hexdigest()[:16]


def write_reference(source: Path):
    found = items(source.read_bytes().decode('latin-1'))
    REFERENCE.write_text(''.join(f'{k}\t{digest(v)}\n' for k, v in found.items()))
    print(f'{REFERENCE}: {len(found)} items')


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--no-build', action='store_true')
    ap.add_argument('--windows', type=Path)
    ap.add_argument('--keep', action='store_true')
    args = ap.parse_args()
    if args.windows:
        write_reference(args.windows)
        return 0
    out = neo98.output_directory('gdi-compare')
    out.mkdir(parents=True, exist_ok=True)
    binary = ROOT / 'build/native-app/neo98-host'
    if not args.no_build:
        binary = build_host()
    exe = out / 'GDICMP.EXE'
    plain_fixture.build('gdi_compare_fixture.c', exe)
    drive = plain_fixture.drive_for(out)
    (drive / 'MEAS').mkdir(exist_ok=True)
    shutil.copy(exe, drive / 'MEAS' / 'GDICMP.EXE')
    (drive / 'MEAS' / 'SKIP.TXT').write_text(' '.join(SKIP))
    lines, log = plain_fixture.run(out, binary, drive, r'C:\MEAS\GDICMP.EXE', r'C:\MEAS\GDICMP.TXT',
                                   seconds=600)
    text = '\n'.join(lines)
    if args.keep:
        (out / 'neo98.txt').write_text(text + '\n')
    shutil.rmtree(drive, ignore_errors=True)
    reference = dict(l.split('\t') for l in REFERENCE.read_text().splitlines() if l)
    found = items(text)
    skipped = set(SKIP)
    sections = {'R': ('ell', 'rr', 'poly', 'polypoly'), 'G': ('GrayString', 'DrawState'),
                'C': ('display', 'magic', 'system', 'to', 'back')}
    per = collections.Counter()
    same = collections.Counter()
    unexpected, fixed, missing = [], [], []
    for key, want in reference.items():
        category = key.split()[0]
        if category in skipped or any(category.startswith(p) for s in skipped for p in sections.get(s, ())):
            continue
        known = next((p for p in KNOWN if fnmatch.fnmatchcase(key, p)), None)
        per[category] += 1
        if key not in found:
            if not known:
                missing.append(key)
            continue
        if known and digest(found[key]) != want:
            continue
        if digest(found[key]) == want:
            same[category] += 1
            if known:
                fixed.append(key)
        elif not known:
            unexpected.append(key)
    for category in per:
        print(f'{category:22} {same[category]:5}/{per[category]:<5} as Windows 98')
    for key in missing:
        print(f'MISSING {key}')
    for key in unexpected:
        print(f'DIFFERS {key}')
    if fixed:
        print(f'{len(fixed)} items KNOWN allows to differ are the same')
    if 'MEASURE_DONE' not in log and not lines:
        print(log[-3000:])
    total, matched = sum(per.values()), sum(same.values())
    print(f'{matched} of {total} items as Windows 98, {len(KNOWN)} known patterns')
    return 1 if unexpected or missing else 0


if __name__ == '__main__':
    sys.exit(main())
