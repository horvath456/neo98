#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Calculator's Statistics Box and Disk Defragmenter's Scheduled Settings on
the taskbar.

tools/taskbar_dialog_fixture.c, started by WIN.INI's run= under Explorer,
opens Calculator's Statistics Box (the Sta button of the scientific view)
and Disk Defragmenter's Scheduled Settings (DEFRAG.EXE /SAGESET:1) and
counts the items of the taskbar's tab control before and after each
(docs/ACTIVATION-QUEUES.md, "The taskbar's pressed button"). Windows 98 SE
under QEMU gives both a button of their own: neither has an owner, and both
are windows of a program for 4.0. Neo98 does the same.

    build/analysis-venv/bin/python tools/test_taskbar_dialog_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
        _sys.exit(77)

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
import win98_c  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import shell_fixture  # noqa: E402

# Windows 98 SE under QEMU: a button more for each dialog (buttons before
# and after), the dialog's style and extended style, no owner, no parent.
EXPECTED = {'stats': ('+1', '94c80044', '00010100', '0', '0'),
            'schedule': ('+1', '14c821c4', '00010501', '0', '0'),
            'stats.main': ('14ca0044', '00050100')}


def answer(value):
    """The buttons as the difference, the rest as it is."""
    fields = value.split(',')
    if len(fields) == 6 and fields[0].lstrip('-').isdigit() and fields[1].lstrip('-').isdigit():
        return (f'{int(fields[1]) - int(fields[0]):+d}', *fields[2:])
    return tuple(fields)


def main():
    if win98_c.kernel_version(win98_c.use_pristine()) < (4, 10):
        print('SKIP: measured in Windows 98 SE only')
        return 77
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    out = neo98.output_directory('taskbar-dialog')
    lines, log = shell_fixture.run(out, binary, 'taskbar_dialog_fixture.c', 'TASKDLG.EXE', 'TASKDLG', seconds=240)
    got = dict(line.split('=', 1) for line in lines if '=' in line)
    for line in lines:
        print('   ', line)
    checks = {f'{key}: {got.get(key)} (Windows: {",".join(value)})': answer(got.get(key, '')) == value
              for key, value in EXPECTED.items()}
    for name, passed in checks.items():
        print('ok  ' if passed else 'FAIL', name, flush=True)
    if not all(checks.values()):
        print('    log:', out / 'host.log')
    print(f'taskbar dialog host: {sum(checks.values())} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    raise SystemExit(main())
