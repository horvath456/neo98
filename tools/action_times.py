#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""How long the everyday actions take: processor and wall time.

Starts the shell in neo98-host on a copy of the kept first logon
(tools/first_logon.py) and plays a script of input steps, as the tests do
(NEO98_HOST_INPUT). Every action stands between two quiet points of the
machine (`idle=` steps: no thread of any process runnable for that long),
and is measured from the first to the second:

- wall: the time from the input to the moment the machine went quiet, the
  quiet interval itself not counted;
- shown: for actions that wait for a window, the time until it was there and
  visible;
- cpu: the processor time of the host process (all its threads, from
  /proc/PID/task/*/schedstat) over the same interval.

Each action runs ROUNDS times in one session; the first round meets the
modules for the first time in that session, the later ones as they come
again.

    build/analysis-venv/bin/python tools/action_times.py [--no-build] [--rounds 3] [--sessions 1]
        [--only NAME,...] [--json FILE]

Results in build/action-times/results.json; docs/PERFORMANCE.md has the
table of a run and how to read it.
"""
from __future__ import annotations

import argparse
import json
import os
from pathlib import Path
import statistics
import subprocess
import sys
import threading
import time

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import first_logon  # noqa: E402
import win98_c  # noqa: E402

QUIET_MS = 300
CHUNK_MS = 20
SETTLE_MS = 450
# Alt as the keyboard holds it (VK_LMENU).
ALT = 'a4'
TEXT = ('The quick brown fox jumps over the lazy dog. ' * 23)[:1000]


def chord(modifier, letter):
    return [f'keydown={modifier}', f'type={letter}', f'keyup={modifier}']


def esc(times=1):
    return ['key=1b'] * times


def actions(rounds):
    """(name, set-up steps, measured steps, steps after) for each action, in order."""
    notepad = 'C:\\WINDOWS\\NOTEPAD.EXE'
    plan = [('nothing (2 s of the desktop)', [], ['idle=2000'], [])]
    start_menu = win98_c.start_menu_class()
    for _ in range(rounds):
        plan += [
            ('Start menu', [], ['click=25,587', f'wait={start_menu}'], esc()),
            ('Start menu > Programs', ['click=25,587', f'wait={start_menu}', f'idle={QUIET_MS}'],
             ['type=p'], esc(2)),
        ]
    for _ in range(rounds):
        plan += [
            ('start Notepad', [], [f'guestopen={notepad}', 'wait=Notepad'], []),
            ('Notepad: open File menu', [], chord(ALT, 'f') + ['wait=#32768'], esc(2)),
            ('Notepad: Open dialog', chord(ALT, 'f') + ['wait=#32768', f'idle={QUIET_MS}'],
             ['type=o', 'wait=#32770|Open'], esc()),
            # 50 characters at a time, as a fast hand types ahead: the
            # whole text in one step would be 2000 packets at once.
            ('Notepad: type 1000 characters', [],
             [step for at in range(0, len(TEXT), 50) for step in (f'type={TEXT[at:at + 50]}', f'idle={CHUNK_MS}')],
             ['close=Untitled - Notepad', f'idle={QUIET_MS}', 'type=n']),
        ]
    for _ in range(rounds):
        plan += [
            ('start WordPad', [], ['guestopen=C:\\Program Files\\Accessories\\WORDPAD.EXE', 'wait=WordPadClass'],
             ['close=Document - WordPad']),
            ('start Paint', [], ['guestopen=C:\\WINDOWS\\PBRUSH.EXE', 'wait=MSPaintApp'], ['close=untitled - Paint']),
        ]
    for _ in range(rounds):
        plan += [
            ('Explorer: open C:\\WINDOWS', [], ['guestopen=C:\\WINDOWS', 'wait=CabinetWClass|Windows'], ['close=Windows']),
            ('Explorer: open C:\\WINDOWS\\SYSTEM', [], ['guestopen=C:\\WINDOWS\\SYSTEM', 'wait=CabinetWClass|System'], []),
            ('Explorer: large icons', [], chord(ALT, 'v') + ['type=g'], []),
            ('Explorer: details', [], chord(ALT, 'v') + ['type=d'], []),
            ('Explorer: scroll 10 pages', [], ['key=22'] * 10, ['key=24']),
            ('Explorer: close', [], ['close=System'], []),
        ]
    for _ in range(rounds):
        plan += [
            ('Control Panel', [], ['guestopen=C:\\WINDOWS\\CONTROL.EXE', 'wait=CabinetWClass|Control Panel'],
             ['close=Control Panel']),
            ('Display Properties', ['click=25,587', f'wait={start_menu}', f'idle={QUIET_MS}', 'type=r',
                                    'wait=#32770|Run', f'idle={QUIET_MS}', 'type=control desk.cpl'],
             ['key=0d', 'wait=#32770|Display Properties'], esc()),
        ]
    return plan


def cpu_ns(pid):
    total = 0
    try:
        tasks = os.listdir(f'/proc/{pid}/task')
    except OSError:
        return None
    for task in tasks:
        try:
            with open(f'/proc/{pid}/task/{task}/schedstat') as file:
                total += int(file.read().split()[0])
        except (OSError, ValueError, IndexError):
            pass
    return total


def session(binary, out, plan, only):
    drive, registry = first_logon.clone(out / 'session')
    steps = ['0:wait=Shell_TrayWnd', f'0:idle={SETTLE_MS}']
    marks = []  # for each measured action: index of its quiet points among the waits
    waits = 2

    def add(items):
        nonlocal waits
        for item in items:
            steps.append('0:' + item)
            if item.split('=')[0] in ('wait', 'waitchild', 'idle'):
                waits += 1

    for name, before, measured, after in plan:
        if only and name not in only:
            continue
        add(before)
        add([f'idle={SETTLE_MS}'])
        start = waits - 1
        # Quiet the measured steps wait for themselves is not time of the action.
        quiet = sum(CHUNK_MS for item in measured if item == f'idle={CHUNK_MS}') / 1000
        add(measured)
        shown = waits - 1 if measured and measured[-1].startswith('wait=') else None
        add([f'idle={QUIET_MS}'])
        marks.append((name, start, shown, waits - 1, quiet))
        add(after)
        add([f'idle={QUIET_MS}'])
    steps.append('0:menu=quit')
    env = dict(neo98.tool_environment(), SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
               NEO98_HOST_INPUT=';'.join(steps), NEO98_SETTINGS_DIR=str(out / 'settings'),
               NEO98_LOG_DIR=str(out / 'logs'))
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_TRACE_CALLS_FROM', 'NEO98_TRACE_PAINT'):
        env.pop(key, None)
    command = [str(binary), '-', str(ROOT / 'build/generated/notepad-fixedsys.fnt'),
               '--system-tree', str(win98_c.FOLDER), '--drive-c', str(drive), '--registry', str(registry),
               '--desktop', '800x600', '--exe', 'C:\\WINDOWS\\EXPLORER.EXE', '--quiet',
               '--crash-report-dir', str(out / 'reports')]
    process = subprocess.Popen(command, cwd=ROOT, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                               stdin=subprocess.DEVNULL, text=True, errors='replace')
    points = []  # (wall, cpu ns, seconds the host reports, met)
    log = (out / 'host.log').open('w', buffering=1)

    def kill():
        if process.poll() is None:
            process.kill()
    timer = threading.Timer(1800, kill)
    timer.start()
    try:
        for line in process.stdout:
            now, cpu = time.monotonic(), cpu_ns(process.pid)
            log.write(line)
            if line.startswith('NEO98 HOST input ') and (' reached after ' in line or ' timed out after ' in line):
                seconds = float(line.rsplit(' after ', 1)[1].split()[0])
                points.append((now, cpu, seconds, ' reached after ' in line))
        process.wait()
    finally:
        timer.cancel()
        log.close()
    results = []
    for name, start, shown, end, quiet in marks:
        if end >= len(points):
            results.append({'name': name, 'missing': True})
            continue
        t0, c0, _, _ = points[start]
        t1, c1, _, met = points[end]
        row = {'name': name, 'wall': max(0.0, t1 - t0 - QUIET_MS / 1000 - quiet), 'cpu': (c1 - c0) / 1e9,
               'quiet_reached': met}
        if shown is not None:
            row['shown'] = points[shown][2]
            row['shown_reached'] = points[shown][3]
        results.append(row)
    return results, process.returncode


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--no-build', action='store_true')
    parser.add_argument('--rounds', type=int, default=3)
    parser.add_argument('--sessions', type=int, default=1)
    parser.add_argument('--only', default='')
    parser.add_argument('--json')
    parser.add_argument('--binary')
    arguments = parser.parse_args()
    win98_c.use_pristine()
    out = neo98.output_directory('action-times')
    binary = Path(arguments.binary) if arguments.binary else ROOT / 'build/native-app/neo98-host'
    if not arguments.no_build and not arguments.binary:
        binary = build_host()
    only = set(filter(None, arguments.only.split(',')))
    plan = actions(arguments.rounds)
    rows, codes = [], []
    for _ in range(arguments.sessions):
        results, code = session(binary, out, plan, only)
        rows += results
        codes.append(code)
    table = {}
    for row in rows:
        entry = table.setdefault(row['name'], {'wall': [], 'cpu': [], 'shown': [], 'failed': 0})
        if row.get('missing') or not row['quiet_reached'] or not row.get('shown_reached', True):
            entry['failed'] += 1
            continue
        entry['wall'].append(row['wall'])
        entry['cpu'].append(row['cpu'])
        if 'shown' in row:
            entry['shown'].append(row['shown'])
    print(f"{'action':34} {'wall s (median, min-max)':>26} {'cpu s (median)':>15} {'shown s':>8}")
    for name, entry in table.items():
        if not entry['wall']:
            print(f'{name:34} failed')
            continue
        wall = entry['wall']
        print(f"{name:34} {statistics.median(wall):8.2f} ({min(wall):.2f}-{max(wall):.2f})"
              f"{statistics.median(entry['cpu']):>15.2f}"
              f"{(' %8.2f' % statistics.median(entry['shown'])) if entry['shown'] else '':>9}"
              f"{'  failed %d' % entry['failed'] if entry['failed'] else ''}")
    summary = {'binary': str(binary), 'rows': rows, 'exit': codes}
    (out / 'results.json').write_text(json.dumps(summary, indent=2) + '\n')
    if arguments.json:
        Path(arguments.json).write_text(json.dumps(summary, indent=2) + '\n')
    return 0 if all(code == 0 for code in codes) else 1


if __name__ == '__main__':
    sys.exit(main())
