#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Native file copying and multi-sector CD reads. No installation or disc needed."""
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
import neo98
from test_win98_iso import iso_bytes


def main():
    env = neo98.tool_environment()
    compile_flags = ['clang++', '-std=c++17', '-O1', '-g', '-fsanitize=address,undefined',
                     '-fno-omit-frame-pointer', '-fno-sanitize-recover=all']
    with tempfile.TemporaryDirectory(dir=neo98.output_directory('copy-blocks')) as work:
        out = Path(work)
        subprocess.run([*compile_flags, 'tools/test_files.cpp', 'src/files.cpp', 'src/system_tree.cpp',
                        'src/volume.cpp', '-o', out / 'files'], cwd=ROOT, env=env, check=True)
        subprocess.run([out / 'files'], cwd=out, check=True)
        subprocess.run([*compile_flags, 'tools/test_cd_image_reads.cpp', '-o', out / 'read'],
                       cwd=ROOT, env=env, check=True)
        payload = bytes(i % 251 for i in range(6 * 2048 + 17))
        iso = iso_bytes([('PAYLOAD.BIN', payload)])
        (out / 'test.iso').write_bytes(iso)
        subprocess.run([out / 'read', 'test.iso', 'iso'], cwd=out, check=True)
        for mode, header in [('MODE1/2048', 0), ('MODE1/2352', 16), ('MODE2/2352', 24)]:
            # One sector before INDEX 01: a track need not start at byte zero.
            size = 2352 if header else 2048
            track = bytearray(size)
            for i in range(0, len(iso), 2048):
                sector = bytearray(size)
                if header:
                    sector[15] = 2 if header == 24 else 1
                sector[header:header + 2048] = iso[i:i + 2048]
                track.extend(sector)
            (out / 'test.bin').write_bytes(track)
            cue = f'FILE "test.bin" BINARY\n  TRACK 01 {mode}\n    INDEX 01 00:00:01\n'
            (out / 'test.cue').write_text(cue)
            subprocess.run([out / 'read', 'test.cue', mode], cwd=out, check=True)
            if not header:
                second = len(track) // size - 1
                (out / 'test.cue').write_text(cue + f'  TRACK 02 {mode}\n    INDEX 01 00:00:{second:02d}\n')
                subprocess.run([out / 'read', 'test.cue', 'boundary'], cwd=out, check=True)


if __name__ == '__main__':
    main()
