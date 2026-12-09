#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""NT of real mode stays behind when the DPMI host switches to protected mode.

HOLLER.EXE's test for a 286 sets the top four bits of FLAGS, and a 386
keeps them: NT (nested task) stayed set. In real mode it does nothing; in
protected mode the next IRET returns to a task instead. The host carried it
into protected mode, and into the frame of a handler it called for an
interrupt of real mode: the game's handler of the mouse ended in "Task
switch CS Type".

tools/dos_dpmi_nt_fixture.asm runs in the core alone (the probe of
tools/test_dosbox_pure_core.py): it sets NT as that test does, switches,
and raises INT 9 in real mode with NT set for a handler of protected mode
that returns with IRET.

    build/analysis-venv/bin/python tools/test_dos_dpmi_nt_native.py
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

MEANINGS = {42: 'the handler ran once and returned, NT neither in protected mode nor in its frame',
            1: 'no DPMI host', 2: 'no memory for the host', 3: 'the switch to protected mode failed',
            0x50: 'NT was still set in protected mode after the switch',
            0x51: 'the frame of the handler carried NT', 0x52: 'the handler did not run once'}


def main():
    out = ROOT / 'build/dos-dpmi-nt'
    drive = out / 'drive-c'
    drive.mkdir(parents=True, exist_ok=True)
    subprocess.run(['nasm', '-f', 'bin', '-o', str(drive / 'DPMINT.COM'),
                    str(ROOT / 'tools/dos_dpmi_nt_fixture.asm')], check=True)
    (ROOT / 'build/native-app').mkdir(parents=True, exist_ok=True)
    binary, _ = build_probe(ROOT / 'build/native-app')
    result = subprocess.run([str(binary), '--drive', f'C={drive}', '--command', 'DPMINT.COM', '--seconds', '30'],
                            capture_output=True, text=True, timeout=300, cwd=ROOT)
    (out / 'probe.log').write_text(result.stdout + result.stderr)
    run = re.search(r'^DOSBOX PROBE first .* finished=(\d) exit=(\d+) crashed=(\d)', result.stdout, re.M)
    if not run:
        print(f'DOS DPMI NT FAIL: no run reported (probe exit {result.returncode}, see {out})')
        return 1
    finished, code, crashed = run[1] == '1', int(run[2]), run[3] == '1'
    meaning = MEANINGS.get(code, f'exit code {code}')
    print(f'finished={int(finished)} crashed={int(crashed)} {meaning}')
    if not finished or crashed or code != 42:
        print('DOS DPMI NT FAIL: ' + meaning + (' (crashed)' if crashed else '') +
              ('' if finished else ' (did not end)'))
        return 1
    print('DOS DPMI NT PASS')
    return 0


if __name__ == '__main__':
    sys.exit(main())
