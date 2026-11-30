#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""What going through Explorer's drag and drop, the clipboard of files,
Magnifier, Dr. Watson and the Start menu found, against Windows 98 SE.

tools/shell_walk_fixture.c, run in the real Windows 98 SE under QEMU (30 November
2026) and here in Neo98 on a copy of
setup's drive C:. EXPECTED holds the lines of the real Windows.

- lock: DCs of a window LockWindowUpdate holds, COMCTL32's drag image over
  it (Explorer's drag image did not show), and which DCs clip the children
  of a WS_CLIPCHILDREN window.
- paste: WM_PASTE without text on the clipboard (files, as Explorer copies
  them, or nothing) in a single-line and a multiline edit.
- drop: WM_DROPFILES posted and sent to a window of the program and of
  another process (Notepad faulted on a file dropped from Explorer).
- access: the accessibility features with their status indicator.
- events: the WinEvents USER raises itself (Magnifier follows the pointer and
  the caret by them).
- start: SM_NETWORK (Explorer's Log Off) and GetWindowRgn's answer.
- vxd, watson: Dr. Watson's VxD and Dr. Watson itself with a program that
  faults.

Lines that depend on the session rather than on Neo98 are compared in part:
WinEvents of windows other than the fixture's (Explorer's taskbar in
Windows), the addresses inside VMM the VxD hands out, the size of Dr.
Watson's log, and the sections run under Explorer only (the Start menu and
Active Desktop; this run has no shell).

    build/analysis-venv/bin/python tools/test_shell_walk_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
        _sys.exit(77)

import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import plain_fixture  # noqa: E402

