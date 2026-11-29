#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Entries of the 16-bit SHELL, USER and KEYBOARD that Windows 98's own 16-bit
programs reach, as Windows 98 SE answers them.

tools/windows_entries_win16_fixture.asm writes one line per measurement;
EXPECTED is the same program in Windows 98 SE under QEMU. Before, each of
these stopped the run with "Win16 SHELL ordinal 11 is not ported yet" or
"Win16 gate USER.295 has no native provider yet":

- SHELL.11 to 13: Program Manager, DESKCP16, MSVIDEO and RICHED take the
  names and the point of a drop with DragQueryFile and DragQueryPoint and
  free it with DragFinish. The handle holds the 16-bit DROPFILESTRUCT or the
  32-bit DROPFILES; a name comes in its short form when the file exists, and
  the answer is its whole length also when the copy is cut.
- SHELL.38 FindEnvironmentString (DSKMAINT): the value of a variable, the
  name in any case, none for a name longer than 27h characters.
- SHELL.39 InternalExtractIcon and USER.372 GetInternalIconHeader (Program
  Manager): a block of a word per icon; the 12 bytes of an icon's header,
  none of an animated one.
- USER.295 to 298 (DESKCP16, WINOLDAP): the monitor as USER.EXE names it
  (11A2h), and the 32-bit MONITORINFO and MONITORINFOEX.
- USER.828 SystemParametersInfo32 (DESKCP16), USER.831 TranslateCharsetInfo
  (MAINCP16): the 32-bit structures; KEYBOARD.132 GetKBCodePage (DDEML).

    build/analysis-venv/bin/python tools/test_windows_entries_win16_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    _missing = [_t for _t in ['nasm'] if not _shutil.which(_t)]
    if _missing:  # this test builds its fixture with them; docs/BUILDING.md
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
import win16_fixture  # noqa: E402
import win98_c  # noqa: E402

EXPECTED = r'''
kbcp=437
env windir=C:\WINDOWS
env WINDIR=C:\WINDOWS
env NOSUCHVARIABLE=-
env AVERYLONGNAMEOFANENVIRONMENTVARIABLETHATISLONG=-
drop.count=3,first=18
drop.name0=18:C:\WINDOWS\WIN.INI
drop.name1=32:C:\PROGRA~1\ACCESS~1\WORDPAD.EXE
drop.name2=19:C:\NO SUCH FILE.TXT
drop.cut=32:C:\PR
drop.past=0:q
drop.point=1,5,6
drop.point=0,5,6
drop32.count=1,name=18:C:\WINDOWS\WIN.INI
drop.point=1,-7,9
drop.point=0,-7,9
drop.finish=0
monitor=11a2,far=0,primary=s,rect=s,window=s
info.28=1,sw,left=0,workleft=0,flags=1
info.48=1,sw,left=0,workleft=0,flags=1
info.device=\\.\Display1
info.20=0,rr,left=1431655765,workleft=1431655765,flags=1431655765
info.none=0
spi32.work=1,same=0,lock=1,15000
charset=1,238,0,0
charset=1,0,0,0
charset=1,204,0,0
header.animated=0,plain=1,ABCDEFGHIJKL
extract.count=46
extract.0.3=1,size=32,icons=3,destroyed=3
extract.100.2=1,size=32,icons=0,destroyed=0
DONE16
'''

# Where Neo98 is not Windows 98 SE yet (docs/KNOWN-GAPS.md): the line of
# Windows and what Neo98 writes there, so that a change shows.
GAPS = {
    # TranslateCharsetInfo from a locale needs LOCALE_FONTSIGNATURE, which
    # the locale tables of Neo98 do not carry.
    'charset=1,204,0,0': 'charset=0,21845,21845,55555555',
    # GlobalSize of a block of six and of four bytes: KRNL386 gives 32.
    'extract.0.3=1,size=32,icons=3,destroyed=3': 'extract.0.3=1,size=16,icons=3,destroyed=3',
    'extract.100.2=1,size=32,icons=0,destroyed=0': 'extract.100.2=1,size=16,icons=0,destroyed=0',
}


def main():
    pristine = win98_c.use_pristine()
    out = neo98.output_directory('windows-entries-win16')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = out / 'c'
    subprocess.run(['cp', '-a', '--reflink=auto', f'{pristine}/.', str(drive)], check=True)
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    win16_fixture.assemble(ROOT / 'tools/windows_entries_win16_fixture.asm', out / 'ENTRY16.EXE', 'ENTRY16',
                           neo98.tool_environment(), modules=('KERNEL', 'USER', 'SHELL', 'KEYBOARD'), stack=0x2000)
    shutil.copyfile(out / 'ENTRY16.EXE', drive / 'ENTRY16.EXE')
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='60',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    for name in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(name, None)
    with (out / 'log.txt').open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\ENTRY16.EXE', '--quiet',
                        '--system-tree', str(drive), '--drive-c', str(drive), '--registry', str(out / 'c.registry'),
                        '--crash-report-dir', str(out / 'reports')], cwd=out, env=env, stdout=log,
                       stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=180)
    written = win98_c.path('C:\\W16ENTRY.TXT', drive)
    got = written.read_text(errors='replace').replace('\r', '').splitlines() if written else []
    shutil.rmtree(drive, ignore_errors=True)
    expected = EXPECTED.strip().splitlines()
    failed = 0
    for index, line in enumerate(expected):
        have = got[index] if index < len(got) else None
        okay = have == GAPS.get(line, line)
        failed += not okay
        note = f' (not the same as Windows 98 SE: {line})' if line in GAPS else ''
        print(f"{'ok  ' if okay else 'FAIL'} {GAPS.get(line, line)}{note}")
        if not okay:
            print(f'     Neo98: {have}')
    if failed:
        print(f'win16 entries: {failed} of {len(expected)} lines differ; log: {out / "log.txt"}')
        return 1
    print(f'win16 entries: all {len(expected)} lines as Windows 98 SE answers them '
          f'({len(GAPS)} of them the known gaps)')
    return 0


if __name__ == '__main__':
    sys.exit(main())
