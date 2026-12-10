#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Timer 0's counter goes round together with its interrupt, and the interrupt
comes when the program lets it.

A program that keeps the time by the interrupts plus the counter (DJGPP's
uclock, HOLLER's fast timer) saw it go back by a whole period, two ways:
- DOSBox works the counter out from the time and raises the interrupt by an
  event. A read of the counter inside a block of the dynamic core found the
  period over while the event still waited for the end of the block: the
  counter round, nothing requested (x86 hosts).
- The dynamic recompiler of the other hosts (Apple silicon) did not take an
  interrupt that waited when STI or POPF turned interrupts on again, until
  the block chain ran out of cycles: the interrupt still requested when the
  counter was past half its period, where the program takes the request for
  one of the period to come.
HOLLER's wait for the retrace, timed that way, ended at once; after nine such
waits in a row it took the VGA for one without the bit and ran eight times too
fast, and its music by the timer stumbled.

tools/dos_pit_counter_fixture.asm runs in the core alone (the probe of
tools/test_dosbox_pure_core.py) on the dynamic core, timer 0 at 291 Hz, and
reads that time for 600 periods.

    build/analysis-venv/bin/python tools/test_dos_pit_counter.py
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

MEANINGS = {42: 'the time went on for 600 periods without going back',
            0x50: 'the time went back by a period: the counter went round apart from its interrupt',
            0x51: 'no interrupt of timer 0 came'}


def main():
    out = ROOT / 'build/dos-pit-counter'
    drive = out / 'drive-c'
    drive.mkdir(parents=True, exist_ok=True)
    subprocess.run(['nasm', '-f', 'bin', '-o', str(drive / 'PITCNT.COM'),
                    str(ROOT / 'tools/dos_pit_counter_fixture.asm')], check=True)
    (ROOT / 'build/native-app').mkdir(parents=True, exist_ok=True)
    binary, _ = build_probe(ROOT / 'build/native-app')
    result = subprocess.run([str(binary), '--drive', f'C={drive}', '--command', 'PITCNT.COM', '--seconds', '30',
                             '--option', 'cpu_core=dynamic'],
                            capture_output=True, text=True, timeout=300, cwd=ROOT)
    (out / 'probe.log').write_text(result.stdout + result.stderr)
    run = re.search(r'^DOSBOX PROBE first .* finished=(\d) exit=(\d+) crashed=(\d)', result.stdout, re.M)
    if not run:
        print(f'DOS PIT COUNTER FAIL: no run reported (probe exit {result.returncode}, see {out})')
        return 1
    finished, code, crashed = run[1] == '1', int(run[2]), run[3] == '1'
    meaning = MEANINGS.get(code, f'exit code {code}')
    print(f'finished={int(finished)} crashed={int(crashed)} {meaning}')
    if not finished or crashed or code != 42:
        print('DOS PIT COUNTER FAIL: ' + meaning + (' (crashed)' if crashed else '') +
              ('' if finished else ' (did not end)'))
        return 1
    print('DOS PIT COUNTER PASS')
    return 0


if __name__ == '__main__':
    sys.exit(main())
