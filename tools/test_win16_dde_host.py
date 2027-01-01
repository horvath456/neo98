#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Andreas Horvath
"""DDE messages between 16-bit and 32-bit programs and between processes.

An installer of Windows 3.1 asks Program Manager for its group with the bare
messages: WM_DDE_INITIATE to all windows, WM_DDE_EXECUTE with a global block,
WM_DDE_REQUEST, WM_DDE_TERMINATE. The two sides pack lParam differently and
every process has its own global blocks here, so the blocks have to travel
(src/x86_dde_params.cpp). Neo98 stopped a 16-bit program at its first
WM_DDE_ACK before, among them TWUNK_16.EXE, which Imaging starts.

tools/dde_win16_fixture.asm is the 16-bit client and a 16-bit server,
tools/dde_partner_fixture.c a DDEML server, a server with a bare window
procedure and a 32-bit client, with the bare messages and with DDEML.

    build/analysis-venv/bin/python tools/test_win16_dde_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    _missing = [_t for _t in ['nasm', 'i686-w64-mingw32-gcc'] if not _shutil.which(_t)]
    if _missing:  # this test builds its fixtures with them; docs/BUILDING.md
        print('SKIP: needs ' + ', '.join(_missing))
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

SERVER = '''
ddeml.execute=[CreateGroup("Neo98 Test")]
ddeml.request=1
ddeml.disconnect
raw.execute=[CreateGroup("Neo98 Test")]
raw.request=1
raw.request=3
raw.poke=8,1000,2000,1
raw.terminate
raw.execute=[CreateGroup("Neo98 Test")]
raw.request=1
raw.terminate
ddeml.execute=[CreateGroup("Neo98 Test")]
ddeml.request=1
ddeml.disconnect
raw.execute=[CreateGroup("Neo98 Test")]
raw.request=1
raw.terminate
done
'''
CLIENT = '''
client.server=1
client.ack=8000,1
client.freed=1
client.data=3000,1,Main from raw
client.item=1
client.terminate
NEODDEML.connect=1
NEODDEML.execute=1,8000
NEODDEML.request=Main from DDEML
NEODDEML.disconnect=1,0
NEORAW.connect=1
NEORAW.execute=1,8000
NEORAW.request=Main from raw
NEORAW.disconnect=1,0
NEORAW16.connect=1
NEORAW16.execute=1,8000
NEORAW16.request=Main from sixteen
NEORAW16.disconnect=1,0
NOBODY.connect=0
done
'''
# A server answered; the status of WM_DDE_ACK; the block came back; it could be
# freed; the item came back; the flags of DDEDATA; its format; the end.
RECORD = (1, 0x8000, 1, 0, 1, 0x3000, 1, 1)
# What an OLE 1 client needs besides (OLECLI.DLL, Write with a picture of
# Paint): AX of a MakeProcInstance thunk is the data segment of the procedure,
# IsTask knows the tasks of other processes, and the handles in a
# CF_METAFILEPICT name a picture of the receiver: map mode, extents, the type
# and the header size of the metafile.
EXTRA = (0x1234, 3, 8, 1000, 2000, 1, 9)


def main():
    pristine = win98_c.use_pristine()
    out = neo98.output_directory('win16-dde')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = out / 'c'
    copy = ['-c'] if sys.platform == 'darwin' else ['--reflink=auto']
    subprocess.run(['cp', *copy, '-R', str(pristine.resolve()), str(drive)], check=True)
    win16_fixture.assemble(ROOT / 'tools/dde_win16_fixture.asm', out / 'DDE16.EXE', 'DDE16', neo98.tool_environment())
    shutil.copyfile(out / 'DDE16.EXE', drive / 'DDE16.EXE')
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/dde_partner_fixture.c'), '-ffreestanding',
                    '-fno-builtin', '-nostartfiles', '-nostdlib', '-march=pentium', '-mno-sse', '-mno-mmx',
                    '-Wl,--major-subsystem-version,4', '-mwindows', '-Wl,-e,_mainCRTStartup', '-lkernel32',
                    '-luser32', '-lgdi32', '-o', str(drive / 'DDE32.EXE')], check=True)
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='90',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(key, None)
    with (out / 'log.txt').open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\DDE32.EXE', '--quiet',
                        '--system-tree', str(drive), '--drive-c', str(drive), '--registry', str(out / 'c.registry'),
                        '--crash-report-dir', str(out / 'reports')], cwd=out, env=env, stdout=log,
                       stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=180)

    def written(name):
        path = win98_c.path('C:\\' + name, drive)
        return path.read_bytes() if path else b''

    texts = {name: written(name).decode('latin-1').splitlines() for name in ('DDE32.TXT', 'DDECLI.TXT')}
    data = written('DDE16.BIN')
    shutil.rmtree(drive, ignore_errors=True)
    good = total = 0

    def check(what, have, want):
        nonlocal good, total
        total += 1
        good += have == want
        print('ok  ' if have == want else 'FAIL', what if have == want else f'{what}\n      want {want}\n      got  {have}',
              flush=True)

    for name, want in (('DDE32.TXT', SERVER), ('DDECLI.TXT', CLIENT)):
        check(name, texts[name], want.strip().splitlines())
    for i, (service, text) in enumerate((('NEODDEML', b'Main from DDEML'), ('NEORAW', b'Main from raw'),
                                         ('NEORAW16', b'Main from sixteen'))):
        record = data[i * 48:i * 48 + 48]
        check(f'16-bit client to {service}',
              (struct.unpack_from('<8H', record), record[16:].split(b'\0')[0]) if len(record) == 48 else None,
              (RECORD, text))
    found = struct.unpack_from('<7H', data, 144) if len(data) >= 158 else (None,) * 7
    check('the data segment behind MakeProcInstance', found[0], EXTRA[0])
    check('IsTask of the three servers', found[1], EXTRA[1])
    check('the metafile picture of NEORAW', found[2:], EXTRA[2:])
    if good != total:
        print('    log:', out / 'log.txt')
    print(f'win16 dde host: {good} of {total} checks passed')
    return 0 if good == total else 1


if __name__ == '__main__':
    raise SystemExit(main())
