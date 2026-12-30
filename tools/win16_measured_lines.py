#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Runs a 16-bit fixture of tools/*_win16_fixture.asm in Neo98 and compares
the lines it writes with the lines the same program wrote in Windows 98 SE
under QEMU (tools/test_mmsystem_win16_host.py and its siblings).

`machine` maps a line of Windows to the line Neo98 writes because the two
machines differ, not the two systems: QEMU has no sound card, Neo98 has a
wave device, a synthesizer and a mixer. `gaps` maps a line of Windows to what
Neo98 writes where it is not Windows 98 SE yet (docs/KNOWN-GAPS.md). `extra` are lines Windows cannot write
under QEMU (an open device) and Neo98 writes after the line they follow;
they are checked for what the 32-bit side of Neo98 answers. `skipped` are
lines of a part the fixture runs only in Windows."""
from __future__ import annotations

import os
import shutil
import subprocess
from pathlib import Path

import neo98
from native_app import ROOT
import win16_fixture
import win98_c


def run(binary, out, pristine, source, program, modules, written_name, deadline='90'):
    """The lines one fixture writes in a run of its own on a copy of drive C:."""
    drive = out / 'c'
    shutil.rmtree(drive, ignore_errors=True)
    subprocess.run([*__import__('test_support').CLONE, f'{pristine}/.', str(drive)], check=True)
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    win16_fixture.assemble(ROOT / 'tools' / source, out / program, program.split('.')[0], neo98.tool_environment(),
                           modules=modules, stack=0x2000)
    shutil.copyfile(out / program, drive / program)
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE=deadline,
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    for name in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(name, None)
    with (out / f'log-{program}.txt').open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', f'C:\\{program}', '--quiet',
                        '--system-tree', str(drive), '--drive-c', str(drive), '--registry', str(out / 'c.registry'),
                        '--crash-report-dir', str(out / 'reports')], cwd=out, env=env, stdout=log,
                       stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=240)
    written = win98_c.path(f'C:\\{written_name}', drive)
    got = written.read_text(errors='replace').replace('\r', '').splitlines() if written else []
    shutil.rmtree(drive, ignore_errors=True)
    return got


def expected_lines(windows, machine=None, extra=None, skipped=()):
    """The lines Neo98 has to write: those of Windows, with the machine's own
    ones in place, without those of a part the fixture leaves out in Neo98
    (`skipped`), and the lines of an open device behind the line they
    follow."""
    machine = machine or {}
    extra = extra or {}
    lines = []
    for line in windows:
        if line in skipped:
            continue
        lines.append((line, machine.get(line, line)))
        for added in extra.get(line, ()):
            lines.append((None, added))
    return lines


def compare(expected, got, gaps=None):
    """Prints one line per expected line; answers the number that differ."""
    gaps = gaps or {}
    failed = 0
    for index, (windows, line) in enumerate(expected):
        want = gaps.get(windows, line) if windows is not None else line
        have = got[index] if index < len(got) else None
        okay = have == want
        failed += not okay
        note = ''
        if windows in gaps:
            note = f' (not the same as Windows 98 SE: {windows})'
        elif windows is None:
            note = ' (an open device; Windows under QEMU has none)'
        elif line != windows:
            note = f' (the machine: Windows under QEMU {windows})'
        print(f"{'ok  ' if okay else 'FAIL'} {want or '(no line)'}{note}")
        if not okay:
            print(f'     Neo98: {have}')
    if len(got) > len(expected):
        failed += 1
        print(f'FAIL Neo98 wrote {len(got) - len(expected)} lines more, from: {got[len(expected)]}')
    return failed
