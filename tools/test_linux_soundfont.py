#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The SoundFont of Machine > MIDI instruments under Linux, to the speaker, and in a saved state.

tools/soundfont_note_fixture.c plays a MIDI file of one repeated note (A, 440 Hz, program 40) through MCI. It sounds an
octave higher with the SoundFont of tools/soundfont_fixture.py. The sound is read from NEO98_AUDIO_TAP.

1. The settings name a SoundFont that does not exist: the built-in tone, and the setting stays. The menu chooses one
   while the note plays, refuses a file that is none, and settings.ini names the choice.
2. The next start plays with it; the built-in tones come back from the menu and leave no setting behind. The included
   SoundFont is a choice of the menu that the settings keep by its name, and one that is missing leaves the tones.
3. A game machine saves a state while the SoundFont plays. Loaded in the same process, loaded by a new process, and
   loaded with the built-in tones in place of the SoundFont, the music goes on.
4. An MS-DOS program plays the same notes on the MPU-401 at port 330h: with the SoundFont of the menu, and with the one
   the properties of the program name (docs/DOS-MIDI.md).

    build/analysis-venv/bin/python tools/test_linux_soundfont.py [--only choose,keep,state,dos]
"""
import argparse
import array
import json
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys

if __name__ == '__main__' and sys.platform != 'linux':
    print('SKIP: Linux only')
    sys.exit(77)

from native_app import ROOT
import neo98
from soundfont_fixture import soundfont
from test_dos_network_host import make_pif
import win98_c

BINARY = ROOT / 'build/native-app/neo98-host'


def midi():
    """Two hundred notes of half a second."""
    track = b'\x00\xff\x51\x03' + (500000).to_bytes(3, 'big') + b'\x00\xc0\x28'
    track += b'\x00\x90\x45\x7f\x60\x80\x45\x00' * 200 + b'\x00\xff\x2f\x00'
    return b'MThd' + struct.pack('>IHHH', 6, 0, 1, 96) + b'MTrk' + struct.pack('>I', len(track)) + track


def player(out, folder):
    """tools/soundfont_note_fixture.c as a Windows program that plays D:\\NOTE.MID."""
    env = neo98.tool_environment()
    libraries = []
    for dll, entries in {'KERNEL32': ('Sleep@4', 'ExitProcess@4'), 'WINMM': ('mciSendStringA@16',)}.items():
        definition = out / f'{dll}.def'
        definition.write_text(f'LIBRARY {dll}.DLL\nEXPORTS\n' + ''.join(f'{e}\n' for e in entries))
        libraries.append(str(out / f'{dll}.lib'))
        subprocess.run(['llvm-dlltool', '-m', 'i386', '-k', '-d', str(definition), '-l', libraries[-1]], check=True, env=env)
    subprocess.run(['clang', '--target=i686-pc-windows-msvc', '-O1', '-ffreestanding', '-fno-stack-protector',
                    '-DSONG="d:\\\\note.mid"', '-c', str(ROOT / 'tools/soundfont_note_fixture.c'), '-o', str(out / 'note.obj')],
                   check=True, env=env)
    subprocess.run(['lld-link', '/entry:start', '/subsystem:windows', '/nodefaultlib', '/machine:x86', '/timestamp:0',
                    f'/out:{folder / "NOTE.EXE"}', str(out / 'note.obj'), *libraries], check=True, env=env)
    (folder / 'NOTE.MID').write_bytes(midi())


def dos_player(folder, system):
    """NOTE.COM plays the same note on the MPU-401 for ever; FONT.PIF starts it with a SoundFont of its own."""
    def send(*data):
        return b''.join(bytes((0xb0, value, 0xee)) for value in data)  # mov al,value; out dx,al

    def ticks(count):
        return bytes((0xb9, count, 0, 0xf4, 0xe2, 0xfd))               # mov cx,count; hlt; loop hlt
    start = b'\xba\x31\x03' + send(0x3f) + ticks(5) + b'\x4a' + send(0xc0, 40)  # UART mode at 331h, then the data port
    note = send(0x90, 69, 127) + ticks(9) + send(0x80, 69, 0) + ticks(1)
    (folder / 'NOTE.COM').write_bytes(start + note + bytes((0xeb, 256 - len(note) - 2)))  # jmp note
    pif = bytearray(make_pif((system / 'WINDOWS/Start Menu/Programs/MS-DOS Prompt.pif').read_bytes(), 'Note', 'D:\\NOTE.COM', '',
                             'midi=D:\\TEST.SF2'))
    pif[0x65:0x65 + 64] = b'D:\\'.ljust(64, b'\0')
    (folder / 'FONT.PIF').write_bytes(pif)
    (folder / 'TEST.SF2').write_bytes(soundfont())


def heard(path):
    """The pitches that last for at least a second, in order."""
    samples = array.array('h', path.read_bytes()[:path.stat().st_size // 4 * 4])[::2]
    out, last, run = [], None, 0
    for at in range(0, len(samples) - 4410, 4410):
        part = samples[at:at + 4410]
        if max(part) < 300:
            continue
        pitch = 10 * sum(a < 0 <= b for a, b in zip(part, part[1:]))
        name = next((p for p in (440, 880) if abs(pitch - p) <= 10), None)  # not the end of one note with the start of the next
        if not name:
            continue
        run = run + 1 if name == last else 1
        last = name
        if run == 10 and out[-1:] != [name]:
            out.append(name)
    return out


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--only', default='choose,keep,state,dos')
    selected = parser.parse_args().only.split(',')
    system = win98_c.use_pristine()
    out = ROOT / 'build/native-linux/soundfont'
    shutil.rmtree(out, ignore_errors=True)
    programs = out / 'programs'
    programs.mkdir(parents=True)
    player(out, programs)
    font, broken, gone = (out / name for name in ('Test font.sf2', 'broken.sf2', 'gone.sf2'))
    font.write_bytes(soundfont())
    broken.write_bytes(b'not a SoundFont')
    settings = out / 'settings.ini'
    checks = []

    def run(name, steps, *arguments, settings_file=None, included=''):
        tap, log = out / f'{name}.raw', out / f'{name}.log'
        env = dict(os.environ, NEO98_INCLUDED_SOUNDFONT=str(included), SDL_AUDIODRIVER='dummy', NEO98_CLIPBOARD='private', NEO98_HOST_INPUT_ONCE='1',
                   NEO98_AUDIO_TAP=str(tap), NEO98_HOST_INPUT=';'.join(steps))
        for key in ('SDL_VIDEODRIVER', 'WAYLAND_DISPLAY', 'NEO98_LOG_TO_FILE', 'NEO98_SETTINGS_FILE'):
            env.pop(key, None)
        if settings_file:
            env['NEO98_SETTINGS_FILE'] = str(settings_file)
        with log.open('w') as stream:
            code = subprocess.run([str(BINARY), *arguments, '--time-limit', '60'], cwd=ROOT, env=env, stdout=stream, stderr=stream,
                                  timeout=120).returncode
        pitches = heard(tap) if tap.exists() else []
        print(f'{name}: exit {code}, pitches {pitches}', flush=True)
        checks.append((f'{name}: the host ends without an error', code == 0))
        return log.read_text(errors='replace'), pitches

    def setting():
        found = re.search(r'^audio\.soundfont = (.*)$', settings.read_text(), re.M)
        return found and found[1]

    note = ('--ram-drive', '--no-registry-file', '--drive', f'D={programs}', '--exe', 'D:\\NOTE.EXE')
    if 'choose' in selected:
        settings.write_text(f'audio.soundfont = {gone}\n')
        log, pitches = run('choose', ['5:menu=describe', f'6:menu=soundfont={font}', f'9:menu=soundfont={broken}', '12:menu=quit'],
                           *note, settings_file=settings)
        checks += [('a missing SoundFont is reported', f'NEO98 HOST soundfont {gone}: The SoundFont file could not be read.' in log),
                   ('the menu has the instruments', 'soundfont' in log.split('menu=describe', 1)[-1]),
                   ('the chosen SoundFont is loaded', f'NEO98 HOST soundfont {font}: loaded' in log),
                   ('a file that is none is refused', f'NEO98 HOST soundfont {broken}: This is not a SoundFont file.' in log),
                   ('the music changes its instrument while it plays', pitches == [440, 880]),
                   ('settings.ini names the SoundFont', setting() == str(font))]
    if 'keep' in selected:
        settings.write_text(f'audio.soundfont = {font}\n')
        log, pitches = run('keep', ['7:menu=soundfont-none', '11:menu=quit'], *note, settings_file=settings)
        checks += [('the start loads the SoundFont of the settings', f'NEO98 HOST soundfont {font}: loaded' in log),
                   ('back to the built-in tones while it plays', pitches == [880, 440]),
                   ('settings.ini names none any more', not setting())]
        log, pitches = run('included', ['7:menu=soundfont-included', '11:menu=quit'], *note, settings_file=settings, included=font)
        checks += [('the menu chooses the included SoundFont', 'NEO98 HOST soundfont included: loaded' in log and pitches == [440, 880]),
                   ('settings.ini keeps its name, not its path', setting() == 'included')]
        log, pitches = run('included-start', ['7:menu=quit'], *note, settings_file=settings, included=font)
        checks.append(('the next start plays with it', pitches == [880]))
        log, pitches = run('included-gone', ['7:menu=soundfont-included', '10:menu=quit'], *note, settings_file=settings, included=gone)
        checks += [('a build without one plays the built-in tones', pitches == [440] and
                    log.count('NEO98 HOST soundfont included: This build of Neo98 comes without a SoundFont.') == 2),
                   ('and the setting stays', setting() == 'included')]
    if 'state' in selected:
        source = out / 'create.cpp'
        source.write_text(r'''
#include "tools/host_game_machine.h"
#include <cstdio>
int main(int, char **argv) {
    HostGameMachine::Request make;
    make.machine = argv[1]; make.program = "D:\\NOTE.EXE"; make.name = "SoundFont";
    make.source.drives[3] = argv[2]; make.source.soundfont = argv[4]; make.source.seamless = false;
    HostGameMachine::Result result;
    if (!HostGameMachine::Create(make, argv[3], result)) { fprintf(stderr, "%s\n", result.error.c_str()); return 1; }
    puts(result.folder.c_str());
}
''')
        # A game machine lies beside the machine it is made from, so that one is a copy.
        drive = out / 'machine/C'
        drive.parent.mkdir()
        for name in ('', '.registry'):
            if Path(str(system) + name).exists():
                subprocess.run(['cp', '-a', '--reflink=auto', str(system) + name, str(drive) + name], check=True)
        env = neo98.tool_environment()
        subprocess.run(['clang++', '-std=c++17', '-O1', '-I' + str(ROOT), str(source), '-o', str(out / 'create')], check=True, env=env)
        folder = Path(subprocess.check_output([str(out / 'create'), str(drive), str(programs), str(BINARY), str(font)],
                                              text=True, env=env).strip())
        assert out in folder.parents, folder
        machine = ('--game-machine', str(folder))
        log, pitches = run('state', ['6:menu=state-save,A', '10:menu=state-load', '14:pause=0', '19:menu=quit'], *machine)
        checks += [('a game machine takes the SoundFont of its machine', f'NEO98 HOST soundfont {font}: loaded' in log),
                   ('a state is saved while the SoundFont plays', 'state loaded id=' in log),
                   ('the music goes on with the SoundFont after the load', pitches == [880])]
        log, pitches = run('state-start', ['4:menu=state-load', '8:pause=0', '14:menu=quit'], *machine)
        checks += [('a new process loads the state', 'state loaded id=' in log), ('and the SoundFont plays there', pitches == [880])]
        log, pitches = run('state-tones', ['3:menu=soundfont-none', '5:menu=state-load', '9:pause=0', '15:menu=quit'], *machine)
        checks += [('the state loads without the SoundFont it was saved with', 'state loaded id=' in log),
                   ('and the built-in tones take over', pitches[-1:] == [440])]
        shutil.rmtree(drive.parent)
    if 'dos' in selected:
        dos_player(programs, system)
        dos = ('--ram-drive', '--no-registry-file', '--drive', f'D={programs}', '--exe')
        log, pitches = run('dos', [f'8:menu=soundfont={font}', '12:menu=quit'], *dos, 'D:\\NOTE.COM')
        checks.append(('an MS-DOS program changes from the built-in tones to the SoundFont', pitches == [440, 880]))
        log, pitches = run('dos-own', ['10:menu=quit'], *dos, 'D:\\FONT.PIF')
        checks += [('the SoundFont of the properties is found', f'DOSVM midi {programs}/TEST.SF2' in log),
                   ('and the program plays with it', pitches == [880])]
    checks.append(('the system the test starts from is unchanged', not win98_c.pristine_problems(system)))
    for name, okay in checks:
        print(f"{'ok  ' if okay else 'FAIL'} {name}")
    failed = [name for name, okay in checks if not okay]
    (out / 'results.json').write_text(json.dumps({'checks': len(checks), 'failed': failed}, indent=2) + '\n')
    print(f"LINUX SOUNDFONT {'FAIL' if failed else 'PASS'}: {len(checks) - len(failed)} of {len(checks)}; {out}")
    return 1 if failed else 0


if __name__ == '__main__':
    raise SystemExit(main())
