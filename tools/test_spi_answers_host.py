#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""What SystemParametersInfo answers for the actions Windows 98 added, on Windows 98 and on Windows 95.

Measured with tools/spi_answers_fixture.c in Windows 98 SE and 95 OSR2
under QEMU: an action USER does not have answers FALSE and leaves the last
error as it was (the port set ERROR_CALL_NOT_IMPLEMENTED); Windows 98
answers SPI_GETSCREENSAVERRUNNING (114), which the port refused. The test
compares the answer and the last error of every action with the version
the drive holds, and the value where it does not depend on the drive or the
display: the wheel lines, the menu delay, the pointer speed and the running
screen saver.

The three actions from 2000h (the foreground lock timeout, the time of the
active window tracking, the flashes of a refused foreground): Windows 98
answers 15000, 0 and 3, and its set actions take pvParam itself as the value
(uiParam is not read, so a value in uiParam alone sets 0); Windows 95 has
none of them. The port answered FALSE on Windows 98 too.

    build/analysis-venv/bin/python tools/test_spi_answers_host.py [--no-build]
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
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT / 'tools'), str(ROOT)]
import native_app  # noqa: E402
import win98_c  # noqa: E402

BINARY = ROOT / 'build/native-app/neo98-kms'
WORK = ROOT / 'build/spi-answers'
WINDOWS98 = [
    'W get 74 r=1 err=0 value=00000000',
    'W get 94 r=1 err=0 value=00000000',
    'W get 98 r=0 err=0 value=cdcdcdcd',
    'W get 100 r=0 err=0 value=cdcdcdcd',
    'W get 102 r=0 err=0 value=cdcdcdcd',
    'W get 104 r=1 err=0 value=00000003',
    'W get 106 r=1 err=0 value=00000190',
    'W get 108 r=0 err=0 value=cdcdcdcd',
    'W get 110 r=0 err=0 value=cdcdcdcd',
    'W get 112 r=1 err=0 value=0000000a',
    'W get 114 r=1 err=0 value=00000000',
    'W get 4096 r=1 err=0 value=00000000',
    'W get 4098 r=1 err=0 value=00000001',
    'W get 4100 r=1 err=0 value=00000001',
    'W get 4102 r=1 err=0 value=00000001',
    'W get 4104 r=1 err=0 value=00000000',
    'W get 4106 r=1 err=0 value=00000001',
    'W get 4108 r=1 err=0 value=00000000',
    'W get 4110 r=1 err=0 value=00000001',
    'W get 4112 r=0 err=0 value=00000000',
    'W get 4114 r=0 err=0 value=00000000',
    'W get 4116 r=0 err=0 value=00000000',
    'W get 8192 r=1 err=0 value=00003a98',
    'W get 8194 r=1 err=0 value=00000000',
    'W get 8196 r=1 err=0 value=00000003',
    'W set 105 r=1 err=0',
    'W set 107 r=1 err=0',
    'W set 8193 pv r=1 err=0 value=00001388',
    'W set 8193 ui r=1 err=0 value=00000000',
    'W set 8195 pv r=1 err=0 value=00000064',
    'W set 8195 ui r=1 err=0 value=00000000',
    'W set 8197 pv r=1 err=0 value=00000007',
    'W set 8197 ui r=1 err=0 value=00000000',
]
WINDOWS95 = [
    'W get 74 r=0 err=0 value=00000000',
    'W get 94 r=1 err=0 value=00000000',
    'W get 98 r=0 err=0 value=cdcdcdcd',
    'W get 100 r=0 err=0 value=cdcdcdcd',
    'W get 102 r=0 err=0 value=cdcdcdcd',
    'W get 104 r=0 err=0 value=cdcdcdcd',
    'W get 106 r=0 err=0 value=cdcdcdcd',
    'W get 108 r=0 err=0 value=cdcdcdcd',
    'W get 110 r=0 err=0 value=cdcdcdcd',
    'W get 112 r=0 err=0 value=cdcdcdcd',
    'W get 114 r=0 err=0 value=cdcdcdcd',
    'W get 4096 r=0 err=0 value=cdcdcdcd',
    'W get 4098 r=0 err=0 value=cdcdcdcd',
    'W get 4100 r=0 err=0 value=cdcdcdcd',
    'W get 4102 r=0 err=0 value=cdcdcdcd',
    'W get 4104 r=0 err=0 value=cdcdcdcd',
    'W get 4106 r=0 err=0 value=cdcdcdcd',
    'W get 4108 r=0 err=0 value=cdcdcdcd',
    'W get 4110 r=0 err=0 value=cdcdcdcd',
    'W get 4112 r=0 err=0 value=cdcdcdcd',
    'W get 4114 r=0 err=0 value=cdcdcdcd',
    'W get 4116 r=0 err=0 value=cdcdcdcd',
    'W get 8192 r=0 err=0 value=cdcdcdcd',
    'W get 8194 r=0 err=0 value=cdcdcdcd',
    'W get 8196 r=0 err=0 value=cdcdcdcd',
    'W set 105 r=0 err=0',
    'W set 107 r=0 err=0',
    'W set 4097 r=0 err=0',
    'W set 4099 r=0 err=0',
    'W set 4101 r=0 err=0',
    'W set 4103 r=0 err=0',
    'W set 4105 r=0 err=0',
    'W set 4107 r=0 err=0',
    'W set 8193 r=0 err=0',
    'W set 113 r=0 err=0',
]
VALUES = {'104', '106', '112', '114', '8192', '8194', '8196', '8193', '8195', '8197'}


