#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The hook types of SetWindowsHookEx, FormatMessage with a line width and
list boxes of a count only, as Windows 98 SE answers them.

tools/hook_types_fixture.c writes one line per measurement; EXPECTED is the
same program in Windows 98 SE under QEMU (tools/windows_entries_win16_fixture.asm
started it there, the lines came over COM1).

- SetWindowsHookExA sets every type from -1 to 12 for a thread but the two
  journal types and WH_SYSMSGFILTER, which are for all threads only; a
  refusal leaves the last error alone (Neo98 set 120 and 1426 and refused
  WH_SYSMSGFILTER, WH_HARDWARE, WH_DEBUG, WH_SHELL, WH_FOREGROUNDIDLE and
  WH_CALLWNDPROCRET).
- WH_CALLWNDPROC and WH_CALLWNDPROCRET are the hooks of the sending thread:
  wParam 0 for a window of the thread, 1 for one of another thread, whose
  own hooks see nothing; the return hook gets the answer and cannot change
  it; a dispatched message and CallWindowProc pass neither. Windows Media
  Player's control names its property frame from the return hook's
  WM_INITDIALOG. (Neo98 called the receiving thread's hook with wParam 1.)
- WH_SHELL: HSHELL_WINDOWCREATED and HSHELL_WINDOWACTIVATED when a window of
  the taskbar's kind shows, HSHELL_REDRAW for its caption,
  HSHELL_WINDOWDESTROYED when it hides; a tool window only activates, with no
  window; an owned window says nothing.
- FormatMessage with a width from 1 to 254 ends a line at the first space at
  or past the width; with any width CR LF and a lone CR of the text are
  spaces and a lone LF a line break; flag bits it does not know change
  nothing (Neo98 stopped the run for both).
- LB_SETCOUNT sets the count of a list its owner draws without strings,
  LBS_NODATA or not, and LB_RESETCONTENT answers TRUE (Neo98 stopped the run
  at the creation of an LBS_NODATA list and answered 0).

The journal lines record2, record.thread and the call order of
playback.mouse come from a second run in Windows 98 SE; playback.thread is
the first run's, with the order of its five calls as playback.calls measured
it (g0 g0 s0 g1 s1): in the second run the reading thread had ended before
the hook was set, a race of the fixture that it now waits out.

The item data of the "y" inserted into the list of a count only is the
address of that text in the program, which the fixture now writes as "y";
the measured program wrote the number (4212382).

- WH_KEYBOARD and WH_MOUSE hear the input of the devices (keybd_event,
  mouse_event, SendInput) and no key or mouse message posted to a window,
  whether the thread itself, a second thread or another process posted it
  (Neo98 called both for every posted one). The input lines come from a
  third run in Windows 98 SE, with the property sheet of
  tools/sheet_default_fixture.c in the same boot.
- The journal hooks: a record hook hears every input event in the thread
  that set it, when that thread reads its messages (also while another
  thread reads the input); a playback hook plays instead of the devices,
  asked in its own thread, one HC_GETNEXT more for the first event and
  before a mouse move; a click and an extended key, recorded and played.

Not the same in Neo98 (docs/HOOK-TYPES.md): GAPS holds what Neo98 answers
there, so that a change shows.

    build/analysis-venv/bin/python tools/test_hook_types_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
        _sys.exit(77)

import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import win98_c  # noqa: E402

EXPECTED = r'''
types -2=0/0 -1=made/0 0=0/0 1=0/0 2=made/0 3=made/0 4=made/0 5=made/0 6=0/0 7=made/0 8=made/0 9=made/0 10=made/0 11=made/0 12=made/0 13=0/0 14=0/0 15=0/0
global 0=made/0 1=made/0 100=0/0 record-thread=0/0 12=made/0
ret.hooks=made,made
ret.send= cwp(0,0,401,1,11) proc(401,1,11) ret(0,0,401,1,11,33) answer=33
ret.rewrite= cwp(0,0,401,2,22) proc(401,2,22) ret(0,0,401,2,22,33) answer=33
ret.post= proc(402,3,33) dispatch=33
ret.callwindowproc= proc(403,5,55) call=33
ret.thread= proc(404,4,44) sent=33
ret.senderhooks= scwp(0,1,404) proc(404,4,44) sret(0,1,404,33) sent=33
ret.create=81,83,1,5,3,210
ret.dialog= initdialog(#32770,1) caption="Renamed by the hook" result=7
shell.hook=made/0
shell.overlapped= 1:own:0@show 4:own:0@show 6:own:0@text 2:own:0@hide
shell.visible= 1:other:0@create 4:other:0@create 6:own:0@text 2:own:0@hide
shell.tool= 4:0:0@show
shell.popup= 1:own:0@show 4:own:0@show 6:own:0@text 2:own:0@hide
shell.owned=
shell.global=made/0
shell.globalhook= 1:own:0@show 4:own:0@show 6:own:0@text 2:own:0@hide
record.foreground=1,focus=1
record.hook=made/0
record.events= 200:0 100:647c:1:t:0 101:647c:1:t:0 |keys 200:0 |mouse |posted
playback.foreground=1,focus=1
playback.hook=made/0
playback.calls= g0 g0 s0 g1 s1 g2 s2 g3 s3
playback.keys= 100:41:10001 102:61:10001 101:41:c0010001 100:42:10001 102:62:10001 101:42:c0010001
playback.text="ab",played=4
record2.hook=made/0
record2.events= 200:0,0:0 |set 201:0,0:button 202:0,0:button 200:0,0:0 |click 100:4d27:8001:0 101:4d27:8001:0 |right,clicked=1
record.thread=waiting:0,after:4,threads=mmmm,events= 200:0,0:0 100:647c:1:0 101:647c:1:0 200:0,0:0
playback.thread=waiting:0,after:5,played=2,threads=mmmmm,text="c",calls= g0 g0 s0 g1 s1
playback.mouse=played:3,clicked:1,cursor:0,0,calls=8: g0 g0 g0 s0 g1 s1 g2 s2
input.hooks=made,made,foreground=1
input.posted= w100 w101 w201 w202 wa0
input.peek= |peek w100 w201
input.thread= w100 w101 w201 w202 wa0
input.process= w100 w101 w201 w202 wa0
input.keys= k0:7c w100 k0:7c w101
input.mouse= m0:200:f |move m0:201:f w201 m0:202:f w202
input.sendinput=3, k0:7c w100 k0:7c w101 m0:200:f
spi 2000=1/15000/0 2001=1/43981/0 2002=1/0/0 2003=1/43981/0 2004=1/3/0 2005=1/43981/0
spi.set=1/0,2500,back=15000
format.0.10=83:"The quick brown\r\nfox jumps over\r\nthe lazy dog\r\nand runs away\r\ninto the deep\r\nforest"
format.0.20=81:"The quick brown fox jumps\r\nover the lazy dog and\r\nruns away into the deep\r\nforest"
format.0.1=93:"The\r\nquick\r\nbrown\r\nfox\r\njumps\r\nover\r\nthe\r\nlazy\r\ndog\r\nand\r\nruns\r\naway\r\ninto\r\nthe\r\ndeep\r\nforest"
format.0.255=78:"The quick brown fox jumps over the lazy dog and runs away into the deep forest"
format.0.0=78:"The quick brown fox jumps over the lazy dog and runs away into the deep forest"
format.1.10=59:"Short words:\r\na bb ccc dddd\r\neeeee ffffff\r\nggggggg hhhhhhhh"
format.1.20=58:"Short words: a bb ccc\r\ndddd eeeee ffffff ggggggg\r\nhhhhhhhh"
format.1.1=65:"Short\r\nwords:\r\na\r\nbb\r\nccc\r\ndddd\r\neeeee\r\nffffff\r\nggggggg\r\nhhhhhhhh"
format.1.255=56:"Short words: a bb ccc dddd eeeee ffffff ggggggg hhhhhhhh"
format.1.0=56:"Short words: a bb ccc dddd eeeee ffffff ggggggg hhhhhhhh"
format.2.10=55:"Averyveryverylongwordwithoutanyspaceinit\r\nand then some"
format.2.20=55:"Averyveryverylongwordwithoutanyspaceinit\r\nand then some"
format.2.1=57:"Averyveryverylongwordwithoutanyspaceinit\r\nand\r\nthen\r\nsome"
format.2.255=54:"Averyveryverylongwordwithoutanyspaceinit and then some"
format.2.0=54:"Averyveryverylongwordwithoutanyspaceinit and then some"
format.3.10=55:"Line one\r\nLine two\r\r\nwith    many\r\n  spaces  \r\nand	tabs"
format.3.20=54:"Line one\r\nLine two\r\r\nwith    many   spaces\r\n  and	tabs"
format.3.1=61:"Line\r\none\r\nLine\r\ntwo\r\r\nwith\r\n \r\n many\r\n \r\nspaces\r\n \r\nand	tabs"
format.3.255=53:"Line one\r\nLine two\r\r\nwith    many   spaces   and	tabs"
format.3.0=53:"Line one\r\nLine two\r\r\nwith    many   spaces   and	tabs"
format.4.10=21:"Trailing space\r\nhere "
format.4.20=20:"Trailing space here "
format.4.1=23:"Trailing\r\nspace\r\nhere\r\n"
format.4.255=20:"Trailing space here "
format.4.0=20:"Trailing space here "
format.5.10=41:"One two three\r\nfour five six\r\nseven eight"
format.5.20=41:"One two three four five\r\nsix\r\nseven eight"
format.5.1=46:"One\r\ntwo\r\nthree\r\nfour\r\nfive\r\nsix\r\nseven\r\neight"
format.5.255=40:"One two three four five six\r\nseven eight"
format.5.0=42:"One\r\ntwo three four five six\r\nseven\r\neight"
format.6.10=13:"a  b  c\r\n\r\nd "
format.6.20=13:"a  b  c\r\n\r\nd "
format.6.1=16:"a\r\n b\r\n c\r\n\r\nd\r\n"
format.6.255=13:"a  b  c\r\n\r\nd "
format.6.0=15:"a\r\n\r\nb  c\r\n\r\nd "
format.system2.12=45:"The system cannot\r\nfind the file\r\nspecified. "
format.flags 4000=3/0/"abc" 8000=3/0/"abc" 10000=3/0/"abc" 40000=3/0/"abc"
nodata.create=made/0,style=50002010,measured=1,setcount=0,count=100,add=100,insert=2,count=102,delete=101,count=101,textlen=4,text=4,0,data=0,setdata=1,data=77,select=50,cur=50,find=100,drawn=0/0,1/y,2/0,3/77,4/0,5/0,6/0
nodata.reset=1,count=0
nodata.strings=made/0,setcount=-1,add=0,count=1
nodata.ownerdraw=made/0,style=50000010,setcount=0,count=5,add=5,count=6,data=0,measured=1
nodata.plain=made/0,style=50000000,setcount=-1,count=0,add=0,count=1,data=0,measured=0,reset=1,count=0
nodata.alone=made/0,style=50002000,setcount=-1,count=0,add=0,count=1,data=0,measured=0
nodata.sorted=made/0,style=50002012,setcount=0,count=5,add=2,count=6,data=0,measured=1
nodata.variable=made/0,style=50002020,setcount=0,count=5,add=5,count=6,data=0,measured=6
nodata.multiple=made/0,style=50002810,setcount=0,count=5,add=5,count=6,data=0,measured=1,selrange=0,selcount=3
'''

# What Neo98 answers where it is not Windows 98 SE yet.
GAPS = {
    # Neo98 also records the move USER makes at the pointer when the second
    # thread's window appears elsewhere on the screen (User::
    # TakePointerMoveRequest); Windows 98 records only the one after.
    'record.thread': 'record.thread=waiting:0,after:5,threads=mmmmm,events= 200:0,0:0 200:0,0:0 '
                     '100:647c:1:0 101:647c:1:0 200:0,0:0',
}


def key(line):
    """The name of a line: what stands before its first space or "="."""
    return re.match(r'[^ =]*', line)[0]


def main():
    pristine = win98_c.use_pristine()
    out = neo98.output_directory('hook-types')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = out / 'c'
    subprocess.run([*__import__('test_support').CLONE, f'{pristine}/.', str(drive)], check=True)
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    # Built as for the real Windows under QEMU: no SSE, subsystem 4.0.
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/hook_types_fixture.c'), '-ffreestanding',
                    '-fno-builtin', '-nostartfiles', '-nostdlib', '-Wl,-e,_mainCRTStartup', '-mwindows',
                    '-march=pentium', '-mno-sse', '-mno-mmx', '-Wl,--major-subsystem-version,4',
                    '-lkernel32', '-luser32', '-lgdi32', '-o', str(drive / 'HOOKTYPE.EXE')], check=True)
    # No shell runs here: the fixture need not wait for the desktop.
    (drive / 'HOOKTYPE').mkdir(exist_ok=True)
    (drive / 'HOOKTYPE' / 'NOWAIT').write_bytes(b'')
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='120',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    for name in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(name, None)
    with (out / 'log.txt').open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\HOOKTYPE.EXE', '--quiet',
                        '--system-tree', str(drive), '--drive-c', str(drive), '--registry', str(out / 'c.registry'),
                        '--crash-report-dir', str(out / 'reports')], cwd=out, env=env, stdout=log,
                       stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=240)
    written = win98_c.path('C:\\HOOKTYPE\\RESULT.TXT', drive)
    got = written.read_text(errors='replace').replace('\r', '').splitlines() if written else []
    (out / 'result.txt').write_text('\n'.join(got) + '\n')
    shutil.rmtree(drive, ignore_errors=True)
    expected = [line for line in EXPECTED.strip().splitlines() if line != 'MEASURE_DONE']
    have = {key(line): line for line in got}
    failed = 0
    for line in expected:
        name = key(line)
        if name in GAPS:
            want = GAPS[name]
            okay = want is None and name not in have or have.get(name) == want
            print(f"{'ok  ' if okay else 'FAIL'} {name} (not the same as Windows 98 SE: {line})")
        else:
            okay = have.get(name) == line
            print(f"{'ok  ' if okay else 'FAIL'} {line}")
        if not okay:
            print(f'     Neo98: {have.get(name)}')
            failed += 1
    if failed:
        print(f'hook types: {failed} of {len(expected)} lines differ; log: {out / "log.txt"}')
        return 1
    print(f'hook types: all {len(expected)} lines as Windows 98 SE answers them '
          f'({sum(key(line) in GAPS for line in expected)} of them the known gaps)')
    return 0


if __name__ == '__main__':
    sys.exit(main())
