#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The entries of the 16-bit MMSYSTEM beside the wave output: what Windows 98
SE answers and Neo98 does.

tools/mmsystem_win16_fixture.asm writes one line per measurement; EXPECTED
is the same program in Windows 98 SE under QEMU (30 November 2026, three
boots; the program as it is now ran to the last line before the file opened
through its own IO procedure, where Windows stopped twice). Before, each
entry stopped the run ("Win16 MMSYSTEM ordinal 604 is not ported yet"): the
timer (601 to 606), the aux devices, the rest of the wave output, mmio (1215
to 1222, 1225, 1226), MIDI output and input, the joystick, the mixer, MCI and
the driver calls.

QEMU has no sound card and Windows there no joystick driver; Neo98 has a
wave device, a synthesizer, a mixer and the joystick driver of the host.
MACHINE has the lines where that is all that differs; the lines of an open
device (EXTRA) come only from Neo98 and are checked for what its 32-bit side
answers. GAPS lists where Neo98 is not Windows 98 SE, with the reason.

    build/analysis-venv/bin/python tools/test_mmsystem_win16_host.py [--no-build]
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
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import win16_measured_lines as lines  # noqa: E402
import win98_c  # noqa: E402

EXPECTED = r'''
aux devs=0
auxcaps 0=2
auxcaps ffff=2
auxcaps size0=0
auxcaps null=2
auxvol get=2
auxvol getnull=2
auxvol set=2
auxmsg 800=11
auxmsg ffff=11
wtext 0=0:MMSYSTEM000 The specified command was carried out.
wtext 1=0:MMSYSTEM001 Undefined external error.
wtext 2=0:MMSYSTEM002 A device ID has been used that is out of range for your system.
wtext 3=0:MMSYSTEM003 The driver was not enabled.
wtext 5=0:MMSYSTEM005 The specified device handle is invalid.
wtext 6=0:MMSYSTEM006 There is no driver installed on your system.
wtext 8=0:MMSYSTEM008 This function is not supported. Use the Capabilities function to determine what this driver supports.
wtext 9=0:MMSYSTEM009 An error number was specified that is not defined in the system.
wtext 10=0:MMSYSTEM010 An invalid flag was passed to a system function.
wtext 11=0:MMSYSTEM011 An invalid parameter was passed to a system function.
wtext 12=0:MMSYSTEM012 Handle being used simultaneously on another thread (eg callback).
wtext 20=0:MMSYSTEM020 The driver did not generate a valid OPEN callback.
wtext 21=9:
wtext 31=9:
wtext 32=0:MMSYSTEM032 The specified format cannot be translated or supported. Use the Capabilities function to view supported formats
wtext 33=0:MMSYSTEM033 Media data is still playing. Reset the device, or wait until the data is finished playing.
wtext 34=0:MMSYSTEM034 The wave header was not prepared. Use the Prepare function to prepare the header, and then try again.
wtext 35=0:MMSYSTEM035 Cannot open the device without using the WAVE_ALLOWSYNC flag. Use the flag, and then try again.
wtext 36=9:
wtext 64=9:
wtext 99=9:
wtext cut=0:MMSYSTEM0
wtext one=0,7800
wtext zero=0,7878
wtext null=0
wave devs=0
wvol bad=2
wvol 0=2
wpitch get 0=5,55555555
wpitch set 0=5
wrate get 0=5,55555555
wrate set 0=5
wbreak 0=5
wid 0=5,5555
wid 0 null=5
wpitch get 1234=5,55555555
wpitch set 1234=5
wrate get 1234=5,55555555
wrate set 1234=5
wbreak 1234=5
wid 1234=5,5555
wid 1234 null=5
fourcc wave=65766177
fourcc upper=45564157
fourcc ab=20206261
fourcc long=64636261
fourcc empty=20202020
fourcc high=20420041
open=1
getinfo=0
info flags=11002,size=8192,next=0,read=0,write=8192,sel=1,buf=0,disk=0,fcc=20534f44,proc=1,err=0,task=0,h=1,info=2f1,0,0
ck=0,id=46464952,size=0,type=54534554,offset=8,flags=10000000
ck=0,id=61746164,size=0,type=0,offset=20,flags=10000000
write=10
getinfo=0
info flags=10011002,size=8192,next=30,read=30,write=8192,sel=1,buf=0,disk=0,fcc=20534f44,proc=1,err=0,task=0,h=1,info=2f1,0,0
setinfo=0
ck=0,id=61746164,size=16,type=0,offset=20,flags=10000000
ck=0,id=46464952,size=28,type=54534554,offset=8,flags=10000000
flush=0
seekcur=36
seek20=20
getinfo=0
info flags=11002,size=8192,next=20,read=36,write=8192,sel=1,buf=0,disk=36,fcc=20534f44,proc=1,err=0,task=0,h=1,info=2f1,0,0
buffer=0123456789ABCDEF
setinfo4=0
seekcur=24
read=4:4567
seekend=36
getinfo=0
info flags=11002,size=8192,next=36,read=36,write=8192,sel=1,buf=0,disk=36,fcc=20534f44,proc=1,err=0,task=0,h=1,info=2f1,0,0
advancew=0
info flags=11002,size=8192,next=0,read=0,write=8192,sel=1,buf=36,disk=36,fcc=20534f44,proc=1,err=0,task=0,h=1,info=2f1,0,0
setbuffer none=0
getinfo=0
info flags=1002,size=0,next=0,read=0,write=0,sel=0,buf=36,disk=36,fcc=20534f44,proc=1,err=0,task=0,h=1,info=2f1,0,0
advance none=266
setbuffer 1024=0
getinfo=0
info flags=11002,size=1024,next=0,read=0,write=1024,sel=1,buf=36,disk=36,fcc=20534f44,proc=1,err=0,task=0,h=1,info=2f1,0,0
setbuffer own=0
getinfo=0
info flags=1002,size=512,next=0,read=0,write=512,sel=1,buf=36,disk=36,fcc=20534f44,proc=1,err=0,task=0,h=1,info=2f1,0,0
own buffer=1
setbuffer 64k=0
flush empty=0
send user=0
send seek=0
close=0
setinfo closed=5
flush closed=5
file=36:524946461c00000054455354646174611000000030313233343536373839414243444546
rename=0
exist new=1
exist old=0
rename none=2
open none=0,err=257
midiout devs=0
midicaps 99=2
midicaps size0=0
midicaps null=2
mtext 0=0:MMSYSTEM000 The specified command was carried out.
mintext 0=0:MMSYSTEM000 The specified command was carried out.
mtext 1=0:MMSYSTEM001 Undefined external error.
mintext 1=0:MMSYSTEM001 Undefined external error.
mtext 2=0:MMSYSTEM002 A device ID has been used that is out of range for your system.
mintext 2=0:MMSYSTEM002 A device ID has been used that is out of range for your system.
mtext 5=0:MMSYSTEM005 The specified device handle is invalid.
mintext 5=0:MMSYSTEM005 The specified device handle is invalid.
mtext 11=0:MMSYSTEM011 An invalid parameter was passed to a system function.
mintext 11=0:MMSYSTEM011 An invalid parameter was passed to a system function.
mtext 20=0:MMSYSTEM020 The driver did not generate a valid OPEN callback.
mintext 20=0:MMSYSTEM020 The driver did not generate a valid OPEN callback.
mtext 21=9:
mintext 21=9:
mtext 32=9:
mintext 32=9:
mtext 63=9:
mintext 63=9:
mtext 64=0:MMSYSTEM064 The MIDI header was not prepared. Use the Prepare function to prepare the header, and then try again.
mintext 64=0:MMSYSTEM064 The MIDI header was not prepared. Use the Prepare function to prepare the header, and then try again.
mtext 65=0:MMSYSTEM065 Media data is still playing. Reset the device, or wait until the data is finished playing.
mintext 65=0:MMSYSTEM065 Media data is still playing. Reset the device, or wait until the data is finished playing.
mtext 66=0:MMSYSTEM066 There are no instruments defined for MIDI mapper. Use the MIDI tab in 'Multimedia Properties' to set up instrum
mintext 66=0:MMSYSTEM066 There are no instruments defined for MIDI mapper. Use the MIDI tab in 'Multimedia Properties' to set up instrum
mtext 67=0:MMSYSTEM067 The port is transmitting data to the device. Wait until the data has been transmitted, and then try again.
mintext 67=0:MMSYSTEM067 The port is transmitting data to the device. Wait until the data has been transmitted, and then try again.
mtext 68=9:
mintext 68=9:
mtext 69=0:MMSYSTEM069 The MIDI Instrument Description File (.IDF) is invalid. For more information, contact the file's manufacturer.
mintext 69=0:MMSYSTEM069 The MIDI Instrument Description File (.IDF) is invalid. For more information, contact the file's manufacturer.
mtext 70=0:MMSYSTEM070 A MIDI call was made which is invalid with the current open mode. Reopen the device with the correct mode.
mintext 70=0:MMSYSTEM070 A MIDI call was made which is invalid with the current open mode. Reopen the device with the correct mode.
mtext 71=0:MMSYSTEM071 Driver condition - do not callback this input event
mintext 71=0:MMSYSTEM071 Driver condition - do not callback this input event
mtext 72=9:
mintext 72=9:
mtext 99=9:
mintext 99=9:
midiopen 99=2,0
midiopen kind7=11
midiopen null=2
midiclose 0=5
midishort 0=5
midireset 0=5
midiprepare 0=5
midiunprepare 0=5
midilong 0=5
midigetvol 0=2
midisetvol 0=2
midicache 0=5
midicachedrum 0=5
midiid 0=5
midimsg 0=5
midiclose 1234=5
midishort 1234=5
midireset 1234=5
midiprepare 1234=5
midiunprepare 1234=0
midilong 1234=64
midigetvol 1234=2
midisetvol 1234=2
midicache 1234=5
midicachedrum 1234=5
midiid 1234=5
midimsg 1234=5
streamopen 99=2,0
streamclose 0=5
streampos 0=5
streamout 0=5
streampause 0=5
streamrestart 0=5
streamstop 0=5
streamprop 0=5
midiin devs=0
midiincaps 0=2
midiincaps size0=0
midiinopen 0=2
midiinclose=5
midiinprepare=5
midiinunprepare=5
midiinadd=5
midiinstart=5
midiinstop=5
midiinreset=5
midiinid=5
midiinmsg=5
joy devs=0
joycaps 0=6,5555
joycaps 99=6
joycaps size0=0
joycaps ffff=6
joypos 0=6
joypos 99=6
joythreshold 0=11
joysetthreshold 0=11
joycapture 0=11
joyrelease 0=11
joyposex 0=6
joyposex small=11
joyconfig=6
mixer devs=0
mixcaps 99=2
mixcaps size0=0
mixopen 99=2,0
mixclose 0=5
mixmsg 0=5
mixline 99=2
mixline small=11
mixid 99=2
mixcontrols 99=11
mixgetdetails 99=11
mixsetdetails 99=11
tcaps 4=0,1,ffff
tcaps 8=0,1,ffff
tcaps 3=129,43690,aaaa
tcaps 0=129,43690,aaaa
tcaps 4=0,43690,aaaa
tsys 8=0,type=1,near=1,last=aaaa
tsys 6=0,type=1,near=1,last=aaaa
tsys 5=129,type=aaaa,near=0,last=aaaa
tsys 0=129,type=aaaa,near=0,last=aaaa
tbegin 0=97
tbegin 1=0
tbegin 10=0
tend 10=0
tend 1=0
tend 1=97
tend 5=0
tbegin 1000=0
tend 1000=0
tbegin 1001=0
tend 1001=0
tbegin 65535=0
tend 0=97
oneshot set=1
oneshot count=1,same=1,msg=0,user=1111,dw=0
oneshot kill=97
periodic set=1
periodic kill=0,many=1,stopped=1,same=1,user=2222
flags2 set=0
flags10 set=0
flags100 set=0
null set=0
beyond set=0
res0 set=1
delayffff set=1
two first=321,step=65
kills=0,0,again=97,zero=6,none=97
mciid waveaudio=0
mciid all=65535
mciid empty=0
mciid nosuch=0
mciid element=0
creator 0=0
creator 1=0
creator ffff=0
getyield 1=0,55555555
getyield null=0
setyield 1=0
execute=0
sysinfo=0:5
open new=0
dev.mciid alias=1
dev.creator=1
dev.getyield=1f2f2d8c,3
dev.setyield=1
dev.getyield=0,0,66
dev.setyield none=1
dev.execute close=1
drvopen nosuch=0
drvclose 0=0
drvsend 0=0
drvmodule 0=0
drvdef load=0
drvdef user=0
debugstr=1234
stackenter=1234,carry=ffff
stackleave=1234,carry=ffff
install=0,0
find=0,0
find dos=1
find none=0
find with=0
'''

