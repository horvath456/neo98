#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The fourth set of entries: what Windows 98 SE answers and Neo98 now does.

tools/windows_entries4_fixture.c (ENT32.EXE) starts
tools/windows_entries4_win16_fixture.asm (ENT16.EXE) and forwards its lines,
lets it drop files on a window of its own, and has System Information export
its report while the 16-bit program runs with two hooks of its task. EXPECTED
is the same pair in Windows 98 SE under QEMU, in two boots on 29 and 30
November 2026 (the second with C:\\ENT16.SKIP16 for System Information alone,
after the first had found no file name field to fill):

- GetCodeInfo of segment 1 and GetExpWinVer of the modules of the system
  (MSISYS.OCX lists a module only when the SEGINFO has a handle; KERNEL is
  4.03), UserSeeUserDo(16), USER's table of hook chains.
- KERNEL's entries of its own components: GlobalMasterHandle, GetTaskQueue,
  SetPriority, PostEvent and WaitEvent, AllocResource, SetResourceHandler
  with LoadResource, DirectResAlloc, SelectorAccessRights, ReplaceInst,
  GetSetKernelDOSProc, GetHeapSpaces, GlobalFreeAll.
- TOOLHELP's local heap walk, stack traces, ClassFirst and ClassNext,
  MemoryRead and MemoryWrite, TimerCount, the task CS:IP entries,
  Local32Info and TerminateApp.
- USER's and KEYBOARD's entries of the Windows 95 and 98 kind, two of the
  additions of Windows 95 to KERNEL, and Notepad started by WinExec: what its
  instance is as a module and a task.
- WM_DROPFILES of the 16-bit program to a 32-bit window of another process
  (a 16-bit DROPFILESTRUCT posted, sent, outside the client area, and a
  32-bit DROPFILES), and QuerySendMessage in the 16-bit window procedure.
- System Information's "16-bit Modules Loaded" and "System Hooks".

