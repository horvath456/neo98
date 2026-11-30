#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Siblings that overlap without WS_CLIPSIBLINGS: which one ends on top.

tools/sibling_paint_fixture.c makes children that overlap and invalidates
them in several ways (docs/WINDOW-ORDER.md). EXPECTED is the same program in
Windows 98 SE under QEMU (29 November 2026). USER paints the parent first
and the siblings front to back, so the one lower in the order ends on top,
also over an EDIT, whose content Neo98 draws itself; a window invalidated
alone paints over the others. Compared: the order of the children and the
colours where they overlap. The order of the paint messages is printed: a
window that Neo98's EDIT makes paint again after it gets one WM_PAINT more
than in Windows, and a window that moves or comes back does not repaint the
siblings under it.

    build/analysis-venv/bin/python tools/test_sibling_paint_host.py [--no-build]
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

EXPECTED = r'''
s1.z=A B C
s1.show.order=e:P P e:A A e:B B e:C C
s1.px ab=B bc=C
s1.inval.order=e:P P e:A A e:B B e:C C
s1.inval.px ab=B bc=C
s1.invupd.order=e:P P e:A A e:B B e:C C
s1.invupd.px ab=B bc=C
s1.acb.order=e:A A e:B B e:C C
s1.acb.px ab=B bc=C
s1.ca.order=e:A A e:C C
s1.ca.px ab=A bc=C
s1.b.order=e:B B
s1.b.px ab=B bc=B
s1.rdw.order=e:P P e:A A e:B B e:C C
s1.rdw.px ab=B bc=C
s1.rdwnow.order=e:P P e:A A e:B B e:C C
s1.rdwnow.px ab=B bc=C
s1.ctop.z=C A B
s1.ctop.order=
s1.ctop.px ab=B bc=C
s1.abot.z=C B A
s1.abot.order=
s1.abot.px ab=B bc=C
s1.inval2.order=e:P P e:C C e:B B e:A A
s1.inval2.px ab=A bc=B
s1.moveb.order=e:P P e:A A
s1.moveb.px ab=A bc=B
s1.showa.order=e:P P e:B B e:P P e:B B e:A A
s1.showa.px ab=A bc=B
s2.z=edit D
s2.create.order=e:P e:P P e:D D
s2.px=D
s2.inval.order=e:P P e:D D
s2.inval.px=D
s2.invedit.order=
s2.invedit.px=W
s2.settext.order=
s2.settext.px=W
s2.focus.order=
s2.focus.px=W
s3.z=D edit
s3.create.order=e:P e:P P e:D D
s3.px=W
s3.inval.order=e:P P e:D D
s3.inval.px=W
s3.invd.order=e:D D
s3.invd.px=D
s4.z=0 msctls_updown32
s4.ud=20,40,37,64
MEASURE_DONE
'''


def main():
    out = neo98.output_directory('sibling-paint')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = plain_fixture.drive_for(out)
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/sibling_paint_fixture.c'), '-ffreestanding',
                    '-fno-builtin', '-nostartfiles', '-nostdlib', '-Wl,-e,_mainCRTStartup', '-mwindows',
                    '-march=pentium', '-mno-sse', '-mno-mmx', '-Wl,--major-subsystem-version,4', '-lkernel32',
                    '-luser32', '-lgdi32', '-lcomctl32', '-o', str(drive / 'SIBPAINT.EXE')], check=True)
    got, log = plain_fixture.run(out, binary, drive, 'C:\\SIBPAINT.EXE', 'C:\\SIBPAINT.TXT', 90)
    shutil.rmtree(drive, ignore_errors=True)
    got = [line.rstrip() for line in got]
    want = EXPECTED.strip().splitlines()
    mine = {line.split('=', 1)[0]: line for line in got}
    failed = 0
    for line in want:
        key = line.split('=', 1)[0]
        have = mine.get(key)
        if '.order' in key:
            if have != line:
                print(f'     order, not compared: {line}  Neo98: {have}')
            continue
        okay = have == line
        failed += not okay
        print(f"{'ok  ' if okay else 'FAIL'} {line}" + ('' if okay else f'  (Neo98: {have})'))
    if failed:
        print(f'sibling paint host: {failed} checks fail; log: {out / "log.txt"}')
        return 1
    print(f'sibling paint host: all {sum(".order" not in line for line in want)} places and colours as in Windows 98 SE')
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
