#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Andreas Horvath
"""A 32-bit program connects the 16-bit half of a thunk pair it brings along.

ThunkConnect32 loads the 16-bit DLL when no one has loaded it yet, and
LoadLibrary of KRNL386 looks beside the program. Neo98 knew only the pairs of
Windows itself in a 32-bit process, so SYS_RW32.DLL of AntiVir refused its
initialization and the scanner did not start (error 1114).

tools/thunk_pair_fixture.c is the program and the 32-bit half; the 16-bit half
is assembled here.

    build/analysis-venv/bin/python tools/test_thunk_pair_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
        _sys.exit(77)

import os
import shutil
import struct
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import win16_fixture  # noqa: E402
import win98_c  # noqa: E402

EXPECTED = '''
loaded=1
difference=1234002a
freed=1
loaded=1
difference=1234002a
freed=1
lone=0
error=45a
done=1
'''


def pair16():
    """PAIR16.DLL: LibMain, Difference(a, b) with 1234h in DX, the table of
    targets and the thunk data block, exported as pair_ThunkData16."""
    code = bytearray(b'\xb8\x01\x00\xcb')  # LibMain: mov ax, 1 / retf
    routine = len(code)
    # push bp / mov bp, sp / mov ax, [bp+8] / sub ax, [bp+6] / mov dx, 1234h / pop bp / retf 4
    code += b'\x55\x89\xe5\x8b\x46\x08\x2b\x46\x06\xba\x34\x12\x5d\xca\x04\x00'
    code += bytes(-len(code) % 4)
    table = len(code)
    code += b'\xff\xff\0\0'
    block = len(code)
    code += struct.pack('<II', 0x3130534c, 0x98aa) + b'\xff\xff\0\0'
    code += bytes(-len(code) % 16)
    # Far pointers into the first segment.
    fixes = [struct.pack('<BBHBBH', 3, 0, at, 1, 0, to) for at, to in ((table, routine), (block + 8, table))]
    return win16_fixture.build(lambda: (bytes(code), struct.pack('<H', len(fixes)) + b''.join(fixes)), bytes(64),
                               name='PAIR16', modules=('KERNEL',), library=True,
                               exports=(('PAIR_THUNKDATA16', block),))


def main():
    pristine = win98_c.use_pristine()
    out = neo98.output_directory('thunk-pair')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = out / 'c'
    copy = ['-c'] if sys.platform == 'darwin' else ['--reflink=auto']
    subprocess.run(['cp', *copy, '-R', str(pristine.resolve()), str(drive)], check=True)
    folder = drive / 'PAIR'
    folder.mkdir()
    (folder / 'PAIR16.DLL').write_bytes(pair16())
    compile_ = ['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/thunk_pair_fixture.c'), '-ffreestanding',
                '-fno-builtin', '-nostartfiles', '-nostdlib', '-march=pentium', '-mno-sse', '-mno-mmx',
                '-Wl,--major-subsystem-version,4']
    for name, partner in (('PAIR32.DLL', 'PAIR16.DLL'), ('LONE32.DLL', 'LONE16.DLL')):
        subprocess.run([*compile_, f'-DPAIR_DLL="{partner}"', '-shared', '-Wl,-e,_DllMain@12', '-Wl,--kill-at',
                        '-Wl,--export-all-symbols', '-lkernel32', '-o', str(folder / name)], check=True)
    subprocess.run([*compile_, '-mwindows', '-Wl,-e,_mainCRTStartup', '-lkernel32', '-luser32', '-o',
                    str(folder / 'PAIR.EXE')], check=True)
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='60',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(key, None)
    with (out / 'log.txt').open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\PAIR\\PAIR.EXE', '--quiet',
                        '--system-tree', str(drive), '--drive-c', str(drive), '--registry', str(out / 'c.registry'),
                        '--crash-report-dir', str(out / 'reports')], cwd=out, env=env, stdout=log,
                       stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=180)
    written = win98_c.path('C:\\PAIR.TXT', drive)
    got = written.read_text(errors='replace').splitlines() if written else []
    shutil.rmtree(drive, ignore_errors=True)
    want = EXPECTED.strip().splitlines()
    good = 0
    for i, line in enumerate(want):
        have = got[i] if i < len(got) else None
        good += have == line
        print('ok  ' if have == line else 'FAIL', line if have == line else f'{line}\n      got {have}', flush=True)
    if good != len(want):
        print('    log:', out / 'log.txt')
    print(f'thunk pair host: {good} of {len(want)} checks passed')
    return 0 if good == len(want) and len(got) == len(want) else 1


if __name__ == '__main__':
    raise SystemExit(main())
