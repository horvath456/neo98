#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""High Contrast against the real Windows 98 SE and 95 OSR2.

USER keeps no name for SPI_SETHIGHCONTRAST: SPI_GETHIGHCONTRAST answers in
lpszDefaultScheme the pointer the last set passed, none before the first,
and leaves the caller's buffer as it was; no "High Contrast Scheme" is
written. The scheme is the helper's (ENABLE3.DLL): "High Contrast Black
(large)" unless the registry names another, the current one kept as
"Pre-HighContrast Scheme" and brought back when High Contrast is turned off
(docs/ACCESSIBILITY.md).

tools/high_contrast_fixture.c reads SPI_GETHIGHCONTRAST, SERIALKEYS and
SOUNDSENTRY, turns High Contrast on and off twice, once without "High
Contrast Scheme" and once with it, and writes the colours, the caption height
and the registry values after each step. REFERENCE is what the same program
wrote in Windows 95 OSR2 and Windows 98 SE under QEMU; the port has to write
the same over a private copy of drive C:, with the reference of the Windows
on that drive. Not compared:

  - the values "soon" after each set: Windows puts the scheme into effect a
    moment after the call, the port before it returns;
  - the pointers of SERIALKEYS: Windows copies the port names into the
    caller's buffers and points the structure at its own copies, the port
    copies the same text and leaves the caller's pointers;
  - Windows 98 with no scheme named: its DESK.CPL put only the metrics of
    "High Contrast Black (large)" into effect under QEMU (caption height 31)
    and kept the colours and "Current"; the port puts the whole scheme into
    effect, as Windows 95 does.

    build/analysis-venv/bin/python tools/test_high_contrast_host.py [--no-build]

Results in build/high-contrast/results.json.
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    _missing = [_t for _t in ['i686-w64-mingw32-gcc'] if not _shutil.which(_t)]
    if _missing:  # this test builds its fixture with them; docs/BUILDING.md
        print('SKIP: needs ' + ', '.join(_missing))
        _sys.exit(77)

import json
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

# Written by the fixture under QEMU on 28 November 2026, without the "soon" values.
REFERENCE95 = '''
start.get=1 start.flags=5a start.pointer=none start.buffer=unchanged serial.get=1 serial.active_pointer=other
serial.active=COM2 serial.port_pointer=other serial.port= sentry.get=1 sentry.effect_pointer=none
sentry.effect=unchanged start.window=ffffff start.text=0 start.caption=800000 start.caption_height=12
start.current=Windows Standard start.scheme=- start.kept=- start.kept_spaced=- start.on=0 a_on.set=1
a_on.window=0 a_on.text=ffffff a_on.caption=800080 a_on.caption_height=1f a_on.current=High Contrast Black
(large) a_on.scheme=- a_on.kept=Windows Standard a_on.kept_spaced=- a_on.on=1 a_on.get=1 a_on.flags=5b
a_on.pointer=passed a_on.buffer=unchanged a_off.set=1 a_off.window=ffffff a_off.text=0 a_off.caption=800000
a_off.caption_height=12 a_off.current=Windows Standard a_off.scheme=- a_off.kept=Windows Standard
a_off.kept_spaced=- a_off.on=0 b_on.set=1 b_on.window=ffffff b_on.text=0 b_on.caption=0
b_on.caption_height=14 b_on.current=High Contrast White b_on.scheme=High Contrast White b_on.kept=Windows
Standard b_on.kept_spaced=- b_on.on=1 b_off.set=1 b_off.window=ffffff b_off.text=0 b_off.caption=800000
b_off.caption_height=12 b_off.current=Windows Standard b_off.scheme=High Contrast White b_off.kept=Windows
Standard b_off.kept_spaced=- b_off.on=0 done=1
'''
# Windows 98 SE wrote the same but for these.
DIFFERENT98 = {'a_on.window': 'ffffff', 'a_on.text': '0', 'a_on.caption': '800000',
               'a_on.current': 'Windows Standard'}
