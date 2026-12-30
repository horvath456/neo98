#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The shift keys of the DOS machine around a menu of the MS-DOS window,
compared with Windows 95 and 98.

tools/dos_menu_keys_fixture.c types into DOSPROBE.COM (tools/dos_probe_fixture.asm
with "S", which writes down the keys it reads with INT 16h AH=10h) with
keybd_event: a key; Alt+Space for the system menu of USER's menu mode, Alt
let go while it is open, Escape twice, a key; Alt held while a hook of the
session (tools/dos_menu_keys_dll_fixture.c, MENUHK.DLL) opens the system menu
with TrackPopupMenu in the window's own process, as a shell does, Alt let go,
Escape, a key; Shift held while the hook's menu opens and closes with
Escape, a key with Shift still down, Shift let go, a key. EXPECTED is what
Windows 95 OSR2 and Windows 98 SE answer, measured with the same programs in
a virtual machine (docs/DOS-WINDOW-MENU.md): the program reads a, b, c
without Alt, D with Shift, e. The window lets go of the keys the machine
holds when its menu opens (WM_ENTERMENULOOP) and gives it the shift keys
held when the menu ends (WM_EXITMENULOOP), as WINOLDAP hands the keyboard
to the system and back.

Not compared: the BIOS shift flags between the keys. Windows gives the
machine each key with the shift state it was typed with, and the flags did
not change where the program could see them; Neo98 gives it the shift keys
as they go down and up.

    build/analysis-venv/bin/python tools/test_dos_menu_keys_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    _missing = [_t for _t in ['i686-w64-mingw32-gcc', 'nasm'] if not _shutil.which(_t)]
    if _missing:  # the fixtures are built with them; docs/BUILDING.md
        print('SKIP: needs ' + ', '.join(_missing))
        _sys.exit(77)

import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import win98_c  # noqa: E402

FLAGS = ['-march=pentium', '-mno-sse', '-mno-mmx', '-Os', '-ffreestanding', '-fno-builtin', '-nostdlib',
         '-Wl,--major-subsystem-version,4', '-Wl,--minor-subsystem-version,0']
# Windows 95 OSR2 and Windows 98 SE.
EXPECTED = {
    'dll': '1',
    'window': '1',
    'system.menu': '1',
    'system.popup': '0',
    'system.closed': '0',
    'hook.menu': '1',
    'hook.closed': '0',
    'held.menu': '1',
    'held.closed': '0',
    'keys': 'a:1e b:30 c:2e D:20 e:12 ~:29',
    'hook': 'menu=0  menu=0  ',
}


def main():
    out = neo98.output_directory('dos-menu-keys')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    subprocess.run(['nasm', '-f', 'bin', str(ROOT / 'tools/dos_probe_fixture.asm'), '-o', str(out / 'DOSPROBE.COM')],
                   check=True)
    subprocess.run(['i686-w64-mingw32-gcc', *FLAGS, '-shared', str(ROOT / 'tools/dos_menu_keys_dll_fixture.c'),
                    '-nostartfiles', '-Wl,-e,_DllMain@12', '-lkernel32', '-luser32', '-o', str(out / 'MENUHK.DLL')],
                   check=True)
    subprocess.run(['i686-w64-mingw32-gcc', *FLAGS, str(ROOT / 'tools/dos_menu_keys_fixture.c'), '-nostartfiles',
                    '-Wl,-e,_mainCRTStartup', '-mwindows', '-lkernel32', '-luser32', '-o', str(out / 'DOSKEYS.EXE')],
                   check=True)
    drive = out / 'c'
    subprocess.run([*__import__('test_support').CLONE, f'{win98_c.use_pristine()}/.', str(drive)], check=True)
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    for name in ('DOSKEYS.EXE', 'MENUHK.DLL', 'DOSPROBE.COM'):
        shutil.copy(out / name, drive / name)
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='300',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'), NEO98_KEYMAP='US')
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(key, None)
    log_path = out / 'log.txt'
    with log_path.open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\DOSKEYS.EXE', '--quiet',
                        '--desktop', '800x600', '--system-tree', str(drive), '--drive-c', str(drive),
                        '--registry', str(out / 'c.registry'), '--crash-report-dir', str(out / 'reports')],
                       cwd=out, env=env, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=500)
    written = win98_c.path('C:\\DOSKEYS.TXT', drive)
    got = dict(line.split('=', 1) for line in (written.read_text(errors='replace').splitlines() if written else [])
               if '=' in line)
    # The keys the program read, without the flags between them.
    got['keys'] = ' '.join(re.findall(r'\bk(\S+)', got.get('log', '')))
    checks = {}
    for key, value in EXPECTED.items():
        mine = got.get(key)
        label = f'{key}: as in Windows'
        checks[label if mine == value else f'{label}\n      got      {mine}\n      expected {value}'] = mine == value
    for name, passed in checks.items():
        print('ok  ' if passed else 'FAIL', name, flush=True)
    if not all(checks.values()):
        print('    log:', log_path)
    print(f'dos menu keys host: {sum(checks.values())} of {len(checks)} checks passed')
    shutil.rmtree(drive, ignore_errors=True)
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    raise SystemExit(main())
