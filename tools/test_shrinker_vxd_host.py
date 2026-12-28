#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
r"""The VxD of Shrinker 3.3 (src/x86_shrinker_vxd.cpp) as a program sees it.

No packed program is needed: this script makes a small one, its header block,
three sections in clusters (some packed, some as they are) and relocations,
and tools/shrinker_vxd_fixture.c does what the start code of a packed file
does. The device opens only by the name of a file whose module is SHRINK33.
The unpacked image is compared byte by byte: the original header, the
sections, the addresses moved to where the image lies, and the exports, which
stay. A damaged or missing file and an output without room answer an error
and leave the image as it was.

The format is the one the VxD in packed files reads; the answers were not
measured in Windows 98 SE.

    build/analysis-venv/bin/python tools/test_shrinker_vxd_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
        _sys.exit(77)

import random
import shutil
import struct
import sys
import zlib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import plain_fixture  # noqa: E402

CLUSTER, SIZE, PREFERRED, DATA = 0x1000, 0xb000, 0x10000000, 0x77
EXPECTED = ['device=2', 'device=2', 'device=0', 'deleted=1', 'version=31e', 'version bytes=4', 'block=41c',
            'damaged=78', 'missing=2', 'no output=7a', 'short output=7a', 'code before=11111111',
            'unpacked=0', 'names the image=1', 'code after=12345678', None, 'ended=1', 'unknown code=32', 'closed=1']


def packed_program():
    """The header block, the packed clusters and the image without its header."""
    rng = random.Random(3)
    text = bytearray((b'some code that packs well ' * 400)[:0x2400])
    text[:6] = b'\xa1' + struct.pack('<I', PREFERRED + 0x4010) + b'\xc3'  # mov eax,[.data+10h]; ret
    data = bytearray(rng.randbytes(0x1800))  # does not get smaller
    data[0x10:0x14] = struct.pack('<I', 0x12345678)
    data[0x20:0x24] = struct.pack('<I', PREFERRED + 0x1000)
    relocations = struct.pack('<IIHH', 0x1000, 12, 0x3001, 0) + struct.pack('<IIHH', 0x4000, 12, 0x3020, 0)
    sections = [(b'.text', 0x1000, 0x2345, bytes(text)), (b'.data', 0x4000, 0x3000, bytes(data)),
                (b'.reloc', 0x8000, 0x18, relocations.ljust(0x200, b'\0'))]
    stream, offsets, table, raw, image = b'', [], b'', 0x100, bytearray(SIZE)
    for name, at, size, body in sections:
        table += struct.pack('<8sIIIIIIHHI', name, size, at, len(body), raw, 0, 0, 0, 0, 0x60000020)
        image[at:at + len(body)] = body
        for start in range(0, len(body), CLUSTER):
            plain = body[start:start + CLUSTER]
            packer = zlib.compressobj(9, zlib.DEFLATED, -15)
            small = packer.compress(plain) + packer.flush()
            offsets.append(len(stream))
            stream += small if len(small) < len(plain) else plain
            raw += CLUSTER
    offsets.append(len(stream))
    header = bytearray(0x134)
    for at, value in ((0x00, 0x14c | len(sections) << 16), (0x10, 0xe0), (0x14, 0x10b), (0x30, PREFERRED),
                      (0x4c, SIZE), (0x9c, 0x8000), (0xa0, 0x18), (0x104, CLUSTER), (0x12c, DATA)):
        struct.pack_into('<I', header, at, value)
    block = (bytes(header) + table).ljust(0x400, b'\0') + struct.pack(f'<{len(offsets)}I', *offsets)
    image[0:2] = b'MZ'
    struct.pack_into('<I', image, 0x3c, 0x80)
    image[0x80:0x84] = b'PE\0\0'
    image[0x84:0x178] = header[:0xf4]
    image[0x178:0x178 + len(table)] = table
    image[0xa000:0xa00d] = b'KEPT IN PLACE'
    return block, stream, image


def main():
    out = neo98.output_directory('shrinker-vxd')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    block, stream, image = packed_program()
    damaged = bytearray(stream)
    damaged[-9] ^= 0xff  # in the last cluster, after all the others
    drive = plain_fixture.drive_for(out)
    plain_fixture.build('shrinker_vxd_fixture.c', drive / 'SHRVXD.EXE')
    (drive / 'BLOCK.BIN').write_bytes(block)
    (drive / 'PACKED.BIN').write_bytes(b'#' * DATA + stream)
    (drive / 'DAMAGED.BIN').write_bytes(b'#' * DATA + damaged)
    lines, _ = plain_fixture.run(out, binary, drive, 'C:\\SHRVXD.EXE', 'C:\\SHRVXD.TXT', seconds=60)
    failures = [f'{have!r}, not {want!r}' for have, want in zip(lines, EXPECTED) if want and have != want]
    if len(lines) != len(EXPECTED):
        failures.append(f'{len(lines)} lines, not {len(EXPECTED)}')
    base = next((int(line[5:], 16) for line in lines if line.startswith('base=')), 0)
    written = (drive / 'IMAGE.BIN').read_bytes() if (drive / 'IMAGE.BIN').is_file() else b''
    if not base or base == PREFERRED:
        failures.append(f'the image has to lie elsewhere than at {PREFERRED:x}: {base:x}')
    for at in (0x1001, 0x4020):
        struct.pack_into('<I', image, at, struct.unpack_from('<I', image, at)[0] + base - PREFERRED & 0xffffffff)
    wrong = [at for at in range(SIZE) if written[at:at + 1] != image[at:at + 1]]
    if wrong:
        failures.append(f'{len(wrong)} bytes of the image are different, the first at {wrong[0]:x}')
    for failure in failures:
        print('FAIL', failure)
    print(f'SHRINKER VXD {"FAIL" if failures else "PASS"}: {SIZE:#x} bytes of image compared')
    return 1 if failures else 0


if __name__ == '__main__':
    raise SystemExit(main())
