#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The settings, title, folder and end of a DOS program's window, compared
with Windows 95 and 98.

tools/dos_title_fixture.c asks PIFMGR (SHELL32's PifMgr_OpenProperties,
GetProperties and SetProperties) for the PRG group of COMMAND.COM, EDIT.COM
and programs APPS.INF does not know, starts them with WinExec, ShellExecute
and CreateProcess from C:\\WINDOWS\\SYSTEM and reads the windows' titles, the
folders they start in and whether they close when the program ends; one of
the programs has a PIF of its own made through SetProperties with "Close on
exit" off, one with it on. EXPECTED is what Windows 95 OSR2 and Windows 98 SE
answer, measured with the same program in a virtual machine
(docs/DOS-WINDOW-START.md); it also closes the windows of a program that
asks for Close (INT 2Fh AX=168Fh, as EDIT does), one that cancels it and one
that does not know it, and reads where a white screen lies in the window.
Not compared:

- PIFMGR's answer for COMMAND.COM other than its title and "Close on
  exit": Windows found C:\\COMMAND.PIF of its boot drive in the current
  folder of the fixture (tools/test_dos_pif_search_host.py); both say
  "MS-DOS Prompt";
- EDIT's end and the PASTEDOS window that ends at once: the keys typed do
  not reach EDIT in Windows, and Windows closed the other window before the
  fixture saw it;
- what INT 2Fh AX=1600h and 1700h answer: Windows says it is there (4.00 or
  4.10) and offers WINOLDAP's clipboard (2.00); Neo98 offers the clipboard
  (tools/test_dos_clipboard_host.py) but does not say Windows is there, so
  that DOS programs that refuse a DOS box of Windows still run;
- the size of the window: the virtual machine's screen is 640 x 480, and
  "Auto" takes another font there.

    build/analysis-venv/bin/python tools/test_dos_title_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    _missing = [_t for _t in ['i686-w64-mingw32-gcc', 'nasm'] if not _shutil.which(_t)]
    if _missing:  # the fixtures are built with them; docs/BUILDING.md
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

# Windows 95 OSR2 and Windows 98 SE.
EXPECTED = {
    'command.open': '1',
    'command.title': '"MS-DOS Prompt"',
    'system.command.title': '"MS-DOS Prompt"',
    'edit.open': '1',
    'edit.prg': '658,flags=0000,init=4000',
    'edit.title': '"MS-DOS Editor"',
    'edit.command': '"C:\\WINDOWS\\COMMAND\\EDIT.COM"',
    'edit.folder': '""',
    'edit.icon': '"pifmgr.dll",12',
    'edit.other': '"ATTRIB.EXE"',
    'edit.pif': '"C:\\WINDOWS\\COMMAND\\EDIT.PIF"',
    'plain.open': '1',
    'plain.prg': '658,flags=0000,init=1000',
    'plain.title': '"PASTEDOS"',
    'plain.command': '"C:\\PASTEDOS.COM"',
    'plain.folder': '"C:\\WINDOWS\\SYSTEM"',
    'plain.icon': '"PIFMGR.DLL",0',
    'plain.other': '""',
    'plain.pif': '"C:\\PASTEDOS.PIF"',
    'prompt.window': '"MS-DOS Prompt"',
    'prompt.folder': '"C:\\WINDOWS\\SYSTEM"',
    'prompt.closed': '1',
    'editor.window': '"MS-DOS Editor"',
    'plain.closed': '1',
    'inf.open': '1',
    'inf.prg': '658,flags=0000,init=4000',
    'inf.title': '"Microsoft Basic"',
    'inf.command': '"C:\\TEST\\BASIC.COM"',
    'inf.folder': '"C:\\TEST"',
    'inf.icon': '"PROGMAN.EXE",6',
    'inf.other': '""',
    'inf.pif': '"C:\\TEST\\BASIC.PIF"',
    'inf.window': '"Microsoft Basic"',
    'inf.closed': '1',
    'keep.prg': '658,flags=0000,init=0000',
    'keep.title': '"Own PIF"',
    'keep.command': '"C:\\TEST\\KEEP.COM"',
    'keep.pif': '"C:\\TEST\\KEEP.PIF"',
    'keep.window': '"Own PIF"',
    'close.prg': '658,flags=0001,init=0000',
    'close.title': '"Own PIF"',
    'close.window': '"Own PIF"',
    'close.closed': '1',
    # A PIF of its own with "Close on exit" off: a program that never wrote to
    # the screen closes its window, started in any of four ways, one that
    # printed a line, and a batch file that echoed one, stay as "Finished - ".
    'keep.closed': '1',
    'shell.closed': '1',
    'pif.closed': '1',
    'create.closed': '1',
    'echo.prg': '658,flags=0000,init=0000',
    'echo.title': '"Own PIF"',
    'echo.pif': '"C:\\TEST\\ECHO.PIF"',
    'show.window': '"Own PIF"',
    'show.closed': '0',
    'show.after': '"Finished - Own PIF"',
    'echo.closed': '0,1',
    'echo.after': '"Finished - Own PIF"',
    'editor.closing': '"Closing - MS-DOS Editor"',
    'editor.box': '0',
    'editor.ended': '1',
    'aware.closing': '""',
    'aware.box': '0',
    'aware.closed': '1',
    'cancel.closing': '"PASTEDOS"',
    'cancel.box': '0',
    'cancel.running': '"PASTEDOS"',
    'cancel.closed': '1',
    'unaware.closing': '"PASTEDOS"',
    'unaware.box': '1',
    'unaware.box.title': '"PASTEDOS"',
    'unaware.box.0': 'Button,"&Yes"',
    'unaware.box.1': 'Button,"&No"',
    'unaware.box.3': 'Static,"Windows cannot shut down this program automatically.  It is recommended that you exit '
                     'the program with its quit or exit command.||If the program consistently encounters problems, '
                     'click the Start butt"',
    'unaware.answered': '"PASTEDOS"',
    'unaware.running': '"PASTEDOS"',
    'unaware.closed': '1',
    'done': '1',
}
# The answers of the Close calls (INT 2Fh AX=168Fh) of PASTEDOS.COM Q: enable,
# the query that saw Close, the Closes seen, acknowledge, cancel.
CLOSE_CALLS = {'aware': '0000 0000 0001 0000 ffff', 'cancel': '0000 0000 0001 ffff 0000'}


