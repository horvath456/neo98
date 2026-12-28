#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Who gets a signaled object, and where the turn of a thread ends.

tools/thread_wake_fixture.c lets threads and a second process wait for events,
semaphores and a mutex, signals them and takes the signal back at once
(src/x86_multiwait.cpp, SatisfyWaits). A waiter of a higher priority has run
before the signaling call is over (Application::WakeThread). Then a thread
takes a lock, makes all its calls while it holds it, and works without calls
outside: another thread has to find the lock open now and then
(src/x86_app.cpp, Slice). The runtime of .NET lives on the first and the last.

The order was read in VWIN32's code (the services of SetEvent, PulseEvent,
ReleaseSemaphore and ReleaseMutex); it was not measured in Windows 98 SE.

    build/analysis-venv/bin/python tools/test_thread_wake_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
        _sys.exit(77)

import shutil
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import plain_fixture  # noqa: E402

EXPECTED = [
    'set and reset, one=0', 'set and reset, any=1', 'the same twice=ffffffff', 'pulse, first=0', 'pulse, second=102',
    'event taken back=102', 'event, waiter=0', 'count before=0', 'semaphore taken back=102', 'semaphore, first=0',
    'semaphore, second=0', 'mutex taken back=102', 'mutex, waiter=0', 'mutex after that=0', 'all, one missing=102',
    'all, still there=0', 'all, both=0', 'all, used up=102', 'order=123', 'at once, event=1', 'at once, pulse=1',
    'at once, semaphore=1', 'at once, mutex=1', 'at once, section=1', 'child=1', 'other process=20', 'lock seen open=1']


def main():
    out = neo98.output_directory('thread-wake')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = plain_fixture.drive_for(out)
    plain_fixture.build('thread_wake_fixture.c', drive / 'WAKE.EXE')
    lines, log = plain_fixture.run(out, binary, drive, 'C:\\WAKE.EXE', 'C:\\WAKE.TXT', seconds=30)
    failures = [f'{have!r}, not {want!r}' for have, want in zip(lines, EXPECTED) if have != want]
    if len(lines) != len(EXPECTED):
        failures.append(f'{len(lines)} lines, not {len(EXPECTED)}: {log[-600:]}')
    for failure in failures:
        print('FAIL', failure)
    print(f'THREAD WAKE {"FAIL" if failures else "PASS"}: {len(EXPECTED)} answers')
    return 1 if failures else 0


if __name__ == '__main__':
    raise SystemExit(main())
