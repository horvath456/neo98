#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The SoundFont of Machine > MIDI instruments, from settings.ini to the speaker.

One run of build/native-app/neo98-host without a command line, under SDL's
dummy video driver, with the sound written to a file. A program that starts
with Windows (tools/soundfont_note_fixture.c) plays a MIDI file of one
repeated note (A, 440 Hz, program 40), which sounds an octave higher with the SoundFont of tools/soundfont_fixture.py:

1. settings.ini names a SoundFont that does not exist: the built-in tone, and
   the setting stays.
2. The menu chooses a SoundFont while the note plays; the next notes are the
   sampled ones. A file that is none is refused and changes nothing. User Bank
   1 has no choice before that, and takes a file of its own after it.
3. The restart of the machine keeps the choice; the built-in tones come back
   from the menu and leave no setting behind.
4. The included SoundFont is a choice of the menu that the settings keep by its name.

    build/analysis-venv/bin/python tools/test_soundfont_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import sys as _sys
    if _sys.platform != 'darwin':
        print('SKIP: settings.ini and the menu of this test are the Mac app\'s')  # macOS only; skipped elsewhere
        _sys.exit(77)

import array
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
from soundfont_fixture import EXTRA, soundfont  # noqa: E402
from test_mac_app_host import clone_machine, run_host  # noqa: E402


def midi():
    """Eighty notes of half a second."""
    track = b'\x00\xff\x51\x03' + (500000).to_bytes(3, 'big') + b'\x00\xc0\x28'
    track += b'\x00\x90\x45\x7f\x60\x80\x45\x00' * 80 + b'\x00\xff\x2f\x00'
    return b'MThd' + struct.pack('>IHHH', 6, 0, 1, 96) + b'MTrk' + struct.pack('>I', len(track)) + track


def player(out):
    """tools/soundfont_note_fixture.c as a Windows program."""
    env = neo98.tool_environment()
    libraries = []
    for dll, entries in {'KERNEL32': ('Sleep@4', 'ExitProcess@4'), 'WINMM': ('mciSendStringA@16',)}.items():
        definition = out / f'{dll}.def'
        definition.write_text(f'LIBRARY {dll}.DLL\nEXPORTS\n' + ''.join(f'{e}\n' for e in entries))
        libraries.append(str(out / f'{dll}.lib'))
        subprocess.run(['llvm-dlltool', '-m', 'i386', '-k', '-d', str(definition), '-l', libraries[-1]], check=True, env=env)
    subprocess.run(['clang', '--target=i686-pc-windows-msvc', '-O1', '-ffreestanding', '-fno-stack-protector', '-c',
                    str(ROOT / 'tools/soundfont_note_fixture.c'), '-o', str(out / 'note.obj')], check=True, env=env)
    subprocess.run(['lld-link', '/entry:start', '/subsystem:windows', '/nodefaultlib', '/machine:x86', '/timestamp:0',
                    f'/out:{out / "NOTE.EXE"}', str(out / 'note.obj'), *libraries], check=True, env=env)
    return out / 'NOTE.EXE'


