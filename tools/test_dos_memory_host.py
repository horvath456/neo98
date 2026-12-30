#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The memory a DOS program is given in an MS-DOS window and the DPMI host
behind it, compared with Windows 98 SE.

tools/dos_memory_fixture.c starts tools/dos_dpmi_fixture.asm without a PIF
(the memory, then a DPMI client of 16 bits and one of 32 bits) and with
PIFs of conventional memory 256, 512 and 640 KB, XMS 2048, 1024 KB and
none, the environment's size and DPMI 2048 and 1024 KB. Windows 98 answered,
measured with the same programs (docs/DOS-WINDOW-MEMORY.md):

- INT 12h and the top of the program's block: the PIF's conventional
  memory counted from paragraph B00h (300 KB for 256);
- XMS 3.00 of a driver 3.5Fh with the HMA (DOS's): free memory and blocks
  within the PIF's size, the highest address after it; None leaves the
  driver with nothing;
- the environment: TMP, TEMP, PROMPT, winbootdir, PATH, COMSPEC, windir,
  and the program's block of it as large as its strings and its name; a PIF
  with an environment size runs the program through COMMAND.COM, which
  adds CMDLINE;
- a DPMI host 0.9 in every box: the selectors, descriptors, DOS memory,
  vectors, exceptions, translation services and callbacks of INT 31h as
  the table below has them, INT 21h with pointers translated.

What depends on the machine is not compared: addresses of memory, the
segments DOS gives, the processor, the amounts of free memory, the
offsets of the host's handlers. Neo98's machine has its own DOS (5.0, where
Windows 98 has 7.10) and a Sound Blaster (BLASTER in the environment).

    build/analysis-venv/bin/python tools/test_dos_memory_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    _missing = [_t for _t in ['i686-w64-mingw32-gcc', 'nasm'] if not _shutil.which(_t)]
    if _missing:  # the fixtures are built with them; docs/BUILDING.md
        print('SKIP: needs ' + ', '.join(_missing))
        _sys.exit(77)

import os
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import win98_c  # noqa: E402

# Windows 98 SE, the lines of C:\DPMI.OUT of the two DPMI clients.
WINDOWS98_AUTO = {
    'pm_entry': '0097,008f,008f,009f,cbaffffe,0292',
    'pm_env': '00a7',
    'pm_lar': '0000fa00,0000f300,0000f300,0000f300,0000f200,',
    'f0400': '005a,000d,0004,0870',
    'f0000': '00b7,0008',
    'f000b': '0000f200.00000000',
    'f0007': '0007,00012345',
    'f0008': '0008,000ff201.2345ffff',
    'f0009': '0009,004ff201.2345ffff',
    'f0008_big': '!0008,004ff201.2345ffff',
    'f000a': '00c7,0000f200.b0e0ffff',
    'f000c': '000c,0000f234.5678ffff',
    'f0001': '0001,0001,0001,0001,',
    'f0002': '00b7,00b7,00bf,0000f200.0400ffff',
    'f0004': '0004,0005,',
    'f000d': '000d,',
    'f0101': '0101,!0101,',
    'f0100_max': '!0008,84c7',
    'f0202': '003b:000003d0,003b:000003e8,003b:000003ba,003b:000003be,003b:000003c2,003b:000003ea,003b:000003ec,003b:00000000!',
    'f0300': '0300,0a07,0b0e,3002,0000,0000',
    'f0301': '0301,11111234,0000',
    'f0302': '0302,5678,3002',
    'f0301_stack': '0301,1111,2222,fcb2,0b0e',
    'f0303': '0303,fda8:2097,0301,0001,4242,4343,0304,',
    'f0305': '0024,fcbc:2f57,003b:0218',
    'f0501': '0501,82771000,82771000,6789,0503,827d8000,827d8000,0502,',
    'f0501_max': '!0501,',
    'f0600': '0600,0601,!0602,!0603,!0702,!0703,',
    'f0604': '0604,00001000',
    'f0900': '0001,0000,0000,0001',
    'f0a00': '!0a00,008f:1000',
    'f0b00': '0b00,0b01,',
    'f_other': '0034,0e01,!0c00,!0d00,!0700,!0401,1b39,!0000,',
    'pm_int21': '07ea,003b:03b0,0006,009f,0003',
    'f0203': '0203,0203,0203,0001,0006,0b0f,0000,003b,0097,008f,0001,000d,c08e,fffc,003b,0097,008f,',
    'f0205': '0205,0003',
}
WINDOWS98_WIDE = {
    'pm_entry': '008f,0087,0087,0097,0000fffe,0202',
    'pm_env': '009f',
    'pm_lar': '0000fa00,0040f300,0040f300,0040f300,0040f200,',
    'f0400': '005a,000d,0004,0870',
    'f0000': '00b7,0008',
    'f000b': '0000f200.00000000',
    'f0007': '0007,00012345',
    'f0008': '0008,000ff201.2345ffff',
    'f0009': '0009,004ff201.2345ffff',
    'f0008_big': '!0008,004ff201.2345ffff',
    'f000a': '00a7,0000f200.b0e0ffff',
    'f000c': '000c,0000f234.5678ffff',
    'f0001': '0001,0001,0001,0001,',
    'f0002': '00a7,00a7,00b7,0000f200.0400ffff',
    'f0004': '0004,0005,',
    'f000d': '000d,',
    'f0101': '0101,!0101,',
    'f0100_max': '!0008,84c7',
    'f0202': '003b:000003d0,003b:000003e8,003b:000003ba,003b:000003be,003b:000003c2,003b:000003ea,003b:000003ec,003b:00000000!',
    'f0300': '0300,0a07,0b0e,3002,0000,0000',
    'f0301': '0301,11111234,0000',
    'f0302': '0302,5678,3002',
    'f0301_stack': '0301,1111,2222,fcb2,0b0e',
    'f0303': '0303,fda8:2097,0301,0001,4242,4343,0304,',
    'f0305': '0024,fcbc:2f57,003b:0218',
    'f0501': '0501,82771000,82771000,6789,0503,827d8000,827d8000,0502,',
    'f0501_max': '!0501,',
    'f0600': '0600,0601,!0602,!0603,!0702,!0703,',
    'f0604': '0604,00001000',
    'f0900': '0001,0000,0000,0001',
    'f0a00': '!0a00,0087:1000',
    'f0b00': '0b00,0b01,',
    'f_other': '0034,0e01,!0c00,!0d00,!0700,!0401,1b39,!0000,',
    'pm_int21': '07ea,003b:03b0,0006,0097,0003',
    'f0203': '0203,0203,0203,0001,0006,0b0f,0000,003b,008f,0087,0001,000d,c08e,fffc,003b,008f,0087,',
    'f0205': '0205,0003',
}
# The fields of each line that do not depend on the machine: indices into
# the comma-separated values, all of them where a line is not named. A
# descriptor ("hhhhhhhh.llllllll") is compared without its base.
FIELDS = {
    'pm_entry': (0, 1, 2, 3),
    'f0400': (0, 1, 3),
    'f000a': (0, 1),
    'f0100_max': (0,),
    'f0202': 'selectors',
    'f0300': (0, 4, 5),
    'f0302': (0, 1),
    'f0301_stack': (0, 1, 2),
    'f0303': (0, 2, 3, 4, 5, 6),
    'f0305': (0,),
    'f0501': (0, 3, 4, 7),
    'f_other': (0, 1, 2, 3, 4, 5, 7),
    'pm_int21': (2, 3, 4),
}
# The memory of the PIF cases, as Windows 98 answered.
MEMORY = {
    'low.int12': '012c', 'low.psp_top': '4b00', 'low.xms': '0300,035f,0001,0800,0800,0000',
    'low.xms_88': '00000800,0000,00000800,0030ffff', 'low.hma': '0000,0091',
    'mid.int12': '022c', 'mid.psp_top': '8b00', 'mid.xms': '0300,035f,0001,0400,0400,0000',
    'mid.xms_88': '00000400,0000,00000400,0020ffff',
    'none.int12': '0280', 'none.xms': '0300,035f,0001,0000,0000,0000', 'none.xms_88': '00000000,0000,00000000,0010ffff',
    'plain.int12': '0280', 'plain.hma': '0000,0091',
    # Without a limit the program's block ends at A000h.
    'plain.psp_top': 'a000', 'none.psp_top': 'a000',
}
WINDOWS_VARIABLES = ['TMP', 'TEMP', 'PROMPT', 'winbootdir', 'PATH', 'COMSPEC', 'windir']


def descriptor_part(value):
    """A descriptor without its base: the attributes and the limit."""
    if '.' not in value:
        return value
    high, low = value.split('.', 1)
    try:
        return f'{int(high, 16) & 0x00ffff00:08x}.{int(low, 16) & 0xffff:04x}'
    except ValueError:
        return value


def compared(key, value):
    fields = value.split(',')
    which = FIELDS.get(key)
    if which == 'selectors':
        return ','.join(f.split(':')[0] + ('!' if f.endswith('!') else '') for f in fields)
    if which:
        fields = [fields[i] if i < len(fields) else '' for i in which]
    return ','.join(descriptor_part(f) for f in fields)


def run(out, binary):
    drive = out / 'c'
    shutil.rmtree(drive, ignore_errors=True)
    subprocess.run([*__import__('test_support').CLONE, f'{win98_c.use_pristine()}/.', str(drive)], check=True)
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    for name in ('DOSMEM.EXE', 'DPMIT.COM'):
        shutil.copy(out / name, drive / name)
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='900',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'), NEO98_KEYMAP='US')
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(key, None)
    log_path = out / 'log.txt'
    with log_path.open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\DOSMEM.EXE', '--quiet',
                        '--desktop', '800x600', '--system-tree', str(drive), '--drive-c', str(drive),
                        '--registry', str(out / 'c.registry'), '--crash-report-dir', str(out / 'reports')],
                       cwd=out, env=env, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=1200)
    written = win98_c.path('C:\\DOSMEM.TXT', drive)
    got = dict(line.split('=', 1) for line in (written.read_text(errors='replace').splitlines() if written else [])
               if '=' in line)
    shutil.rmtree(drive, ignore_errors=True)
    return got, log_path


