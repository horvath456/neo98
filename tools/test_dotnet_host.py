#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Programs of .NET 2.0 with the real runtime (docs/DOTNET.md).

Needs a drive C: on which the .NET Framework 2.0 is installed, with its
registry beside it (<drive>.registry); without one the test is skipped. The
test works on a copy. The C# compiler of the framework makes both programs in
the guest: tools/dotnet_threads_fixture.cs (garbage collections against
threads that allocate, spin and sleep, Thread.Abort, the thread pool, faults)
and tools/dotnet_forms_fixture.cs (a window of Windows Forms whose button is
pressed with the mouse).

    build/analysis-venv/bin/python tools/test_dotnet_host.py [--drive FOLDER] [--no-build]
"""
from __future__ import annotations

import argparse
import os
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
import win98_c  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402

COMPILER = 'WINDOWS/Microsoft.NET/Framework/v2.0.50727/csc.exe'
THREADS = ['runtime 2.0', 'collected True', 'ended True, ran True, damaged 0', 'abort: caught', 'abort: finally',
           'abort: joined True', 'pool True 50', 'null reference', 'divide by zero', 'end']
FORMS = ['invoked', 'collected', 'clicks 1', 'end']


def run(out, binary, drive, program, arguments='', seconds=60, steps=''):
    """One program as the first of its session; the host's log."""
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE=str(seconds),
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'), NEO98_HOST_INPUT=steps)
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU'):
        env.pop(key, None)
    if not steps:
        env.pop('NEO98_HOST_INPUT')
    name = program.rsplit('\\', 1)[1]
    log = out / f'{name}.log'
    with log.open('wb') as target:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', program,
                        '--command', f'{name} {arguments}'.strip(), '--quiet', '--desktop', '800x600',
                        '--system-tree', str(drive), '--drive-c', str(drive),
                        '--registry', str(win98_c.journal(drive)), '--crash-report-dir', str(out / 'reports')],
                       cwd=out, env=env, stdout=target, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL,
                       timeout=seconds + 60)
    return log.read_text(errors='replace')


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--drive', type=Path, default=ROOT / 'build/dotnet/c')
    parser.add_argument('--no-build', action='store_true')
    args = parser.parse_args()
    source = args.drive.resolve()
    if not (source / COMPILER).is_file():
        print(f'SKIP: no .NET Framework 2.0 on {args.drive}')
        return 77
    # Not build/dotnet: that holds the drive with the framework, and this folder is emptied.
    out = neo98.output_directory('dotnet-host')
    if out.resolve() == source or out.resolve() in source.parents or source in out.resolve().parents:
        raise SystemExit(f'{args.drive} and {out}, which this test empties, lie one inside the other')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    drive = out / 'c'
    copy = ['cp', '-c', '-R', '-p'] if sys.platform == 'darwin' else [*__import__('test_support').CLONE]
    subprocess.run([*copy, str(source), str(drive)], check=True)
    if win98_c.journal(source).is_file():
        shutil.copy2(win98_c.journal(source), win98_c.journal(drive))
    binary = ROOT / 'build/native-app/neo98-host' if args.no_build else build_host()
    failures = []
    compiler = 'C:\\' + COMPILER.replace('/', '\\')
    for name, kind, expected, steps in (('THREADS', 'exe', THREADS, ''), ('FORMS', 'winexe', FORMS, '3:click=283,90')):
        text = (ROOT / f'tools/dotnet_{name.lower()}_fixture.cs').read_text()
        (drive / f'{name}.CS').write_bytes(text.replace('\n', '\r\n').encode())
        log = run(out, binary, drive, compiler, f'/nologo /optimize /target:{kind} /out:C:\\{name}.EXE C:\\{name}.CS')
        if not (drive / f'{name}.EXE').is_file():
            failures.append(f'{name}: not compiled: {log[-400:]}')
            continue
        log = run(out, binary, drive, f'C:\\{name}.EXE', steps=steps)
        written = drive / f'{name}.TXT'
        lines = written.read_text(errors='replace').splitlines() if written.is_file() else []
        if lines != expected:
            failures.append(f'{name}: {lines}, not {expected}: {log[-400:]}')
    for failure in failures:
        print('FAIL', failure)
    print(f'DOTNET {"FAIL" if failures else "PASS"}: {len(THREADS)} answers of threads, {len(FORMS)} of a window')
    return 1 if failures else 0


if __name__ == '__main__':
    raise SystemExit(main())
