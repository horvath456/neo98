#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Paste of the MS-DOS window, compared with Windows 95 and 98.

tools/dos_paste_fixture.c puts a text on the clipboard, starts
tools/dos_paste_fixture.asm (PASTEDOS.COM) with WinExec and sends WINOLDAP's
Paste; the DOS program reads the keys with INT 16h AH=00h and 10h, INT 21h
AH=08h and 3Fh, with an IRQ1 handler of its own, slowly, and writes down every
character with its scan code. EXPECTED is what Windows 95 OSR2 and Windows 98
SE answer, measured with the same programs in a virtual machine
(docs/DOS-WINDOW-PASTE.md); the two agree in every line compared here. The
machine of the measurement has the US layout, so the comparison runs with
NEO98_KEYMAP=US. A second run with the German layout of the host checks that
the text arrives whole there too (the scan codes are the German keys).

Compared: what each program read (the characters, their scan codes, the BIOS
shift flags, IRQ1 calls), the CF_OEMTEXT USER makes of the characters 80h to
FFh, the titles ("PASTEDOS", "Paste - PASTEDOS" while a slow program reads,
"MS-DOS Prompt" for COMMAND.COM), and that the window of a program without a
PIF closes when the program ends. Not compared:

- the BIOS ticks the paste took: Windows typed 5926 characters in 3, Neo98
  must take less than two seconds;
- the window of a program that ended at the last pasted key: Windows and
  Neo98 keep it as it is, neither closed nor "Finished -" (its paste never
  ends; tools/test_dos_clipboard_host.py compares it), and the fixture closes
  it after ten seconds;
- EDIT: Windows 98's screen shows the pasted lines, but the keys the fixture
  types do not reach EDIT there; in Neo98 Alt+F S saves them, which is
  checked;
- the scan codes of the second run.

The case "burst" types forty keys at once with keybd_event, as a touch
keyboard does; the core gives every key of a frame to the keyboard
controller, whose buffer of 32 bytes dropped what did not fit, and the host
now gives it a few keys a frame.

The case "alt" pastes as a person does it: Alt+Space opens the system menu,
E its Edit, P Paste. Before, the release of Alt went to the menu, the DOS
machine kept Alt down, and only characters typed with AltGr arrived.

    build/analysis-venv/bin/python tools/test_dos_paste_host.py [--no-build]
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

