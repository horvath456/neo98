#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""What a setting of the MS-DOS window's properties does when it is changed
in the sheet of the running window or in the PIF, compared with Windows 95
and 98.

tools/dos_settings_effect_fixture.c opens the window's own property sheet
(WINOLDAP's Properties), changes one setting on a page as a user does and
applies it with OK, then looks at the window and at what the DOS program
(tools/dos_probe_fixture.asm, tools/dos_paste_fixture.asm) gets. What
Windows 95 OSR2 and Windows 98 SE do, measured with the same programs in a
virtual machine (docs/DOS-WINDOW-START.md):

- at once: "Close on exit" (the window goes with the program), "Display
  toolbar", a font size, Full-screen, and "Fast pasting" (the next paste
  comes through the keyboard interrupt; measured in Windows 98);
- not before the next start: the memory sizes, with PIFMGR's box "The
  changes made to Memory setting(s) will not take effect until you restart
  the program.", and Alt+Enter left to the program (the key still switched
  the window to the full screen);
- from a PIF before the start: 256 KB of conventional memory leave the
  program a block of 11771 to 11773 paragraphs.

Not compared: how a full screen shows (Windows hides the window, Neo98's
covers the screen), the font list of the Font page, the bits of memory the
two DOS machines differ in (INT 12h, the sizes of XMS and EMS, DPMI and
the environment; docs/DOS-WINDOW-START.md), and the title of a program
with a PIF of its own started with parameters (Windows: "SETPIF - SETPIF").

    build/analysis-venv/bin/python tools/test_dos_settings_effect_host.py [--no-build]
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

DESKTOP = (800, 600)


def client(line):
    """The window's client size of a state line, and whether it is there."""
    match = re.search(r'client (\d+)x(\d+)', line or '')
    return (line or '').startswith('1,'), (int(match.group(1)), int(match.group(2))) if match else (0, 0)


def main():
    out = neo98.output_directory('dos-settings-effect')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    for source, name in (('tools/dos_probe_fixture.asm', 'DOSPROBE.COM'), ('tools/dos_paste_fixture.asm', 'PASTEDOS.COM')):
        subprocess.run(['nasm', '-f', 'bin', str(ROOT / source), '-o', str(out / name)], check=True)
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/dos_settings_effect_fixture.c'),
                    '-ffreestanding', '-fno-builtin', '-nostartfiles', '-nostdlib', '-Wl,-e,_mainCRTStartup',
                    '-mwindows', '-luser32', '-lkernel32', '-lgdi32', '-o', str(out / 'DOSSET.EXE')], check=True)
    drive = out / 'c'
    subprocess.run([*__import__('test_support').CLONE, f'{win98_c.use_pristine()}/.', str(drive)], check=True)
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    for name in ('DOSSET.EXE', 'DOSPROBE.COM', 'PASTEDOS.COM'):
        shutil.copy(out / name, drive / name)
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='900',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'), NEO98_KEYMAP='US')
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(key, None)
    log_path = out / 'log.txt'
    with log_path.open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\DOSSET.EXE', '--quiet',
                        '--desktop', f'{DESKTOP[0]}x{DESKTOP[1]}', '--system-tree', str(drive), '--drive-c', str(drive),
                        '--registry', str(out / 'c.registry'), '--crash-report-dir', str(out / 'reports')],
                       cwd=out, env=env, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=1200)
    written = win98_c.path('C:\\DOSSET.TXT', drive)
    got = dict(line.split('=', 1) for line in (written.read_text(errors='replace').splitlines() if written else [])
               if '=' in line)
    checks = {}

    def check(label, passed, detail):
        checks[f'{label} ({detail})'] = passed

    check('"Close on exit" of the running sheet: the window goes with the program',
          not client(got.get('exit.end'))[0] and got.get('exit.before') == '0', got.get('exit.end'))
    there, start = client(got.get('toolbar.start'))
    _, applied = client(got.get('toolbar.applied'))
    check('"Display toolbar" off: the window loses its strip at once', there and applied == (start[0], start[1] - 28),
          f'{start} -> {applied}')
    _, start = client(got.get('font.start'))
    _, applied = client(got.get('font.applied'))
    check('a font size of the Font page: the window takes it at once', applied != start and applied != (0, 0),
          f'{start} -> {applied}')
    box = got.get('memory.box', '')
    check('memory: PIFMGR\'s box that the change waits for the next start',
          'The changes made to Memory setting(s) will not take effect until you restart the program.' in box, box[-40:])
    _, typed = client(got.get('altenter.typed'))
    check('Alt+Enter left to the program in the running sheet: still the full screen', typed == DESKTOP, typed)
    check('Alt+Enter left to the program in the running sheet: the program does not get it',
          got.get('altenter.keys') == ' 7e:29', got.get('altenter.keys'))
    check('"Fast pasting" off: the next paste comes through the keyboard interrupt',
          got.get('fast.paste') == 'count 4 irq1 8', got.get('fast.paste'))
    check('a program that ends at the last key of that paste keeps its window',
          (got.get('fast.end') or '').startswith('1,"SETFAST"'), got.get('fast.end'))
    _, applied = client(got.get('usage.applied'))
    _, back = client(got.get('usage.back'))
    _, start = client(got.get('usage.start'))
    check('Full-screen of the running sheet: the full screen at once, Alt+Enter back',
          applied == DESKTOP and back == start, f'{applied}, {back}')
    match = re.search(r'block=(\d+)', got.get('pif.memory', ''))
    block = int(match.group(1)) if match else 0
    check('256 KB of conventional memory in the PIF: a block of about 11772 paragraphs', abs(block - 11772) < 120,
          block)
    for name, passed in checks.items():
        print('ok  ' if passed else 'FAIL', name, flush=True)
    if not all(checks.values()):
        print('    log:', log_path)
    print(f'dos settings effect host: {sum(checks.values())} of {len(checks)} checks passed')
    shutil.rmtree(drive, ignore_errors=True)
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    raise SystemExit(main())
