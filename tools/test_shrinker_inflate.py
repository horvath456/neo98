#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The Deflate decoder for programs packed with Shrinker, against zlib.

src/shrinker_inflate.h unpacks what a packed file holds, so a damaged file
must never make it read or write outside its buffers. This script makes all
the data itself: plain blocks packed by zlib in each of its ways, then the
same streams with bytes changed, cut short, or asked for at another size.
zlib says which of them are whole. The decoder is built with
AddressSanitizer and UndefinedBehaviorSanitizer.

    python3 tools/test_shrinker_inflate.py
"""
import random
import struct
import subprocess
import sys
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
import neo98  # noqa: E402

OUT = ROOT / 'build/shrinker-inflate'


def pack(data, level, strategy):
    packer = zlib.compressobj(level, zlib.DEFLATED, -15, 9, strategy)
    return packer.compress(data) + packer.flush()


def whole(stream, size):
    """The plain text when the stream ends and gives exactly size bytes."""
    unpacker = zlib.decompressobj(-15)
    try:
        data = unpacker.decompress(stream, size + 1)
    except zlib.error:
        return None
    return data if unpacker.eof and len(data) == size else None


def record(stream, size):
    data = whole(stream, size)
    plain = data or b''
    return struct.pack('<4I', len(stream), size, data is not None, len(plain)) + stream + plain


def main():
    rng = random.Random(33)
    words = [rng.randbytes(rng.randrange(2, 12)) for _ in range(60)]
    records = []
    for size in (1, 2, 100, 4096, 32768, 65536):
        for data in (bytes(size), rng.randbytes(size),
                     b''.join(rng.choice(words) for _ in range(size // 2 + 1))[:size]):
            for level, strategy in ((0, zlib.Z_DEFAULT_STRATEGY), (9, zlib.Z_DEFAULT_STRATEGY),
                                    (6, zlib.Z_FIXED), (6, zlib.Z_HUFFMAN_ONLY)):
                stream = pack(data, level, strategy)
                assert whole(stream, size) == data
                records += [record(stream, size), record(stream, size + 1), record(stream, size - 1),
                            record(stream[:-1], size), record(stream[:len(stream) // 2], size)]
                for _ in range(60 if size <= 4096 else 6):
                    damaged = bytearray(stream)
                    for _ in range(rng.randrange(1, 4)):
                        damaged[rng.randrange(min(len(damaged), 400))] = rng.randrange(256)
                    records.append(record(bytes(damaged), size))
    OUT.mkdir(parents=True, exist_ok=True)
    corpus, binary = OUT / 'streams.bin', OUT / 'test'
    corpus.write_bytes(b''.join(records))
    subprocess.run(['clang++', '-std=c++20', '-O1', '-g', '-Wall', '-Wextra', '-fsanitize=address,undefined',
                    '-fno-sanitize-recover=all', str(ROOT / 'tools/test_shrinker_inflate.cpp'), '-o', str(binary)],
                   cwd=ROOT, env=neo98.tool_environment(), check=True)
    return subprocess.run([str(binary), str(corpus)], timeout=120).returncode


if __name__ == '__main__':
    sys.exit(main())
