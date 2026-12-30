#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""A saved state holds every process of a session that has as many as it can have.

tools/state_processes_fixture.c runs 64 children in a game machine. A state is
saved while they run, the children are let go and end, and the state is
loaded: the host starts over with it. All 64 have to run again, each with the
number it keeps in its own memory, and end when they are let go once more.

    build/analysis-venv/bin/python tools/test_state_processes_host.py [--no-build]

Results in build/state-processes.
"""
from __future__ import annotations

import argparse
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

if not shutil.which('i686-w64-mingw32-gcc'):
    print('SKIP: needs i686-w64-mingw32-gcc')
    sys.exit(77)

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from native_app import ROOT, build_host  # noqa: E402
import win98_c  # noqa: E402

WORK = ROOT / 'build/state-processes'
STEPS = ['0:wait=StateProcesses|ready', '0:idle=500', '0:state=save:All', '3:key=47', '3:wait=StateProcesses|done',
         '3.5:shot={work}/before.bmp', '4:state=loadname:All', '6:pause=0', '6:wait=StateProcesses|ready', '6.5:key=47',
         '6.5:wait=StateProcesses|done', '7.5:menu=quit']


def clone_machine(machine):
    """A machine folder with a writable copy of the pristine drive C:."""
    pristine = win98_c.use_pristine()
    machine.mkdir(parents=True)
    copy = ['cp', '-c', '-R'] if sys.platform == 'darwin' else ['cp', '--reflink=auto', '-R']
    subprocess.run([*copy, str(pristine), str(machine / 'C')], check=True)
    (machine / 'C' / win98_c.PRISTINE_MANIFEST).unlink(missing_ok=True)
    if win98_c.journal(pristine).is_file():
        shutil.copyfile(win98_c.journal(pristine), machine / 'C.registry')
    return machine


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--no-build', action='store_true')
    args = parser.parse_args()
    binary = ROOT / 'build/native-app/neo98-host' if args.no_build else build_host()
    shutil.rmtree(WORK, ignore_errors=True)
    (WORK / 'settings').mkdir(parents=True)
    (WORK / 'tmp').mkdir()
    machine = clone_machine(WORK / 'machine')
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/state_processes_fixture.c'), '-nostartfiles',
                    '-nostdlib', '-Wl,-e,_mainCRTStartup', '-mwindows', '-luser32', '-lkernel32',
                    '-o', str(machine / 'C/STPROCS.EXE')], check=True)
    (WORK / 'settings/settings.ini').write_text(f'# Test\nmachine = {machine}\nscale = 1\n')
    env = {'HOME': str(Path.home()), 'PATH': os.environ.get('PATH', ''), 'SDL_VIDEODRIVER': 'dummy',
           'SDL_AUDIODRIVER': 'dummy', 'NEO98_SETTINGS_DIR': str(WORK / 'settings'), 'NEO98_LOG_DIR': str(WORK / 'logs'),
           'TMPDIR': str(WORK / 'tmp'), 'NEO98_REVISION': 'test-1', 'NEO98_HOST_DEADLINE': '200',
           'NEO98_HOST_INPUT_ONCE': '1', 'NEO98_HOST_INPUT': ';'.join(STEPS).format(work=WORK)}
    # GTK opens a display on Linux, with SDL's dummy driver too.
    env.update({name: os.environ[name] for name in ('DISPLAY', 'WAYLAND_DISPLAY', 'XDG_RUNTIME_DIR', 'GDK_BACKEND')
                if name in os.environ})
    log = ''
    try:
        for arguments in (['--game-machine-create', 'C:\\STPROCS.EXE', '--game-machine-name', 'Processes'],
                          ['--game-machine', 'Processes']):
            result = subprocess.run([str(binary), *arguments], cwd=ROOT, env=env, capture_output=True, text=True,
                                    errors='replace', stdin=subprocess.DEVNULL, timeout=280)
            log += f'---- {" ".join(arguments)}: {result.returncode}\n{result.stdout}{result.stderr}'
        written = next(machine.glob('*/Processes/C-Schicht/STPROCS.TXT'), None)
        found = dict(re.findall(r'(\w+)=(-?\d+)', written.read_text())) if written else {}
    finally:
        for path in sorted(p for p in (WORK / 'logs').rglob('*') if p.is_file()):
            log += f'---- {path.name}\n{path.read_text(errors="replace")}'
        (WORK / 'log.txt').write_text(log)
        shutil.rmtree(WORK / 'machine', ignore_errors=True)
    ended = len(re.findall(r'input wait=StateProcesses\|done reached', log))
    checks = {
        'the state was saved while the 64 children ran': 'NEO98 HOST state saved id=' in log,
        'the machine was built from it, and nothing of the load was refused or failed':
            re.search(r'^NEO98 HOST state loaded id=', log, re.M) is not None
            and not re.search(r'NEO98 HOST state (load id=\S+ (failed|refused):|refused:)', log),
        f'the children were let go before the load and after it: {ended}': ended >= 2,
        f'after the load all 64 run, each with its own number, and end with code 0: {found}':
            found == {'started': '64', 'alive': '64', 'sum': str(64 * 65 // 2), 'ended': '64'},
    }
    for name, passed in checks.items():
        print('ok  ' if passed else 'FAIL', name, flush=True)
    print(f'Log in {WORK}', flush=True)
    if not all(checks.values()):
        raise SystemExit(f'{sum(not passed for passed in checks.values())} of {len(checks)} checks failed')
    print(f'state processes host: all {len(checks)} checks passed', flush=True)


if __name__ == '__main__':
    main()