# Windows 95 OSR2 and Windows 98 SE, the US layout.
EXPECTED = {
    'keys.count': '14',
    'keys.flags': '00,00',
    'keys.text.0': '"C:\\x5c>echo abc\\x0d~"',
    'keys.scan.0': '2e 27 2b 34 12 2e 23 18 39 1e 30 2e 1c 29',
    'enhanced.count': '14',
    'enhanced.flags': '00,00',
    'enhanced.text.0': '"C:\\x5c>echo abc\\x0d~"',
    'enhanced.scan.0': '2e 27 2b 34 12 2e 23 18 39 1e 30 2e 1c 29',
    'dos.count': '14',
    'dos.flags': '00,00',
    'dos.text.0': '"C:\\x5c>echo abc\\x0d~"',
    'line.count': '22',
    'line.flags': '00,00',
    'line.text.0': '"first line\\x0d\\x0asecond ~\\x0d\\x0a"',
    'hook.count': '14',
    'hook.flags': '00,00',
    'hook.irq1': '0',
    'hook.text.0': '"C:\\x5c>echo abc\\x0d~"',
    'hook.scan.0': '2e 27 2b 34 12 2e 23 18 39 1e 30 2e 1c 29',
    'oem.count': '16',
    'oem.flags': '00,00',
    'oem.text.0': '"a\\x09b\\x0ac\\x0dd\\x0de\\x84\\xe1\\x82\\x80c\\x15~"',
    'oem.scan.0': '1e 0f 30 1c 2e 1c 20 1c 12 00 00 00 00 2e 16 29',
    'linger.count': '14',
    'linger.flags': '00,00',
    'linger.text.0': '"C:\\x5c>echo abc\\x0d~"',
    'linger.scan.0': '2e 27 2b 34 12 2e 23 18 39 1e 30 2e 1c 29',
    'slow.count': '14',
    'slow.flags': '00,00',
    'slow.text.0': '"C:\\x5c>echo abc\\x0d~"',
    'slow.scan.0': '2e 27 2b 34 12 2e 23 18 39 1e 30 2e 1c 29',
    'ansi.oemtext.0': '80 81 2c 9f 2c 5f fd fc 88 25 53 3c 4f 8d 8e 8f 90 60 27 22 22 f9 2d 5f 98 99 73 3e 6f 9d 9e 59',
    'ansi.oemtext.1': '20 ad 9b 9c 0f 9d dd 15 22 63 a6 ae aa 2d 72 5f f8 f1 fd 33 27 e6 14 fa 2c 31 a7 af ac ab 5f a8',
    'ansi.oemtext.2': '41 41 41 41 8e 8f 92 80 45 90 45 45 49 49 49 49 44 a5 4f 4f 4f 4f 99 78 4f 55 55 55 9a 59 5f e1',
    'ansi.oemtext.3': '85 a0 83 61 84 86 91 87 8a 82 88 89 8d a1 8c 8b 64 a4 95 a2 93 6f 94 f6 6f 97 a3 96 81 79 5f 98',
    'ansi.count': '129',
    'ansi.flags': '00,00',
    'ansi.text.0': '"\\x80\\x81,\\x9f,_\\xfd\\xfc\\x88%S<O\\x8d\\x8e\\x8f\\x90`\'\\x22\\x22\\xf9-_\\x98\\x99s>o\\x9d\\x9eY \\xad\\x9b\\x9c\\x0f\\x9d\\xdd\\x15\\x22c\\xa6\\xae\\xaa-r_\\xf8\\xf1\\xfd3\'\\xe6\\x14\\xfa,1\\xa7\\xaf\\xac\\xab_\\xa8"',
    'ansi.scan.0': '00 00 33 00 33 0c 00 00 00 06 1f 33 18 00 00 00 00 29 28 28 28 00 0c 0c 00 00 1f 34 18 00 00 15 39 00 00 00 18 00 00 16 28 2e 00 00 00 0c 13 0c 00 00 00 04 28 00 14 00 33 02 00 00 00 00 0c 00',
    'ansi.text.1': '"AAAA\\x8e\\x8f\\x92\\x80E\\x90EEIIIID\\xa5OOOO\\x99xOUUU\\x9aY_\\xe1\\x85\\xa0\\x83a\\x84\\x86\\x91\\x87\\x8a\\x82\\x88\\x89\\x8d\\xa1\\x8c\\x8bd\\xa4\\x95\\xa2\\x93o\\x94\\xf6o\\x97\\xa3\\x96\\x81y_\\x98"',
    'ansi.scan.1': '1e 1e 1e 1e 00 00 00 00 12 00 12 12 17 17 17 17 20 00 18 18 18 18 00 2d 18 16 16 16 00 15 0c 00 00 00 00 1e 00 00 00 00 00 00 00 00 00 00 00 00 20 00 00 00 00 18 00 00 18 00 00 00 00 15 0c 00',
    'ansi.text.2': '"~"',
    'ansi.scan.2': '29',
    'alt.count': '14',
    'alt.flags': '00,00',
    'alt.text.0': '"C:\\x5c>echo abc\\x0d~"',
    'alt.scan.0': '2e 27 2b 34 12 2e 23 18 39 1e 30 2e 1c 29',
    'long.count': '5926',
    'long.flags': '00,00',
    'long.scan.0': '0b 0b 0b 0b 39 1e 30 2e 20 12 21 22 23 17 24 25 26 32 31 18 19 10 13 1f 14 16 2f 11 2d 15 2c 1e 30 2e 20 12 21 22 23 17 24 25 26 32 31 18 19 10 13 1f 14 16 2f 11 2d 15 2c 1e 30 2e 20 12 21 22',
    'long.scan.1': '23 17 24 25 26 32 31 18 19 10 13 1f 14 16 1c 0b 0b 0b 02 39 30 2e 20 12 21 22 23 17 24 25 26 32 31 18 19 10 13 1f 14 16 2f 11 2d 15 2c 1e 30 2e 20 12 21 22 23 17 24 25 26 32 31 18 19 10 13 1f',
    'long.scan.2': '14 16 2f 11 2d 15 2c 1e 30 2e 20 12 21 22 23 17 24 25 26 32 31 18 19 10 13 1f 14 16 2f 1c 0b 0b 0b 03 39 2e 20 12 21 22 23 17 24 25 26 32 31 18 19 10 13 1f 14 16 2f 11 2d 15 2c 1e 30 2e 20 12',
    'long.scan.3': '21 22 23 17 24 25 26 32 31 18 19 10 13 1f 14 16 2f 11 2d 15 2c 1e 30 2e 20 12 21 22 23 17 24 25 26 32 31 18 19 10 13 1f 14 16 2f 11 1c 0b 0b 0b 04 39 20 12 21 22 23 17 24 25 26 32 31 18 19 10',
    'keys.title': '"PASTEDOS"',
    'slow.pasting': '"Paste - PASTEDOS"',
    'typed.closed': '1,0',
    'linger.closed': '1,0',
    'slow.closed': '1,0',
    'exit.title': '"MS-DOS Prompt"',
    'exit.closed': '1,0',
    'command.title': '"MS-DOS Prompt"',
    'command.echo': '"abc\\x0d\\x0a"',
    'edit.title': '"MS-DOS Editor"',
}


