#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""A window reads the press of a click before its release.

A press asks the window under it (WM_NCHITTEST, WM_MOUSEACTIVATE) before it goes
into the queue. While the thread that delivers it waits for the answer, another
thread of the process took the release behind it and queued that first. The
taskbar of Explorer then kept its button pressed, and the click did nothing.
tools/click_order_fixture.c lets the answer take 300 ms, so the order does not
depend on the speed of the machine.

    python3 tools/test_click_order_host.py [--host PROGRAM] [--drive FOLDER]
"""
from __future__ import annotations

import argparse
import os
import shutil
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
import win98_c  # noqa: E402

ROOT = Path(__file__).resolve().parents[1]
IMPORTS = {'KERNEL32': {'ExitProcess': 4, 'GetModuleHandleA': 4, 'Sleep': 4, 'CreateThread': 24, 'GetCommandLineA': 0,
                         'GetTickCount': 0},
           'USER32': {'RegisterClassA': 4, 'DefWindowProcA': 16, 'DispatchMessageA': 4, 'CreateWindowExA': 48,
                      'PeekMessageA': 20, 'GetMessageA': 16, 'SetForegroundWindow': 4, 'SetWindowTextA': 8, 'SetCapture': 4,
                      'SetCursorPos': 8, 'mouse_event': 20, 'keybd_event': 16, 'SendMessageA': 16}}
DRAG = '1:down=100,120;1:move=340,120;1:up=340,120'
STEPS = {'click': '1:click=100,120', 'drag': DRAG, 'capture': DRAG,
         'both': '', 'nested': '', 'wait': ''}  # the program makes the input itself


def build_fixture(out):
    env, libs = neo98.tool_environment(), []

    def run(*args):
        subprocess.run(list(map(str, args)), env=env, check=True)
    for dll, entries in IMPORTS.items():
        definition, lib = out / f'{dll}.def', out / f'{dll}.lib'
        definition.write_text(f'LIBRARY {dll}.DLL\nEXPORTS\n' + ''.join(f'{n}@{b}\n' for n, b in entries.items()))
        run('llvm-dlltool', '-m', 'i386', '-k', '-d', definition, '-l', lib)
        libs.append(lib)
    obj, exe = out / 'fixture.obj', out / 'ORDER.EXE'
    run('clang', '--target=i686-pc-windows-msvc', '-O1', '-ffreestanding', '-fno-builtin', '-fno-stack-protector',
        '-c', ROOT / 'tools/click_order_fixture.c', '-o', obj)
    run('lld-link', '/entry:mainCRTStartup', '/subsystem:windows', '/timestamp:0', '/nodefaultlib', '/machine:x86',
        f'/out:{exe}', obj, *libs)
    return exe


def play(host, drive, exe, out, mode):
    run = out / mode
    run.mkdir()
    copy = run / 'c'
    subprocess.run([*(['/bin/cp', '-c'] if sys.platform == 'darwin' else ['cp', '--reflink=auto']), '-R', str(drive), str(copy)], check=True)
    if win98_c.journal(drive).is_file():
        shutil.copyfile(win98_c.journal(drive), run / 'c.registry')
    shutil.copyfile(exe, copy / 'ORDER.EXE')
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='20',
               NEO98_HOST_INPUT=';'.join(filter(None, ['0:wait=ClickOrder|Click order ready', STEPS[mode]])),
               NEO98_SETTINGS_DIR=str(run / 'settings'), NEO98_LOG_DIR=str(run / 'logs'))
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU'):
        env.pop(key, None)
    result = subprocess.run([str(host.resolve()), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--system-tree', str(copy), '--drive-c',
                             str(copy), '--offline', '--no-microphone', '--quiet', '--desktop', '800x600', '--exe', 'C:\\ORDER.EXE',
                             '--command', f'C:\\ORDER.EXE {mode}'],
                            cwd=ROOT, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors='replace', timeout=120)
    (run / 'log').write_text(result.stdout)
    shutil.rmtree(copy)
    (run / 'c.registry').unlink(missing_ok=True)
    return result.stdout


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('--host', type=Path, default=ROOT / 'build/native-app/neo98-host')
    parser.add_argument('--drive', type=Path, help='an installed drive C:, copied for the test')
    args = parser.parse_args()
    drive = args.drive or win98_c.use_pristine()
    out = neo98.output_directory('click-order-host')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    exe = build_fixture(out)
    with ThreadPoolExecutor() as pool:
        logs = dict(zip(STEPS, pool.map(lambda mode: play(args.host, drive, exe, out, mode), STEPS)))
    names = {'click': 'a click: the press is read before the release',
             'drag': 'released over another window: that window reads the release, after the press',
             'capture': 'released over another window while the first holds the mouse: the first reads the release',
             'both': 'both buttons pressed at once: the left press is read before its release',
             'nested': 'a key read while the press is delivered: the press is read before its release',
             'wait': 'a key that comes while the press is delivered: the thread that waits for it goes on at once'}
    checks = {names[mode]: 'HOST exited code=0 ' in logs[mode] for mode in STEPS}
    for name, passed in checks.items():
        print('ok  ' if passed else 'FAIL', name)
    print(f'{sum(checks.values())}/{len(checks)} checks pass; logs in {out}')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    sys.exit(main())
