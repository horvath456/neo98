#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Run a command in a Wayland session of its own: Weston inside an X server.

The Wayland tests (tools/test_linux_wayland*.py) skip without a Wayland
session. This starts Weston with its X11 backend in the X server of DISPLAY
(Xvfb serves), so the pointer and the keyboard of that X server are Weston's
seat: XTEST moves the pointer for the Wayland programs, and the X11 window
Weston draws into shows what they show, pointer included. The X server stays
there for the tests that check that a Wayland program made no X11 window.

    xvfb-run -a -s "-screen 0 1280x1024x24" \\
        python3 tools/weston_session.py -- build/analysis-venv/bin/python tools/test_linux_wayland.py

Weston comes from PATH, or else from build/weston/root; with --fetch, a
Debian or Ubuntu system without it gets it there unpacked without root
(apt-get download, dpkg -x), together with the libraries the system lacks.
"""
from __future__ import annotations

import argparse
import os
import shutil
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
HOME = ROOT / 'build/weston'
LOCAL = HOME / 'root'
LIBRARIES = LOCAL / 'usr/lib/x86_64-linux-gnu'


def local_environment():
    env = {}
    if not (LOCAL / 'usr/bin/weston').is_file():
        return env
    env['LD_LIBRARY_PATH'] = ':'.join(filter(None, [str(LIBRARIES), str(LIBRARIES / 'weston'),
                                                     os.environ.get('LD_LIBRARY_PATH', '')]))
    # Weston looks for its modules and helpers where the package puts them;
    # the map points it at the unpacked ones.
    modules = sorted(LIBRARIES.glob('libweston-*/*.so')) + sorted((LIBRARIES / 'weston').glob('*.so'))
    entries = [f'{module.name}={module}' for module in modules]
    entries += [f'{helper.name}={helper}' for helper in sorted((LOCAL / 'usr/libexec').glob('weston-*'))]
    env['WESTON_MODULE_MAP'] = ';'.join(entries)
    return env


def fetch():
    """Unpacks Weston, and those of its dependencies this system lacks, into
    build/weston/root."""
    if not shutil.which('apt-get') or not shutil.which('dpkg'):
        raise SystemExit('weston_session: no weston, and no apt-get to fetch it')
    debs = HOME / 'debs'
    debs.mkdir(parents=True, exist_ok=True)
    wanted, seen = ['weston'], set()
    while wanted:
        package = wanted.pop()
        if package in seen:
            continue
        seen.add(package)
        if package != 'weston' and subprocess.run(['dpkg', '-s', package], capture_output=True).returncode == 0:
            continue
        if not list(debs.glob(f'{package}_*.deb')):
            subprocess.run(['apt-get', 'download', package], cwd=debs, check=True)
        subprocess.run(['dpkg', '-x', str(next(debs.glob(f'{package}_*.deb'))), str(LOCAL)], check=True)
        depends = subprocess.run(['apt-cache', 'depends', '--no-recommends', '--no-suggests', package],
                                 capture_output=True, text=True, env=dict(os.environ, LC_ALL='C')).stdout
        wanted += [line.split(':', 1)[1].strip() for line in depends.splitlines()
                   if line.strip().startswith('Depends:') and '<' not in line]


def main():
    parser = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    parser.add_argument('--fetch', action='store_true', help='unpack Weston into build/weston if it is missing')
    parser.add_argument('--size', default='1024x768', help='the size of Weston\'s output')
    parser.add_argument('command', nargs=argparse.REMAINDER)
    args = parser.parse_args()
    command = args.command[1:] if args.command[:1] == ['--'] else args.command
    if not command:
        parser.error('no command')
    if not os.environ.get('DISPLAY'):
        raise SystemExit('weston_session: needs an X server (xvfb-run)')
    weston = shutil.which('weston')
    if not weston:
        if not (LOCAL / 'usr/bin/weston').is_file() and args.fetch:
            fetch()
        if not (LOCAL / 'usr/bin/weston').is_file():
            print('SKIP: no weston (install it, or pass --fetch)')
            return 77
        weston = str(LOCAL / 'usr/bin/weston')
    env = dict(os.environ)
    if weston.startswith(str(LOCAL)):
        env.update(local_environment())
    runtime = Path(env.get('XDG_RUNTIME_DIR') or f'/run/user/{os.getuid()}')
    env['XDG_RUNTIME_DIR'] = str(runtime)
    socket = f'neo98-weston-{os.getpid()}'
    # Debian 12 keeps the shell's client in its library folder: Weston finds it
    # by itself there. The fetched one has to be named.
    client = Path(weston).parents[1] / 'libexec/weston-desktop-shell'
    HOME.mkdir(parents=True, exist_ok=True)
    config = HOME / f'weston-{os.getpid()}.ini'
    # No panel, no lock, no animations, no on-screen keyboard: only the
    # programs' own windows on a plain background.
    config.write_text('[core]\nidle-time=0\nrequire-input=false\n'
                      '[shell]\n' + (f'client={client}\n' if client.is_file() else '') + 'panel-position=none\n'
                      'background-color=0xff3a6ea5\nlocking=false\nanimation=none\nstartup-animation=none\n'
                      'close-animation=none\nfocus-animation=none\n'
                      '[input-method]\npath=\n[keyboard]\nkeymap_layout=us\n')
    width, height = args.size.split('x')
    log = HOME / f'weston-{os.getpid()}.log'
    # Weston before 12 (Debian 12 has 10) knows neither the short name of the
    # backend nor --renderer.
    version = subprocess.run([weston, '--version'], capture_output=True, text=True).stdout.split()
    old = bool(version) and version[-1].split('.')[0].isdigit() and int(version[-1].split('.')[0]) < 12
    x11 = ['--backend=x11-backend.so', '--use-pixman'] if old else ['--backend=x11', '--renderer=pixman']
    process = subprocess.Popen([weston, *x11, f'--socket={socket}',
                                f'--width={width}', f'--height={height}', f'--config={config}',
                                f'--log={log}'], env=env, stdin=subprocess.DEVNULL,
                               stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        deadline = time.monotonic() + 20
        while not (runtime / socket).exists():
            if process.poll() is not None or time.monotonic() > deadline:
                print(log.read_text(errors='replace')[-3000:] if log.is_file() else '', file=sys.stderr)
                raise SystemExit('weston_session: Weston did not start')
            time.sleep(.1)
        time.sleep(.5)  # the shell's background
        env['WAYLAND_DISPLAY'] = socket
        env['NEO98_WESTON_PID'] = str(process.pid)
        for name in ('LD_LIBRARY_PATH', 'WESTON_MODULE_MAP'):
            if name in os.environ:
                env[name] = os.environ[name]
            else:
                env.pop(name, None)
        return subprocess.run(command, env=env).returncode
    finally:
        process.terminate()
        try:
            process.wait(timeout=10)
        except subprocess.TimeoutExpired:
            process.kill()
            process.wait(timeout=10)
        config.unlink(missing_ok=True)


if __name__ == '__main__':
    sys.exit(main())
