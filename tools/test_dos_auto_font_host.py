#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The font "Auto" of the MS-DOS window at four screen sizes, compared with
Windows 98 and 95.

tools/dos_auto_font_fixture.c starts a DOS program without a PIF
(tools/dos_probe_fixture.asm, which fills its text screen) and measures the
window as it opens, maximized and restored. EXPECTED98 and EXPECTED95 are
the cells Windows 98 SE and 95 OSR2 gave it, measured with the same program
in a virtual machine
at 640 x 480, 800 x 600, 1024 x 768 and 1280 x 1024 with a taskbar of 28
pixels (docs/DOS-WINDOW-START.md): PIFMGR chooses the size whose 80 x 25
cells fill an area best, a raster or a TrueType size; for a window that
opens, the client area of a window of USER's default size, at most 348
pixels high with the toolbar; maximized, the work area below the caption.
Windows 95 OSR2 chose by the same rule from its own sizes. Its maximized
window was no wider than the work area and cut the text area by four
pixels; that is not compared.

The client area is the toolbar (28) and the text area, four pixels more
than the cells in each direction. Not compared: a window made smaller
(Windows chooses a smaller size that fits, or keeps its size with scroll
bars; Neo98's window keeps the size it has) and the graphics modes (the
display of the measuring machine runs them full screen).

    build/analysis-venv/bin/python tools/test_dos_auto_font_host.py [--no-build]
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

# The cells Auto takes as the window opens and maximized, measured: Windows
# 98 SE (with its TrueType sizes of TTInitialSizes) and Windows 95 OSR2 (with
# the eight of PIFMGR). The window's client area is the cells of 80 x 25,
# the margin of 4 and the toolbar of 28: Windows 98's were 484 x 282,
# 564 x 332, 644 x 332, 644 x 332 and maximized 644 x 382, 804 x 482,
# 964 x 532, 1044 x 582.
EXPECTED98 = {
    '640x480': ((6, 10), (8, 14)),    # TrueType; TrueType
    '800x600': ((7, 12), (10, 18)),   # raster; raster
    '1024x768': ((8, 12), (12, 20)),  # raster; TrueType
    '1280x1024': ((8, 12), (13, 22)),  # raster; TrueType
}
EXPECTED95 = {
    '640x480': ((6, 8), (8, 16)),
    '800x600': ((7, 12), (10, 20)),
    '1024x768': ((8, 12), (12, 22)),
    '1280x1024': ((8, 12), (12, 22)),
}


def client(cells):
    return f'0,0,{80 * cells[0] + 4},{25 * cells[1] + 4 + 28}'


def run(out, binary, desktop):
    drive = out / f'c-{desktop}'
    shutil.rmtree(drive, ignore_errors=True)
    subprocess.run([*__import__('test_support').CLONE, f'{win98_c.use_pristine()}/.', str(drive)], check=True)
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    for name in ('DOSAUTO.EXE', 'DOSPROBE.COM'):
        shutil.copy(out / name, drive / name)
    (drive / 'DOSAUTO.ONE').write_bytes(b'')  # the screen as it is, no other sizes
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='300',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'), NEO98_KEYMAP='US')
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(key, None)
    log_path = out / f'log-{desktop}.txt'
    with log_path.open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\DOSAUTO.EXE', '--quiet',
                        '--desktop', desktop, '--system-tree', str(drive), '--drive-c', str(drive),
                        '--registry', str(out / f'c-{desktop}.registry'), '--crash-report-dir', str(out / 'reports')],
                       cwd=out, env=env, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=500)
    written = win98_c.path('C:\\DOSAUTO.TXT', drive)
    got = dict(line.split('=', 1) for line in (written.read_text(errors='replace').splitlines() if written else [])
               if '=' in line)
    shutil.rmtree(drive, ignore_errors=True)
    return got, log_path


def main():
    out = neo98.output_directory('dos-auto-font')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    subprocess.run(['nasm', '-f', 'bin', str(ROOT / 'tools/dos_probe_fixture.asm'), '-o', str(out / 'DOSPROBE.COM')],
                   check=True)
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/dos_auto_font_fixture.c'),
                    '-ffreestanding', '-fno-builtin', '-nostartfiles', '-nostdlib', '-Wl,-e,_mainCRTStartup',
                    '-mwindows', '-luser32', '-lkernel32', '-lgdi32', '-o', str(out / 'DOSAUTO.EXE')], check=True)
    checks = {}
    logs = []
    windows95 = win98_c.kernel_version(win98_c.use_pristine()) < (4, 10)
    name = 'Windows 95' if windows95 else 'Windows 98'
    for desktop, (opened, maximized) in (EXPECTED95 if windows95 else EXPECTED98).items():
        got, log = run(out, binary, desktop)
        logs.append(log)
        for key, cells in (('now.open.client', opened), ('now.max.client', maximized), ('now.restored.client', opened)):
            mine, value = got.get(key), client(cells)
            label = f'{desktop} {key}: {cells[0]} x {cells[1]} as in {name}'
            checks[label if mine == value else f'{label}\n      got      {mine}\n      expected {value}'] = mine == value
    for name, passed in checks.items():
        print('ok  ' if passed else 'FAIL', name, flush=True)
    if not all(checks.values()):
        print('    logs:', ' '.join(str(p) for p in logs))
    print(f'dos auto font host: {sum(checks.values())} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    raise SystemExit(main())
