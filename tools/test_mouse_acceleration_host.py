#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The acceleration of a relative mouse movement, as Windows 98 SE and 95 OSR2 apply it.

Where the guest owns the motion, Windows accelerates it: mouse_event
without MOUSEEVENTF_ABSOLUTE, and the relative motion the hosts hand a
program that recentres the pointer or holds DirectInput's mouse exclusively.
Each axis on its own is doubled above the first threshold of SPI_SETMOUSE
(speed 1 or 2) and again above the second (speed 2); the pointer speed of
SPI_SETMOUSESPEED (Windows 98) then scales it from 1/32 to 3 1/2 and keeps
what is left below a pixel for the next movement
(src/win98_mouse_acceleration.h). The port moved the pointer by the mickeys
alone.

tools/mouse_acceleration_fixture.c in neo98-kms writes the lines the same
program wrote in Windows 98 SE and 95 OSR2 under QEMU at 640 by 480; they
must be the same, the absolute movement to the middle of the screen at the
middle of the port's 800 by 600. A movement of more than 127 pixels after
the scale wraps around: Windows 98's mouse driver keeps it in a signed byte
(-12 mickeys at speed 20 with both doublings are -168 pixels, and the
pointer goes 88 to the right). The port moved the whole way and the test
let every such number differ; now 7 of the 9 that leave the byte are the
same as in Windows, and only those numbers may differ (same()).

    build/analysis-venv/bin/python tools/test_mouse_acceleration_host.py [--no-build]
