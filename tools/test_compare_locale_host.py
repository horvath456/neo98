#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""CompareStringA in locales of an order of their own and of other code pages.

tools/compare_locale_fixture.c, the same program in Windows 95 OSR2 and
Windows 98 SE under QEMU (the first program after the start of Windows) and
here on a private copy of drive C:. Each line is a case: the locale, the
flags and the answer of CompareStringA (1, 2, 3, or 0 and the error).

KERNEL32 sorts a locale by the weights of its ANSI code page's file
(CP_1252.NLS, CP_1250.NLS and so on) with the entries of the locale's
record put over them, and some records add letters sorted as one: pairs
(Danish and Norwegian "aa" after "z", traditional Spanish "ch" after "c" and
"ll" after "l", Czech and Slovak "ch" after "h", Croatian "lj" and "nj")
and triples (Hungarian "dzs"). The port compared in code page 1252 alone
and stopped the program as not ported for a locale with pairs or of
another code page (Russian, Greek, Czech, Polish, Turkish, Estonian...).
What the measurement shows about the pairs: a side whose letter's weight
carries the mark of a pair looks at the next letter, also in the first
position, since a locale with pairs skips no equal beginning ("aa" sorts
after "ab" in Danish); "aA" is no pair; a count that ends after the first
letter keeps it single; NORM_IGNORECASE and NORM_IGNORENONSPACE apply to
the pair's weight as to a letter's.

Windows 95 installs code page 1252 alone: the locales of the others are not
installed there (0, error 87), nor the German phone book order.

    build/analysis-venv/bin/python tools/test_compare_locale_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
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

# The answers measured, case by case: "result error".
MEASURED = {
    (4, 0): ('3 0 3 0 3 0 3 0 3 0 3 0 3 0 1 0 1 0 1 0 3 0 3 0 2 0 3 0 2 0 3 0 2 0 3 0 3 0 3 0 3 0 3 0 3 0 3 0 '
             '3 0 3 0 1 0 1 0 3 0 3 0 3 0 1 0 2 0 3 0 1 0 2 0 1 0 3 0 0 87 0 87 0 87 0 87 0 87 0 87 0 87 0 87 '
             '0 87 0 87 0 87 0 87 0 87 0 87 0 87 0 87 0 87 0 87 0 87 0 87 0 87 0 87 0 87 0 87 0 87 0 87 0 87 0 '
             '87 0 87 0 87 0 87 0 87 0 87 0 87 0 87 0 87 0 87 0 87 0 87 0 87 3 0 1 0 1 0 1 0 0 87 1 0'),
    (4, 10): ('3 0 3 0 3 0 3 0 3 0 3 0 3 0 1 0 1 0 1 0 3 0 3 0 2 0 3 0 2 0 3 0 2 0 3 0 3 0 3 0 3 0 3 0 3 0 3 0 '
             '3 0 3 0 1 0 1 0 3 0 3 0 3 0 1 0 2 0 3 0 1 0 2 0 1 0 1 0 3 0 3 0 1 0 1 0 1 0 1 0 1 0 3 0 3 0 1 0 '
             '1 0 1 0 3 0 3 0 1 0 3 0 3 0 3 0 1 0 1 0 1 0 1 0 1 0 1 0 1 0 2 0 1 0 3 0 1 0 1 0 2 0 3 0 1 0 3 0 '
             '1 0 1 0 1 0 1 0 1 0 1 0 3 0 1 0 1 0 1 0 0 87 1 0'),
}


def main():
    pristine = win98_c.use_pristine()
    out = neo98.output_directory('compare-locale')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = out / 'c'
    subprocess.run(['cp', *(['-c'] if sys.platform == 'darwin' else ['--reflink=auto']), '-R',
                    str(pristine.resolve()), str(drive)], check=True)
    version = win98_c.kernel_version(drive)
    # Built as for the real Windows under QEMU: no SSE, subsystem 4.0.
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/compare_locale_fixture.c'), '-ffreestanding',
                    '-fno-builtin', '-nostartfiles', '-nostdlib', '-Wl,-e,_mainCRTStartup', '-mwindows',
                    '-march=pentium', '-mno-sse', '-mno-mmx', '-Wl,--major-subsystem-version,4',
                    '-lkernel32', '-luser32', '-o', str(drive / 'CMPLOC.EXE')], check=True)
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='90',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(key, None)
    registry = win98_c.journal(pristine)
    if registry.is_file():
        shutil.copy2(registry, out / 'c.registry')
    with (out / 'log.txt').open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\CMPLOC.EXE', '--quiet',
                        '--system-tree', str(drive), '--drive-c', str(drive), '--registry', str(out / 'c.registry'),
                        '--crash-report-dir', str(out / 'reports')], cwd=out, env=env, stdout=log,
                       stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=240)
    written = win98_c.path('C:\\CMPLOC.TXT', drive)
    lines = written.read_bytes().decode('latin-1').replace('\r', '').splitlines() if written else []
    shutil.rmtree(drive, ignore_errors=True)
    (out / 'CMPLOC.TXT').write_text('\n'.join(lines) + '\n', encoding='latin-1')
    fixture = (ROOT / 'tools/compare_locale_fixture.c').read_text(encoding='latin-1')
    cases = [line.strip() for line in fixture.splitlines() if line.strip().startswith('{ 0x')]
    want = (MEASURED.get(version) or MEASURED[(4, 10)]).split()
    got = {int(line.split()[0]): line.split()[3:5] for line in lines if line[:1].isdigit()}
    checks = {f'the fixture went through all {len(cases)} cases (KERNEL32 {version[0]}.{version[1]:02d})':
              'done' in lines and len(got) == len(cases) == len(want) // 2}
    for index, case in enumerate(cases):
        expected = want[2 * index:2 * index + 2]
        answer = got.get(index)
        checks[f'{index:2} {case.rstrip(",")}: {" ".join(answer or ["-"])} (Windows: {" ".join(expected)})'] = \
            answer == expected
    stops = [line for line in (out / 'log.txt').read_text(errors='replace').splitlines()
             if 'CRASHREPORT' in line or 'not installed' in line or 'not ported' in line]
    checks[f'no comparison stopped the program: {stops[:1]}'] = not stops
    for name, passed in checks.items():
        print('ok  ' if passed else 'FAIL', name, flush=True)
    if not all(checks.values()):
        print('    log:', out / 'log.txt')
    print(f'compare locale host: {sum(map(bool, checks.values()))} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    raise SystemExit(main())
