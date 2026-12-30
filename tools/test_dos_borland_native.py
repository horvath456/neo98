#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""DOS programs of Borland's 16-bit DOS extender run as DOS programs.

Borland Pascal 7 and Borland C++ keep their protected mode programs in NE
files, the format of 16-bit Windows programs. The DOS stub starts RTM.EXE,
which loads the image under DPMI and is the module RTM the image imports.
Tyrian (FILE0001.EXE, SETUP.EXE) is one. The DOS window handed the file to
Windows, whose loader found no RTM.DLL, and the window closed.

- An NE file that imports RTM runs its stub in the DOS machine; one that
  imports USER goes to Windows (tools/build_dosbox_pure.py, patch_execute).
- The process loader decides the same (Win98Ne::IsDosExtended).
- INT 21h AH=50h, 51h and 62h in protected mode speak of selectors both ways
  (tools/dos_dpmi_psp_fixture.asm), as RTM.EXE needs it.

    build/analysis-venv/bin/python tools/test_dos_borland_native.py
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    _missing = [_t for _t in ['clang++', 'nasm'] if not _shutil.which(_t)]
    if _missing:
        print('SKIP: needs ' + ', '.join(_missing))
        _sys.exit(77)

import re
import struct
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(ROOT / 'tools'))
import neo98  # noqa: E402
from test_dosbox_pure_core import build_probe  # noqa: E402

MEANINGS = {42: 'as expected', 1: 'no DPMI host', 2: 'no memory for the host', 3: 'the switch to protected mode failed',
            0x10: '51h gave no selector of the PSP', 0x11: 'DOS has another PSP after 50h',
            0x12: "51h or 62h gave no selector of another program's PSP", 0x13: 'DOS did not get its PSP back'}
CHECK = r'''
#include "win98_ne_image.h"
#include <stdio.h>
int main(int argc, char **argv)
{
    for (int i = 1; i < argc; ++i) {
        FILE *f = fopen(argv[i], "rb"); static unsigned char b[65536]; const unsigned n = (unsigned)fread(b, 1, sizeof b, f); fclose(f);
        printf("%d", Win98Ne::IsImage(b, n) ? Win98Ne::IsDosExtended(b, n) ? 2 : 1 : 0);
        // Every shorter piece of the file is read inside its bounds (ASan).
        for (unsigned k = 0; k < n; ++k) { unsigned char *p = new unsigned char[k ? k : 1]; for (unsigned j = 0; j < k; ++j) p[j] = b[j]; Win98Ne::IsDosExtended(p, k); delete[] p; }
    }
    puts("");
}
'''


def ne_program(modules):
    """An NE file importing `modules`; its DOS stub ends with exit code 42."""
    stub = bytes.fromhex('b82a4ccd21')
    head = bytearray(0x40)
    names, references = b'\0', b''
    for name in modules:
        references += struct.pack('<H', len(names))
        names += bytes([len(name)]) + name.encode()
    ne = bytearray(0x40)
    ne[0:2] = b'NE'
    struct.pack_into('<H', ne, 0x1e, len(modules))
    struct.pack_into('<HH', ne, 0x28, 0x40, 0x40 + len(references))
    ne[0x36] = 1
    at = 0x40 + 0x10
    body = stub.ljust(0x10, b'\0') + bytes(ne) + references + names
    size = (0x40 + len(body) + 511) & ~511
    struct.pack_into('<2sHHHHHHHHHHHHH', head, 0, b'MZ', 0, size // 512, 0, 4, 0, 0xffff, 0, 0x400, 0, 0, 0, 0x40, 0)
    struct.pack_into('<I', head, 0x3c, at)
    return (bytes(head) + body).ljust(size, b'\0')


def main():
    out = ROOT / 'build/dos-borland'
    drive = out / 'drive-c'
    drive.mkdir(parents=True, exist_ok=True)
    files = {'BORLAND.EXE': ne_program(['KERNEL', 'KERNEL', 'RTM']), 'WINDOWS.EXE': ne_program(['KERNEL', 'USER', 'RTMX'])}
    for name, data in files.items():
        (drive / name).write_bytes(data)
    subprocess.run(['nasm', '-f', 'bin', '-o', str(drive / 'DPMIPSP.COM'), str(ROOT / 'tools/dos_dpmi_psp_fixture.asm')], check=True)
    failed = 0

    def check(text, good, detail=''):
        nonlocal failed
        failed += not good
        print(('ok   ' if good else 'FAIL ') + text + (f': {detail}' if not good else ''))

    (out / 'check.cpp').write_text(CHECK)
    subprocess.run(['clang++', '-std=c++17', '-O1', '-fsanitize=address,undefined', '-I', str(ROOT / 'src'), str(out / 'check.cpp'),
                    '-o', str(out / 'check')], check=True, env=neo98.tool_environment())
    kinds = subprocess.run([str(out / 'check'), *(str(drive / name) for name in files)], capture_output=True, text=True)
    check('the process loader tells the two NE files apart', kinds.stdout.strip() == '21', kinds.stdout + kinds.stderr[-600:])
    (ROOT / 'build/native-app').mkdir(parents=True, exist_ok=True)
    binary, _ = build_probe(ROOT / 'build/native-app')
    for name, windows in (('BORLAND.EXE', False), ('WINDOWS.EXE', True), ('DPMIPSP.COM', False)):
        result = subprocess.run([str(binary), '--drive', f'C={drive}', '--command', name, '--seconds', '30'],
                                capture_output=True, text=True, timeout=300, cwd=ROOT)
        (out / f'{name}.log').write_text(result.stdout + result.stderr)
        run = re.search(r'^DOSBOX PROBE first .* finished=(\d) exit=(\d+) crashed=(\d)', result.stdout, re.M)
        code = int(run[2]) if run and run[1] == '1' and run[3] == '0' else None
        started = f'DOSVM windows program="C:\\{name}"' in result.stdout
        if windows:
            check(f'{name} goes to Windows', started and code == 0, f'started={started} exit={code}')
        else:
            check(f'{name} runs in the DOS machine', not started and code == 42,
                  f'started={started} {MEANINGS.get(code, f"exit {code}")}, see {out}')
    print(f'DOS BORLAND {"FAIL" if failed else "PASS"}')
    return 1 if failed else 0


if __name__ == '__main__':
    raise SystemExit(main())
