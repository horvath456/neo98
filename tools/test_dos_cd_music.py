#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The music of a CD image in an MS-DOS session.

A DOS session had an ISO image and a folder as a CD-ROM, but not the disc of
a CUE sheet, so a game on a mixed CD was not found at all. A program on the
data track (tools/dos_cd_music_fixture.asm) asks MSCDEX for the tracks and
plays one second of track 3. The sound of the session must be that track:
its pitch, both channels, for that long. Once with the whole disc in one file
of raw sectors, once with a file per track.

    python3 tools/test_dos_cd_music.py
"""
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    _missing = [_t for _t in ['clang++', 'nasm'] if not _shutil.which(_t)]
    if _missing:
        print('SKIP: needs ' + ', '.join(_missing))
        _sys.exit(77)

import subprocess
import sys
from array import array
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(ROOT / 'tools'))
import neo98  # noqa: E402
from build_dosbox_pure import core_dylib  # noqa: E402
from test_win98_iso import iso_bytes  # noqa: E402

RATE, SECTOR = 44100, 588
HALF = {2: 50, 3: 15}  # frames of half a wave: 441 Hz and 1470 Hz


def tone(track, sectors):
    """A square wave, the right channel at half the level of the left."""
    out = array('h')
    for i in range(sectors * SECTOR):
        level = 12000 if i // HALF[track] % 2 else -12000
        out.extend((level, level // 2))
    return out.tobytes()


def raw(data):
    """2048-byte sectors as MODE1/2352."""
    data += bytes(-len(data) % 2048)
    out = bytearray()
    for i in range(len(data) // 2048):
        m, s, f = (i + 150) // 4500, (i + 150) // 75 % 60, (i + 150) % 75
        out += b'\0' + b'\xff' * 10 + b'\0' + bytes(int(str(v), 16) for v in (m, s, f)) + b'\1'
        out += data[i * 2048:(i + 1) * 2048] + bytes(288)
    return bytes(out), len(data) // 2048


def msf(sector):
    return f'{sector // 4500:02}:{sector // 75 % 60:02}:{sector % 75:02}'


def images(out, program):
    iso = iso_bytes([('MUSIC.COM', program)])
    data, sectors = raw(iso)
    gap, music = 150, 150
    (out / 'whole.bin').write_bytes(data + bytes(gap * 2352) + tone(2, music) + tone(3, music))
    second = sectors + gap
    (out / 'whole.cue').write_text(
        'FILE "whole.bin" BINARY\n  TRACK 01 MODE1/2352\n    INDEX 01 00:00:00\n'
        f'  TRACK 02 AUDIO\n    INDEX 00 {msf(sectors)}\n    INDEX 01 {msf(second)}\n'
        f'  TRACK 03 AUDIO\n    INDEX 01 {msf(second + music)}\n')
    (out / 'data.iso').write_bytes(iso)
    for track in (2, 3):
        (out / f'track{track}.bin').write_bytes(tone(track, music))
    (out / 'files.cue').write_text(
        'FILE "data.iso" BINARY\n  TRACK 01 MODE1/2048\n    INDEX 01 00:00:00\n'
        'FILE "track2.bin" BINARY\n  TRACK 02 AUDIO\n    PREGAP 00:02:00\n    INDEX 01 00:00:00\n'
        'FILE "track3.bin" BINARY\n  TRACK 03 AUDIO\n    INDEX 01 00:00:00\n')
    return ['whole.cue', 'files.cue']


def heard(path):
    """The loud part: its length in seconds, its pitch, and right over left."""
    samples = array('h', path.read_bytes())
    left, right = samples[0::2], samples[1::2]
    loud = [i for i, v in enumerate(left) if abs(v) > 2000]
    if not loud:
        return 0.0, 0.0, 0.0
    part = left[loud[0]:loud[-1] + 1]
    turns = sum((a < 0) != (b < 0) for a, b in zip(part, part[1:]))
    seconds = len(part) / RATE
    level = sum(abs(v) for v in part)
    return seconds, turns / 2 / seconds, sum(abs(v) for v in right[loud[0]:loud[-1] + 1]) / level


def main():
    out = ROOT / 'build/dos-cd-music'
    out.mkdir(parents=True, exist_ok=True)
    subprocess.run(['nasm', '-f', 'bin', '-o', str(out / 'music.com'), str(ROOT / 'tools/dos_cd_music_fixture.asm')], check=True)
    binary = out / 'test-dos-cd-music'
    names = ['tools/test_dos_cd_music.cpp', 'tools/host_dos_vm.cpp', 'src/dos_vm.cpp', 'src/sound_synth.cpp',
             'src/sound_microphone.cpp', 'src/sound_mixer.cpp', 'src/pc_speaker.cpp', 'src/volume.cpp', 'src/cd_audio.cpp']
    subprocess.run(['clang++', '-std=c++17', '-O1', '-g', '-fsanitize=address,undefined', '-pthread',
                    f'-DNEO98_DOSBOX_CORE="{core_dylib()}"', *(str(ROOT / n) for n in names), '-o', str(binary)],
                   check=True, env=neo98.tool_environment(), cwd=ROOT)
    failed = 0
    for name in images(out, (out / 'music.com').read_bytes()):
        sound = out / f'{name}.s16'
        sound.unlink(missing_ok=True)
        result = subprocess.run([str(binary), str(out / name), str(sound)], cwd=ROOT, capture_output=True, text=True, timeout=60)
        (out / f'{name}.log').write_text(result.stdout + result.stderr)
        seconds, pitch, balance = heard(sound) if sound.exists() else (0.0, 0.0, 0.0)
        ok = result.returncode == 0 and abs(seconds - 1) < 0.03 and abs(pitch - 1470) < 8 and abs(balance - 0.5) < 0.02
        failed += not ok
        print('ok  ' if ok else 'FAIL', f'{name}: {seconds:.3f} s at {pitch:.0f} Hz, right/left {balance:.2f};',
              result.stdout.strip() or result.stderr[-1500:], flush=True)
    print('DOS CD music:', 'FAIL' if failed else 'PASS')
    return 1 if failed else 0


if __name__ == '__main__':
    raise SystemExit(main())
