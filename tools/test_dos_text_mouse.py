#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The last column and row of an 80x25 DOS text screen (INT 33h)."""
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
import neo98
from build_dosbox_pure import core_dylib


def reader(x, y):
    # Mode 3, reset the mouse, optionally set the range (functions 7 and 8).
    code = bytearray.fromhex('b80300 cd10 31c0 cd33')
    for function, maximum in [(7, x), (8, y)]:
        if maximum is not None:
            code += bytes.fromhex(f'b8{function:02x}00 31c9 ba') + struct.pack('<H', maximum) + b'\xcd\x33'
    # Function 3 until button 1 is pressed. Return 1 for a wrong column,
    # 2 for a wrong row, 42 for the origin of the bottom right cell.
    code += bytes.fromhex('b80300 cd33 f6c301 74f6'
                          ' b8014c 81f97802 750a b002 81fac000 7502 b02a cd21')
    return code


def main():
    out = neo98.output_directory('dos-text-mouse')
    core = core_dylib()
    binary = out / 'test-dos-text-mouse'
    sources = ['tools/test_dos_text_mouse.cpp', 'tools/host_dos_vm.cpp', 'src/dos_vm.cpp',
               'src/sound_synth.cpp', 'src/sound_microphone.cpp', 'src/sound_mixer.cpp',
               'src/pc_speaker.cpp', 'src/volume.cpp']
    subprocess.run(['clang++', '-std=c++17', '-O1', '-g', '-fsanitize=address,undefined', '-pthread',
                    f'-DNEO98_DOSBOX_CORE="{core}"', *sources, '-o', str(binary)], cwd=ROOT,
                   check=True, env=neo98.tool_environment())
    with tempfile.TemporaryDirectory(dir=out) as drive:
        for name, x, y in [('DEFAULT', None, None), ('PIXELS', 639, 199), ('XONLY', 632, None),
                           ('YONLY', None, 192), ('CELLS', 632, 192)]:
            (Path(drive) / (name + '.COM')).write_bytes(reader(x, y))
        subprocess.run([str(binary), drive], check=True, timeout=60)


if __name__ == '__main__':
    main()
