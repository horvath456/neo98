#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Windows 98's programs print the bytes Windows 98 writes.

Notepad and WordPad print a text file of two lines (/p), WordPad an RTF
document with a DIB and a metafile picture, and MSPRINT2.DLL the printer test
page, each to Apple LaserWriter II NT (PSCRIPT.DRV) and to Generic / Text Only
(TTY.DRV over UNIDRV, which bands) on FILE:; GDI asks for the file name and
the test answers it. Windows 98 SE under QEMU wrote the same jobs; the test
compares SHA-256 of each job with them, the PostScript without the line of its
creation date. Generic / Text Only stopped at StartDoc before, and Notepad's
lines were clipped to the page instead of the box of each string.

    python3 tools/test_print_programs_host.py [--no-build] [--keep]
"""
from __future__ import annotations

import argparse
import hashlib
import re
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import win98_c  # noqa: E402
from test_device_manager_host import failures, host  # noqa: E402

PS = 'Apple LaserWriter II NT'
TTY = 'Generic / Text Only'
TEXT = b'Hello printer from Notepad\r\nSecond line\r\n'
WORDPAD = 'C:\\Program Files\\Accessories\\WORDPAD.EXE'
# (name, printer, program, command, SHA-256 of what Windows 98 SE wrote).
CASES = [
    ('notepad-ps', PS, 'C:\\WINDOWS\\NOTEPAD.EXE', 'NOTEPAD.EXE /p C:\\PRTEST.TXT',
     '577e59188e361c684a1da158e0ce58cd1db47e31498ad8e66029da7993d5d23f'),
    ('wordpad-ps', PS, WORDPAD, 'WORDPAD.EXE /p C:\\PRTEST.TXT',
     'e70901e2685035874276b4dc2395d5bd2d32d4d1b2519d1ad534537b39ffff6c'),
    ('pictures-ps', PS, WORDPAD, 'WORDPAD.EXE /p C:\\PICT.RTF',
     '02f8504beb83e7e892e746a0641915219996320050dc9910fca9d780d095bac7'),
    ('test-page-ps', PS, 'C:\\WINDOWS\\RUNDLL32.EXE', 'RUNDLL32.EXE MSPRINT2.DLL,RUNDLL_PrintTestPage ' + PS,
     '1268c19e19359ce1507e90da849408207bf83ad5de0ed6e50051b18d4bd1ee7b'),
    ('notepad-text', TTY, 'C:\\WINDOWS\\NOTEPAD.EXE', 'NOTEPAD.EXE /p C:\\PRTEST.TXT',
     '1c461b8b7dd61310dc89af8e3b34dc7806c3d56cd5914b1a3f82c740d08b7b2f'),
    ('wordpad-text', TTY, WORDPAD, 'WORDPAD.EXE /p C:\\PRTEST.TXT',
     'bf8ad611ad10c5aa61cb7acc82537ac3bd9f807c51f0ba6a21e83613d8234e98'),
    ('pictures-text', TTY, WORDPAD, 'WORDPAD.EXE /p C:\\PICT.RTF',
     'bf39840e8ab9b5341202ad7d01d493a81c2b4969e3b902b5bcc75fb875bf69b9'),
    ('test-page-text', TTY, 'C:\\WINDOWS\\RUNDLL32.EXE', 'RUNDLL32.EXE MSPRINT2.DLL,RUNDLL_PrintTestPage ' + TTY,
     '0379d87cf913baa70fad2f1b81c296cb0dc34f3bcacd23a7146d79f6d0fcd042'),
]


def picture_rtf():
    """The RTF of the measurement: a line, a 32 by 32 DIB, a line in Arial, a
    metafile of a rectangle, an ellipse and a line, a last line."""
    import struct
    rows = []
    for y in range(32):
        row = bytearray()
        for x in range(32):
            c = (0, 0, 0) if x == y or x == 31 - y else ((255, 255, 0) if (x // 8 + y // 8) % 2 else (0, 128, 255))
            row += bytes(c)
        rows.append(bytes(row))
    dib = struct.pack('<IiiHHIIiiII', 40, 32, 32, 1, 24, 0, 0, 0, 0, 0, 0) + b''.join(rows)

    def record(function, *words):
        return struct.pack('<IH', 3 + len(words), function) + struct.pack('<%dh' % len(words), *words)
    records = (record(0x020B, 0, 0) + record(0x020C, 100, 100) +
               struct.pack('<IH', 7, 0x02FC) + struct.pack('<HIH', 0, 0x00C0C0C0, 0) + record(0x012D, 0) +
               struct.pack('<IH', 8, 0x02FA) + struct.pack('<HhhI', 0, 3, 0, 0) + record(0x012D, 1) +
               record(0x041B, 90, 90, 10, 10) + record(0x0418, 80, 80, 20, 20) + record(0x0214, 10, 10) +
               record(0x0213, 90, 90) + struct.pack('<IH', 3, 0))
    meta = struct.pack('<HHHIHIH', 1, 9, 0x300, (18 + len(records)) // 2, 2, 8, 0) + records

    def hexs(data):
        return '\n'.join(data[i:i + 64].hex() for i in range(0, len(data), 64))
    text = ('{\\rtf1\\ansi\\deff0{\\fonttbl{\\f0\\froman Times New Roman;}{\\f1\\fswiss Arial;}}\n'
            '\\f0\\fs24 Text before the pictures, in Times New Roman 12.\\par\n'
            '{\\pict\\dibitmap0\\picw32\\pich32\\picwgoal1440\\pichgoal1440\n' + hexs(dib) + '}\\par\n'
            '{\\f1\\fs20 Between the pictures, in Arial 10.}\\par\n'
            '{\\pict\\wmetafile8\\picw2540\\pich2540\\picwgoal1440\\pichgoal1440\n' + hexs(meta) + '}\\par\n'
            'Text after the pictures.\\par\n}\n')
    return text.replace('\n', '\r\n').encode('ascii')


def main():
    parser = argparse.ArgumentParser(description=__doc__.split('\n', 1)[0])
    parser.add_argument('--no-build', action='store_true')
    parser.add_argument('--keep', action='store_true', help='keep the run folders with their clone of C:')
    parser.add_argument('cases', nargs='*', help='run only these cases')
    arguments = parser.parse_args()
    pristine = win98_c.use_pristine()
    out = neo98.output_directory('print-programs-host')
    out.mkdir(parents=True, exist_ok=True)
    binary = ROOT / 'build/native-app/neo98-host' if arguments.no_build else build_host()
    checks = {}

    def check(name, condition, detail=''):
        checks[name] = bool(condition)
        print(('ok  ' if condition else 'FAIL'), name, flush=True)
        if not condition and detail:
            print('    ', detail)

    for name, printer, program, command, digest in CASES:
        if arguments.cases and name not in arguments.cases:
            continue

        def prepare(run, printer=printer):
            from test_support import require_printer_inputs
            require_printer_inputs()
            subprocess.run([sys.executable, str(ROOT / 'tools/install_printer.py'), '--drive-c', str(run / 'c'),
                            '--registry', str(run / 'c.registry'), '--tree', str(run / 'c'), '--model', printer,
                            '--port', 'FILE:'], check=True, stdout=subprocess.DEVNULL)
            (run / 'c' / 'PRTEST.TXT').write_bytes(TEXT)
            (run / 'c' / 'PICT.RTF').write_bytes(picture_rtf())
        steps = ['0:wait=#32770|Print To File', '1.0:type=C:\\OUT.PRN', '2.0:key=0d', '14.0:tops=2']
        code, text, run = host(binary, out, name, program, command, steps, 40, pristine, win98_c.journal(pristine),
                               prepare=prepare, keep=True)
        check(f'{name}: no crash or call the host does not carry', not failures(text) and 'CRASHREPORT' not in text)
        files = [path for path in (run / 'c').iterdir() if path.name.upper() == 'OUT.PRN']
        job = files[0].read_bytes() if files else b''
        job = re.sub(rb'%%CreationDate: [^\r\n]*', b'%%CreationDate:', job)
        found = hashlib.sha256(job).hexdigest()
        check(f'{name}: the job is the bytes Windows 98 wrote ({len(job)} bytes)', found == digest, found)
        if not arguments.keep:
            shutil.rmtree(run / 'c', ignore_errors=True)
    print(f'{sum(checks.values())}/{len(checks)} checks pass, {out}')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    sys.exit(main())