NOT_COMPARED = {'serial.active_pointer', 'serial.port_pointer'}


def pairs(text):
    """name=value pairs; a value may hold spaces, a name never does."""
    out, name = {}, None
    for word in text.split():
        head = word.split('=', 1)[0]
        if '=' in word and ('.' in head or head == 'done'):
            name, value = word.split('=', 1)
            out[name] = value
        elif name:
            out[name] += ' ' + word
    return out


def main():
    pristine = win98_c.use_pristine()
    windows95 = win98_c.kernel_version(pristine) < (4, 10)
    out = neo98.output_directory('high-contrast')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = out / 'c'
    subprocess.run(['cp', *(['-c'] if sys.platform == 'darwin' else ['--reflink=auto']), '-R',
                    str(pristine.resolve()), str(drive)], check=True)
    (drive / win98_c.PRISTINE_MANIFEST).unlink(missing_ok=True)
    # Built as for the real Windows under QEMU: no SSE, subsystem 4.0.
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/high_contrast_fixture.c'), '-ffreestanding',
                    '-fno-builtin', '-nostartfiles', '-nostdlib', '-Wl,-e,_mainCRTStartup', '-mwindows',
                    '-march=pentium', '-mno-sse', '-mno-mmx', '-Wl,--major-subsystem-version,4',
                    '-lkernel32', '-luser32', '-ladvapi32', '-o', str(drive / 'CONTRAST.EXE')],
                   env=neo98.tool_environment(), check=True)
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='90',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(key, None)
    with (out / 'log.txt').open('wb') as log:
        result = subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\CONTRAST.EXE',
                                 '--quiet', '--system-tree', str(drive), '--drive-c', str(drive),
                                 '--registry', str(out / 'c.registry'), '--crash-report-dir', str(out / 'reports')],
                                cwd=out, env=env, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL,
                                timeout=180)
    written = win98_c.path('C:\\CONTRAST.TXT', drive)
    got = pairs(written.read_text(errors='replace')) if written else {}
    shutil.rmtree(drive, ignore_errors=True)
    wanted = pairs(REFERENCE95)
    if not windows95:
        wanted.update(DIFFERENT98)
    steps = {'start': 'before any set: no pointer, the buffer as it was; the strings of SERIALKEYS and SOUNDSENTRY',
             'a_on': 'on, no "High Contrast Scheme": High Contrast Black (large), the pointer passed',
             'a_off': 'off: Windows Standard again',
             'b_on': 'on, "High Contrast Scheme" High Contrast White: that one, not the name passed',
             'b_off': 'off: Windows Standard again'}
    known = DIFFERENT98 if not windows95 else {}
    checks = {f'the program ran to its end: {result.returncode}': got.get('done') == '1' and result.returncode == 0}
    for step, meaning in steps.items():
        prefixes = (step + '.',) + (('serial.', 'sentry.') if step == 'start' else ())
        differ = [f'{name}={got.get(name)} (Windows: {value})' for name, value in wanted.items()
                  if name.startswith(prefixes) and name not in NOT_COMPARED and name not in known
                  and got.get(name) != value]
        checks[f'{step}, {meaning}' + (': ' + ', '.join(differ) if differ else '')] = not differ
    (out / 'results.json').write_text(json.dumps({'windows': '95' if windows95 else '98', 'written': got,
                                                  'checks': checks}, indent=1))
    for name, passed in checks.items():
        print('ok  ' if passed else 'FAIL', name, flush=True)
    for name in sorted(known):
        print(f'     not compared: {name}={got.get(name)}, Windows 98 under QEMU wrote {known[name]}')
    if not all(checks.values()):
        print('    log:', out / 'log.txt')
        return 1
    print(f'high contrast: passed (Windows {"95" if windows95 else "98"})')
    return 0


if __name__ == '__main__':
    sys.exit(main())