# The lines of Windows 98 SE (Dr. Watson's box text spans three lines).
EXPECTED = r'''
shwalk.start
lock.clip_cache=2,0,0,200,150;child:00ffffff
lock.clip_window=2,0,0,200,150;child:00ffffff
lock.clip_usestyle=3,0,0,200,150;child:ffffffff
lock.clip_window_usestyle=2,0,0,200,150;child:00ffffff
lock.clip_clipchildren=3,0,0,200,150;child:ffffffff
lock.clip_getdc=3,0,0,200,150;getwindowdc=2,0,0,200,150
lock.lock=1
lock.getdc=clip:1,0,0,0,0;pixel:ffffffff
lock.lockdc=1,clip:2,0,0,200,150;pixel:000000ff,00ffffff
lock.screen=000000ff,00ffffff
lock.image=0,begin:1,enter:1;at50:0000ff00,00ffffff,move:1;at80:00ffffff,0000ff00;screen:0000ff00,leave:1;after:00ffffff
lock.unlock=1,screen:00ffffff,00ffffff,00ffffff
paste.files=hlo,sel:1,1,text:0
paste.files_ctrlv=hlo,sel:1,1,text:0
paste.empty=hlo,sel:1,1,text:1
paste.text=hXYlo,sel:3,3,text:1
paste.nothing=hlo,sel:1,1,text:0
paste.multi_files=hello,sel:1,3,text:0
paste.multi_empty=hlo,sel:1,1,text:1
drop.own_post=1,seen:1,same:0,size:64,count:1,name:C:\WINDOWS\WIN.INI,point:7,9,1
drop.own_send=7,seen:1,same:1,size:40,count:1,name:C:\WINDOWS\WIN.INI,point:7,9,1
drop.other_post=1,after:size:0,flags:8000
drop.other_send=7,after:size:44,flags:0
drop.other_seen=same:0,size:64,count:1,name:C:\WINDOWS\WIN.INI,point:7,9,1
drop.other_seen=same:0,size:64,count:1,name:C:\WINDOWS\SYSTEM.INI,point:7,9,1
access.before=0
access.sticky=1,flags:1fa,accstat:1,after_off:1
access.mouse=1,flags:3a,accstat:1,no_indicator:1,after_off:0
access.filter=1,flags:7a,accstat:1,after_off:0
access.sentry_old=flags:2,effect:1,ms:500
access.sentry=1;beep0:changes:0,took:short;beep40:changes:0,took:short;beepffffffff:changes:0,took:short
events.hook=1
events.cursor=0:
events.mouse_event=1: 800b/0/-9/0
events.create=2: 8004/W/0/0 8000/W/0/0
events.create_child=2: 800e/E/-4/0 8000/E/0/0
events.show=5: 8002/W/0/0 3/W/0/0 8000/x/-4/2 8005/W/-4/0 800a/x/-4/0
events.foreground=0:
events.focus=4: 8005/E/-4/0 8000/E/-8/0 800b/E/-8/0 8002/E/-8/0
events.caret_move=3: 8003/E/-8/0 800b/E/-8/0 8002/E/-8/0
events.typed=4: 8003/E/-8/0 800b/E/-8/0 8002/E/-8/0 800e/E/-4/0
events.focus_parent=3: 8003/E/-8/0 8001/E/-8/0 8005/W/-4/0
events.caret_create=1: 8000/W/-8/0
events.caret_show=1: 8002/W/-8/0
events.caret_pos=1: 800b/W/-8/0
events.caret_destroy=2: 8003/W/-8/0 8001/W/-8/0
events.move=1: 800b/W/0/0
events.text=1: 800c/W/0/0
events.hide=7: 8003/W/0/0 8001/x/-4/2 3/x/0/0 8004/x/-4/0 800a/x/-4/0 8005/x/-4/0 8006/x/-4/1
events.destroy=1: 8001/W/0/0
start.network=2,0;region:3,0,0,30,30
start.menu=1,visible:0,rect:2,114,2,114
desk.before=SysListView32:1;bk:ffffffff,textbk:00808000,text:00ffffff,ex:00000c10,style:56002a40,region:0;
desk.create=00000000,get:00000000,components:1,active:0,set:00000000,apply:00000000
desk.on=SysListView32:1;bk:00808000,textbk:00808000,text:00ffffff,ex:00000e10,style:56002a40,region:3;Internet Explorer_Server:1;
desk.off=00000000
desk.after=SysListView32:1;bk:ffffffff,textbk:00808000,text:00ffffff,ex:00000c10,style:56002a40,region:0;
vxd.resource=1,size:11177,open:1,error:87
vxd.register=1,got:0,out:c2800000,c0011360,in:014775eb,014779dd,014779c2
vxd.list=c003f490 0001040a 60070a04 204d4d56 20202020 00000000 c0002788 c0002f30 c0002f30 00000000 003b03b8 00000000 c0010c68 000001be c00134d8 c14c2778 00000050 52737631 52737632 52737633 
vxd.ddb=1,got:0,c14cb240,bytes:b0a84bc10178274cc1000070604ac158564c440300000070b24cc100000000000000000100000000000000000000000050274cc1780000000100000000000000d0b04cc1700100001100000000000000
vxd.read=1,got:0,ffffffff,fc9ce4a1
vxd.fault=1,child:fffe9a61,fffd2bf1
vxd.record+00=000000a8 0000000e 00000000 0001001f 00000000 00000000 00000000 00000000 
vxd.record+20=00000000 00000000 0000037f 00000000 00000000 00000000 00000000 00000000 
vxd.record+40=00001f80 00000000 00000000 00000000 00000000 00000000 00000000 00000000 
vxd.record+60=00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000 
vxd.record+80=00000000 00000000 00000000 00000000 00000000 00000008 00000000 00000e07 
vxd.record+a0=0000016f 0000016f 00650000 55555555 22222222 44444444 33333333 11111111 
vxd.record+c0=0063ff78 00401d77 00000167 00010246 0063f744 0000016f fffe9a61 fffd2bf1 
vxd.record+e0=00000e07 8171952c 0063f64c 
vxd.release=1
vxd.child=258,exit:00000103
watson.start=1,running:258
watson.window=Watson|Watson|visible:0
watson.child=258
watson.window=#32770|SHWALK.EXE -fault|visible:1|Button:1:&Close|Button:16:&Details...|Static:3:This program has performed an illegal operation and will be shut down.

If the problem persists, contact the program vendor.|Static:17:
watson.window=Watson|Watson|visible:0
watson.close0=SHWALK.EXE -fault,doctor:1,child:0
watson.close1=Welcome to Windows 98,doctor:0,child:0
watson.child_end=258
watson.file=FRAME.HTM,375
watson.file=WATSON00.WLG,259487
watson.window=Watson|Watson|visible:0
MEASURE_DONE
'''
# What Neo98 still answers otherwise (docs/KNOWN-GAPS.md).
KNOWN = {
    # Measured at 8 bits per pixel, where COMCTL32 draws the drag image's
    # colours as they are; Neo98 runs this at 32, where COMCTL32 mixes the
    # image with a new bitmap, black in Neo98 and old memory in Windows
    # (docs/DRAG-AND-DROP.md).
    'lock.image=0,begin:1,enter:1;at50:0000ff00,00ffffff,move:1;at80:00ffffff,0000ff00;screen:0000ff00,leave:1;after:00ffffff':
        'lock.image=0,begin:1,enter:1;at50:00007f00,00ffffff,move:1;at80:00ffffff,0000b000;screen:0000b000,leave:1;after:00ffffff',
    # ACCSTAT.EXE starts and ends as in Windows. In this run of Windows it had
    # only just started when StickyKeys went off, and was still there three
    # seconds after that and after MouseKeys lost its indicator; on the real
    # clock (tools/enable_vxd_fixture.c, tools/test_enable_vxd_host.py) it
    # was gone within three seconds both times, as in Neo98.
    'access.sticky=1,flags:1fa,accstat:1,after_off:1':
        'access.sticky=1,flags:1fa,accstat:1,after_off:0',
    'access.mouse=1,flags:3a,accstat:1,no_indicator:1,after_off:0':
        'access.mouse=1,flags:3a,accstat:1,no_indicator:0,after_off:0',
    'events.create_child=2: 800e/E/-4/0 8000/E/0/0':
        'events.create_child=0:',
    'events.caret_move=3: 8003/E/-8/0 800b/E/-8/0 8002/E/-8/0':
        'events.caret_move=1: 800b/E/-8/0',
    'vxd.ddb=1,got:0,c14cb240,bytes:b0a84bc10178274cc1000070604ac158564c440300000070b24cc100000000000000000100000000000000000000000050274cc1780000000100000000000000d0b04cc1700100001100000000000000':
        'vxd.ddb=1,got:0,00000000',
    'vxd.record+00=000000a8 0000000e 00000000 0001001f 00000000 00000000 00000000 00000000 ':
        'vxd.record+00=000000a8 0000000e 00000000 00010007 00000000 00000000 00000000 00000000 ',
}
# Lines this run cannot compare: the shell's own windows are not there, and
# the VMM of Windows 98 has addresses Neo98 has none of.
SKIPPED = ('start.menu=', 'desk.', 'vxd.list=', 'vxd.child=', 'watson.close1=', 'watson.child_end=')