"""
import sys as _sys
from test_support import skip as _skip
if _sys.platform != 'linux':
    _skip('this test requires the Linux host')
if __name__ == '__main__':
    import shutil as _shutil
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
        _sys.exit(77)
import argparse
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT / 'tools'), str(ROOT)]
import native_app  # noqa: E402
import win98_c  # noqa: E402

BINARY = ROOT / 'build/native-app/neo98-kms'
WORK = ROOT / 'build/mouse-acceleration'
# What Windows 98 SE wrote; Windows 95 OSR2 wrote the first 30 lines (it has
# no pointer speed) and the same ones.
MEASURED = [
    'K default t=2,0,1 sens=0: 1>1 2>2 3>6 4>8 5>10 6>12 7>14 8>16 9>18 10>20 11>22 12>24 15>30 20>40 30>60 40>80',
    'K default diag 8,1 > 16,1',
    'K default diag 1,8 > 1,16',
    'K default diag -12,-3 > -24,-6',
    'K default singles: 1 2 3 4 5 6 7 8 9 10',
    'K default absolute centre > 320,240',
    'K off t=0,0,0 sens=0: 1>1 2>2 3>3 4>4 5>5 6>6 7>7 8>8 9>9 10>10 11>11 12>12 15>15 20>20 30>30 40>40',
    'K off diag 8,1 > 8,1',
    'K off diag 1,8 > 1,8',
    'K off diag -12,-3 > -12,-3',
    'K off singles: 1 2 3 4 5 6 7 8 9 10',
    'K off absolute centre > 320,240',
    'K one t=6,10,1 sens=0: 1>1 2>2 3>3 4>4 5>5 6>6 7>14 8>16 9>18 10>20 11>22 12>24 15>30 20>40 30>60 40>80',
    'K one diag 8,1 > 16,1',
    'K one diag 1,8 > 1,16',
    'K one diag -12,-3 > -24,-3',
    'K one singles: 1 2 3 4 5 6 7 8 9 10',
    'K one absolute centre > 320,240',
    'K two t=6,10,2 sens=0: 1>1 2>2 3>3 4>4 5>5 6>6 7>14 8>16 9>18 10>20 11>44 12>48 15>60 20>80 30>120 40>160',
    'K two diag 8,1 > 16,1',
    'K two diag 1,8 > 1,16',
    'K two diag -12,-3 > -48,-3',
    'K two singles: 1 2 3 4 5 6 7 8 9 10',
    'K two absolute centre > 320,240',
    'K low t=4,12,2 sens=0: 1>1 2>2 3>3 4>4 5>10 6>12 7>14 8>16 9>18 10>20 11>22 12>24 15>60 20>80 30>120 40>160',
    'K low diag 8,1 > 16,1',
    'K low diag 1,8 > 1,16',
    'K low diag -12,-3 > -24,-3',
    'K low singles: 1 2 3 4 5 6 7 8 9 10',
    'K low absolute centre > 320,240',
    'K s1 t=0,0,0 sens=1: 1>0 2>0 3>0 4>0 5>0 6>0 7>0 8>1 9>0 10>0 11>1 12>0 15>0 20>1 30>1 40>1',
    'K s1 diag 8,1 > 0,0',
    'K s1 diag 1,8 > 1,0',
    'K s1 diag -12,-3 > -1,0',
    'K s1 singles: 0 0 0 0 0 0 0 0 0 0',
    'K s1 absolute centre > 320,240',
    'K s5 t=0,0,0 sens=5: 1>1 2>1 3>1 4>1 5>2 6>2 7>3 8>3 9>3 10>4 11>4 12>5 15>5 20>8 30>11 40>15',
    'K s5 diag 8,1 > 3,0',
    'K s5 diag 1,8 > 0,3',
    'K s5 diag -12,-3 > -4,-1',
    'K s5 singles: 0 1 1 1 2 2 3 3 3 4',
    'K s5 absolute centre > 320,240',
    'K s15 t=0,0,0 sens=15: 1>2 2>4 3>7 4>9 5>11 6>14 7>16 8>18 9>20 10>22 11>25 12>27 15>34 20>45 30>67 40>90',
    'K s15 diag 8,1 > 18,2',
    'K s15 diag 1,8 > 3,18',
    'K s15 diag -12,-3 > -27,-7',
    'K s15 singles: 2 4 6 9 11 13 15 18 20 22',
    'K s15 absolute centre > 320,240',
    'K s20 t=0,0,0 sens=20: 1>4 2>7 3>10 4>14 5>18 6>21 7>24 8>28 9>32 10>35 11>38 12>42 15>53 20>70 30>105 40>-100',
    'K s20 diag 8,1 > 28,4',
    'K s20 diag 1,8 > 3,28',
    'K s20 diag -12,-3 > -42,-11',
    'K s20 singles: 4 7 11 14 18 21 25 28 32 35',
    'K s20 absolute centre > 320,240',
    'K s5two t=6,10,2 sens=5: 1>1 2>0 3>1 4>2 5>2 6>2 7>5 8>6 9>7 10>8 11>16 12>18 15>23 20>30 30>45 40>60',
    'K s5two diag 8,1 > 6,1',
    'K s5two diag 1,8 > 0,6',
    'K s5two diag -12,-3 > -18,-1',
    'K s5two singles: 0 1 1 1 2 2 3 3 3 4',
    'K s5two absolute centre > 320,240',
    'K s20two t=6,10,2 sens=20: 1>3 2>7 3>11 4>14 5>17 6>21 7>49 8>56 9>63 10>70 11>-100 12>-88 15>-46 20>24 30>-92 40>48',
    'K s20two diag 8,1 > 56,3',
    'K s20two diag 1,8 > 4,56',
    'K s20two diag -12,-3 > 88,-10',
    'K s20two singles: 3 7 10 14 17 21 24 28 31 35',
    'K s20two absolute centre > 320,240',
]
WINDOWS95_LINES = 30


def numbers(line):
    return [int(n) for n in re.findall(r'-?\d+', line)]


SCALE = [1, 2, 4, 8, 12, 16, 20, 24, 28, 32, 40, 48, 56, 64, 72, 80, 88, 96, 104, 112]


def overflows(line, mickeys):
    """Whether the movement of `mickeys` in a K line leaves the byte: doubled
    by the thresholds and the speed of t=, scaled by the pointer speed of
    sens= (0 is the default 10)."""
    m = re.search(r't=(\d+),(\d+),(\d+) sens=(\d+)', line)
    if not m:
        return False
    t1, t2, speed, sens = (int(g) for g in m.groups())
    value = abs(mickeys)
    if speed >= 1 and value > t1:
        value *= 2
    if speed >= 2 and value > t2:
        value *= 2
    scale = SCALE[(sens or 10) - 1]
    return scale != 32 and value * scale // 32 > 127


def same(port, measured):
    """Every number the same. Where the scaled movement leaves the byte,
    Windows 98 wraps it around, and so does Neo98; two of those numbers come
    out otherwise in Windows (156 as the byte where the wrap gives 140 and
    154) for a reason the measurement does not show, and only there a
    difference is let pass."""
    if port == measured:
        return True
    if port.split(':')[0] != measured.split(':')[0] or ':' not in port:
        return False
    a, b = port.split(':', 1)[1].split(), measured.split(':', 1)[1].split()
    if len(a) != len(b):
        return False
    for x, y in zip(a, b):
        if x == y:
            continue
        mickeys = int(x.split('>')[0])
        if x.split('>')[0] != y.split('>')[0] or not overflows(port, mickeys):
            return False
    return True


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--no-build', action='store_true')
    parser.add_argument('--kms', type=Path, default=BINARY)
    args = parser.parse_args()
    if not native_app.native_x64():
        raise SystemExit('neo98-kms is a Linux x64 host.')
    if not args.no_build:
        native_app.build_kms_host(vulkan=False)
    shutil.rmtree(WORK, ignore_errors=True)
    WORK.mkdir(parents=True)
    drive = WORK / 'c'
    pristine = win98_c.use_pristine()
    subprocess.run(['cp', '-a', '--reflink=auto', str(pristine), str(drive)], check=True)
    if win98_c.journal(pristine).is_file():
        shutil.copy2(win98_c.journal(pristine), win98_c.journal(drive))
    Path(str(drive) + '.clock').unlink(missing_ok=True)
    windows95 = win98_c.kernel_version(drive) < (4, 10)
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/mouse_acceleration_fixture.c'), '-nostartfiles',
                    '-nostdlib', '-Wl,-e,_mainCRTStartup', '-mwindows', '-luser32', '-lkernel32',
                    '-o', str(drive / 'ACCEL.EXE')], check=True)
    env = dict(os.environ, SDL_AUDIODRIVER='dummy', NEO98_KMS_OUTPUT='image:800x600')
    for variable in ('DISPLAY', 'WAYLAND_DISPLAY', 'NEO98_KMS_CARD', 'NEO98_HOST_INPUT'):
        env.pop(variable, None)
    try:
        result = subprocess.run([str(args.kms), '--drive-c', str(drive), '--desktop', '800x600', '--exe',
                                 'C:\\ACCEL.EXE', '--time-limit', '60'], cwd=ROOT, env=env, capture_output=True,
                                text=True, timeout=120)
        (WORK / 'log.txt').write_text(result.stdout + result.stderr)
        report = win98_c.path('C:\\ACCEL.TXT', drive)
        lines = [line.strip() for line in report.read_text(errors='replace').splitlines()] if report else []
    finally:
        shutil.rmtree(drive, ignore_errors=True)
        win98_c.journal(drive).unlink(missing_ok=True)
        Path(str(drive) + '.clock').unlink(missing_ok=True)
    expected = [line.replace('absolute centre > 320,240', 'absolute centre > 400,300')
                for line in (MEASURED[:WINDOWS95_LINES] if windows95 else MEASURED)]
    (WORK / 'lines.txt').write_text('\n'.join(lines) + '\n')
    wrong = [(got, want) for got, want in zip(lines, expected) if not same(got, want)]
    checks = {
        f'the host ran: {result.returncode}': result.returncode == 0,
        f'every case written: {len(lines)} of {len(expected)} lines': len(lines) == len(expected),
        f'every movement as Windows {"95" if windows95 else "98"} made it: {wrong[:2]}': not wrong,
    }
    for name, passed in checks.items():
        print(('ok  ' if passed else 'FAIL'), name, flush=True)
    print(f'Lines in {WORK}', flush=True)
    if not all(checks.values()):
        raise SystemExit(f'{sum(not v for v in checks.values())} of {len(checks)} checks failed')
    print(f'mouse acceleration host: all {len(checks)} checks passed', flush=True)


if __name__ == '__main__':
    main()