def main():
    pristine = win98_c.use_pristine()
    out = neo98.output_directory('dos-title')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = out / 'c'
    subprocess.run([*__import__('test_support').CLONE, f'{pristine}/.', str(drive)], check=True)
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    subprocess.run(['nasm', '-f', 'bin', str(ROOT / 'tools/dos_paste_fixture.asm'), '-o', str(drive / 'PASTEDOS.COM')],
                   check=True)
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/dos_title_fixture.c'),
                    '-ffreestanding', '-fno-builtin', '-nostartfiles', '-nostdlib', '-Wl,-e,_mainCRTStartup',
                    '-mwindows', '-luser32', '-lkernel32', '-lgdi32', '-lshell32', '-o', str(drive / 'DOSTITLE.EXE')],
                   check=True)
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='300',
               NEO98_KEYMAP='US', NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(key, None)
    with (out / 'log.txt').open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\DOSTITLE.EXE', '--quiet',
                        '--desktop', '800x600', '--system-tree', str(drive), '--drive-c', str(drive),
                        '--registry', str(out / 'c.registry'), '--crash-report-dir', str(out / 'reports')],
                       cwd=out, env=env, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=400)
    written = win98_c.path('C:\\DOSTITLE.TXT', drive)
    got = dict(line.split('=', 1) for line in (written.read_text(errors='replace').splitlines() if written else [])
               if '=' in line)
    shutil.rmtree(drive, ignore_errors=True)
    checks = {}
    for key, value in EXPECTED.items():
        mine = got.get(key)
        label = f'{key}: as in Windows'
        checks[label if mine == value else f'{label}\n      got      {mine}\n      expected {value}'] = mine == value
    for name, calls in CLOSE_CALLS.items():
        mine = ' '.join(got.get(f'{name}.values', '').split()[2:7])
        checks[f'{name}: the Close calls answer as in Windows: {mine}'] = mine == calls
    # The text of a screen filled white lies at the top left of the text area,
    # which is four pixels wider and higher (Windows 95: 480 x 200 in 484 x 204).
    area = [int(v) for v in got.get('margin.area', '0,0,0,0').split(',')]
    white = [int(v) for v in got.get('margin.white', '-1,-1,-1,-1').split(',')[:4]]
    checks[f'the text area has a margin of 4 pixels: area {area}, text {white}'] = (
        area[1] == 28 and white[0] == 0 and white[1] == 0 and white[2] == area[2] - 5 and white[3] == area[3] - 5)
    flags = got.get('command.prg', '')
    checks[f'COMMAND.COM closes on exit, as in Windows: {flags}'] = ',flags=0001,' in flags
    for name, passed in checks.items():
        print('ok  ' if passed else 'FAIL', name, flush=True)
    if not all(checks.values()):
        print('    log:', out / 'log.txt')
    print(f'dos title host: {sum(checks.values())} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    raise SystemExit(main())
