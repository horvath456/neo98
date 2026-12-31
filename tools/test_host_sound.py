#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Sound from its sources to the audio device of the host, without Windows
(tools/test_host_sound.cpp): wave formats, DirectSound buffers, volume, MIDI,
CD audio, the PC speaker and recording. Plays nothing aloud: SDL's dummy
driver takes the frames. NEO98_TEST_AUDIODRIVER names another one.

    python3 tools/test_host_sound.py
"""
import os
from pathlib import Path
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))


def main():
    if not shutil.which('sdl2-config'):
        print('SKIP: needs SDL2')
        return 77
    import neo98
    out = ROOT / 'build/host-sound'
    out.mkdir(parents=True, exist_ok=True)
    binary = out / 'test'
    flags = subprocess.check_output(['sdl2-config', '--cflags', '--libs'], text=True).split()
    subprocess.run(['clang++', '-std=c++17', '-O2', '-Wall', '-DNEO98_MICROPHONE_WITHOUT_PERMISSION',
                    str(ROOT / 'tools/test_host_sound.cpp'),
                    *(str(ROOT / 'src' / name) for name in ('sound_mixer.cpp', 'sound_synth.cpp', 'sound_microphone.cpp',
                                                            'cd_audio.cpp', 'pc_speaker.cpp')),
                    *flags, '-pthread', '-o', str(binary)], env=neo98.tool_environment(), cwd=ROOT, check=True)
    environment = dict(os.environ, SDL_AUDIODRIVER=os.environ.get('NEO98_TEST_AUDIODRIVER', 'dummy'))
    environment.pop('NEO98_TEST_MICROPHONE', None)
    # Then with the clock that stands in for a sound card in the browser view.
    return (subprocess.run([str(binary), str(out / 'tap.pcm')], env=environment).returncode or
            subprocess.run([str(binary), str(out / 'tap-clock.pcm'), 'clock'], env=dict(environment, SDL_AUDIODRIVER='dummy')).returncode)


if __name__ == '__main__':
    sys.exit(main())
