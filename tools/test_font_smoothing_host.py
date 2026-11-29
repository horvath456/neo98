#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Font smoothing: where "Smooth edges of screen fonts" draws grey levels.

tools/font_smoothing_fixture.c draws text black on white, Arial, Times New
Roman and Courier New at heights from 8 to 40 pixels, with the default
quality and with ANTIALIASED_QUALITY, on the screen and into a DIB section of
32 bits, and counts the pixels that are neither black nor white, before the
switch, after SPI_SETFONTSMOOTHING (with SPIF_UPDATEINIFILE) and in a new
session. Measured with the same program in Windows 98 SE under QEMU at 16
bits per pixel, the screen of the display there:

  - ANTIALIASED_QUALITY smooths without the switch; the switch smooths text
    of the default quality at once, no restart needed, and in a new session;
  - the sizes are those of the font's gasp table: Arial and Times New Roman
    at 8 pixels and from 18, Courier New at 8 and 40 (of these heights);
  - a DIB section gets no grey level, whatever is asked;
  - black on white the levels between are bf, 9f and 7f.

Windows 95 OSR2, measured the same way, draws no grey level at all: its
SPI_SETFONTSMOOTHING answers FALSE and stores nothing, and
ANTIALIASED_QUALITY smooths nothing, also at 16 bits per pixel after a
restart. The test expects what the drive's version does.

The counts of grey pixels depend on the glyphs alone, the same in Windows and
Neo98; what is compared is where there are any, and the levels. Neo98 drew
no grey level anywhere before.

    build/analysis-venv/bin/python tools/test_font_smoothing_host.py [--no-build]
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

import os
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

HEIGHTS = [8, 9, 10, 11, 12, 13, 14, 16, 18, 20, 24, 28, 32, 40]
# Windows 98 SE: the heights with grey pixels, per stage, target, face and
# quality (the rest have none).
GREY = {'Arial': [8, 18, 20, 24, 28, 32, 40], 'Times New Roman': [8, 18, 20, 24, 28, 32, 40],
        'Courier New': [8, 40]}


def expected(stage, target, face, quality, windows95=False):
    if windows95 or target == 'dib':
        return []
    if stage == 'before' and quality == 'default':
        return []
    return GREY[face]


def main():
    pristine = win98_c.use_pristine()
    windows95 = win98_c.kernel_version(pristine) < (4, 10)
    windows = 'Windows 95' if windows95 else 'Windows 98'
    out = neo98.output_directory('font-smoothing')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = out / 'c'
    subprocess.run(['cp', '-a', '--reflink=auto', f'{pristine}/.', str(drive)], check=True)
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    if win98_c.journal(pristine).is_file():
        shutil.copy2(win98_c.journal(pristine), out / 'c.registry')
    Path(str(drive) + '.clock').unlink(missing_ok=True)
    subprocess.run(['i686-w64-mingw32-gcc', '-O1', str(ROOT / 'tools/font_smoothing_fixture.c'), '-ffreestanding',
                    '-fno-builtin', '-nostartfiles', '-nostdlib', '-Wl,-e,_mainCRTStartup', '-mwindows',
                    '-march=pentium', '-mno-sse', '-mno-mmx', '-Wl,--major-subsystem-version,4', '-luser32',
                    '-lgdi32', '-lkernel32', '-ladvapi32', '-o', str(drive / 'FONTSM.EXE')], check=True)
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='90',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(key, None)
    lines = []
    try:
        for command, report in (('before', 'OUT.TXT'), ('set', 'OUT.TXT'), ('restart', 'OUT2.TXT')):
            with (out / f'{command}.txt').open('wb') as log:
                subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\FONTSM.EXE',
                                '--command', f'C:\\FONTSM.EXE {command}', '--quiet', '--desktop', '640x480',
                                '--system-tree', str(drive), '--drive-c', str(drive), '--registry',
                                str(out / 'c.registry'), '--crash-report-dir', str(out / 'reports')], cwd=out, env=env,
                               stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=200)
            written = win98_c.path(f'C:\\FONTSM\\{report}', drive)
            lines += written.read_text(errors='replace').splitlines() if written else []
    finally:
        shutil.rmtree(drive, ignore_errors=True)
    (out / 'OUT.TXT').write_text('\n'.join(lines) + '\n')
    checks = {}
    for line in lines:
        m = re.match(r'grey (\w+) (\w+) (.+) (default|antialiased)=(.*)$', line)
        if not m:
            continue
        stage, target, face, quality, values = m.groups()
        counts = dict((int(a), int(b)) for a, b in (v.split(':') for v in values.split(',')))
        have = [h for h in HEIGHTS if counts.get(h, 0) > 0]
        want = expected(stage, target, face, quality, windows95)
        checks[f'{stage} {target} {face} {quality}: grey at {have} ({windows}: {want})'] = have == want
    for line in lines:
        m = re.match(r'levels (\w+) screen Arial default=(\d+):(.*)$', line)
        if m and m.group(1) != 'before':
            levels = sorted(v for v in m.group(3).split(',') if v)
            want = [] if windows95 else ['7f7f7f', '9f9f9f', 'bfbfbf']
            checks[f'{m.group(1)}: the grey levels of Arial 40 black on white: {levels} ({windows}: {want})'] = \
                levels == want
    answer = next((line for line in lines if line.startswith('set ')), None)
    want = 'set 0' if windows95 else 'set 1'
    checks[f'SPI_SETFONTSMOOTHING answers: {answer} ({windows}: {want})'] = answer == want
    checks[f'the three sessions ran: {lines.count("done")}'] = lines.count('done') == 3
    for name, passed in checks.items():
        print('ok  ' if passed else 'FAIL', name, flush=True)
    print(f'Lines in {out}', flush=True)
    print(f'font smoothing host: {sum(checks.values())} of {len(checks)} checks passed', flush=True)
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    raise SystemExit(main())
