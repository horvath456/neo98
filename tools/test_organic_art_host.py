#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Plus! 98's Organic Art screen saver draws its scene.

The screen saver loads its pictures as palettized DirectDraw surfaces of
640 x 480 and stretches them into textures of 512 x 512. DirectDraw hands
that blit to DDRAW16, which gives it to the DIB engine (DDRAW16's entry 41,
src/win98_ddraw16_blit.h). Each argument block of that routine holds the
height before the width and the y before the x; Neo98 read them the other
way round, read 640 rows of a 480-row surface, and the blit failed. The
screen saver then raised its exception C0000002h ("This program has
performed an illegal operation") before it drew anything.

Copies the installed screen saver (under the name ORGANIC.SCR), its
folder, the system DLLs and the registry of the live drive into a private
session, like
tools/test_3dmark2000_host.py; skips without Plus! 98. The screen saver runs
for twenty seconds and ends with a key.

    build/analysis-venv/bin/python tools/test_organic_art_host.py [--no-build]
"""
import argparse
import os
from pathlib import Path
import shutil
import subprocess
import sys
from PIL import Image
ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT), str(ROOT / 'tools')]
import first_logon  # noqa: E402
import win98_c  # noqa: E402

SAVER = Path('WINDOWS/SYSTEM/Organic Art (Plus! 98).scr')
FOLDER = Path('Program Files/PLUS!/OAPlus')
RUN = Path('WINDOWS/SYSTEM/ORGANIC.SCR')


def main():
    p = argparse.ArgumentParser()
    # Plus! 98 is installed in the live drive C:, not in the pristine snapshot.
    p.add_argument('--source-drive', type=Path, default=win98_c.live_folder())
    p.add_argument('--source-registry', type=Path, default=win98_c.journal(win98_c.live_folder()))
    p.add_argument('--host', type=Path)
    p.add_argument('--no-build', action='store_true')
    args = p.parse_args()
    if not (args.source_drive / SAVER).is_file() or not (args.source_drive / FOLDER).is_dir():
        __import__('test_support').skip(f'Organic Art of Plus! 98 is not installed in {args.source_drive}')
    if args.host is None:
        from native_app import build_host
        args.host = ROOT / 'build/native-app/neo98-host' if args.no_build else build_host(vulkan=sys.platform != 'darwin')
    out = ROOT / 'build/organic-art-host'
    out.mkdir(exist_ok=True)
    drive, reg = first_logon.clone(out / 'session')
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    copy = ['cp', *(['-c'] if sys.platform == 'darwin' else ['--reflink=auto']), '-R']
    target = drive / FOLDER
    target.parent.mkdir(parents=True, exist_ok=True)
    subprocess.run([*copy, str(args.source_drive / FOLDER), str(target)], check=True)
    subprocess.run([*copy, str(args.source_drive / 'WINDOWS/SYSTEM') + '/.', str(drive / 'WINDOWS/SYSTEM')], check=True)
    shutil.copyfile(args.source_registry, reg)
    # Windows starts a screen saver by its short name; the screen saver's
    # own parsing of its command line stops at the long one's parentheses.
    shutil.copyfile(args.source_drive / SAVER, drive / RUN)
    program = 'C:\\' + str(RUN).replace('/', '\\')
    shot = out / 'scene.ppm'
    steps = ['0:wait=WindowsScreenSaverClass', f'20:shot={shot}', '22:key=20']
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_INPUT=';'.join(steps),
               NEO98_HOST_DEADLINE='60', NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    env.pop('NEO98_HOST_MENU', None)
    with (out / 'host.log').open('w') as log:
        process = subprocess.Popen([str(args.host.resolve()), '-', str(ROOT / 'build/generated/notepad-fixedsys.fnt'),
                                    '--system-tree', str(args.source_drive.resolve()), '--drive-c', str(drive),
                                    '--registry', str(reg), '--exe', program, '--command', program + ' /s', *([] if os.environ.get('VERBOSE') else ['--quiet']),
                                    '--crash-report-dir', str(out / 'reports')],
                                   env=env, stdout=log, stderr=subprocess.STDOUT)
        try:
            process.wait(timeout=90)
        except subprocess.TimeoutExpired:
            process.terminate()
            process.wait(timeout=20)
            raise
    text = (out / 'host.log').read_text(errors='replace')
    checks = {
        'no fault box': 'FAULT BOX' not in text,
        'no crash report': 'CRASHREPORT' not in text,
        # Its own exit code (123) is no concern of the test.
        'the screen saver ended after the key': 'NEO98 HOST exited code=' in text and 'deadline' not in text,
    }
    colours = 0
    if shot.is_file():
        frame = Image.open(shot).convert('RGB')
        frame.save(out / 'scene.png')
        colours = len(set(frame.crop((0, 0, frame.width, frame.height)).getdata()))
    checks[f'the scene has colours ({colours})'] = colours > 500
    for name, passed in checks.items():
        print('ok  ' if passed else 'FAIL', name, flush=True)
    if not all(checks.values()):
        print('    log:', out / 'host.log')
    print(f'organic art host: {sum(checks.values())} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    raise SystemExit(main())