MACHINE = {
    'wave devs=0': 'wave devs=1',
    'wvol 0=2': 'wvol 0=0',
    'midiout devs=0': 'midiout devs=1',
    'midicaps null=2': 'midicaps null=0',
    'midiopen null=2': 'midiopen null=11',
    'midigetvol 0=2': 'midigetvol 0=0',
    'midisetvol 0=2': 'midisetvol 0=0',
    'joycaps 0=6,5555': 'joycaps 0=167,5555',
    'joycaps 99=6': 'joycaps 99=167',
    'joycaps ffff=6': 'joycaps ffff=0',
    'joypos 0=6': 'joypos 0=167',
    'joypos 99=6': 'joypos 99=167',
    'joythreshold 0=11': 'joythreshold 0=0',
    'joysetthreshold 0=11': 'joysetthreshold 0=0',
    'joyrelease 0=11': 'joyrelease 0=0',
    'joyposex 0=6': 'joyposex 0=167',
    'joyconfig=6': 'joyconfig=0',
    'mixer devs=0': 'mixer devs=1',
}

EXTRA = {
    # waveOutOpen of device 0 and the handle entries with the open handle.
    'wid 1234 null=5': [
        'dev.wave open=0',
        'wpitch get 1=8,55555555',
        'wpitch set 1=8',
        'wrate get 1=8,55555555',
        'wrate set 1=8',
        'wbreak 1=0',
        'wid 1=0,0',
        'wid 1 null=11',
        'dev.wave getvol=0,ffffffff',
        'dev.wave close=0'],
    # midiOutOpen of device 0 with a callback of the program.
    'midiinmsg=5': [
        'dev.midi open=0,count=1,msg=3c7',
        'dev.midi handle=1,user=7777',
        'dev.midi short=0',
        'dev.midi id=0,0',
        'dev.midi prepare=0,flags=2',
        'dev.midi long=0,flags=3,count=1,msg=3c9,header=0',
        'dev.midi unprepare=0,flags=1',
        'dev.midi getvol=0',
        'dev.midi reset=0',
        'dev.midi msg800=8',
        'dev.midi close=0,count=1,msg=3c8'],
    # The mixer of Neo98.
    'mixsetdetails 99=11': [
        'dev.mixcaps=0,NEO98 Mixer,dest=2',
        'dev.mixopen=0',
        'dev.mixid=0,0',
        'dev.mixline=0,id=0,type=4,channels=2,connections=2,controls=2,Volume Control',
        'dev.mixline target=1,0,1,69,400,NEO98 Mixer',
        'dev.mixcontrols=0,id=1,type=50030001,min=0,max=65535,Volume',
        'dev.mixgetdetails=0,65535',
        'dev.mixsetdetails=0',
        'dev.mixclose=0'],
    # Windows stopped in the mmioOpen of the file of the program's IO
    # procedure; Neo98 opens it, reads and closes it through the procedure.
    'find with=0': [
        'xyz open=1,messages=1,m0003,',
        'xyz read=4:WXYZ,messages=1,m0000,',
        'xyz send=0,messages=0,m0000,',
        'xyz seek=2,messages=0,m0000,',
        'getinfo=0',
        'info flags=0,size=0,next=0,read=0,write=0,sel=0,buf=2,disk=4,fcc=205a5958,proc=1,err=0,task=0,h=1,info=0,0,0',
        'xyz close=0,messages=1,m0004,',
        'remove=ffd1,d245',
        'remove again=2f2dbb',
        'find gone=0',
        'DONE16'],
}

