#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The mouse of a DOS program that moves a pointer of its own by the motion
counters (INT 33h function 0Bh), as Arachne does.

Such a pointer starts where the program likes and stops at the program's own
edges, so it goes its own way beside the Windows pointer and cannot reach
the side of the picture the Windows pointer leaves the window by. The
window holds the mouse for it as for the exclusive mouse of the Misc page:
a click takes it (src/x86_dos_vm.cpp, DosVmCaptureMouse), the Windows
pointer is hidden and goes back to the middle as it nears an edge
(DosVmRecentreMouse), so every step of the hand reaches the program; when
the program ends the mouse is Windows' again. A program that takes the
driver's place (function 3) keeps the Windows pointer: its place follows the
pointer one to one.

tools/dos_mouse_steps_fixture.asm counts the steps (or, with "P", reads the
place) and notes them at each key.

    build/analysis-venv/bin/python tools/test_dos_mouse_steps_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    _missing = [_t for _t in ['nasm'] if not _shutil.which(_t)]
    if _missing:
        print('SKIP: needs ' + ', '.join(_missing))
        _sys.exit(77)

import os
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import win98_c  # noqa: E402

# The picture of mode 12h in its window (class tty), from the window's top
# left: the frame, the caption and the toolbar above it; scale 1.
LEFT, TOP = 4, 52
CENTRE = (LEFT + 320, TOP + 240)


def at(x, y):
    """A point of a script step, from the DOS window's top left."""
    return f'{x},{y}@tty'


def notes(text: str) -> dict:
    """STEPS.TXT: {'steps': (x, y), 'place': (x, y), 0: (sx, sy, px, py), ...}"""
    out = {}
    for line in text.splitlines():
        words = line.split()
        if not words:
            continue
        if words[0] in ('steps', 'place') and len(words) == 3:
            out[words[0]] = (int(words[1]), int(words[2]))
        elif words[0] == 'at' and len(words) == 6:
            out[int(words[1])] = tuple(int(w) for w in words[2:])
    return out


def main():
    out = neo98.output_directory('dos-mouse-steps')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = out / 'c'
    subprocess.run([*__import__('test_support').CLONE, f'{win98_c.use_pristine()}/.', str(drive)], check=True)
    folder = drive / 'MOUSE'
    folder.mkdir()
    subprocess.run(['nasm', '-f', 'bin', '-o', str(folder / 'STEPS.COM'),
                    str(ROOT / 'tools/dos_mouse_steps_fixture.asm')], check=True)
    (folder / 'PLACE.BAT').write_bytes(b'@C:\\MOUSE\\STEPS.COM P\r\n')

    def run(name, exe, script):
        result = drive / 'STEPS.TXT'
        if result.exists():
            result.unlink()
        env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='90',
                   NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / f'logs-{name}'),
                   NEO98_KEYMAP='US', NEO98_HOST_INPUT=script)
        for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_DOS_MODE', 'NEO98_DOS_MODE_COMMAND'):
            env.pop(key, None)
        log_path = out / f'{name}.txt'
        with log_path.open('wb') as log:
            subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', exe, '--quiet',
                            '--desktop', '1024x768', '--system-tree', str(drive), '--drive-c', str(drive),
                            '--registry', str(out / 'c.registry'), '--crash-report-dir', str(out / 'reports')],
                           cwd=out, env=env, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL,
                           timeout=180)
        path = win98_c.path('C:\\STEPS.TXT', drive)
        return log_path, log_path.read_text(errors='replace'), notes(path.read_text(errors='replace') if path else '')

    cx, cy = CENTRE
    # Steps: a click takes the mouse, then thirty movements of 200 pixels to
    # the left, three times what lies between the middle and the edge.
    steps = ['0:wait=tty', f'4:move={at(cx, cy)}', '4.5:key=41', f'5:click={at(cx, cy)}', '5.5:key=42']
    t = 6.0
    for _ in range(30):
        steps.append(f'{t:.1f}:move={at(cx - 200, cy)}')
        t += 0.1
    steps += [f'{t + 0.5:.1f}:key=43', f'{t + 1:.1f}:key=0d', f'{t + 3:.1f}:move={at(cx, cy)}',
              f'{t + 4:.1f}:shot=steps.png', f'{t + 5:.0f}:menu=quit']
    steps_log, steps_host, counted = run('steps', 'C:\\MOUSE\\STEPS.COM', ';'.join(steps))
    # The place: the same click takes nothing, and the place follows the pointer.
    a, b = (LEFT + 120, TOP + 100), (LEFT + 420, TOP + 340)
    place = ['0:wait=tty', f'4:move={at(*a)}', '4.5:key=41', f'5:click={at(*a)}',
             f'5.5:move={at(*b)}', '6:key=42', '6.5:key=0d', '9:menu=quit']
    place_log, place_host, placed = run('place', 'C:\\MOUSE\\PLACE.BAT', ';'.join(place))

    held = 'DOSVM mouse held (the program counts the mouse\'s steps)'
    before, taken, after = counted.get(0), counted.get(1), counted.get(2)
    went = after[0] - taken[0] if taken and after else 0
    first, second = placed.get(0), placed.get(1)
    moved = (second[2] - first[2], second[3] - first[3]) if first and second else None
    checks = {
        'the program counted steps': 'steps' in counted and before is not None,
        'a click takes the mouse for the program that counts steps': held in steps_host,
        'the steps go on past the edge of the window (30 x 200 to the left)': went <= -5000,
        'no step goes the wrong way': after is not None and after[1] - taken[1] in range(-40, 41),
        'the mouse is Windows\' again when the program has ended': 'DOSVM mouse let go' in steps_host.split(held, 1)[-1],
        'a program that takes the place keeps the Windows pointer': 'DOSVM mouse held' not in place_host,
        'its place follows the pointer one to one':
            moved is not None and abs(moved[0] - (b[0] - a[0])) <= 2 and abs(moved[1] - (b[1] - a[1])) <= 2,
        'no fault box': 'FAULT BOX' not in steps_host + place_host,
    }
    for label, passed in checks.items():
        print('ok  ' if passed else 'FAIL', label, flush=True)
    print(f'    steps to the left after the click: {went}; the place moved by {moved}')
    if not all(checks.values()):
        print('    logs:', steps_log, place_log)
        print('    steps:', counted)
        print('    place:', placed)
    print(f'dos mouse steps host: {sum(checks.values())} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    sys.exit(main())
