#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The flags of STARTUPINFO that Windows 98 passes on and does not apply.

tools/startup_flags_fixture.c starts itself and the console program
tools/startup_console_fixture.c with STARTF_USECOUNTCHARS (8),
STARTF_USEFILLATTRIBUTE (10h), STARTF_RUNFULLSCREEN (20h) and the flags
1000h and 80000000h, which Windows does not define, and each child writes
its STARTUPINFO and, as a console program, its console. Windows 98 SE under
QEMU: every start succeeds, GetStartupInfo answers the flags and fields as
given, and none of them changes anything: the console has 80 columns and 24
rows, its window all of them, and the attribute 7 (src/x86_process_children.inc,
src/x86_console.inc). Neo98 refused the five flags with error 50 and gave the
console 25 rows. The size of the largest window (102 by 37 at 640 by 480 in
Windows) and the console's own window are not compared.

    build/analysis-venv/bin/python tools/test_startup_flags_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixtures are built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
        _sys.exit(77)

import re
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
import win98_c  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import plain_fixture  # noqa: E402

# Windows 98 SE under QEMU, line for line, without the windows' places and the
# largest console window. The start with a size (cb) of 0 is not measured: the
# original KERNEL32 (CreateProcessA, BFF77741h) never reads the field.
EXPECTED = """
start.gui.count=ok
gui.count.startup=8 xcount=100 ycount=50 fill=0 show=0
gui.count.end
start.gui.fill=ok
gui.fill.startup=10 xcount=0 ycount=0 fill=1e show=0
gui.fill.end
start.gui.fullscreen=ok
gui.fullscreen.startup=20 xcount=0 ycount=0 fill=0 show=0
gui.fullscreen.end
start.gui.bit1000=ok
gui.bit1000.startup=1000 xcount=0 ycount=0 fill=0 show=0
gui.bit1000.end
start.gui.bit80000000=ok
gui.bit80000000.startup=80000000 xcount=0 ycount=0 fill=0 show=0
gui.bit80000000.end
start.gui.size0=ok
gui.size0.startup=8 xcount=100 ycount=50 fill=0 show=0
gui.size0.end
start.con.none=ok
con.none.startup=0 xcount=0 ycount=0 fill=0 show=0
con.none.buffer=80x24 cursor=0,0 attr=7 window=0,0,79,23 max=80x24
con.none.cells=7,7
con.none.written=7
con.none.end
start.con.count100x50=ok
con.count100x50.startup=8 xcount=100 ycount=50 fill=0 show=0
con.count100x50.buffer=80x24 cursor=0,0 attr=7 window=0,0,79,23 max=80x24
con.count100x50.cells=7,7
con.count100x50.written=7
con.count100x50.end
start.con.count80x50=ok
con.count80x50.startup=8 xcount=80 ycount=50 fill=0 show=0
con.count80x50.buffer=80x24 cursor=0,0 attr=7 window=0,0,79,23 max=80x24
con.count80x50.cells=7,7
con.count80x50.written=7
con.count80x50.end
start.con.count80x43=ok
con.count80x43.startup=8 xcount=80 ycount=43 fill=0 show=0
con.count80x43.buffer=80x24 cursor=0,0 attr=7 window=0,0,79,23 max=80x24
con.count80x43.cells=7,7
con.count80x43.written=7
con.count80x43.end
start.con.count40x10=ok
con.count40x10.startup=8 xcount=40 ycount=10 fill=0 show=0
con.count40x10.buffer=80x24 cursor=0,0 attr=7 window=0,0,79,23 max=80x24
con.count40x10.cells=7,7
con.count40x10.written=7
con.count40x10.end
start.con.fill1e=ok
con.fill1e.startup=10 xcount=0 ycount=0 fill=1e show=0
con.fill1e.buffer=80x24 cursor=0,0 attr=7 window=0,0,79,23 max=80x24
con.fill1e.cells=7,7
con.fill1e.written=7
con.fill1e.end
start.con.fill1e9f=ok
con.fill1e9f.startup=10 xcount=0 ycount=0 fill=9f1e show=0
con.fill1e9f.buffer=80x24 cursor=0,0 attr=7 window=0,0,79,23 max=80x24
con.fill1e9f.cells=7,7
con.fill1e9f.written=7
con.fill1e9f.end
start.con.both=ok
con.both.startup=18 xcount=80 ycount=50 fill=2f show=0
con.both.buffer=80x24 cursor=0,0 attr=7 window=0,0,79,23 max=80x24
con.both.cells=7,7
con.both.written=7
con.both.end
start.con.bit1000=ok
con.bit1000.startup=1000 xcount=0 ycount=0 fill=0 show=0
con.bit1000.buffer=80x24 cursor=0,0 attr=7 window=0,0,79,23 max=80x24
con.bit1000.cells=7,7
con.bit1000.written=7
con.bit1000.end
start.con.bit80000000=ok
con.bit80000000.startup=80000000 xcount=0 ycount=0 fill=0 show=0
con.bit80000000.buffer=80x24 cursor=0,0 attr=7 window=0,0,79,23 max=80x24
con.bit80000000.cells=7,7
con.bit80000000.written=7
con.bit80000000.end
start.con.fullscreen=ok
con.fullscreen.startup=20 xcount=0 ycount=0 fill=0 show=0
con.fullscreen.buffer=80x24 cursor=0,0 attr=7 window=0,0,79,23 max=80x24
con.fullscreen.cells=7,7
con.fullscreen.written=7
con.fullscreen.end
done
""".strip().splitlines()


def main():
    if win98_c.kernel_version(win98_c.use_pristine()) < (4, 10):
        print('SKIP: measured in Windows 98 SE only')
        return 77
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    out = neo98.output_directory('startup-flags')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    drive = plain_fixture.drive_for(out)
    (drive / 'MEAS').mkdir(exist_ok=True)
    plain_fixture.build('startup_flags_fixture.c', drive / 'MEAS' / 'FLAGS.EXE')
    subprocess.run(['i686-w64-mingw32-gcc', *plain_fixture.FLAGS, str(ROOT / 'tools/startup_console_fixture.c'),
                    '-Wl,-e,_mainCRTStartup', '-mconsole', '-Wl,--major-subsystem-version,4', '-lkernel32',
                    '-luser32', '-lgdi32', '-o', str(drive / 'MEAS' / 'CONSIZE.EXE')], check=True)
    lines, log = plain_fixture.run(out, binary, drive, 'C:\\MEAS\\FLAGS.EXE', 'C:\\MEAS\\FLAGS.TXT', 180)
    shutil.rmtree(drive, ignore_errors=True)
    got = [re.sub(r' largest=\d+x\d+', '', line) for line in lines if '.window=' not in line]
    checks = {}
    for i, want in enumerate(EXPECTED):
        have = got[i] if i < len(got) else None
        checks[want + ('' if have == want else f'\n      got {have}')] = have == want
    checks[f'no more lines than in Windows ({len(got)} of {len(EXPECTED)})'] = len(got) == len(EXPECTED)
    for check, passed in checks.items():
        print('ok  ' if passed else 'FAIL', check, flush=True)
    print(f'startup flags host: {sum(checks.values())} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    raise SystemExit(main())
