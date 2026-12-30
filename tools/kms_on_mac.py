#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""neo98-kms on the Mac, for the host tests: neo98-host without a window.

neo98-kms, the Linux host without a window system, draws into a picture in
memory when NEO98_KMS_OUTPUT=image:WIDTHxHEIGHT is set, and many host tests
start their programs so. The Mac has no such program, but neo98-host takes the
same input script (NEO98_HOST_INPUT) and writes the same lines, and with SDL's
video driver "dummy" it opens no window. native_app.build_kms_host puts a
launcher of this file at build/native-app/neo98-kms on the Mac; it translates
the options, the environment and the few steps neo98-host does not have, starts
neo98-host, and says on stderr what neo98-kms says there about the script.

It stands in for the options the tests use. What neo98-kms does with a real
screen, the keyboard and the Wayland compositor has no counterpart here.
"""
import os
import re
import signal
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def steps(script):
    """The input script with the steps of neo98-host."""
    out = []
    for item in script.split(';'):
        match = re.fullmatch(r'([\d.]+):(quit|drag|ctrl|alt)=(.*)', item)
        if not match:
            out.append(item)
            continue
        time, action, value = match.groups()
        if action == 'quit':
            words = ['menu=quit']
        elif action == 'drag':
            x1, y1, x2, y2 = value.split(',')
            words = [f'down={x1},{y1}', f'move={x2},{y2}', f'up={x2},{y2}']
        else:
            modifier = '11' if action == 'ctrl' else '12'
            words = [f'keydown={modifier}', f'key={value}', f'keyup={modifier}']
        out += [f'{time}:{word}' for word in words]
    return ';'.join(out)


def report(line, pixels):
    """What neo98-kms says about a step that waited, for neo98-host's line."""
    match = re.match(r'NEO98 HOST input (wait|waitchild|idle|pixel)=(.*) (reached|timed out) after ([\d.]+) s$', line)
    if not match:
        return None
    action, value, end, seconds = match.groups()
    if action == 'pixel':
        point = pixels.pop(0) if pixels else '?,?'
        if end == 'reached':
            return (f'NEO98 KMS input pixel {point} is {value.lower()} after {float(seconds):.3f} s\n'
                    f'NEO98 KMS input wait={point},{value}')
        action, value = 'wait', f'{point},{value}'
    if end == 'reached' and action != 'idle':
        return f'NEO98 KMS input {action}={value}'
    return f'NEO98 KMS input {action}={value} {end} after {seconds} s'


def translate(arguments, environment):
    """The arguments and the environment of neo98-host for those of neo98-kms."""
    env = dict(environment, SDL_VIDEODRIVER='dummy')
    output = env.pop('NEO98_KMS_OUTPUT', '')
    size = re.fullmatch(r'image:(\d+x\d+)', output)
    if not size:
        raise SystemExit('NEO98 KMS: the Mac has only the picture in memory, NEO98_KMS_OUTPUT=image:WIDTHxHEIGHT')
    given, rest = {}, []
    words = iter(arguments)
    for word in words:
        if word in ('--time-limit', '--drive-c', '--system-tree', '--registry', '--desktop'):
            given[word] = next(words)
        elif word != '--verbose':  # neo98-host logs so without it
            rest.append(word)
    if '--time-limit' in given:
        env['NEO98_HOST_DEADLINE'] = given['--time-limit']
    if 'NEO98_HOST_INPUT' in env:
        env['NEO98_HOST_INPUT'] = steps(env['NEO98_HOST_INPUT'])
    drive = given.get('--drive-c') or env.get('NEO98_WIN98_ROOT') or str(ROOT / 'build/win98-c')
    line = ['-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', *rest, '--system-tree', given.get('--system-tree', drive),
            '--desktop', given.get('--desktop', size[1])]
    if '--ram-drive' not in rest:
        line += ['--drive-c', drive]
    if '--no-registry-file' not in rest:
        line += ['--registry', given.get('--registry', drive + '.registry')]
    return line, env


def main():
    line, env = translate(sys.argv[1:], os.environ)
    host = str(ROOT / 'build/native-app/neo98-host')
    pixels = re.findall(r':wait=(\d+,\d+),[0-9a-fA-F]{6}(?=;|$)', env.get('NEO98_HOST_INPUT', ''))
    child = subprocess.Popen([host, *line], env=env, stdout=subprocess.PIPE, text=True, errors='replace', bufsize=1)
    signal.signal(signal.SIGTERM, lambda *_: child.terminate())
    for text in child.stdout:
        sys.stdout.write(text)
        sys.stdout.flush()
        if said := report(text.rstrip('\n'), pixels):
            print(said, file=sys.stderr, flush=True)
    sys.exit(child.wait())


if __name__ == '__main__':
    main()
