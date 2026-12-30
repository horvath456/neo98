#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Which windows of a process behind the one in front take the foreground.

tools/foreground_system_fixture.c: process A, in front, takes a key before
every case, so that the last input is A's and no process holds its start
permission; then a thread of B, a copy A started, shows a window
(docs/ACTIVATION-QUEUES.md, "A thread of the system and a new thread").

USER of Windows 98 lets a thread that called RegisterSystemThread through
the lock of SetForegroundWindow, and its own activations take the
foreground after flag 4; the dialog manager calls SetForegroundWindow for a
dialog with DS_SETFOREGROUND; and a thread that makes its queue renews the
start permission of its process. Change Windows Password of Passwords, a
dialog of MPREXE (which registers its threads) owned by the sheet in
RUNDLL32, opened behind the sheet and took no keys.

Then Passwords itself under Explorer: Start > Run "control password.cpl",
a click on "Change Windows Password...": the dialog is the foreground and
the focus is in it (in Windows 98 SE it opens in front and takes the keys).

    build/analysis-venv/bin/python tools/test_foreground_system_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
        _sys.exit(77)

import os
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import re  # noqa: E402
import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import shell_fixture  # noqa: E402
import win98_c  # noqa: E402

# Windows 98 SE under QEMU, line for line.
EXPECTED = [
    'started=1',
    'set=1,0',
    'dialog=1,-',
    'show=1,-',
    'sys2dlg=2,-',
    'sys2show=1,-',
    'sys2set=2,1',
    'sys4show=2,-',
    'sys4again=2,-',
    'newshow=2,-',
    'newquiet=1,-',
    'done=1',
]


def main():
    if win98_c.kernel_version(win98_c.use_pristine()) < (4, 10):
        print('SKIP: the foreground lock and these grants were measured in Windows 98 SE only (Windows 95 has no lock)')
        return 77
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    pristine = win98_c.use_pristine()
    out = neo98.output_directory('foreground-system')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    drive = out / 'c'
    subprocess.run([*__import__('test_support').CLONE, f'{pristine}/.', str(drive)], check=True)
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    if win98_c.journal(pristine).is_file():
        shutil.copy2(win98_c.journal(pristine), out / 'c.registry')
    shell_fixture.build('foreground_system_fixture.c', drive / 'FGSYS.EXE')
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='120',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(key, None)
    with (out / 'log.txt').open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\FGSYS.EXE', '--quiet',
                        '--desktop', '800x600', '--system-tree', str(drive), '--drive-c', str(drive),
                        '--registry', str(out / 'c.registry'), '--crash-report-dir', str(out / 'reports')],
                       cwd=out, env=env, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=240)
    written = win98_c.path('C:\\FGSYS\\RESULT.TXT', drive)
    got = written.read_text(errors='replace').splitlines() if written else []
    (out / 'result.txt').write_text('\n'.join(got) + '\n')
    shutil.rmtree(drive, ignore_errors=True)
    reports = sorted(p.name for p in (out / 'reports').glob('*')) if (out / 'reports').is_dir() else []
    checks = {}
    for i, want in enumerate(EXPECTED):
        have = got[i] if i < len(got) else None
        checks[want + ('' if have == want else f'\n      got {have}')] = have == want
    checks[f'no more lines than in Windows ({len(got)} of {len(EXPECTED)})'] = len(got) == len(EXPECTED)
    checks['no crash report' if not reports else f'no crash report\n      got {", ".join(reports)}'] = not reports
    checks.update(passwords(binary, out, pristine))
    for check, passed in checks.items():
        print('ok  ' if passed else 'FAIL', check, flush=True)
    if not all(checks.values()):
        print('    result:', out / 'result.txt', ' log:', out / 'log.txt', out / 'passwords.txt')
    print(f'foreground system host: {sum(map(bool, checks.values()))} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


def passwords(binary, out, pristine):
    """Passwords > Change Windows Password under Explorer at 1024 by 768: the
    Start button, and in the sheet, relative to it, the button."""
    drive = out / 'passwords-c'
    shutil.rmtree(drive, ignore_errors=True)
    subprocess.run([*__import__('test_support').CLONE, f'{pristine}/.', str(drive)], check=True)
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    if win98_c.journal(pristine).is_file():
        shutil.copy2(win98_c.journal(pristine), out / 'passwords.registry')
    steps = ['0:wait=Shell_TrayWnd', '0:idle=1000', '1:click=25,755', f'1:wait={win98_c.start_menu_class(pristine)}',
             '1.5:type=r', '1.5:wait=#32770|Run', '1.5:idle=300', '2:type=control password.cpl', '2.5:key=0d',
             '2.5:wait=#32770|Passwords Properties', '2.5:idle=800', '3:click=224,140@#32770|Passwords Properties',
             '3:wait=#32770|Change Windows Password', '3:idle=1500', '4:tops=2', '5:menu=quit']
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_KEYMAP='US',
               NEO98_HOST_INPUT=';'.join(steps), NEO98_HOST_DEADLINE='150',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU'):
        env.pop(key, None)
    with (out / 'passwords.txt').open('wb') as log:
        subprocess.run([str(binary), '-', str(ROOT / 'build/generated/notepad-fixedsys.fnt'), '--system-tree',
                        str(drive), '--exe', 'C:\\WINDOWS\\EXPLORER.EXE', '--quiet', '--desktop', '1024x768',
                        '--drive-c', str(drive), '--registry', str(out / 'passwords.registry'),
                        '--crash-report-dir', str(out / 'reports')], cwd=out, env=env, stdout=log,
                       stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=300)
    shutil.rmtree(drive, ignore_errors=True)
    text = (out / 'passwords.txt').read_text(errors='replace')
    tops = re.search(r'NEO98 HOST tops foreground=(\w+) focus=(\w+)', text)
    dialog = re.search(r'NEO98 HOST top id=(\w+) visible=1 .*title=Change Windows Password$', text, re.M)
    children = re.findall(r'NEO98 HOST child id=(\w+) ', text.split('title=Change Windows Password', 1)[-1])
    front = tops and dialog and tops[1] == dialog[1]
    inside = tops and tops[2] in children[:12]
    return {f'Passwords: Change Windows Password is the foreground ({tops[1] if tops else None})': bool(front),
            'Passwords: the focus is in the dialog': bool(inside),
            'Passwords: every menu and dialog came': 'timed out' not in text}


if __name__ == '__main__':
    raise SystemExit(main())
