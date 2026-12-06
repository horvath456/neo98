#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""An interrupt a second DPMI client passes on reaches real mode once.

HOLLER.EXE starts HOLLERC.EXE (the same game without MMX), and DJGPP's start
takes INT 9 in both. The host took the vector of real mode for the first
client, and the second found the host's own entry there as the vector before
it: a key pressed while the second ran went from its handler through the
host's default to real mode, into the host's entry and back to the same
handler, without end. The game hung on its loading screen, its sound card
repeating the last of its buffer. In a DOS window started with a typed
command the key was the release of Enter.

tools/dos_dpmi_nested_irq_fixture.asm runs in the core alone (the probe of
tools/test_dosbox_pure_core.py): the first client starts the second, which
raises INT 9 once with a handler that counts and passes it on.

    build/analysis-venv/bin/python tools/test_dos_dpmi_nested_irq_native.py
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

MEANINGS = {42: 'the handler ran once', 1: 'no DPMI host', 2: 'no memory for the host',
            3: 'the switch to protected mode failed', 0x60: 'the interrupt came back to the handler, round and round',
            0x61: 'the handler did not run', 0x70: 'the second client did not start'}


def main():
    out = ROOT / 'build/dos-dpmi-nested-irq'
    drive = out / 'drive-c'
    drive.mkdir(parents=True, exist_ok=True)
    subprocess.run(['nasm', '-f', 'bin', '-o', str(drive / 'DPMINEST.COM'),
                    str(ROOT / 'tools/dos_dpmi_nested_irq_fixture.asm')], check=True)
    (ROOT / 'build/native-app').mkdir(parents=True, exist_ok=True)
    binary, _ = build_probe(ROOT / 'build/native-app')
    result = subprocess.run([str(binary), '--drive', f'C={drive}', '--command', 'DPMINEST.COM', '--seconds', '30'],
                            capture_output=True, text=True, timeout=300, cwd=ROOT)
    (out / 'probe.log').write_text(result.stdout + result.stderr)
    run = re.search(r'^DOSBOX PROBE first .* finished=(\d) exit=(\d+) crashed=(\d)', result.stdout, re.M)
    if not run:
        print(f'DOS DPMI NESTED IRQ FAIL: no run reported (probe exit {result.returncode}, see {out})')
        return 1
    finished, code, crashed = run[1] == '1', int(run[2]), run[3] == '1'
    meaning = MEANINGS.get(code, f'exit code {code}')
    print(f'finished={int(finished)} crashed={int(crashed)} {meaning}')
    if not finished or crashed or code != 42:
        print('DOS DPMI NESTED IRQ FAIL: ' + meaning + (' (crashed)' if crashed else '') +
              ('' if finished else ' (did not end)'))
        return 1
    print('DOS DPMI NESTED IRQ PASS')
    return 0


if __name__ == '__main__':
    sys.exit(main())
