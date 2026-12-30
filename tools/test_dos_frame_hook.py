#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The host looks at the DOS machine only while its thread stands.

Between two frames the host types pasted text into the BIOS keyboard buffer
and reads the text screen (DBP_Neo98FrameHook, tools/build_dosbox_pure.py).
It did so while the machine ran, through the TLB the machine was rebuilding:
"No byte handler for read from 1048" (418h, the keyboard flags) ended a DOS
program after some minutes. Arachne, which maps an EMS page for every piece
of a page it loads, crashed in three of nine runs.

The program here maps an EMS page and reads the BIOS data without end for
some seconds, and NEO98_DOS_FRAME_HOOKS repeats the look of the host, so the
two meet within a second.

    build/analysis-venv/bin/python tools/test_dos_frame_hook.py
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if not _shutil.which('clang++'):
        print('SKIP: needs clang++')
        _sys.exit(77)

import os
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(ROOT / 'tools'))
from test_dosbox_pure_core import build_probe  # noqa: E402

# mov ah,43h / mov bx,4 / int 67h / or ah,ah / jnz bad / xor ax,ax / mov es,ax / mov si,[es:46Ch]
# more: mov cx,200 / map: mov ax,4400h / xor bx,bx / int 67h / mov al,[es:418h] / loop map
# mov ax,[es:46Ch] / sub ax,si / cmp ax,TICKS / jb more / mov ah,45h / int 67h / mov ax,4C2Ah / int 21h
# bad: mov ax,4C01h / int 21h
TICKS = 40
PROGRAM = bytes.fromhex('b443bb0400cd6708e4752d31c08ec0268b366c04b9c800b8004431dbcd6726a01804e2f326a16c0429f03d'
                        f'{TICKS:02x}0072e5b445cd67b82a4ccd21b8014ccd21')
RUNS = 3


def main():
    out = ROOT / 'build/dos-frame-hook'
    (ROOT / 'build/native-app').mkdir(parents=True, exist_ok=True)
    binary, _ = build_probe(ROOT / 'build/native-app')
    environment = dict(os.environ, NEO98_DOS_FRAME_HOOKS='200000')
    runs = []
    for i in range(RUNS):
        drive = out / f'drive-{i}'
        drive.mkdir(parents=True, exist_ok=True)
        (drive / 'EMSMAP.COM').write_bytes(PROGRAM)
        log = (out / f'probe-{i}.log').open('w')
        runs.append((subprocess.Popen([str(binary), '--drive', f'C={drive}', '--command', 'EMSMAP.COM', '--seconds', '90'],
                                      stdout=log, stderr=subprocess.STDOUT, env=environment, cwd=ROOT), log))
    failed = 0
    for i, (process, log) in enumerate(runs):
        process.wait(timeout=300)
        log.close()
        text = (out / f'probe-{i}.log').read_text(errors='replace')
        run = re.search(r'^DOSBOX PROBE first .* finished=(\d) exit=(\d+) crashed=(\d) message=(.*)$', text, re.M)
        good = process.returncode == 0 and run and run.group(1, 2, 3) == ('1', '42', '0')
        failed += not good
        print(('ok   ' if good else 'FAIL ') + f'run {i + 1}: ' +
              ('the machine ran to its end' if good else run[0] if run else f'probe exit {process.returncode}, see {out}'))
    print(f'DOS FRAME HOOK {"FAIL" if failed else "PASS"}')
    return 1 if failed else 0


if __name__ == '__main__':
    raise SystemExit(main())
