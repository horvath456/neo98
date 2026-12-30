#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""MIDI music with the instruments of a SoundFont.

tools/test_soundfont.cpp plays the synthesizer (src/sound_synth.cpp) through
tools/host_soundfont.cpp with the file of tools/soundfont_fixture.py, whose
pitches tell the instruments apart: the messages of a channel, the change of
the instruments in the middle of a piece, and files that are damaged.

    python3 tools/test_soundfont.py
"""
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(ROOT / 'tools'))
import neo98  # noqa: E402
from build_dosbox_pure import core_dylib  # noqa: E402
from soundfont_fixture import EXTRA, soundfont  # noqa: E402


def main():
    out = ROOT / 'build/soundfont'
    out.mkdir(parents=True, exist_ok=True)
    core_dylib()  # the source of the player comes with the core
    files = {'good.sf2': (2, 1), 'old.sbk': (1, 0), 'packed.sf3': (3, 0)}
    for name, version in files.items():
        (out / name).write_bytes(soundfont(version))
    (out / 'extra.sf2').write_bytes(soundfont(sounds=EXTRA))
    binary = out / 'test-soundfont'
    subprocess.run(['clang++', '-std=c++17', '-O1', '-g', '-fsanitize=address,undefined', '-fno-sanitize-recover=undefined',
                    '-fno-sanitize=function', '-pthread',
                    *(str(ROOT / n) for n in ('tools/test_soundfont.cpp', 'tools/host_soundfont.cpp', 'src/sound_synth.cpp')),
                    '-o', str(binary)], check=True, env=neo98.tool_environment(), cwd=ROOT)
    return subprocess.run([str(binary), *(str(out / n) for n in files), str(out / 'damaged.sf2'), str(out / 'extra.sf2')], timeout=300).returncode


if __name__ == '__main__':
    raise SystemExit(main())
