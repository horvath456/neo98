#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""WINOLDAP's clipboard for DOS programs, and the end of a paste, compared
with Windows 95 and 98.

tools/dos_clipboard_fixture.c puts a text on the Windows clipboard, starts
tools/dos_clipboard_fixture.asm (CLIPDOS.COM), which calls INT 2Fh AX=1700h
to 170Ah and writes down every answer, and reads what the DOS program left
on the clipboard. EXPECTED is what Windows 95 OSR2 and Windows 98 SE answer,
measured with the same programs in a virtual machine
(docs/DOS-WINDOW-CLIPBOARD.md): the version 2.00, open, empty, set, the
sizes rounded up to the 32 bytes of the global heap, the data with USER's
OEM and ANSI forms of a text, close, compact, the device capabilities of
the display, and that set needs the clipboard open.

The end of a paste: PASTEDOS.COM (tools/dos_paste_fixture.asm) ends at the
last key a paste typed, and the MS-DOS prompt gets "exit" pasted; Windows
leaves both windows as they are, neither closed nor "Finished -", keys do
nothing, and Close closes them without a question.

Not compared: the sizes the Windows program sees (GlobalSize of its own
blocks: Neo98 gives the size asked for, Windows a multiple of 32), the bits
of a pixel and the colours of the display (170Ah, 0Ch and 18h: the
virtual machine has 256 colours).

    build/analysis-venv/bin/python tools/test_dos_clipboard_host.py [--no-build]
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

PADDING = '00' * 18
FILL = 'ee' * 32
# Windows 95 OSR2 and Windows 98 SE.
EXPECTED = {
    'read.version': '0002',
    'read.open': '0001',
    'read.size.text': '0000:0020',
    'read.size.oem': '0000:0020',
    'read.size.bitmap': '0000:0000',
    'read.size.300': '0000:0000',
    'read.data.text': '0001',
    'read.data.text.data': '57696e20e4f6fcdf20a7800d0a00' + PADDING + FILL,
    'read.data.oem': '0001',
    'read.data.oem.data': '57696e20849481e12015800d0a00' + PADDING + FILL,
    'read.open.again': '0001',
    'read.close': '0001',
    'read.close.again': '0000',
    'read.size.closed': '0000:0000',
    'read.data.closed': '0000',
    'read.data.closed.data': FILL * 2,
    'read.compact': '00ff:0000',
    'read.caps.0002': '0001',
    'read.caps.000e': '0001',
    'oem.open': '0001',
    'oem.empty': '0001',
    'oem.set.oem': '0001',
    'oem.close': '0001',
    'oem.after.formats': ' 7 1',
    'ansi.open': '0001',
    'ansi.empty': '0001',
    'ansi.set.text': '0001',
    'ansi.close': '0001',
    'both.open': '0001',
    'both.empty': '0001',
    'both.set.text': '0001',
    'both.set.oem': '0001',
    'both.close': '0001',
    'closed.set.oem': '0000',
    'empty.open': '0001',
    'empty.empty': '0001',
    'empty.close': '0001',
    'empty.after.formats': '',
    'end.before': '1,"PASTEDOS"',
    'end.read': '1',
    'end.2s': '1,"PASTEDOS"',
    'end.8s': '1,"PASTEDOS"',
    'end.key': '1,"PASTEDOS"',
    'end.close': '0,""',
    'exit.before': '1,"MS-DOS Prompt"',
    'exit.2s': '1,"MS-DOS Prompt"',
    'exit.8s': '1,"MS-DOS Prompt"',
    'exit.key': '1,"MS-DOS Prompt"',
    'exit.close': '0,""',
}
# The text of a block as the Windows program reads it: the bytes up to the
# end of the text (the rest of the block is the heap's).
TEXTS = {
    'oem.after.text': '444f5320e4f6fcdf202d2d0d0a00',
    'oem.after.oem': '444f5320849481e120c4cd0d0a00',
    'ansi.after.text': '416e736920e4f6fcdf20a700',
    'ansi.after.oem': '416e736920849481e1201500',
    'both.after.text': '416e736920e4f6fcdf20a700',
    'both.after.oem': '444f5320849481e120c4cd0d0a00',
    'closed.after.text': '57696e00',
}
# The formats after a CF_TEXT of the program: CF_TEXT, CF_LOCALE, CF_OEMTEXT,
# in this or another order.
FORMATS = {'ansi.after.formats': {'1', '10', '7'}, 'both.after.formats': {'1', '7', '10'}}


def main():
    out = neo98.output_directory('dos-clipboard')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    for source, name in (('tools/dos_clipboard_fixture.asm', 'CLIPDOS.COM'), ('tools/dos_paste_fixture.asm', 'PASTEDOS.COM')):
        subprocess.run(['nasm', '-f', 'bin', str(ROOT / source), '-o', str(out / name)], check=True)
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/dos_clipboard_fixture.c'),
                    '-ffreestanding', '-fno-builtin', '-nostartfiles', '-nostdlib', '-Wl,-e,_mainCRTStartup',
                    '-mwindows', '-luser32', '-lkernel32', '-lgdi32', '-o', str(out / 'DOSCLIP.EXE')], check=True)
    drive = out / 'c'
    subprocess.run([*__import__('test_support').CLONE, f'{win98_c.use_pristine()}/.', str(drive)], check=True)
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    for name in ('DOSCLIP.EXE', 'CLIPDOS.COM', 'PASTEDOS.COM'):
        shutil.copy(out / name, drive / name)
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='400',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'), NEO98_KEYMAP='US')
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(key, None)
    log_path = out / 'log.txt'
    with log_path.open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\DOSCLIP.EXE', '--quiet',
                        '--desktop', '800x600', '--system-tree', str(drive), '--drive-c', str(drive),
                        '--registry', str(out / 'c.registry'), '--crash-report-dir', str(out / 'reports')],
                       cwd=out, env=env, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=600)
    written = win98_c.path('C:\\DOSCLIP.TXT', drive)
    got = dict(line.split('=', 1) for line in (written.read_text(errors='replace').splitlines() if written else [])
               if '=' in line)
    checks = {}
    for key, value in EXPECTED.items():
        mine = got.get(key)
        label = f'{key}: as in Windows'
        checks[label if mine == value else f'{label}\n      got      {mine}\n      expected {value}'] = mine == value
    for key, value in TEXTS.items():
        mine = got.get(key, '')
        bytes_ = mine.split(':', 1)[1] if ':' in mine else ''
        checks[f'{key}: the text as in Windows ({bytes_[:len(value)]})'] = bytes_.startswith(value)
    for key, value in FORMATS.items():
        mine = set(got.get(key, '').split())
        checks[f'{key}: CF_TEXT, CF_LOCALE and CF_OEMTEXT ({got.get(key)})'] = mine == value
    # 170Ah: the display of the session, 800 x 600.
    checks[f'device capabilities: the width and height of the display ({got.get("read.caps.0008")},'
           f' {got.get("read.caps.000a")})'] = got.get('read.caps.0008') == '0320' and got.get('read.caps.000a') == '0258'
    for name, passed in checks.items():
        print('ok  ' if passed else 'FAIL', name, flush=True)
    if not all(checks.values()):
        print('    log:', log_path)
    print(f'dos clipboard host: {sum(checks.values())} of {len(checks)} checks passed')
    shutil.rmtree(drive, ignore_errors=True)
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    raise SystemExit(main())
