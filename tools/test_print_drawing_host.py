#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Every drawing call on a printer DC, and a banding printer.

tools/print_draw_fixture.c prints two pages with the drawing calls of GDI32
(shapes, lines and curves, regions and pixels, paths, bitmaps; text in device
and TrueType fonts, aligned, opaque, clipped) to a plain file name, which GDI
writes without asking. It ran on Windows 98 SE under QEMU with Apple
LaserWriter II NT (PSCRIPT.DRV) in two variants, US Letter portrait and A4
landscape with two collated copies, and with Generic / Text Only (TTY.DRV over
UNIDRV, which bands). The checks are what Windows 98 answered and wrote:

- the answer of every call, line by line as the fixture logs them;
- lines of the PostScript job: the shapes as PSCRIPT writes the Output styles
  GDI gives it (an ellipse's rectangle inclusive, a polygon closed, Beziers as
  curves, a shape inside the clip without a clip), the clip rectangle GDI
  gives a string (one maximum character width before it, count + 1 after it),
  monochrome blits as imagemasks, the clip of StretchDIB cut by the
  destination, the tiles of a pattern brush;
- the job of the text-only printer, byte for byte (its SHA-256).

Neo98 stopped the fixture at StretchDIBits and the others before, and at
StartDoc for the text-only printer. Not checked: the rows of the elliptic
region and the corners of the widened path, where GDI's region and WidenPath
of Neo98 differ from Windows 98 by a pixel (docs/KNOWN-GAPS.md).

    python3 tools/test_print_drawing_host.py [--no-build] [--keep]
