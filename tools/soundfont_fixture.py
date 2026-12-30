# SPDX-License-Identifier: GPL-2.0-or-later
"""A small SoundFont 2 file with pitches a test can tell apart.

Key 69 (440 Hz) sounds as
- program 0:                 a sine of  440 Hz
- program 40:                a sine of  880 Hz
- bank 8, program 40:        a sine of 1760 Hz
- the percussion of bank 128: a sine of 3520 Hz
The notes hold while the key is down. EXTRA is a second set for User Bank 1:
- program 0:                 a sine of  660 Hz
- bank 1, program 3:         a sine of 1100 Hz
- the percussion of bank 128: a sine of 2200 Hz
"""
import math
import struct

RATE = 44100
LENGTH = 4410  # whole periods of every pitch: the loop has no seam


def chunk(name, data):
    return name + struct.pack('<I', len(data)) + data + bytes(len(data) & 1)


MAIN = [('A440', 0, 0, 440), ('A880', 40, 0, 880), ('A1760', 40, 8, 1760), ('Drum', 0, 128, 3520)]
EXTRA = [('E660', 0, 0, 660), ('C1100', 3, 1, 1100), ('Drum', 0, 128, 2200)]


def soundfont(version=(2, 1), sounds=MAIN):
    samples = b''
    phdr = pbag = pgen = inst = ibag = igen = shdr = b''
    for index, (name, program, bank, pitch) in enumerate(sounds):
        label = name.encode()
        start = len(samples) // 2
        samples += b''.join(struct.pack('<h', round(12000 * math.sin(2 * math.pi * pitch * i / RATE))) for i in range(LENGTH))
        samples += bytes(2 * 46)
        phdr += struct.pack('<20sHHHIII', label, program, bank, index, 0, 0, 0)
        pbag += struct.pack('<HH', index, 0)
        pgen += struct.pack('<HH', 41, index)              # instrument
        inst += struct.pack('<20sH', label, index)
        ibag += struct.pack('<HH', index * 2, 0)
        igen += struct.pack('<HHHH', 54, 1, 53, index)     # loops, sampleID
        shdr += struct.pack('<20sIIIIIBbHH', label, start, start + LENGTH, start, start + LENGTH, RATE, 69, 0, 0, 1)
    count = len(sounds)
    phdr += struct.pack('<20sHHHIII', b'EOP', 0, 0, count, 0, 0, 0)
    pbag += struct.pack('<HH', count, 0)
    pgen += bytes(4)
    inst += struct.pack('<20sH', b'EOI', count)
    ibag += struct.pack('<HH', count * 2, 0)
    igen += bytes(4)
    shdr += struct.pack('<20s26x', b'EOS')
    tables = {b'phdr': phdr, b'pbag': pbag, b'pmod': bytes(10), b'pgen': pgen, b'inst': inst,
              b'ibag': ibag, b'imod': bytes(10), b'igen': igen, b'shdr': shdr}
    body = (b'sfbk' + chunk(b'LIST', b'INFO' + chunk(b'ifil', struct.pack('<HH', *version)) + chunk(b'INAM', b'Neo98 test'))
            + chunk(b'LIST', b'sdta' + chunk(b'smpl', samples))
            + chunk(b'LIST', b'pdta' + b''.join(chunk(name, data) for name, data in tables.items())))
    return b'RIFF' + struct.pack('<I', len(body)) + body
