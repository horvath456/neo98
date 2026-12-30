#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Mark, Copy and Scroll of the MS-DOS window and its toolbar, compared with
Windows 95 and 98.

tools/dos_mark_fixture.c starts C:\\WINDOWS\\COMMAND.COM with WinExec, types
"cls" and "echo mark test", and uses the window as a hand does, with
keybd_event and mouse_event (WINOLDAP ignores posted mouse messages): Mark
from the system menu, the arrows and Shift, Enter; Mark and a block dragged
by the mouse, Enter; Mark and Escape; Mark and a drag of posted messages to
the text area (ttyGrab), which marks as the mouse does (Windows 98 SE, 30
November 2026); a drag without Mark; Scroll and
Escape; the toolbar's Mark button, a drag, its Copy button; "exit".
EXPECTED is what Windows 95 OSR2 and Windows 98 SE answer, measured with the
same program in a virtual machine (docs/DOS-WINDOW-MENU.md); {title} is
"MS-DOS Prompt". Not compared:

- the window's size and the size of its text cells: the virtual machine's
  screen is 640x480 and Windows chose smaller fonts for "Auto" there;
- the child windows other than the size box: WINOLDAP's toolbar and its
  text area are windows of their own ("ToolbarWindow", "ttyGrab"), Neo98
  draws both in the window itself.

The block dragged by the mouse is compared with Windows 95; Windows 98's
cells of 5 pixels end it one column earlier.

    build/analysis-venv/bin/python tools/test_dos_mark_host.py [--no-build]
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

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import win98_c  # noqa: E402

# Windows 95 OSR2 and Windows 98 SE.
EXPECTED = {
    'started': '1',
    'window': '1',
    'title': '"{title}"',
    'caller.directory': 'C:\\',
    'combobox': '0,5,92,24',
    'cells.top': '28',
    'keys.mark': '"Mark - {title}"',
    'keys.moved': '"Mark - {title}"',
    'keys.selected': '"Mark - {title}"',
    'keys.copied': '"{title}"',
    'keys.clipboard': '"|/:\\>ec|/"',
    'mouse.during': '"Select - {title}"',
    'mouse.after': '"Select - {title}"',
    'mouse.copied': '"{title}"',
    'mouse.clipboard': '"|/C:\\>echo m|/"',
    'escape': '"{title}"',
    'posted.during': '"Select - {title}"',
    'posted.after': '"Select - {title}"',
    'posted.escape': '"{title}"',
    'plain.during': '"{title}"',
    'plain.after': '"{title}"',
    'plain.clipboard': '""',
    'scroll': '"Scroll - {title}"',
    'scroll.key': '"Scroll - {title}"',
    'scroll.escape': '"{title}"',
    'button.mark': '"Mark - {title}"',
    'button.during': '"Select - {title}"',
    'button.after': '"Select - {title}"',
    'button.copied': '"{title}"',
    'button.clipboard': '"|/"',
    'exit.closed': '1',
    'done': '1',
}


def main():
    pristine = win98_c.use_pristine()
    out = neo98.output_directory('dos-mark')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = out / 'c'
    subprocess.run([*__import__('test_support').CLONE, f'{pristine}/.', str(drive)], check=True)
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/dos_mark_fixture.c'),
                    '-ffreestanding', '-fno-builtin', '-nostartfiles', '-nostdlib', '-Wl,-e,_mainCRTStartup',
                    '-mwindows', '-luser32', '-lkernel32', '-lgdi32', '-o', str(drive / 'DOSMARK.EXE')], check=True)
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='200',
               NEO98_KEYMAP='US', NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(key, None)
    with (out / 'log.txt').open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\DOSMARK.EXE', '--quiet',
                        '--desktop', '800x600', '--system-tree', str(drive), '--drive-c', str(drive),
                        '--registry', str(out / 'c.registry'), '--crash-report-dir', str(out / 'reports')],
                       cwd=out, env=env, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=300)
    written = win98_c.path('C:\\DOSMARK.TXT', drive)
    got = dict(line.split('=', 1) for line in (written.read_text(errors='replace').splitlines() if written else [])
               if '=' in line)
    shutil.rmtree(drive, ignore_errors=True)
    for key, value in list(got.items()):
        if key.startswith('child.') and value.startswith('ComboBox,'):
            got['combobox'] = ','.join(value.split(',')[1:5])
    got['cells.top'] = got.get('cells', '').split(',')[0]
    checks = {}
    for key, value in EXPECTED.items():
        value = value.replace('{title}', 'MS-DOS Prompt')
        mine = got.get(key)
        label = f'{key}: as in Windows'
        checks[label if mine == value else f'{label}\n      got      {mine}\n      expected {value}'] = mine == value
    for name, passed in checks.items():
        print('ok  ' if passed else 'FAIL', name, flush=True)
    if not all(checks.values()):
        print('    log:', out / 'log.txt')
    print(f'dos mark host: {sum(checks.values())} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    raise SystemExit(main())
