#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The registers of a DPMI client across 0300h, 0301h and 0302h.

tools/dos_dpmi_registers_fixture.asm switches to protected mode as a 16-bit
and as a 32-bit client, fills every register with a pattern and calls INT 21h
AH=30h through 0300h, a far procedure through 0301h and an interrupt
procedure through 0302h; real mode changes every register. The DPMI
specification answers only through the registers structure, so all registers
of the client have to come back as they were. The host returned those of real
mode, and DJGPP's __dpmi_int, which leaves its frame through EBP right after
INT 31h, ran into the program's startup again: Holler 0.1.0 ended with
exception 06h at 00A7:A700001Eh. The core alone runs the fixture (the probe of
tools/test_dosbox_pure_core.py), without Windows.

    build/analysis-venv/bin/python tools/test_dos_dpmi_registers_native.py
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    _missing = [_t for _t in ['clang++', 'nasm'] if not _shutil.which(_t)]
    if _missing:
        print('SKIP: needs ' + ', '.join(_missing))
        _sys.exit(77)

import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(ROOT / 'tools'))
from test_dosbox_pure_core import build_probe  # noqa: E402

PASS = 42
CALLS = ['0300h', '0301h', '0302h']
REGISTERS = ['EAX', 'EBX', 'ECX', 'EDX', 'ESI', 'EDI', 'EBP', 'ES']
SWITCH = {1: 'no DPMI host', 2: 'no memory for the host', 3: 'the switch to protected mode failed'}


def meaning(code):
    if code == PASS:
        return 'all registers kept'
    if code in SWITCH:
        return SWITCH[code]
    if 0x10 <= code < 0x10 + 8 * len(CALLS):
        call, register = divmod(code - 0x10, 8)
        return f'{CALLS[call]} changed {REGISTERS[register]}'
    if 0x30 <= code < 0x30 + len(CALLS):
        return f'{CALLS[code - 0x30]} failed or real mode did not answer'
    return f'exit code {code}'


def main():
    out = ROOT / 'build/dos-dpmi-registers'
    drive = out / 'drive-c'
    drive.mkdir(parents=True, exist_ok=True)
    subprocess.run(['nasm', '-f', 'bin', '-o', str(drive / 'DPMIREG.COM'),
                    str(ROOT / 'tools/dos_dpmi_registers_fixture.asm')], check=True)
    (ROOT / 'build/native-app').mkdir(parents=True, exist_ok=True)
    binary, _ = build_probe(ROOT / 'build/native-app')
    failures = []
    for label, tail in (('16-bit', ''), ('32-bit', ' X')):
        result = subprocess.run([str(binary), '--drive', f'C={drive}', '--command', 'DPMIREG.COM' + tail,
                                 '--seconds', '30'], capture_output=True, text=True, timeout=300, cwd=ROOT)
        (out / f'probe-{label}.log').write_text(result.stdout + result.stderr)
        run = re.search(r'^DOSBOX PROBE first .* finished=(\d) exit=(\d+) crashed=(\d)', result.stdout, re.M)
        if not run:
            failures.append(f'{label}: no run reported (probe exit {result.returncode}, see {out})')
            continue
        finished, code, crashed = run[1] == '1', int(run[2]), run[3] == '1'
        print(f'{label} client: finished={int(finished)} crashed={int(crashed)} {meaning(code)}')
        if not finished or crashed or code != PASS:
            failures.append(f'{label}: {meaning(code)}' + (' (crashed)' if crashed else ''))
    if failures:
        print('DOS DPMI REGISTERS FAIL: ' + '; '.join(failures))
        return 1
    print('DOS DPMI REGISTERS PASS')
    return 0


if __name__ == '__main__':
    sys.exit(main())