def main():
    out = neo98.output_directory('dos-memory')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    subprocess.run(['nasm', '-f', 'bin', str(ROOT / 'tools/dos_dpmi_fixture.asm'), '-o', str(out / 'DPMIT.COM')],
                   check=True)
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/dos_memory_fixture.c'),
                    '-ffreestanding', '-fno-builtin', '-nostartfiles', '-nostdlib', '-Wl,-e,_mainCRTStartup',
                    '-mwindows', '-luser32', '-lkernel32', '-lgdi32', '-o', str(out / 'DOSMEM.EXE')], check=True)
    got, log = run(out, binary)
    checks = {}

    def check(label, mine, value):
        checks[label if mine == value else f'{label}\n      got      {mine}\n      expected {value}'] = mine == value

    for key, value in MEMORY.items():
        check(f'{key}: as in Windows 98', got.get(key), value)
    for case in ('plain', 'auto', 'wide', 'low', 'mid', 'none'):
        # The environment's block is as large as its strings and the name.
        env = got.get(f'{case}.env', '').split(',')
        name = got.get(f'{case}.env_program', '')
        if len(env) == 4:
            size, used = int(env[1], 16), int(env[2], 16)
            check(f'{case}: the environment block fits its strings and {name}', size, (used + 2 + len(name) + 1 + 15) // 16 * 16)
        names = [entry.split('=', 1)[0] for entry in got.get(f'{case}.env_text', '').split('|') if '=' in entry]
        check(f'{case}: the variables of Windows 98 in its order', [n for n in names if n in WINDOWS_VARIABLES],
              WINDOWS_VARIABLES)
        check(f'{case}: CMDLINE only where the PIF sets the environment\'s size', 'CMDLINE' in names, case in ('low', 'mid'))
    check('plain: INT 2Fh AX=1687h as in Windows 98 (AX, BX, DX, SI)',
          [got.get('plain.dpmi_1687', '').split(',')[i] for i in (0, 1, 3, 4)] if got.get('plain.dpmi_1687') else None,
          ['0000', '0001', '005a', '0029'])
    for case, table in (('auto', WINDOWS98_AUTO), ('wide', WINDOWS98_WIDE)):
        check(f'{case}: the client ran to its end', got.get(f'{case}.complete'), None)
        for key, value in table.items():
            mine = got.get(f'{case}.{key}')
            check(f'{case}.{key}: as in Windows 98', compared(key, mine) if mine is not None else None, compared(key, value))
        check(f'{case}: a file named in protected mode was created (INT 21h translated)', got.get(f'{case}.xlat'), '1')
    for case, limit in (('low', '00200000'), ('mid', '00100000')):
        info = got.get(f'{case}.f0500', '').split(',')
        check(f'{case}: 0500h, the largest block of the PIF\'s DPMI size', info[1] if len(info) > 1 else None, limit)
    for label, passed in checks.items():
        print('ok  ' if passed else 'FAIL', label, flush=True)
    if not all(checks.values()):
        print('    log:', log)
    print(f'dos memory host: {sum(checks.values())} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    sys.exit(main())
