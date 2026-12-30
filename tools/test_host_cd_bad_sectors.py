#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The unreadable sectors of an original disc stay unreadable in its BIN/CUE.

A raw image holds the checksum (EDC) of every data sector. A sector whose data
does not match it could not be read on the original disc, and the drive says
so; SafeDisc accepts a disc only with those errors. Checksums of zero (an
image made without them) count as good, and a disc without the file every disc
with SafeDisc has, 00000001.TMP, is not checked at all. An ISO file with whole
sectors, a BIN under another name, is read like the BIN.

First the image reader alone (tools/test_host_cd_bad_sectors.cpp), then a
16-bit program that sends READ LONG to the CD-ROM driver
(tools/read_long_win16_fixture.asm).

    build/analysis-venv/bin/python tools/test_host_cd_bad_sectors.py [--no-build]
"""
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if not _shutil.which('nasm'):  # this test builds its fixture with it; docs/BUILDING.md
        print('SKIP: needs nasm')
        _sys.exit(77)
import os
import shutil
import struct
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
from test_win98_iso import iso_bytes, record  # noqa: E402
import win16_fixture  # noqa: E402
import win98_c  # noqa: E402


def edc(data):
    value = 0
    for byte in data:
        value ^= byte
        for _ in range(8):
            value = value >> 1 ^ (0xd8018001 if value & 1 else 0)
    return value


def raw_image(iso, bad, zero):
    """MODE1/2352 sectors; the error correction bytes stay empty."""
    out = bytearray()
    for lba in range(len(iso) // 2048):
        at = lba + 150
        address = bytes(int(str(v), 16) for v in (at // 4500, at // 75 % 60, at % 75))
        sector = b'\0' + b'\xff' * 10 + b'\0' + address + b'\1' + bytes(iso[lba * 2048:lba * 2048 + 2048])
        check = 0 if lba == zero else edc(sector) ^ (1 if lba == bad else 0)
        out += sector + struct.pack('<I', check) + bytes(284)
    return bytes(out)


def main():
    out = neo98.output_directory('host-cd-bad-sectors').resolve()
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    iso = iso_bytes([('GOOD.TXT', b'good'), ('BAD.TXT', b'bad!'), ('ZERO.TXT', b'zero')])
    # The folder of these files is named after the Windows of this tree.
    folder = 'WIN9X' if b'WIN9X' in iso else 'WIN98'
    good, bad, zero = (iso.index(text) // 2048 for text in (b'good', b'bad!', b'zero'))
    def disc(name, data):
        (out / f'{name}.BIN').write_bytes(raw_image(data, bad, zero))
        cue = out / f'{name}.CUE'
        cue.write_text(f'FILE "{name}.BIN" BINARY\n  TRACK 01 MODE1/2352\n    INDEX 01 00:00:00\n')
        return cue

    plain = disc('PLAIN', iso)
    # The mark of SafeDisc, behind the one record of the root directory.
    at = 20 * 2048 + iso[20 * 2048]
    mark = record('00000001.TMP;1', good, 4)
    iso[at:at + len(mark)] = mark
    cue = disc('DISC', iso)

    unit = out / 'unit'
    subprocess.run(['c++', '-std=c++20', '-Isrc', '-Itools', 'tools/test_host_cd_bad_sectors.cpp', '-o', str(unit)],
                   cwd=ROOT, check=True)
    raw_iso = out / 'RAW.ISO'
    shutil.copyfile(plain.with_suffix('.BIN'), raw_iso)
    subprocess.run([str(unit), str(cue), folder, str(good), str(bad), str(zero), str(plain), str(raw_iso)], check=True)

    drive = out / 'c'
    subprocess.run(['cp', *(['-c'] if sys.platform == 'darwin' else ['--reflink=auto']), '-R',
                    str(win98_c.use_pristine().resolve()), str(drive)], check=True)
    try:
        win16_fixture.assemble(ROOT / 'tools/read_long_win16_fixture.asm', out / 'READLONG.EXE', 'READLONG',
                               neo98.tool_environment(), ('KERNEL', 'USER'))
        program = (out / 'READLONG.EXE').read_bytes()
        at = program.index(b'SECT') + 4
        (drive / 'READLONG.EXE').write_bytes(program[:at] + struct.pack('<2I', good, bad) + program[at + 8:])
        env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='40',
                   NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
        for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
            env.pop(key, None)
        with (out / 'log.txt').open('wb') as log:
            subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\READLONG.EXE',
                            '--quiet', '--system-tree', str(drive), '--drive-c', str(drive),
                            '--registry', str(out / 'c.registry'), '--cdrom', f'D={cue}',
                            '--crash-report-dir', str(out / 'reports')], cwd=out, env=env, stdout=log,
                           stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=60)
        written = win98_c.path('C:\\READLONG.BIN', drive)
        data = written.read_bytes() if written else b''
    finally:
        shutil.rmtree(drive, ignore_errors=True)
    results = [struct.unpack('<HH20s', data[i:i + 24]) for i in range(0, len(data) - 23, 24)]
    checks = {'the program wrote four results': len(results) == 4}
    if len(results) == 4:
        checks.update({
            'a good sector is read as data': results[0][:2] == (0x0100, 1) and results[0][2][:4] == b'good',
            'and raw, with its header': results[1][:2] == (0x0100, 1) and results[1][2][:2] == b'\0\xff'
                                        and results[1][2][15:20] == b'\1good',
            'the bad sector is a read fault': results[2][:2] == (0x810b, 0) and not any(results[2][2]),
            'also raw': results[3][:2] == (0x810b, 0) and not any(results[3][2]),
        })
    for name, passed in checks.items():
        print('ok  ' if passed else 'FAIL', name)
    if not all(checks.values()):
        print('    results:', results, 'log:', out / 'log.txt')
        return 1
    print(f'HOST CD BAD SECTORS PASS: {len(checks)} checks')
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