def key(line, with_value):
    words = line.split()
    kept = words[:5] if len(words) > 4 else words
    if with_value and len(words) > 5:
        kept = words
    return ' '.join(kept)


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
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/spi_answers_fixture.c'), '-nostartfiles',
                    '-nostdlib', '-Wl,-e,_mainCRTStartup', '-mwindows', '-luser32', '-lkernel32',
                    '-o', str(drive / 'SPIANS.EXE')], check=True)
    env = dict(os.environ, SDL_AUDIODRIVER='dummy', NEO98_KMS_OUTPUT='image:800x600')
    for variable in ('DISPLAY', 'WAYLAND_DISPLAY', 'NEO98_KMS_CARD', 'NEO98_HOST_INPUT'):
        env.pop(variable, None)
    try:
        result = subprocess.run([str(args.kms), '--drive-c', str(drive), '--desktop', '800x600', '--exe',
                                 'C:\\SPIANS.EXE', '--time-limit', '30'], cwd=ROOT, env=env, capture_output=True,
                                text=True, timeout=90)
        (WORK / 'log.txt').write_text(result.stdout + result.stderr)
        report = win98_c.path('C:\\SPIANS.TXT', drive)
        lines = [line.strip() for line in report.read_text(errors='replace').splitlines()] if report else []
    finally:
        shutil.rmtree(drive, ignore_errors=True)
        win98_c.journal(drive).unlink(missing_ok=True)
        Path(str(drive) + '.clock').unlink(missing_ok=True)
    expected = WINDOWS95 if windows95 else WINDOWS98
    (WORK / 'lines.txt').write_text('\n'.join(lines) + '\n')
    wrong = []
    for got, want in zip(lines, expected):
        action = want.split()[2]
        with_value = action in VALUES or windows95
        if key(got, with_value) != key(want, with_value):
            wrong.append((got, want))
    checks = {
        f'the host ran: {result.returncode}': result.returncode == 0,
        f'every action asked: {len(lines)} of {len(expected)} lines': len(lines) == len(expected),
        f'every answer and last error as Windows {"95" if windows95 else "98"} gives them: {wrong[:3]}': not wrong,
    }
    for name, passed in checks.items():
        print(('ok  ' if passed else 'FAIL'), name, flush=True)
    print(f'Lines in {WORK}', flush=True)
    if not all(checks.values()):
        raise SystemExit(f'{sum(not v for v in checks.values())} of {len(checks)} checks failed')
    print(f'spi answers host: all {len(checks)} checks passed', flush=True)


if __name__ == '__main__':
    main()