def pitches(path):
    """The pitch of each tenth of a second that is not silent, in order,
    without repeats that follow each other."""
    samples = array.array('h', path.read_bytes()[:path.stat().st_size // 4 * 4])[::2]
    heard = []
    for at in range(0, len(samples) - 4410, 4410):
        part = samples[at:at + 4410]
        if max(part) < 300:
            continue
        pitch = 10 * sum(a < 0 <= b for a, b in zip(part, part[1:]))
        name = next((p for p in (440, 880) if abs(pitch - p) <= 20), None)
        if name:
            heard.append(name)
    return heard


def changes(heard):
    """The pitches that last for at least a second, in order."""
    out, run = [], 0
    for i, pitch in enumerate(heard):
        run = run + 1 if i and heard[i - 1] == pitch else 1
        if run == 10 and out[-1:] != [pitch]:
            out.append(pitch)
    return out


def main():
    out = neo98.output_directory('soundfont-host').resolve()
    for name in ('settings', 'logs', 'tmp', 'machine'):
        shutil.rmtree(out / name, ignore_errors=True)
    binary = ROOT / 'build/native-app/neo98-host'
    if '--no-build' not in sys.argv:
        binary = build_host()
    machine = clone_machine(out / 'machine')
    (machine / 'C/NOTE.MID').write_bytes(midi())
    shutil.copy(player(out), machine / 'C/NOTE.EXE')
    # It starts with Windows, whatever else has the focus then.
    ini = machine / 'C/WINDOWS/WIN.INI'
    text = re.sub(rb'(?im)^(run|load)=.*\r?\n', b'', ini.read_bytes())
    ini.write_bytes(re.sub(rb'(?i)\[windows\]\r?\n', lambda m: m[0] + b'run=c:\\note.exe\r\n', text, count=1))
    font, extra, broken, gone = (out / name for name in ('Test font.sf2', 'Extra.sf2', 'broken.sf2', 'gone.sf2'))
    font.write_bytes(soundfont())
    extra.write_bytes(soundfont(sounds=EXTRA))
    broken.write_bytes(b'not a SoundFont')
    (out / 'settings').mkdir()
    (out / 'tmp').mkdir()
    settings = out / 'settings/settings.ini'
    settings.write_text(f'# Test\nmachine = {machine}\nscale = 1\nseamless = 0\naudio.soundfont = {gone}\n')
    environment = {'HOME': str(Path.home()), 'SDL_VIDEODRIVER': 'dummy', 'SDL_AUDIODRIVER': 'dummy',
                   'NEO98_SETTINGS_DIR': str(out / 'settings'), 'NEO98_LOG_DIR': str(out / 'logs'), 'TMPDIR': str(out / 'tmp'),
                   'NEO98_INCLUDED_SOUNDFONT': '', 'NEO98_HOST_INPUT_ONCE': '1', 'NEO98_HOST_DEADLINE': '120'}
    checks = []

    def run(name, steps):
        sound = out / f'{name}.raw'
        sound.unlink(missing_ok=True)
        extra = {'NEO98_AUDIO_TAP': str(sound), 'NEO98_HOST_INPUT': ';'.join(steps)}
        code, log = run_host([str(binary)], dict(environment, **extra), out / f'{name}.log')
        heard = changes(pitches(sound)) if sound.exists() else []
        print(f'{name}: exit {code}, pitches {heard}')
        return log, heard

    def setting(name='soundfont'):
        found = re.search(rf'^audio\.{re.escape(name)} = (.*)$', settings.read_text(), re.M)
        return found and found[1]

    log, heard = run('choose', ['0:wait=Shell_TrayWnd', '1:menu=describe', f'14:menu=soundfont={font}', f'17:menu=soundfont={broken}',
                                f'17.5:menu=extra-soundfont={extra}', '18:menu=describe', '20:menu=quit'])
    checks += [('a missing SoundFont is reported', f'NEO98 HOST soundfont {gone}: The SoundFont file could not be read.' in log),
               ('the menu then shows the built-in tones', 'Built-in tones [soundfont-none] (enabled)' in log),
               ('the chosen SoundFont is loaded', f'NEO98 HOST soundfont {font}: loaded' in log),
               ('the menu shows its name', 'SoundFont: Test font.sf2' in log),
               ('a file that is none is refused', f'NEO98 HOST soundfont {broken}: This is not a SoundFont file.' in log),
               ('the music changes its instrument while it plays', heard == [440, 880]),
               ('settings.ini names the SoundFont', setting() == str(font)),
               ('User Bank 1 has no choice with the built-in tones', 'Choose extra SoundFont … [extra-soundfont] (disabled)' in log),
               ('User Bank 1 takes its SoundFont', f'NEO98 HOST extra soundfont {extra}: loaded' in log and 'Extra: Extra.sf2' in log),
               ('settings.ini names that one too', setting('soundfont.extra') == str(extra))]
    log, heard = run('keep', ['0:wait=Shell_TrayWnd', '15:menu=soundfont-none', '19:menu=quit'])
    checks += [('the next start loads it', f'NEO98 HOST soundfont {font}: loaded' in log),
               ('back to the built-in tones while it plays', heard == [880, 440]),
               ('settings.ini names none any more', setting() is None),
               ('the SoundFont of User Bank 1 comes back too, and stays', f'NEO98 HOST extra soundfont {extra}: loaded' in log
                and setting('soundfont.extra') == str(extra))]
    environment['NEO98_INCLUDED_SOUNDFONT'] = str(font)
    log, heard = run('included', ['0:wait=Shell_TrayWnd', '14:menu=soundfont-included', '17.5:menu=describe', '18:menu=quit'])
    checks += [('the menu chooses the included SoundFont', 'NEO98 HOST soundfont included: loaded' in log and heard == [440, 880]),
               ('and shows it as an item of its own', 'Included SoundFont (TimGM6mb) [soundfont-included] (enabled)' in log
                and 'Choose SoundFont … [soundfont]' in log),
               ('settings.ini keeps its name, not its path', setting() == 'included')]
    for name, okay in checks:
        print(f"{'ok  ' if okay else 'FAIL'} {name}")
    failed = sum(not okay for _, okay in checks)
    print(f"SOUNDFONT HOST {'FAIL' if failed else 'PASS'}: {len(checks) - failed} of {len(checks)}; {out}")
    return 1 if failed else 0


if __name__ == '__main__':
    raise SystemExit(main())