The lines of the session (the modules of System Information, the classes,
the local heap's places) are checked for what they must hold, not compared;
the rows of System Information of the modules both name alike are compared.
KNOWN lists where Neo98 is not Windows 98 SE, with the reason. The keyboard
layout is US English, as in the measured Windows.

    build/analysis-venv/bin/python tools/test_windows_entries4_host.py [--no-build]
    build/analysis-venv/bin/python tools/test_windows_entries4_host.py --fixtures FOLDER
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    _missing = [_t for _t in ['nasm', 'i686-w64-mingw32-gcc'] if not _shutil.which(_t)]
    if _missing:  # this test builds its fixtures with them; docs/BUILDING.md
        print('SKIP: needs ' + ', '.join(_missing))
        _sys.exit(77)

import os
import re
import shutil
import struct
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
win16.start=1
win16.end=1
codeinfo KERNEL=4:1fc,d1fa,c146,d1fa,h1,4,ver=403
codeinfo USER=5:1d6,182a,4146,182c,h1,5,ver=400
codeinfo GDI=4:27a,b043,4146,b043,h1,4,ver=400
codeinfo KEYBOARD=4:4c,71,5556,71,h1,4,ver=400
codeinfo SYSTEM=4:28,32b,4546,32b,h1,4,ver=400
codeinfo SHELL=4:9e,74c,5556,74c,h1,4,ver=400
codeinfo ENT16=4:11,1c00,4556,1c00,h1,4,ver=30a
seeuser16=1,offset=1,userds=1
chains= 10:1
master=1,1:000000003e0280000000e00000000002
taskqueue=ffff,ffff
priority= 1:1 -2:ffff -100:ffe0 0:ffe0 100:f -15:0
postevent=1,wait=0
allocres=1:32,1:128,0
reshandler=1,calls=1,load=1:32,back=1
directres=1:128,0
access=12,1a,set=0,10
replaceinst=5a5a
dosproc=1,open=1,calls=1,back=1
heapspaces.own=c78e/c7cf
localinfo=1,items=7
local 3824,3824,8,1,0,0,0,382c
local 3830,3830,2c,1,0,0,0,385c
local 3860,3860,c,1,0,0,0,386c
local 3870,3870,84,1,0,0,0,38f4
local 3872,38fa,1a,4,1,0,0,3914
local 0,3918,23c,2,0,ff,0,3b54
locals=6
localinfo.user=1
stfirst=0
frame ss1,bp+0,cs1,ip=160f,seg=1,flags=0,module1,task1
frame ss1,bp+8,cs1,ip=15e7,seg=1,flags=0,module1,task1
frames=2
classes=14,own=0: ToolTips #32771 Message #32769 MDIClient ComboBox ComboLBox ScrollBar ListBox Edit #32770 Static Button #32768
memory=4:50524f42,limit=16,zero=0,write=2:a55a
timer=1,tick=1,vm=1,vmset=1
taskcsip=0,set=0,switch=0
local32info=0
qsm.outside=0,5555
lockinput=1,1
setsystemmenu=1,same=0
keybd_event=keydown 1,char 1
mouse_event=x1,y1
monitors=1,calls=1,data=5678,handle=1,rect=0,0,640,480
copycursor=1,differs=1
menuinfo=1,1:1c000000080000000000000000000000000000000000000021436587
trackmouseevent=1:e,0,0,0,0,0
cursoricon=1
iconid=1,handler=1,destroy=1
internalpos=0:21845,0,0,0
setinternalpos=0:20,20,320,220
childscroll=6b6b,6c6c
cdsex=0
input=0,1,0
winevent=1,1
windowmodule=12:C:\ENT16.EXE
cursorinfo=1,flags=0,0,same=0
guithreadinfo=1,flags=0,active=1,focus=1
inquire=6:fffefffe040055555555555555555555
toascii=1:61,1:41
kbex=1:62,vk=41,map=1e,none=ffff
oemkeyscan=2001e,2,4001e
kbtype=seg1,4,0,12
inquireex=6:fffefffe040055555555555555555555
kbmisc=7777,2,1
win95=1,bff70000
winexec=1,usage=1,module=1,same=1,file=C:\WINDOWS\NOTEPAD.EXE
winexec.entry=8935:NOTEPAD,1,C:\WINDOWS\NOTEPAD.EXE
winexec.names=0,word=1,ver=400,task=1,inst=0,mod=1,Notepad
winexec.db=1:4e450100000000000000d501308000000000000000000000000000000000000000004c004c00cc01cc01cc010000000000000000000000000000000000000004
winexec.end=0
terminate=1,window=0,usage=0
freeall=ffff,size=0,flags=0
DONE16
drop.start=1,window=1
sent=77
drop32=high,size=128,flags=0,lock=1:0800050006000000433a5c57494e444f57535c4e4f544550
drop32.names=2: 22:C:\WINDOWS\NOTEPAD.EXE 19:C:\NO SUCH FILE.TXT,point=5,6,client=1
drop32=high,size=128,flags=0,lock=1:0800050006000000433a5c57494e444f57535c4e4f544550
drop32.names=2: 22:C:\WINDOWS\NOTEPAD.EXE 19:C:\NO SUCH FILE.TXT,point=5,6,client=1
drop32=high,size=128,flags=0,lock=1:0800fdff04000100433a5c57494e444f57535c4e4f544550
drop32.names=2: 22:C:\WINDOWS\NOTEPAD.EXE 19:C:\NO SUCH FILE.TXT,point=-3,4,client=0
drop32=high,size=128,flags=0,lock=1:1400000007000000080000000000000000000000433a5c57
drop32.names=2: 22:C:\WINDOWS\NOTEPAD.EXE 19:C:\NO SUCH FILE.TXT,point=7,8,client=1
drop.done=1
msinfo.window=1
msinfo.export=1
msinfo.edit=1,button=1
msinfo.report=1
msi16 KERNEL|4.10.1998|Microsoft Corporation|Windows Kernel core component|C:\WINDOWS\SYSTEM\KRNL386.EXE|4.3|Microsoft(R) Windows(R) Operating System
msi16 SYSTEM|4.10.1998|Microsoft Corporation|Windows System Driver core component|C:\WINDOWS\SYSTEM\system.drv|4.0|Microsoft(R) Windows(R) Operating System
msi16 KEYBOARD|4.10.2222|Microsoft Corporation|Windows Keyboard Driver|C:\WINDOWS\SYSTEM\keyboard.drv|4.0|Microsoft(R) Windows(R) Operating System
msi16 MOUSE|9.01.0.000|Microsoft Corporation|Microsoft Pointing Device Driver|C:\WINDOWS\SYSTEM\mouse.drv|4.0|Microsoft® Pointing Device Software
msi16 DISPLAY|4.10.1612|Microsoft Corporation|Cirrus Logic driver|C:\WINDOWS\SYSTEM\cirrus.drv|4.0|Microsoft(R) Windows(TM) Operating System
msi16 DIBENG|4.10.1998|Microsoft Corporation|Windows 98 DIB Engine|C:\WINDOWS\SYSTEM\DIBENG.DLL|4.0|Microsoft(R) Windows(R) Operating System
msi16 SOUND|4.10.1998|Microsoft Corporation|Windows Sound Driver core component|C:\WINDOWS\SYSTEM\mmsound.drv|4.0|Microsoft(R) Windows(R) Operating System
msi16 COMM|4.10.1998|Microsoft Corporation|Windows COMM Driver|C:\WINDOWS\SYSTEM\comm.drv|4.0|Microsoft(R) Windows(R) Operating System
msi16 GDI|4.10.2222|Microsoft Corporation|Windows Graphics Device Interface core component|C:\WINDOWS\SYSTEM\gdi.exe|4.0|Microsoft(R) Windows(R) Operating System
msi16 USER|4.10.2222|Microsoft Corporation|Windows User-interface core component|C:\WINDOWS\SYSTEM\user.exe|4.0|Microsoft(R) Windows(R) Operating System
msi16 DDEML|4.10.1998|Microsoft Corporation|DDE Management library|C:\WINDOWS\SYSTEM\DDEML.DLL|4.0|Microsoft(R) Windows(R) Operating System
msi16 MSPLUS|4.40.500|Microsoft Corporation|Cool stuff for Windows|C:\WINDOWS\SYSTEM\COOL.DLL|4.0|Microsoft(R)  Plus!  for  Windows(R)  
msi16 MSGSRV32|4.10.2222|Microsoft Corporation|Windows 32-bit VxD Message Server|C:\WINDOWS\SYSTEM\MSGSRV32.EXE|4.0|Microsoft(R) Windows(R) Operating System
msi16 MMSYSTEM|4.03.1998|Microsoft Corporation|System APIs for Multimedia|C:\WINDOWS\SYSTEM\mmsystem.dll|4.0|Microsoft Windows
msi16 POWER|4.10.1998|Microsoft Corporation|Advanced Power Management driver|C:\WINDOWS\SYSTEM\power.drv|4.0|Microsoft(R) Windows(R) Operating System
msi16 LZEXPAND|4.00.429|Microsoft Corporation|LZExpand Libraries|C:\WINDOWS\SYSBCKUP\LZEXPAND.DLL|4.0|Microsoft® Windows(TM) Operating System
msi16 VER|4.10.1998|Microsoft Corporation|Version Checking and File Installation Libraries|C:\WINDOWS\SYSBCKUP\VER.DLL|4.0|Microsoft(R) Windows(R) Operating System
msi16 SHELL|4.10.1998|Microsoft Corporation|Windows Shell library|C:\WINDOWS\SYSTEM\SHELL.DLL|4.0|Microsoft(R) Windows(R) Operating System
msi16 COMMCTRL|4.10.1998|Microsoft Corporation|Custom Controls Library|C:\WINDOWS\SYSTEM\COMMCTRL.DLL|4.0|Microsoft(R) Windows(R) Operating System
msi16 COMMDLG|4.00.950|Microsoft Corporation|Common Dialogs libraries|C:\WINDOWS\SYSTEM\COMMDLG.DLL|4.0|Microsoft® Windows® Operating System
msi16 SYSTHUNK|4.10.1998|Microsoft Corporation|Windows System Thunk Library|C:\WINDOWS\SYSTEM\SYSTHUNK.DLL|4.0|Microsoft(R) Windows(R) Operating System
msi16 OLECLI|1.20.000|Microsoft Corporation|Object Linking and Embedding Client Library|C:\WINDOWS\SYSTEM\OLECLI.DLL|4.0|Microsoft Object Linking and Embedding Libraries for Windows
msi16 OLESVR|1.10.000|Microsoft Corporation|Object Linking and Embedding Server Library|C:\WINDOWS\SYSTEM\OLESVR.DLL|4.0|Microsoft Object Linking and Embedding Libraries for Windows
msi16 PIFMGR|4.10.2222|Microsoft Corporation|Program Information File (PIF) Management Services|C:\WINDOWS\SYSTEM\PIFMGR.DLL|4.0|Microsoft(R) Windows(R) Operating System
msi16 ENT16||||C:\ENT16.EXE|3.1|
msi16 TOOLHELP|4.10.1998|Microsoft Corporation|Windows Debug/Tool helper library|C:\WINDOWS\SYSTEM\TOOLHELP.DLL|4.0|Microsoft(R) Windows(R) Operating System
msi16.count=26
msihook.count=0
drop.end=1
drop.hooks=1,1
qsm=1,hwnd=1,msg=405,wp=1234,lp=9abc
drop16.0=1,size=5952,flags=0
drop16.1=0,size=0,flags=0
drop16.2=1,size=0,flags=0
drop16.3=1,size=0,flags=0
DONE16
DONE32
'''

# Where Neo98 is not Windows 98 SE: the line of Windows (normalized) and what
# Neo98 writes there, with the reason.
KNOWN = {
    'dosproc=1,open=1,calls=1,back=1':
        ('dosproc=1,open=1,calls=0,back=1', "KERNEL's file entries do not go through a DOS procedure a program set"),
    'localinfo.user=1': ('localinfo.user=0', "USER is of our side here and has no local heap"),
    'winexec.db=1:4e450100000000000000d501308000000000000000000000000000000000000000004c004c00cc01cc01cc010000000000000000000000000000000000000004':
        ('winexec.db=0:', "the word of a 32-bit program's module is no selector of a module database here"),
    'drop16.0=1,size=5952,flags=0':
        ('drop16.0=1,size=0,flags=0', 'the handle is freed in both; Windows had given it to another block meanwhile'),
    'cursorinfo=1,flags=0,0,same=0':
        ('cursorinfo=1,flags=1,0,same=0', "the pointer shows here; Windows under QEMU had it hidden"),
}

# Lines that describe the session: checked for what they must hold.
SESSION = ('msi16 ', 'msi16.count=', 'msihook ', 'classes=', 'local ', 'locals=', 'localinfo=', 'chains=',
           'seeuser16=', 'box=', 'master=', 'heapspaces.own=')
# The modules whose rows of "16-bit Modules Loaded" are the same as Windows':
# files of the drive that both name alike (Windows loaded VER from SYSBCKUP
# and its display driver is QEMU's).
SAME_MODULES = ('KERNEL', 'USER', 'GDI', 'KEYBOARD', 'SYSTEM', 'MOUSE', 'SOUND', 'COMM', 'MMSYSTEM', 'SHELL',
                'COMMCTRL', 'COMMDLG', 'TOOLHELP', 'ENT16')


def icon_resources():
    """A 16 x 16 icon of two colours: the RT_GROUP_ICON directory and the
    RT_ICON image (a BITMAPINFOHEADER, two colours, the XOR and AND masks)."""
    image = struct.pack('<IiiHHIIiiII', 40, 16, 32, 1, 1, 0, 128, 0, 0, 2, 0)
    image += bytes([0, 0, 0, 0, 255, 255, 255, 0])
    image += bytes([0xf0, 0x0f, 0, 0] * 16) + bytes([0x0f, 0xf0, 0, 0] * 16)
    group = struct.pack('<HHH', 0, 1, 1) + struct.pack('<BBBBHHIH', 16, 16, 2, 0, 1, 1, len(image), 1)
    return [(14, 1, group), (3, 1, image)]


def build_fixtures(out: Path) -> tuple[Path, Path]:
    """ENT32.EXE and ENT16.EXE in out."""
    out.mkdir(parents=True, exist_ok=True)
    program32 = out / 'ENT32.EXE'
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/windows_entries4_fixture.c'), '-ffreestanding',
                    '-fno-builtin', '-nostartfiles', '-nostdlib', '-Wl,-e,_mainCRTStartup', '-mwindows',
                    '-march=pentium', '-mno-sse', '-mno-mmx', '-Wl,--major-subsystem-version,4', '-lkernel32',
                    '-luser32', '-lgdi32', '-lshell32', '-o', str(program32)], check=True)
    program16 = win16_fixture.assemble(ROOT / 'tools/windows_entries4_win16_fixture.asm', out / 'ENT16.EXE', 'ENT16',
                                       neo98.tool_environment(),
                                       modules=('KERNEL', 'USER', 'GDI', 'TOOLHELP', 'KEYBOARD'),
                                       resources=[(10, 1, b'RESOURCE01'), *icon_resources()], stack=0x2000)
    return program32, program16


def normal(line):
    """What of a line is compared: control characters spelled out, the flags
    of a segment in GetCodeInfo (KRNL386 keeps its own bits of a loaded
    segment there; Neo98 answers the file's, docs/KNOWN-GAPS.md) and the
    size of the screen a monitor has."""
    line = ''.join(c if 32 <= ord(c) != 127 else '\\x%02x' % ord(c) for c in line)
    line = re.sub(r'^(codeinfo [^=]+=\d+:[0-9a-f]+,[0-9a-f]+,)[0-9a-f]+,', r'\g<1>*,', line)
    line = re.sub(r'^(monitors=.*,rect=0,0,)\d+,\d+$', r'\g<1>*,*', line)
    # The word of a 32-bit program's module.
    line = re.sub(r'^winexec\.entry=\d+:', 'winexec.entry=*:', line)
    return line


def session_checks(lines):
    """The lines of the session: what Windows answers in any session."""
    get = lambda prefix: [line for line in lines if line.startswith(prefix)]
    modules = [line[6:].split('|') for line in get('msi16 ')]
    names = {m[0].upper() for m in modules if m}
    windows = {line[6:].split('|')[0]: line for line in EXPECTED.strip().splitlines() if line.startswith('msi16 ')}
    rows = {line[6:].split('|')[0]: line for line in get('msi16 ')}
    classes = (get('classes=') or [''])[0]
    m = re.match(r'classes=(\d+),own=(\d+):(.*)', classes)
    class_names = set(m.group(3).split()) if m else set()
    local = get('local ')
    return {
        "System Information lists the 16-bit modules: KERNEL, USER, GDI and the program":
            {'KERNEL', 'USER', 'GDI', 'ENT16'} <= names,
        'each module with its file and the version of Windows it expects':
            bool(modules) and all(len(row) == 7 and '\\' in row[4] and row[5] for row in modules),
        "the module lines count as the report's":
            get('msi16.count=') == [f'msi16.count={len(modules)}'],
        'the rows of the modules both name alike are those of Windows':
            all(rows.get(name) == windows[name] for name in SAME_MODULES),
        "ClassFirst and ClassNext walk USER's classes of the system, not the program's":
            bool(m) and m.group(2) == '0' and {'Button', 'Edit', 'Static', '#32770', 'ComboBox'} <= class_names,
        'LocalFirst and LocalNext walk the heap of the data segment': len(local) >= 3,
    }


def run(binary, out, pristine):
    drive = out / 'c'
    shutil.rmtree(drive, ignore_errors=True)
    subprocess.run([*__import__('test_support').CLONE, f'{pristine}/.', str(drive)], check=True)
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    (drive / 'MEAS').mkdir(exist_ok=True)
    program32, program16 = build_fixtures(out / 'fixtures')
    shutil.copyfile(program32, drive / 'MEAS/ENT32.EXE')
    shutil.copyfile(program16, drive / 'ENT16.EXE')
    # No shell runs here: the program need not wait for the taskbar.
    (drive / 'ENT16.NOWAIT').write_bytes(b'')
    # The keyboard layout of the measured Windows: US English.
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='420', NEO98_KEYMAP='US',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    for name in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(name, None)
    with (out / 'log.txt').open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\MEAS\\ENT32.EXE', '--quiet',
                        '--system-tree', str(drive), '--drive-c', str(drive), '--registry', str(out / 'c.registry'),
                        '--crash-report-dir', str(out / 'reports')], cwd=out, env=env, stdout=log,
                       stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=600)
    written = win98_c.path('C:\\ENT32.TXT', drive)
    got = written.read_bytes().decode('cp1252', errors='replace').replace('\r', '').splitlines() if written else []
    shutil.rmtree(drive, ignore_errors=True)
    return [line.replace('\ufffd', '?') for line in got]


def main():
    if '--fixtures' in sys.argv:
        for program in build_fixtures(Path(sys.argv[sys.argv.index('--fixtures') + 1])):
            print(program)
        return 0
    pristine = win98_c.use_pristine()
    if win98_c.kernel_version(pristine)[:2] != (4, 10):
        print('SKIP: the lines are measured in Windows 98 SE')
        return 77
    out = neo98.output_directory('windows-entries4')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    got = run(binary, out, pristine)
    expected = EXPECTED.strip().splitlines()
    session = lambda line: line.startswith(SESSION)
    want = [line for line in expected if not session(line)]
    have = [line for line in got if not session(line)]
    failed = 0
    for index, line in enumerate(want):
        mine = have[index] if index < len(have) else None
        target = normal(line)
        reason = KNOWN.get(target)
        okay = mine is not None and (normal(mine) == (reason[0] if reason else target))
        failed += not okay
        note = f' (not the same as Windows 98 SE: {reason[1]})' if reason else ''
        print(f"{'ok  ' if okay else 'FAIL'} {target[:150]}{note}")
        if not okay:
            print(f'     Neo98: {mine}')
    if len(have) != len(want):
        print(f'FAIL Neo98 wrote {len(have)} lines of the kind compared, Windows {len(want)}')
        for line in have[len(want):]:
            print(f'     Neo98: {line}')
        failed += 1
    for name, yes in session_checks(got).items():
        print(f"{'ok  ' if yes else 'FAIL'} {name}")
        failed += not yes
    windows = {line[6:].split('|')[0]: line for line in expected if line.startswith('msi16 ')}
    for line in got:
        name = line[6:].split('|')[0] if line.startswith('msi16 ') else None
        if name in SAME_MODULES and windows.get(name) != line:
            print(f'     Windows: {windows.get(name)}\n     Neo98:   {line}')
    listed = {line[6:].split('|')[0] for line in got if line.startswith('msi16 ')}
    for name in SAME_MODULES:
        if name not in listed:
            print(f'     Neo98 does not list {name}')
    if failed:
        print(f'windows entries 4: {failed} checks fail; log: {out / "log.txt"}')
        return 1
    print(f'windows entries 4: all {len(want)} lines as Windows 98 SE answers them ({len(KNOWN)} of them known '
          f'gaps) and {len(session_checks(got))} checks of the session')
    return 0


if __name__ == '__main__':
    sys.exit(main())