def long_text():
    """The 75 lines of the case "long" as the program reads them: CR LF one
    carriage return, the "~" at the end."""
    text = ''.join(f'{row:04d} ' + ''.join(chr(97 + (row + c) % 26) for c in range(73)) + '\r'
                   for row in range(75)) + '~'
    return ''.join(c if ' ' <= c < '\x7f' and c not in '\\"' else f'\\x{ord(c):02x}' for c in text)


def run(out, binary, keymap):
    drive = out / 'c'
    shutil.rmtree(drive, ignore_errors=True)
    subprocess.run([*__import__('test_support').CLONE, f'{win98_c.use_pristine()}/.', str(drive)], check=True)
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    shutil.copy(out / 'DOSPASTE.EXE', drive / 'DOSPASTE.EXE')
    shutil.copy(out / 'PASTEDOS.COM', drive / 'PASTEDOS.COM')
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='400',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT', 'NEO98_KEYMAP'):
        env.pop(key, None)
    if keymap:
        env['NEO98_KEYMAP'] = keymap
    log_path = out / f'log-{keymap or "host"}.txt'
    with log_path.open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\DOSPASTE.EXE', '--quiet',
                        '--desktop', '800x600', '--system-tree', str(drive), '--drive-c', str(drive),
                        '--registry', str(out / 'c.registry'), '--crash-report-dir', str(out / 'reports')],
                       cwd=out, env=env, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=600)
    written = win98_c.path('C:\\DOSPASTE.TXT', drive)
    edited = win98_c.path('C:\\EDITPST.TXT', drive)
    got = dict(line.split('=', 1) for line in (written.read_text(errors='replace').splitlines() if written else [])
               if '=' in line)
    got['edit.saved'] = edited.read_bytes() if edited else b''
    shutil.rmtree(drive, ignore_errors=True)
    return got, log_path


def main():
    out = neo98.output_directory('dos-paste')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    subprocess.run(['nasm', '-f', 'bin', str(ROOT / 'tools/dos_paste_fixture.asm'), '-o', str(out / 'PASTEDOS.COM')],
                   check=True)
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/dos_paste_fixture.c'),
                    '-ffreestanding', '-fno-builtin', '-nostartfiles', '-nostdlib', '-Wl,-e,_mainCRTStartup',
                    '-mwindows', '-luser32', '-lkernel32', '-lgdi32', '-o', str(out / 'DOSPASTE.EXE')], check=True)
    checks = {}
    got, log = run(out, binary, 'US')
    for key, value in EXPECTED.items():
        mine = got.get(key)
        label = f'{key}: as in Windows'
        checks[label if mine == value else f'{label}\n      got      {mine}\n      expected {value}'] = mine == value
    text = ''.join(got.get(f'long.text.{i}', '').strip('"') for i in range(93))
    checks[f'a long text, {got.get("long.count")} characters, arrives whole'] = (
        got.get('long.count') == '5926' and text == long_text())
    ticks = int(got.get('long.ticks', '999'))
    checks[f'at the pace the program reads it: {ticks} BIOS ticks (Windows: 3)'] = ticks <= 36
    burst = got.get('burst.text', '')
    checks[f'forty keys typed at once all arrive: {burst}'] = burst == '"Burst: The Quick Brown Fox, 0123456789~"'
    saved = got['edit.saved']
    checks[f'EDIT gets the text and saves it: {saved[:40]!r}'] = saved.startswith(b'hello edit\r\nsecond line\r\n')
    # The German layout of the host: the same text, other keys.
    de, _ = run(out, binary, '')
    for case in ('keys', 'alt', 'oem', 'hook', 'ansi'):
        for i in range(3):
            key = f'{case}.text.{i}'
            if key in EXPECTED:
                checks[f'German layout, {key}: the same text'] = de.get(key) == EXPECTED[key]
    for name, passed in checks.items():
        print('ok  ' if passed else 'FAIL', name, flush=True)
    if not all(checks.values()):
        print('    log:', log)
    print(f'dos paste host: {sum(checks.values())} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    raise SystemExit(main())