"""
from __future__ import annotations

import sys as _sys
import shutil as _shutil
if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture; docs/BUILDING.md
    print('SKIP: needs i686-w64-mingw32-gcc')
    _sys.exit(77)

import argparse
import hashlib
import re
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import win98_c  # noqa: E402
from test_device_manager_host import failures, host  # noqa: E402

PS = 'Apple LaserWriter II NT'
TTY = 'Generic / Text Only'

# The answers on Windows 98 SE, page 1 and 2 of the letter variant.
ANSWERS = '''DocumentProperties size 844
DocumentProperties out 1
devmode fields 0000671f orientation 1 paper 1 copies 1 collate 0
CreateDC 1
caps dpi 300 300 page 2421 3229 raster 2a39 curves 03ff lines 00f2 polygons 00ff text 1fff
SaveDC 2
RestoreDC 2
StartDoc 1
StartPage 1
TextOut head 1
Rectangle 1
Ellipse 1
RoundRect 1
Arc 1
Pie 1
Chord 1
Polygon 1
PolyBezier 1
PolylineTo 1
PolyBezierTo 1
PolyPolyline 1
Polyline 1
FillRgn 1
PaintRgn 1
FrameRgn 1
SetPixel 0
SetPixelV 1
FloodFill 0
ExtFloodFill 0
PatBlt 1
StrokePath 1
FillPath 1
StrokeAndFillPath 1
DrawEscape 0
memory dc 1 bitmap 1
BitBlt 1
StretchBlt 1
StretchDIBits 16
SetDIBitsToDevice 16
PatBlt pattern 1
EndPage 1
StartPage 1
TextOut head 1
TextOut 1
face Courier New -> Courier New
TextOut 1
face Arial -> Arial
TextOut 1
face Times New Roman -> Times New Roman
TextOut 1
TextOut right 1
TextOut centre 1
ExtTextOut opaque 1
TextOut clipped 1
EndPage 1
EndDoc 1
DeleteDC 1
PRDRAW done'''.split('\n')
LANDSCAPE = {
    'devmode fields 0000671f orientation 2 paper 9 copies 2 collate 0',
    'caps dpi 300 300 page 3421 2346 raster 2a39 curves 03ff lines 00f2 polygons 00ff text 1fff',
}
# Lines PSCRIPT wrote on Windows 98 for page 1 and 2, in this order.
LETTER_LINES = [
    '150 150 N M 300 300 rr : 0.502 0.502 0.502 sco O ; 6 Lw 0 Lc 0 Lj solid 0 0 0 sco K',
    'N 689 299 149.500 360 0 An C : 0.502 0.502 0.502 sco O ; 1 Lc 1 Lj 0 0 0 sco K',
    'N 930 150 1229 449 45.000 rrp C : 0.502 0.502 0.502 sco O ; 0 0 0 sco K',
    'N 1469.500 299.500 149.500 0.190 179.808 An',
    '1859.500 299.500 N M 1859.500 299.500 149.500 0.190 -89.808 An',
    'N 2249.500 299.500 149.500 0.190 179.808 An',
    '150 840 N M 240 -240 - 240 240 - -120 240 - -240 0 - -120 -240 - C : 0.502 0.502 0.502 sco O ; '
    '0 0 0 sco K : 0 0 2421 3229 rc',
    '750 840 N M 90 -300 210 300 300 0 -C 90 -300 180 300 270 0 -C 0 0 0 sco K ;',
    '1410 840 N M 0 -240 - 180 480 - 180 -480 - 180 480 - 0 0 0 sco K : 0 0 2421 3229 rc',
    '750 1200 N M 90 -660 210 -60 300 -360 -C 90 -300 180 300 270 0 -C 0 0 0 sco K ;',
    '2040 600 N M 240 0 - -120 240 - 0 0 0 sco K',
    '2040 900 N M 240 0 - -120 210 - 0 0 0 sco K',
    '1410 600 N M 180 480 - 180 -480 - 180 480 - 0 0 0 sco K',
    '540 1350 N M 300 300 rr : : 1.000 1.000 1.000 sco O ; 0 0 0 h5 F hf',
    '1980 1350 N M 300 300 rr : : 1.000 1.000 1.000 sco O ; 0 0 0 h5 F hf',
    '16 16 1 2 16 16 150 2250 F F 1',
    '16 16 1 2 240 240 300 2250 F F 1',
    ': 600 2250 240 240 rc pagesave restore',
    '; : 900 2250 16 16 rc 16 16 8 16 16 -16 900 2266 F T 1',
    '16 6 1 2 16 6 1216 2250 F F 1',
    ': 119 30 682 50 rc : 1.000 1.000 1.000 sco 150 30 560 50 rf ; 0 0 0 sco %%IncludeFont: Courier',
    '; : 119 150 868 50 rc : 1.000 1.000 1.000 sco 150 150 728 50 rf ; 0 0 0 sco F0_47',
    '; : 117 300 429 53 rc : 1.000 1.000 1.000 sco 150 300 330 53 rf ; 0 0 0 sco (F0_50) cvn',
    '; : 15 450 945 57 rc : 1.000 1.000 1.000 sco 150 450 102 57 rf ; 0 0 0 sco %%IncludeFont: Helvetica',
    '; : 20 600 2210 57 rc : 1.000 1.000 1.000 sco 150 600 404 57 rf ; 0 0 0 sco %%IncludeFont: Times-Bold',
    '; : 1621 850 558 50 rc : 1.000 1.000 1.000 sco 1652 850 448 50 rf ; 0 0 0 sco F0_47',
    '; : 1071 960 279 50 rc : 1.000 1.000 1.000 sco 1102 960 196 50 rf ; 0 0 0 sco F0_47',
    '; : 150 1200 1050 150 rc : 0.753 0.753 0.753 sco 150 1200 1050 150 rf ; : 0.753 0.753 0.753 sco '
    '150 1200 1428 50 rf ; 0 0 0 sco F0_47',
    '; : 150 1500 600 50 rc : 0.753 0.753 0.753 sco 150 1500 1176 50 rf ; 0 0 0 sco F0_47',
]
LANDSCAPE_LINES = [
    '%%BoundingBox: 14 11 577 832',
    '%%BeginFeature: *PageSize A4',
    '/mysetup [ 0 0.240 0.240 0 14.000 11.000 ] |',
    ': 300 2250 240 96 rc 16 16 1 2 240 240 300 2250 F F 1',
    '%%Pages: 2',
]
# The text-only printer: what Windows 98 answered where it differs from the
# PostScript printer's answers, and the SHA-256 of the job it wrote, the same
# for both variants (the text-only printer has no A4 nor landscape).
TTY_ANSWERS = {
    'devmode fields 0000671f orientation 1 paper 1 copies 1 collate 0':
        'devmode fields 04006602 orientation 0 paper 1 copies 1 collate 0',
    'DocumentProperties size 844': 'DocumentProperties size 212',
    'caps dpi 300 300 page 2421 3229 raster 2a39 curves 03ff lines 00f2 polygons 00ff text 1fff':
        'caps dpi 120 6 page 1020 66 raster 0012 curves 0000 lines 0000 polygons 0000 text 1e01',
    'SetPixel 0': 'SetPixel 4294967295', 'SetPixelV 1': 'SetPixelV 0', 'memory dc 1 bitmap 1': 'memory dc 0 bitmap 1',
    'StretchDIBits 16': 'StretchDIBits 0', 'SetDIBitsToDevice 16': 'SetDIBitsToDevice 0',
    'PatBlt pattern 1': 'PatBlt pattern 0', 'face Courier New -> Courier New': 'face Courier New -> Roman 10cpi',
    'face Arial -> Arial': 'face Arial -> Roman 10cpi',
    'face Times New Roman -> Times New Roman': 'face Times New Roman -> Roman 10cpi',
}
TTY_DROPPED = {'BitBlt 1', 'StretchBlt 1'}
TTY_END_PAGES = ['EndPage 29', 'EndPage 321']
TTY_JOB = 'e3c6b6f057b8e98f3247decfa7b7689692e733371676a61698100b3cda00de38'


def build_fixture(out):
    exe = out / 'PRDRAW.EXE'
    subprocess.run(['i686-w64-mingw32-gcc', '-O1', '-march=pentium', '-mno-sse', '-mno-mmx', '-ffreestanding',
                    '-nostdlib', '-Wl,--entry=_mainCRTStartup', '-mwindows', '-Wl,--major-subsystem-version,4',
                    '-Wl,--minor-subsystem-version,0', '-o', str(exe), str(ROOT / 'tools/print_draw_fixture.c'),
                    '-lwinspool', '-lgdi32', '-luser32', '-lkernel32', '-lmsvcrt'], check=True)
    return exe


# The sha256 of the PostScript jobs Windows 98 SE wrote, without their
# %%CreationDate line (29 November 2026): the letter and the landscape variant.
PS_JOBS = {'letter': 'ff28a55ba8e2b568230837e712699f87c098cdf9700b2b044992bead0c99359b',
           'landscape': '13db3f8df377a47508a9f75875f0a5508c72efa57710341fad3942cc6e6f7e4f'}


def undated(job):
    return hashlib.sha256(re.sub(r'%%CreationDate:[^\n]*\n', '', job).encode('latin-1')).hexdigest()


def in_order(text, lines):
    """The lines that are not in `text` in this order."""
    body = [line.rstrip() for line in text.replace('\r', '\n').split('\n')]
    missing, at = [], 0
    for line in lines:
        try:
            at = body.index(line, at) + 1
        except ValueError:
            missing.append(line)
    return missing


def main():
    parser = argparse.ArgumentParser(description=__doc__.split('\n', 1)[0])
    parser.add_argument('--no-build', action='store_true')
    parser.add_argument('--keep', action='store_true', help='keep the run folders with their clone of C:')
    arguments = parser.parse_args()
    pristine = win98_c.use_pristine()
    out = neo98.output_directory('print-drawing-host')
    out.mkdir(parents=True, exist_ok=True)
    binary = ROOT / 'build/native-app/neo98-host' if arguments.no_build else build_host()
    fixture = build_fixture(out)
    checks = {}

    def check(name, condition, detail=''):
        checks[name] = bool(condition)
        print(('ok  ' if condition else 'FAIL'), name, flush=True)
        if not condition and detail:
            print('    ', detail)

    def run(name, model, driver, variant):
        def prepare(run_folder):
            from test_support import require_printer_inputs
            require_printer_inputs()
            subprocess.run([sys.executable, str(ROOT / 'tools/install_printer.py'), '--drive-c',
                            str(run_folder / 'c'), '--registry', str(run_folder / 'c.registry'), '--tree',
                            str(run_folder / 'c'), '--model', model, '--port', 'FILE:'], check=True,
                           stdout=subprocess.DEVNULL)
            shutil.copy(fixture, run_folder / 'c' / 'PRDRAW.EXE')
        command = f'C:\\PRDRAW.EXE {driver}|{model}|C:\\JOB.PRN|{variant}|C:\\ANSWERS.TXT'
        code, text, folder = host(binary, out, name, 'C:\\PRDRAW.EXE', command, [], 60, pristine,
                                  win98_c.journal(pristine), prepare=prepare, keep=True)
        check(f'{name}: no crash or call the host does not carry', not failures(text) and 'CRASHREPORT' not in text)
        answers = (folder / 'c' / 'ANSWERS.TXT').read_bytes().decode('latin-1').replace('\r', '').split('\n') \
            if (folder / 'c' / 'ANSWERS.TXT').is_file() else []
        job = (folder / 'c' / 'JOB.PRN').read_bytes().decode('latin-1') if (folder / 'c' / 'JOB.PRN').is_file() else ''
        if not arguments.keep:
            shutil.rmtree(folder / 'c', ignore_errors=True)
        # The first line names the run; the region lines are GDI's, not the
        # printer's (docs/KNOWN-GAPS.md).
        return [line for line in answers[1:] if line and not line.startswith('region ')], job

    answers, job = run('letter', PS, 'PSCRIPT', 'letter')
    check('letter: every call answers as on Windows 98', answers == ANSWERS,
          [(a, b) for a, b in zip(answers, ANSWERS) if a != b][:3] or (len(answers), len(ANSWERS)))
    missing = in_order(job, LETTER_LINES)
    check('letter: the PostScript lines Windows 98 wrote, in order', not missing, missing[:3])
    check('letter: the job is the bytes Windows 98 wrote, but for the date', undated(job) == PS_JOBS['letter'],
          undated(job))
    answers, job = run('landscape', PS, 'PSCRIPT', 'landscape')
    expected = [line for line in ANSWERS if not line.startswith(('devmode', 'caps'))]
    check('landscape: A4, landscape, two copies as on Windows 98',
          LANDSCAPE <= set(answers) and [line for line in answers if line.startswith('DocumentProperties merge')] ==
          ['DocumentProperties merge 1'] and
          [line for line in answers if not line.startswith(('devmode', 'caps', 'DocumentProperties merge'))] ==
          expected, answers[:6])
    missing = in_order(job, LANDSCAPE_LINES)
    check('landscape: the PostScript lines Windows 98 wrote, in order', not missing, missing[:3])
    check('landscape: the job is the bytes Windows 98 wrote, but for the date', undated(job) == PS_JOBS['landscape'],
          undated(job))
    expected = [TTY_ANSWERS.get(line, line) for line in ANSWERS if line not in TTY_DROPPED]
    ends = iter(TTY_END_PAGES)
    expected = [next(ends) if line == 'EndPage 1' else line for line in expected]
    # A4 is a paper of the text-only printer, landscape is not: the page is
    # 992 by 70 cells, the job the same lines.
    landscape = {'devmode fields 04006602 orientation 0 paper 1 copies 1 collate 0':
                     'devmode fields 04006602 orientation 0 paper 9 copies 1 collate 0',
                 'caps dpi 120 6 page 1020 66 raster 0012 curves 0000 lines 0000 polygons 0000 text 1e01':
                     'caps dpi 120 6 page 992 70 raster 0012 curves 0000 lines 0000 polygons 0000 text 1e01'}
    for variant in ('letter', 'landscape'):
        answers, job = run(f'text-only-{variant}', TTY, 'TTY', variant)
        wanted = expected
        if variant == 'landscape':
            wanted = expected[:2] + ['DocumentProperties merge 1'] + [landscape.get(line, line) for line in expected[2:]]
        check(f'text-only {variant}: every call answers as on Windows 98', answers == wanted,
              [(a, b) for a, b in zip(answers, wanted) if a != b][:3] or (len(answers), len(wanted)))
        digest = hashlib.sha256(job.encode('latin-1')).hexdigest()
        check(f'text-only {variant}: the job is the bytes Windows 98 wrote', digest == TTY_JOB, digest)
    print(f'{sum(checks.values())}/{len(checks)} checks pass, {out}')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    sys.exit(main())