def normal(line: str) -> str:
    """The part of a line that does not depend on the session."""
    if line.startswith('events.'):
        # Events of other windows (Explorer's taskbar) come and go with the
        # shell; the count follows what is left.
        name, _, rest = line.partition('=')
        # The focus that goes nowhere when the only window hides is the
        # focus of the next window there.
        tokens = [t for t in rest.split(':', 1)[1].split() if '/x/' not in t and not t.startswith('8005/0/')] \
            if ':' in rest else []
        return f"{name}={len(tokens)}:" + ''.join(' ' + t for t in tokens)
    if line.startswith('vxd.register='):
        return re.sub(r'out:[0-9a-f]+,[0-9a-f]+,in:.*', 'out:..', line)
    if line.startswith('vxd.read='):
        return re.sub(r',[0-9a-f]{8},[0-9a-f]{8}$', ',...', line)
    if line.startswith('vxd.fault='):
        return re.sub(r'child:.*', 'child:...', line)
    if line.startswith('vxd.record'):
        words = line.split('=')[1].split()
        offset = int(line[len('vxd.record+'):line.index('=')], 16)
        keep = []
        for i, word in enumerate(words):
            at = offset + 4 * i
            # The header and the registers the faulting program set: the
            # rest are selectors, flags, addresses and ids of the session.
            if at in (0x00, 0x04, 0x08) or 0xac <= at <= 0xbc:
                keep.append(f'{at:02x}:{word}')
        return 'vxd.record ' + ' '.join(keep)
    if line.startswith('watson.file=WATSON'):
        return re.sub(r',\d+$', ',size', line)
    return line


def main():
    out = neo98.output_directory('shell-walk')
    out.mkdir(parents=True, exist_ok=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = plain_fixture.drive_for(out)
    (drive / 'MEAS').mkdir(exist_ok=True)
    plain_fixture.build('shell_walk_fixture.c', drive / 'MEAS' / 'SHWALK.EXE',
                        ('kernel32', 'user32', 'gdi32', 'advapi32', 'comctl32', 'shell32'))
    got, _ = plain_fixture.run(out, binary, drive, 'C:\\MEAS\\SHWALK.EXE', 'C:\\MEAS\\SHWALK.TXT', seconds=300)
    expected = EXPECTED.strip('\n').split('\n')
    neo = [line for line in got if not line.startswith(SKIPPED)]
    win = [line for line in expected if not line.startswith(SKIPPED)]
    # Neo98's Dr. Watson box is still there, hidden, when the fixture asks.
    neo = [line for line in neo if line != 'watson.window=#32770|SHWALK.EXE -fault|visible:0']
    failed = gaps = 0
    for index, line in enumerate(win):
        have = neo[index] if index < len(neo) else None
        okay = have is not None and normal(have) == normal(line)
        known = not okay and KNOWN.get(line) == have
        failed += not okay and not known
        gaps += known
        print(f"{'ok  ' if okay else 'gap ' if known else 'FAIL'} {line}")
        if not okay:
            print(f'     Neo98: {have}')
    if len(neo) > len(win):
        failed += 1
        print('FAIL more lines than Windows wrote:', neo[len(win):])
    print(f'{len(win) - failed - gaps} of {len(win)} lines as Windows 98 SE, {gaps} known gaps, {failed} failed')
    sys.exit(1 if failed else 0)


if __name__ == '__main__':
    main()
