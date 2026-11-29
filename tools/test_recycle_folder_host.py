#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""A deleted folder stays in the Recycle Bin when the Recycle Bin is listed.

tools/recycle_folder_fixture.c deletes D:\\BBFOLDER and D:\\BBFILE.TXT into the
Recycle Bin and lists it twice through SHELL32's folder object, as the
Recycle Bin's window does. SHELL32 checks each record of INFO2 against the
files FindFirstFileA("D:\\RECYCLED\\D*.*") finds; the folder is DD0, without
an extension, and Neo98's search did not find it: SHELL32 marked its record
purged (0 as the first byte of the path) and the window stayed empty
(docs/FILE-SEARCH.md). Windows 98 SE lists both.

    python3 tools/test_recycle_folder_host.py [--cpu ENGINE]

Uses the existing host (build it first).
"""
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    _missing = [_t for _t in ['i686-w64-mingw32-gcc'] if not _shutil.which(_t)]
    if _missing:  # this test builds its fixture with them; docs/BUILDING.md
        print('SKIP: needs ' + ', '.join(_missing))
        _sys.exit(77)
from pathlib import Path
import argparse
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
sys.path.insert(0, str(ROOT))
import native_app  # noqa: E402
import neo98  # noqa: E402


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--cpu', choices=native_app.ENGINE_NAMES, default=native_app.test_engines()[0])
    args = parser.parse_args()
    out = ROOT / 'build/recycle-folder' / args.cpu
    out.mkdir(parents=True, exist_ok=True)
    env = neo98.tool_environment()
    exe = out / 'RBFOLDER.EXE'
    subprocess.run(['i686-w64-mingw32-gcc', str(ROOT / 'tools/recycle_folder_fixture.c'), '-O1', '-nostartfiles',
                    '-Wl,-e,_mainCRTStartup', '-mwindows', '-lshell32', '-lole32', '-luuid', '-luser32', '-lkernel32', '-o', str(exe)],
                   env=env, check=True)
    import win98_c
    source = win98_c.use_pristine()
    drive, drive_d = out / 'drive-c', out / 'drive-d'
    for path in (drive, drive_d):
        if path.exists():
            shutil.rmtree(path)
    drive_d.mkdir()
    shutil.copy(exe, drive_d / 'RBFOLDER.EXE')
    subprocess.run(['cp', '-R', *(['-c'] if sys.platform == 'darwin' else ['--reflink=auto']), str(source),
                    str(drive)], check=True)
    env.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_CPU=args.cpu,
               NEO98_HOST_INPUT='', NEO98_HOST_MENU='60:quit', NEO98_HOST_DEADLINE='90',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    run = subprocess.run([str(ROOT / 'build/native-app/neo98-host'), '-',
                          str(ROOT / 'build/generated/notepad-fixedsys.fnt'),
                          '--exe', 'D:\\RBFOLDER.EXE', '--drive', 'D=' + str(drive_d),
                          '--system-tree', str(drive), '--drive-c', str(drive), '--no-registry-file', '--quiet'],
                         env=env, capture_output=True, text=True)
    log = run.stdout + run.stderr
    (out / 'host.log').write_text(log)
    shutil.rmtree(drive, ignore_errors=True)
    lines = [line for line in log.splitlines() if 'RECYCLE FOLDER' in line]
    assert lines, log[-3000:]
    result = lines[0].split('RECYCLE FOLDER ', 1)[1]
    # Windows 98 SE: both deletions succeed, the Recycle Bin lists both items
    # twice, both records keep their path (first byte 'D').
    assert result == 'delete=0,0 listed=2,2 records=44,44 folder=00000010', result
    print('RECYCLE FOLDER PASS (' + args.cpu + '): ' + result)


if __name__ == '__main__':
    main()
