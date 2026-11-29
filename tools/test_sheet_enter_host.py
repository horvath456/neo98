#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Enter on a push button of a property sheet's page presses that button.

tools/sheet_enter_fixture.c shows a property sheet whose page holds a push
button and a check box, puts the focus on the button and gives it Enter,
then on the check box and gives it Enter. Windows 98 SE presses the button
(the page gets BN_CLICKED), and Enter on the check box presses the sheet's
OK. Neo98's IsDialogMessage looked the focused button up among the sheet's
own children, did not find a button of the page and did nothing: Enter on
"Browse..." in Display Properties or on "Change Windows Password..." in
Passwords stayed without effect (docs/PROPERTY-SHEET-KEYS.md).

    python3 tools/test_sheet_enter_host.py [--cpu ENGINE]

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
    out = ROOT / 'build/sheet-enter' / args.cpu
    out.mkdir(parents=True, exist_ok=True)
    env = neo98.tool_environment()
    exe = out / 'SHEETENT.EXE'
    subprocess.run(['i686-w64-mingw32-gcc', str(ROOT / 'tools/sheet_enter_fixture.c'), '-O1', '-nostartfiles',
                    '-Wl,-e,_mainCRTStartup', '-mwindows', '-lcomctl32', '-luser32', '-lkernel32', '-o', str(exe)],
                   env=env, check=True)
    import win98_c
    source = win98_c.use_pristine()
    drive = out / 'drive-c'
    if drive.exists():
        shutil.rmtree(drive)
    subprocess.run(['cp', '-R', *(['-c'] if sys.platform == 'darwin' else ['--reflink=auto']), str(source),
                    str(drive)], check=True)
    env.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_CPU=args.cpu,
               NEO98_HOST_INPUT='', NEO98_HOST_MENU='60:quit', NEO98_HOST_DEADLINE='90',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    run = subprocess.run([str(ROOT / 'build/native-app/neo98-host'), '-',
                          str(ROOT / 'build/generated/notepad-fixedsys.fnt'),
                          '--exe', 'E:\\SHEETENT.EXE', '--drive-readonly', 'E=' + str(out),
                          '--system-tree', str(drive), '--drive-c', str(drive), '--no-registry-file', '--quiet'],
                         env=env, capture_output=True, text=True)
    log = run.stdout + run.stderr
    (out / 'host.log').write_text(log)
    shutil.rmtree(drive, ignore_errors=True)
    lines = [line for line in log.splitlines() if 'SHEET ENTER' in line]
    assert lines, log[-3000:]
    result = lines[0].split('SHEET ENTER ', 1)[1]
    fields = dict(part.split('=') for part in result.split())
    # Windows 98 SE: the first Enter presses the page's button.
    assert fields['first'] == '1', result
    print('SHEET ENTER PASS (' + args.cpu + '): ' + result)


if __name__ == '__main__':
    main()
