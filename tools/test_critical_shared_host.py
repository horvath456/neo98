#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""A critical section in a DLL's shared data outlives the process that left first.

KERNEL32 keeps a list of processes with each section: InitializeCriticalSection
puts the caller in it, ReinitializeCriticalSection adds the caller to the
list of a section that is one already, and UninitializeCriticalSection takes
the caller out and deletes the section only when no process is left in it.
COMDLG32 of Windows 95 keeps its section in shared data and calls the two as
each process attaches and detaches. Neo98 answered UninitializeCriticalSection
as DeleteCriticalSection: the first program to end took the section from the
others, and the next one to end met a dead section ("Unhandled
critical-section exception c0000005" at its ExitProcess).

tools/critical_shared_fixture.c does what COMDLG32 does with a DLL of its own,
in a parent and a child; the parent leaves first, the child enters the
section afterwards and leaves last.

    build/analysis-venv/bin/python tools/test_critical_shared_host.py [--no-build]

Results in build/critical-shared/results.json.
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


def build(drive, env):
    import pefile
    source = ROOT / 'tools/critical_shared_fixture.c'
    common = ['i686-w64-mingw32-gcc', str(source), '-O1', '-nostartfiles']
    dll = drive / 'CRITSHR.DLL'
    subprocess.run([*common, '-DBUILD_DLL', '-shared', '-Wl,--entry,_DllMain@12', '-Wl,--kill-at',
                    '-Wl,--image-base,0xb5000000', '-lkernel32', '-o', str(dll)], env=env, check=True)
    pe = pefile.PE(str(dll))
    section = next(s for s in pe.sections if s.Name.rstrip(b'\0') == b'.shared')
    section.Characteristics |= 0x10000000  # IMAGE_SCN_MEM_SHARED
    data = pe.write()
    pe.close()
    dll.write_bytes(data)
    subprocess.run([*common, '-Wl,-e,_mainCRTStartup', '-mwindows', '-luser32', '-lkernel32',
                    '-o', str(drive / 'CRITSHR.EXE')], env=env, check=True)


def main():
    pristine = win98_c.use_pristine()
    out = neo98.output_directory('critical-shared')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = out / 'c'
    subprocess.run(['cp', *(['-c'] if sys.platform == 'darwin' else ['--reflink=auto']), '-R',
                    str(pristine.resolve()), str(drive)], check=True)
    (drive / win98_c.PRISTINE_MANIFEST).unlink(missing_ok=True)
    build(drive, neo98.tool_environment())
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='60',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(key, None)
    with (out / 'log.txt').open('wb') as log:
        result = subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\CRITSHR.EXE',
                                 '--quiet', '--system-tree', str(drive), '--drive-c', str(drive),
                                 '--registry', str(out / 'c.registry'), '--crash-report-dir', str(out / 'reports')],
                                cwd=out, env=env, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL,
                                timeout=180)
    written = win98_c.path('C:\\CRITSHR.TXT', drive)
    got = dict(line.split('=', 1) for line in written.read_text().split() if '=' in line) if written else {}
    shutil.rmtree(drive, ignore_errors=True)
    log = (out / 'log.txt').read_text(errors='replace')
    faults = [line for line in log.splitlines() if 'critical-section exception' in line or 'CRASHREPORT' in line]
    checks = {
        f'the parent ran to its end and started the child: {result.returncode}':
            got.get('done') == '1' and got.get('started') == '1' and got.get('child_ready') == '1',
        f'the section is one in the parent: type {got.get("parent_use")}': got.get('parent_use') == '4',
        f'it is still one after the parent left, the child being in its list: type {got.get("parent_left")}':
            got.get('parent_left') == '4',
        f'the child enters it afterwards and deletes it as the last to leave: exit code {got.get("child_code")}':
            got.get('child_ended') == '1' and got.get('child_code') == '0',
        f'no critical-section exception: {faults[:1]}': not faults,
    }
    (out / 'results.json').write_text(json.dumps({'written': got, 'checks': checks}, indent=1))
    for name, passed in checks.items():
        print('ok  ' if passed else 'FAIL', name, flush=True)
    if not all(checks.values()):
        print('    log:', out / 'log.txt')
        return 1
    print('critical shared: passed')
    return 0


if __name__ == '__main__':
    sys.exit(main())
