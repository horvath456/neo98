#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Notepad starts with Word Wrap stored.

tools/notepad_wrap_fixture.c stores Word Wrap for Notepad (fWrap = 1 under
HKEY_CURRENT_USER\\Software\\Microsoft\\Notepad), starts Notepad, closes it
and starts it again, and writes each time whether Notepad runs with its
window shown and whether its edit wraps; then it switches Word Wrap through
Notepad's menu, off and on again in Windows 98 (on and off in Windows 95),
with a long line in the edit. The Notepad of Windows 98 reads Word Wrap from
the registry and sends its edit EM_FMTLINES(TRUE) in WM_CREATE: Neo98 failed
it there, and Notepad's window never showed behind the box of the fault.
The Notepad of Windows 95 does not read it, and wraps when it is switched on.
EXPECTED is the same program in Windows 95 OSR2 and in Windows 98 SE, chosen
by the version the program writes first (tools/test_fmtlines_host.py has
what EM_FMTLINES does).

    build/analysis-venv/bin/python tools/test_notepad_wrap_host.py [--no-build]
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

EXPECTED = {
    'windows=4.10': ['window=1', 'wrap=1', 'alive=1', 'wrap2=1', 'menu=1', 'switched=1,0', 'back=1,1', 'done=1'],
    'windows=4.0': ['window=1', 'wrap=0', 'alive=1', 'wrap2=0', 'menu=1', 'switched=1,1', 'back=1,0', 'done=1'],
}


def main():
    pristine = win98_c.use_pristine()
    out = neo98.output_directory('notepad-wrap')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = out / 'c'
    subprocess.run([*__import__('test_support').CLONE, f'{pristine}/.', str(drive)], check=True)
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    if win98_c.journal(pristine).is_file():
        shutil.copy2(win98_c.journal(pristine), out / 'c.registry')
    # Built as for the real Windows under QEMU: no SSE, subsystem 4.0.
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/notepad_wrap_fixture.c'), '-ffreestanding',
                    '-fno-builtin', '-nostartfiles', '-nostdlib', '-Wl,-e,_mainCRTStartup', '-mwindows',
                    '-march=pentium', '-mno-sse', '-mno-mmx', '-Wl,--major-subsystem-version,4',
                    '-lkernel32', '-luser32', '-lgdi32', '-ladvapi32', '-o', str(drive / 'NPWRAP.EXE')], check=True)
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='90',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(key, None)
    with (out / 'log.txt').open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\NPWRAP.EXE', '--quiet',
                        '--desktop', '640x480', '--system-tree', str(drive), '--drive-c', str(drive),
                        '--registry', str(out / 'c.registry'), '--crash-report-dir', str(out / 'reports')],
                       cwd=out, env=env, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=240)
    written = win98_c.path('C:\\NPWRAP\\RESULT.TXT', drive)
    got = written.read_text(errors='replace').splitlines() if written else []
    (out / 'result.txt').write_text('\n'.join(got) + '\n')
    shutil.rmtree(drive, ignore_errors=True)
    reports = sorted(p.name for p in (out / 'reports').glob('*')) if (out / 'reports').is_dir() else []
    version = got[0] if got else None
    want = EXPECTED.get(version, [])
    checks = {f'a version of Windows the test knows ({version})': bool(want)}
    for i, line in enumerate(want, 1):
        have = got[i] if i < len(got) else None
        checks[line if have == line else f'{line}\n      got {have}'] = have == line
    checks['no more lines than in Windows'] = len(got) == len(want) + 1
    checks['no crash report' if not reports else f'no crash report\n      got {", ".join(reports)}'] = not reports
    for name, passed in checks.items():
        print('ok  ' if passed else 'FAIL', name, flush=True)
    if not all(checks.values()):
        print('    result:', out / 'result.txt', ' log:', out / 'log.txt')
    print(f'notepad wrap host: {sum(map(bool, checks.values()))} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    raise SystemExit(main())
