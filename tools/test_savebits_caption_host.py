#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""A caption repainted under a CS_SAVEBITS popup is not put back stale.

The Start menu dropping from a taskbar at the top of the screen covered the
caption of the active window; the click on Start deactivated the window, and
when the menu went, the part of the caption it had covered came back blue in
an otherwise inactive caption. USER drew the inactive caption straight onto
the screen and did not tell the saved pixels of the windows above. Windows 98
paints it through the window's DC, whose release drops the saved pixels it
covers (SpbCheckDce), so that part is painted again, not restored.

tools/savebits_caption_fixture.c does it with its own windows. Checks, on
screenshots taken without a screen: the caption is active beside the popup
while it stands, inactive beside it after the other window took the
activation, and inactive also where the popup was once it went.

    build/analysis-venv/bin/python tools/test_savebits_caption_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    _missing = [_t for _t in ['i686-w64-mingw32-gcc'] if not _shutil.which(_t)]
    if _missing:  # the fixture is built with it; docs/BUILDING.md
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
import win98_c  # noqa: E402
win98_c.use_pristine()  # tests start from setup's C:, never the user's

# The window stands at 40,40, 400 wide; its caption runs from y 43 to 61. The
# popup covers 100..320 from y 30 down.
UNDER = [(150, 52), (250, 52), (300, 52)]
BESIDE = [(340, 52), (360, 52)]


def image(path):
    magic, size, depth, body = Path(path).read_bytes().split(b'\n', 3)
    width = int(size.split()[0])

    def at(x, y):
        i = (y * width + x) * 3
        return tuple(body[i:i + 3])
    return at


def active(rgb):
    return rgb[2] > rgb[0] + 40


def inactive(rgb):
    return max(rgb) - min(rgb) <= 8 and 0x70 <= rgb[0] < 0xf0


def main():
    out = neo98.output_directory('savebits-caption-host')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    exe = out / 'SBCAP.EXE'
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/savebits_caption_fixture.c'),
                    '-ffreestanding', '-fno-builtin', '-nostartfiles', '-nostdlib', '-Wl,-e,_mainCRTStartup',
                    '-mwindows', '-luser32', '-lgdi32', '-lkernel32', '-o', str(exe)], check=True)
    drive = out / 'c'
    subprocess.run([*__import__('test_support').CLONE, f'{win98_c.FOLDER.resolve()}/.', str(drive)], check=True)
    shutil.copy(exe, drive / 'SBCAP.EXE')
    shots = {name: out / f'{name}.ppm' for name in ('shown', 'inactive', 'hidden')}
    steps = []
    for name, path in shots.items():
        steps += [f'0:wait=SAVEBITS_CAPTION|{name}', '0.3:idle=300', f'0.2:shot={path}']
    steps.append('0.2:menu=quit')
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='90',
               NEO98_HOST_INPUT=';'.join(steps))
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU'):
        env.pop(key, None)
    log_path = out / 'host.log'
    with log_path.open('wb') as log:
        result = subprocess.run([str(binary), '-', str(ROOT / 'build/generated/notepad-fixedsys.fnt'),
                                 '--system-tree', '--exe', 'C:\\SBCAP.EXE', '--quiet', '--desktop', '800x600',
                                 '--drive-c', str(drive), '--no-registry-file', '--crash-report-dir', str(out / 'reports')],
                                cwd=out, env=env, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL,
                                timeout=150)
    shutil.rmtree(drive, ignore_errors=True)
    checks = {'host ended': result.returncode == 0,
              'screenshots written': all(path.exists() for path in shots.values())}
    if checks['screenshots written']:
        shown, gone_inactive, hidden = (image(shots[name]) for name in shots)
        checks['the caption is active beside the popup while it stands'] = all(active(shown(x, y)) for x, y in BESIDE)
        checks['the popup covers the caption'] = all(shown(x, y) == (255, 255, 255) for x, y in UNDER)
        checks['the caption is inactive beside the popup after the other window took the activation'] = all(
            inactive(gone_inactive(x, y)) for x, y in BESIDE)
        checks['the caption is inactive where the popup was'] = all(inactive(hidden(x, y)) for x, y in UNDER)
        if not checks['the caption is inactive where the popup was']:
            print('    where the popup was:', ' '.join(bytes(hidden(x, y)).hex() for x, y in UNDER))
    for name, okay in checks.items():
        print(f"{'ok  ' if okay else 'FAIL'} {name}")
    if not all(checks.values()):
        print(f'    log: {log_path}')
    print(f'savebits caption host: {sum(checks.values())} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    sys.exit(main())
