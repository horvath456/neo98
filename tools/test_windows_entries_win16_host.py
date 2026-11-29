#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Entries of the 16-bit KERNEL, SHELL, USER and KEYBOARD that Windows 98's own
16-bit programs reach, as Windows 98 SE answers them.

tools/windows_entries_win16_fixture.asm and
tools/windows_entries2_win16_fixture.asm write one line per measurement;
EXPECTED and EXPECTED2 are the same programs in Windows 98 SE under QEMU (the
second ran its up-down section before lib32 there; the two are independent,
and the lines stand in the order of the program as it is now). Before, each of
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
- USER.828 SystemParametersInfo32 (DESKCP16): USER.483 with a long action;
  USER.831 TranslateCharsetInfo (MAINCP16): the 16-bit CHARSETINFO;
  KEYBOARD.132 GetKBCodePage (DDEML).
- GlobalSize: every block is rounded up to 32 bytes (Neo98: 16).
- KERNEL.403 FarSetOwner, 404 FarGetOwner (COMPOBJ): the PDB of the task or
  the module; KERNEL.452, 453 and 486 (DESKCP16): LoadLibrary32,
  GetProcAddress32 and FreeLibrary32.
- USER.27 EnumProps (OLESVR): the properties in the order they were set, a
  string atom spelled out, the answer 0 after the last one and -1 without
  properties.
- USER.499 WNetErrorText (File Manager): USER.EXE's text of the error, the
  general text with the error's number for one without, written whole
  whatever the buffer's size.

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

EXPECTED2 = r'''
size 1=32
size 4=32
size 6=32
size 15=32
size 16=32
size 17=32
size 31=32
size 32=32
size 33=64
size 48=64
size 100=128
size 256=256
size 1000=1024
size 4096=4096
size 65535=65536
size 65536=65536
size 70000=70016
size 1=32
size 6=32
size 16=32
size 17=32
size 33=64
size 100=128
owner=p,set=m,back=p
props=0,calls=3: Alpha=11 Gamma=33 Beta=22
props.none=-1,calls=0
wnet 0=79:A network error occurred that Windows could not recognize: 0x%4.4X.
Try again l
wnet 1=79:Your computer does not currently support this network function.
To change your 
wnet 2=0:
wnet 3=98:A network error occurred that Windows could not recognize: 0x0003.
Try again later, or check with 
wnet 4=98:A network error occurred that Windows could not recognize: 0x0004.
Try again later, or check with 
wnet 5=98:A network error occurred that Windows could not recognize: 0x0005.
Try again later, or check with 
wnet 6=62:The password you entered was incorrect.
Try entering it again.
wnet 7=79:You do not have the required access to perform this task.
Ask your network admi
wnet 8=98:A network error occurred that Windows could not recognize: 0x0008.
Try again later, or check with 
wnet 9=98:A network error occurred that Windows could not recognize: 0x0009.
Try again later, or check with 
wnet 50=79:The device you are trying to connect to does not exist.
Check the device name, 
wnet.short=98:A network error occurred that Windows could not recognize: 0x0003.
Try again later, or check with 
lib32=1,proc=0,none=0,free=1
updown=1,class=msctls_updown,range=3f,pos=7/1,parent=1
DONE16B
'''

# Where Neo98 is not Windows 98 SE yet (docs/KNOWN-GAPS.md): the line of
# Windows and what Neo98 writes there, None for a line Neo98 does not reach,
# so that a change shows.
GAPS = {
    # COMMCTRL.16 CreateUpDownControl stops the run: the 16-bit COMMCTRL has
    # its own class msctls_updown, and the port's up-down control knows
    # neither the alignment styles nor the UDM_ messages.
    'updown=1,class=msctls_updown,range=3f,pos=7/1,parent=1': None,
    'DONE16B': None,
    # TranslateCharsetInfo from a locale needs LOCALE_FONTSIGNATURE, which
    # the locale tables of Neo98 do not carry.
    'charset=1,204,0,0': 'charset=0,21845,21845,55555555',
}


def run(binary, out, pristine, source, program, modules, written_name):
    """The lines one fixture writes in a run of its own on a copy of drive C:."""
    drive = out / 'c'
    shutil.rmtree(drive, ignore_errors=True)
    subprocess.run(['cp', '-a', '--reflink=auto', f'{pristine}/.', str(drive)], check=True)
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    win16_fixture.assemble(ROOT / 'tools' / source, out / program, program.split('.')[0], neo98.tool_environment(),
                           modules=modules, stack=0x2000)
    shutil.copyfile(out / program, drive / program)
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='60',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    for name in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(name, None)
    with (out / f'log-{program}.txt').open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', f'C:\\{program}', '--quiet',
                        '--system-tree', str(drive), '--drive-c', str(drive), '--registry', str(out / 'c.registry'),
                        '--crash-report-dir', str(out / 'reports')], cwd=out, env=env, stdout=log,
                       stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=180)
    written = win98_c.path(f'C:\\{written_name}', drive)
    got = written.read_text(errors='replace').replace('\r', '').splitlines() if written else []
    shutil.rmtree(drive, ignore_errors=True)
    return got


def compare(expected, got):
    failed = 0
    for index, line in enumerate(expected):
        have = got[index] if index < len(got) else None
        okay = have == GAPS.get(line, line)
        failed += not okay
        note = f' (not the same as Windows 98 SE: {line})' if line in GAPS else ''
        print(f"{'ok  ' if okay else 'FAIL'} {GAPS.get(line, line) or '(no line)'}{note}")
        if not okay:
            print(f'     Neo98: {have}')
    return failed


def main():
    pristine = win98_c.use_pristine()
    out = neo98.output_directory('windows-entries-win16')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    first = run(binary, out, pristine, 'windows_entries_win16_fixture.asm', 'ENTRY16.EXE',
                ('KERNEL', 'USER', 'SHELL', 'KEYBOARD'), 'W16ENTRY.TXT')
    second = run(binary, out, pristine, 'windows_entries2_win16_fixture.asm', 'ENTRY16B.EXE',
                 ('KERNEL', 'USER', 'COMMCTRL'), 'W16ENTR2.TXT')
    expected = EXPECTED.strip().splitlines(), EXPECTED2.strip().splitlines()
    failed = compare(expected[0], first) + compare(expected[1], second)
    total = len(expected[0]) + len(expected[1])
    if failed:
        print(f'win16 entries: {failed} of {total} lines differ; logs in {out}')
        return 1
    print(f'win16 entries: all {total} lines as Windows 98 SE answers them ({len(GAPS)} of them the known gaps)')
    return 0


if __name__ == '__main__':
    sys.exit(main())
