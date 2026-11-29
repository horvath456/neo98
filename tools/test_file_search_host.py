#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""FindFirstFileA's search patterns as Windows 98 SE answers them.

tools/file_search_fixture.c makes a folder of eight names and searches it
with 90 patterns; the expected lists are what the same program found on
Windows 98 SE (docs/FILE-SEARCH.md). Among them "NAME.*" for a name
without an extension, which SHELL32's Recycle Bin uses ("D*.*" for the
folder DC0): Neo98 did not find it, and the Recycle Bin marked a deleted
folder as purged the first time its window opened.

    python3 tools/test_file_search_host.py [--cpu ENGINE]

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
    out = ROOT / 'build/file-search' / args.cpu
    out.mkdir(parents=True, exist_ok=True)
    env = neo98.tool_environment()
    exe = out / 'FSEARCH.EXE'
    subprocess.run(['i686-w64-mingw32-gcc', str(ROOT / 'tools/file_search_fixture.c'), '-O1', '-nostartfiles',
                    '-Wl,-e,_mainCRTStartup', '-mwindows', '-luser32', '-lkernel32', '-o', str(exe)],
                   env=env, check=True)
    import win98_c
    source = win98_c.use_pristine()
    drive = out / 'drive-c'
    if drive.exists():
        shutil.rmtree(drive)
    subprocess.run(['cp', '-R', *(['-c'] if sys.platform == 'darwin' else ['--reflink=auto']), str(source),
                    str(drive)], check=True)
    env.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_CPU=args.cpu,
               NEO98_HOST_INPUT='', NEO98_HOST_MENU='40:quit', NEO98_HOST_DEADLINE='70',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    run = subprocess.run([str(ROOT / 'build/native-app/neo98-host'), '-',
                          str(ROOT / 'build/generated/notepad-fixedsys.fnt'),
                          '--exe', 'E:\\FSEARCH.EXE', '--drive-readonly', 'E=' + str(out),
                          '--system-tree', str(drive), '--drive-c', str(drive), '--no-registry-file', '--quiet'],
                         env=env, capture_output=True, text=True)
    log = run.stdout + run.stderr
    (out / 'host.log').write_text(log)
    shutil.rmtree(drive, ignore_errors=True)
    failures = [line for line in log.splitlines() if 'FILE SEARCH FAIL' in line]
    assert 'FILE SEARCH PASS' in log, '\n'.join(failures) or log[-3000:]
    print('FILE SEARCH PASS (' + args.cpu + '): 90 patterns as on Windows 98 SE')


if __name__ == '__main__':
    main()
