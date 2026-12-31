#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The keys of the host's keyboard type what their caps show.

The Linux host runs tools/keyboard_map_fixture.c in its X11 window while the
X server has a German, an Austrian or a US English layout (setxkbmap), and
XTEST presses three physical keys, the ones right of T, right of 0 and right
of L, and Return. With German and Austrian the program gets z, sharp s and o
umlaut, Windows names the layout 00000407 and HKCU\\Keyboard Layout\\Preload\\1
says the same; with US English y, minus and semicolon and 00000409. The
drive is setup's English installation, whose registry says 00000409.
With Norwegian y, plus and o stroke. With French y, a closing parenthesis and m. With Spanish and Latin American y, apostrophe and n tilde.
NEO98_KEYMAP=US still overrides a German session. docs/KEYBOARD-MAP.md.

    xvfb-run -a python3 tools/test_keyboard_map_host.py
"""
import json
import os
import shutil
import subprocess
import time
from linux_x11_test import X11
from ui_clipboard_test_support import ROOT, fixture, machine
from test_support import skip

# Keycodes of the evdev rules (the kernel's key code plus 8): the physical
# keys, whatever the layout puts on them.
RIGHT_OF_T, RIGHT_OF_ZERO, RIGHT_OF_L, RETURN = 29, 20, 47, 36
GERMAN = dict(layout='00000407', preload='00000407', sharp='00db', chars='7adff6')
ENGLISH = dict(layout='00000409', preload='00000409', sharp='ffff', chars='792d3b')
SPANISH = dict(layout='0000040a', preload='0000040A', sharp='ffff', chars='7927f1')
LATIN_AMERICAN = dict(layout='0000080a', preload='0000080A', sharp='ffff', chars='7927f1')
NORWEGIAN = dict(layout='00000414', preload='00000414', sharp='ffff', chars='792bf8')
FRENCH = dict(layout='0000040c', preload='0000040C', sharp='ffff', chars='79296d')
CASES = (('no', None, NORWEGIAN, 'session'), ('fr', None, FRENCH, 'session'),
         ('es', None, SPANISH, 'session'), ('latam', None, LATIN_AMERICAN, 'session'),
         ('de', None, GERMAN, 'session'), ('at', None, GERMAN, 'session'),
         ('us', None, ENGLISH, 'session'), ('de', 'US', ENGLISH, 'NEO98_KEYMAP'))


def wait(check, seconds, what):
    until = time.monotonic() + seconds
    while time.monotonic() < until:
        found = check()
        if found:
            return found
        time.sleep(.1)
    raise AssertionError('did not arrive: ' + what)


def main():
    if not os.environ.get('DISPLAY'):
        skip('needs an X11 display (xvfb-run -a)')
    if not shutil.which('setxkbmap'):
        skip('needs setxkbmap')
    x = X11()
    x.require_input()
    out = ROOT / 'build/keyboard-map'
    exe = fixture(out / 'fixture', ROOT / 'tools/keyboard_map_fixture.c', {
        'KERNEL32': {'ExitProcess': 4, 'CreateFileA': 28, 'WriteFile': 20, 'CloseHandle': 4, 'GetModuleHandleA': 4},
        'USER32': {'RegisterClassA': 4, 'CreateWindowExA': 48, 'DefWindowProcA': 16, 'DestroyWindow': 4,
                   'PostQuitMessage': 4, 'GetMessageA': 16, 'TranslateMessage': 4, 'DispatchMessageA': 4,
                   'SetFocus': 4, 'SetTimer': 16, 'GetKeyboardLayoutNameA': 4, 'VkKeyScanA': 4},
        'ADVAPI32': {'RegOpenKeyExA': 20, 'RegQueryValueExA': 24, 'RegCloseKey': 4}})
    query = subprocess.run(['setxkbmap', '-query'], capture_output=True, text=True, check=True).stdout
    before = dict(line.split(':', 1) for line in query.splitlines() if ':' in line)
    results = {}
    try:
        for layout, named, expected, source in CASES:
            name = layout + ('-' + named.lower() if named else '')
            folder = out / name
            if folder.exists():
                shutil.rmtree(folder)
            subprocess.run(['setxkbmap', layout], check=True)
            with machine(folder) as drive:
                env = dict(os.environ, SDL_VIDEODRIVER='x11', GDK_BACKEND='x11', SDL_AUDIODRIVER='dummy',
                           NEO98_HOST_DEADLINE='200', NEO98_SETTINGS_DIR=str(folder / 'settings'),
                           NEO98_LOG_DIR=str(folder / 'logs'), GDK_SCALE='1', GDK_DPI_SCALE='1')
                env.pop('NEO98_KEYMAP', None)
                env.pop('NEO98_HOST_INPUT', None)
                if named:
                    env['NEO98_KEYMAP'] = named
                command = [str(ROOT / 'build/native-app/neo98-host'), '-', r'C:\WINDOWS\FONTS\VGAFIX.FON',
                           '--exe', r'E:\TEST.EXE', '--quiet', '--system-tree', str(drive), '--drive-c', str(drive),
                           '--registry', str(folder / 'c.registry'), '--drive-readonly', 'E=' + str(exe.parent)]
                with (folder / 'host.log').open('w') as log:
                    process = subprocess.Popen(command, env=env, cwd=folder, stdout=log, stderr=subprocess.STDOUT)
                    try:
                        wait(lambda: (drive / 'READY.TXT').exists(), 180, 'the fixture window')
                        window = wait(lambda: [w for w in x.windows(process.pid) if w['width'] >= 400], 30,
                                      'the host window')[0]
                        # The keys go where the pointer is, into SDL's window
                        # inside GTK's (PointerRoot, as without a window manager).
                        x.xt.XTestFakeMotionEvent(x.display, -1, window['x'] + window['width'] // 2,
                                                  window['y'] + window['height'] // 2, 0)
                        x.x.XSetInputFocus(x.display, 1, 1, 0)
                        x.x.XFlush(x.display)
                        time.sleep(1)
                        for code in (RIGHT_OF_T, RIGHT_OF_ZERO, RIGHT_OF_L, RETURN):
                            x.xt.XTestFakeKeyEvent(x.display, code, 1, 0)
                            x.x.XFlush(x.display)
                            time.sleep(.05)
                            x.xt.XTestFakeKeyEvent(x.display, code, 0, 0)
                            x.x.XFlush(x.display)
                            time.sleep(.3)
                        wait(lambda: (drive / 'KEYMAP.TXT').exists(), 60, 'the fixture report')
                        process.wait(timeout=60)
                    finally:
                        if process.poll() is None:
                            process.terminate()
                            process.wait(timeout=20)
                line = (drive / 'KEYMAP.TXT').read_text().strip()
            text = (folder / 'host.log').read_text(errors='replace')
            got = dict(part.split('=', 1) for part in line.split())
            mapped = {'00000407': 'DE', '0000040A': 'ES', '0000080A': 'LA', '00000414': 'NO', '0000040C': 'FR'}.get(expected['preload'], 'US')
            announced = f'NEO98 HOST keyboard map {mapped} from {source}'
            okay = got == expected and announced in text
            results[name] = {'report': line, 'announced': announced in text, 'pass': okay}
            print(name, 'PASS' if okay else 'FAIL', line, flush=True)
            assert okay, (name, line, [l for l in text.splitlines() if 'keyboard map' in l])
    finally:
        restore = ['setxkbmap', before.get('layout', 'us').strip()]
        if before.get('variant', '').strip():
            restore += ['-variant', before['variant'].strip()]
        subprocess.run(restore, check=False)
    (out / 'results.json').write_text(json.dumps(results, indent=2) + '\n')


if __name__ == '__main__':
    main()