# Neo98's MCI opens no "new" waveaudio element (GAPS), so the lines of the
# open device come only from Windows.
SKIPPED = {
        'dev.creator=1',
        'dev.execute close=1',
        'dev.getyield=0,0,66',
        'dev.getyield=1f2f2d8c,3',
        'dev.mciid alias=1',
        'dev.setyield none=1',
        'dev.setyield=1'}

GAPS = {
    # adwInfo[0] of the DOS IO procedure is the native file handle in Neo98,
    # a DOS one in Windows.
    'info flags=11002,size=8192,next=0,read=0,write=8192,sel=1,buf=0,disk=0,fcc=20534f44,proc=1,err=0,task=0,h=1,info=2f1,0,0': 'info flags=11002,size=8192,next=0,read=0,write=8192,sel=1,buf=0,disk=0,fcc=20534f44,proc=1,err=0,task=0,h=1,info=40000101,0,0',
    'info flags=10011002,size=8192,next=30,read=30,write=8192,sel=1,buf=0,disk=0,fcc=20534f44,proc=1,err=0,task=0,h=1,info=2f1,0,0': 'info flags=10011002,size=8192,next=30,read=30,write=8192,sel=1,buf=0,disk=0,fcc=20534f44,proc=1,err=0,task=0,h=1,info=40000101,0,0',
    'info flags=11002,size=8192,next=20,read=36,write=8192,sel=1,buf=0,disk=36,fcc=20534f44,proc=1,err=0,task=0,h=1,info=2f1,0,0': 'info flags=11002,size=8192,next=20,read=36,write=8192,sel=1,buf=0,disk=36,fcc=20534f44,proc=1,err=0,task=0,h=1,info=40000101,0,0',
    'info flags=11002,size=8192,next=36,read=36,write=8192,sel=1,buf=0,disk=36,fcc=20534f44,proc=1,err=0,task=0,h=1,info=2f1,0,0': 'info flags=11002,size=8192,next=36,read=36,write=8192,sel=1,buf=0,disk=36,fcc=20534f44,proc=1,err=0,task=0,h=1,info=40000101,0,0',
    'info flags=11002,size=8192,next=0,read=0,write=8192,sel=1,buf=36,disk=36,fcc=20534f44,proc=1,err=0,task=0,h=1,info=2f1,0,0': 'info flags=11002,size=8192,next=0,read=0,write=8192,sel=1,buf=36,disk=36,fcc=20534f44,proc=1,err=0,task=0,h=1,info=40000101,0,0',
    'info flags=1002,size=0,next=0,read=0,write=0,sel=0,buf=36,disk=36,fcc=20534f44,proc=1,err=0,task=0,h=1,info=2f1,0,0': 'info flags=1002,size=0,next=0,read=0,write=0,sel=0,buf=36,disk=36,fcc=20534f44,proc=1,err=0,task=0,h=1,info=40000101,0,0',
    'info flags=11002,size=1024,next=0,read=0,write=1024,sel=1,buf=36,disk=36,fcc=20534f44,proc=1,err=0,task=0,h=1,info=2f1,0,0': 'info flags=11002,size=1024,next=0,read=0,write=1024,sel=1,buf=36,disk=36,fcc=20534f44,proc=1,err=0,task=0,h=1,info=40000101,0,0',
    'info flags=1002,size=512,next=0,read=0,write=512,sel=1,buf=36,disk=36,fcc=20534f44,proc=1,err=0,task=0,h=1,info=2f1,0,0': 'info flags=1002,size=512,next=0,read=0,write=512,sel=1,buf=36,disk=36,fcc=20534f44,proc=1,err=0,task=0,h=1,info=40000101,0,0',
    # timeEndPeriod of a period never begun: 0 for 5 ms in Windows (a period
    # of 5 ms another part of that system had begun, presumably), 97 here;
    # VTD's numbers of the timers are not counted like Neo98's; mciExecute
    # of "sysinfo all quantity" without a return buffer fails in Windows (its
    # box, which the measuring boot closed); "open new type waveaudio" works
    # in Windows without a wave device and fails in Neo98's MCI.
    'tend 5=0': 'tend 5=97',
    'two first=321,step=65': 'two first=5,step=1',
    'execute=0': 'execute=1',
    'open new=0': 'open new=275',
}


def main():
    # The measured machine has no gamepad; one on this computer stays away from the
    # guest. SDL shows only the devices named here, and there is none of this name.
    os.environ['SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT'] = '0x0000/0x0001'
    pristine = win98_c.use_pristine()
    out = neo98.output_directory('mmsystem-win16')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    got = lines.run(binary, out, pristine, 'mmsystem_win16_fixture.asm', 'MMSYS16.EXE', ('KERNEL', 'USER', 'MMSYSTEM'),
                    'MMSYS16.TXT')
    expected = lines.expected_lines(EXPECTED.strip().splitlines(), MACHINE, EXTRA, SKIPPED)
    failed = lines.compare(expected, got, GAPS)
    if failed:
        print(f'mmsystem win16: {failed} of {len(expected)} lines differ; logs in {out}')
        return 1
    print(f'mmsystem win16: all {len(expected)} lines as Windows 98 SE answers them ({len(MACHINE)} of the machine, '
          f'{len(GAPS)} known gaps, {sum(map(len, EXTRA.values()))} of an open device or past where Windows stopped)')
    return 0


if __name__ == '__main__':
    sys.exit(main())
