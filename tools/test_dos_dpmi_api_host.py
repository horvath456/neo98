#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""What the DPMI host of an MS-DOS window translates and answers beyond the
functions of files and directories, compared with Windows 98 SE.

tools/dos_dpmi_api_fixture.c starts tools/dos_dpmi_api_fixture.asm in MS-DOS
windows: the EMS driver, a 16-bit and a 32-bit client (virtual memory, DPMI
1.0, INT 21h, INT 10h and INT 33h with pointers in protected mode, a mouse
event handler of protected mode), and clients that end in other ways than
INT 21h AH=4Ch in protected mode (docs/DOS-WINDOW-MEMORY.md).

    build/analysis-venv/bin/python tools/test_dos_dpmi_api_host.py [--no-build] [--dump] [--keep] [--only=CASE]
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


# Windows 98 SE, the lines of the 16-bit client (api16) and the 32-bit one
# (api32) that do not depend on the machine: compared as they are, or by the
# fields named in FIELDS (indices into the comma-separated values).
WINDOWS98 = {
    'f0401': '!0401,0000,0000,aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa',
    'f0504': '!0504,00000000,00000000',
    'f0505': '!0505,00000000,00000000',
    'f0506': '!0506,aaaa,!0507,',
    'f0508': '!0508,!0509,',
    'f050a': '!050a,00000000,825bd000',
    'f050b': '!050b,aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa',
    'f0700': '!0700,!0701,0702,0703,',
    'f0d00': '!0d00,!0d01,!0d02,!0d03,',
    'f0c00': '!0c00,',
    'f0e00': '0034,0e01,0037,0e01,0034,0e01,0035,',
    'f000e': '!000e,0002,0000000000000000,!000f,',
    'f0210': '!0210,0000:00000000,!0211,',
    'f0801': '!0801,',
    'vm_lock': '0600,',
    'vm_unlock': '0601,0600,0601,',
    'vm_free': '0502,',
    'i4400': '80d3,80d3',
    'i440d60': '0000,00050100080200000208200002000200',
    'i440c': '!0001,23232323',
    'd3800': '0001,000024000000002c002e002d003a000002006b0dc9002c0023232323232323232323',
    'd6501': '01b5,0029,0126000100b5010000240000',
    'd6502': '01b5,02fa0ac900',
    'd29': '0000,0009,03464f4f2020202020424152',
    'd60': '6023,C:\\BAR.TXT',
    'dfcb': '00ff,0000,0000,0000,0000,034643425445535420544d50',
    'l7139': '3900,',
    'l716c': '0006,0002,71a6,00000020,00000005,00000001',
    'l714e': '0273,0000,00000020,00000005,A Long File Name.text,ALONGF~1.TEX,!0012,71a1,',
    'l7160': '6000,C:\\LONGFO~1\\ALONGF~1.TEX,6000,C:\\Long Folder Name\\A Long File Name.text,6000,'
             'C:\\LONG FOLDER NAME\\A Long File Name.text',
    'l71a0': '0200,4006,00ff,0104,FAT32',
    'l7143': '0020,0020',
    'l7147': '0000,0000,Long Folder Name,0000,',
    'l71a7': '71a7,0800,2821,0000',
    'l7156': '5600,4100,3a00,!7100,',
    'v1002': '003a,003b',
    'v1009': '003a3b030405140738393a3b3c3d3e3f00',
    'v1012': '050607',
    'v1017': '112233050607',
    'v1130': '008f:7140,0010',
    'v1b00': '001b,2323232323232323',
    'v1c00': '001c,000e,001c,2323232323232323,001c',
    'v1301': '',
    'v4f00': '004f,56424532,0000,00000000,00000000,0000',
    'v4f01': '004f,23232323',
    'm0000': 'ffff,0003',
    'm0009': '0009',
    'm000c': '000c',
    'm0016': '01a3,0400000000000000,0017',
}
FIELDS = {
    'f050a': (0,),
    'i440d60': (0, 1),
    'd3800': (0, 1),
    'd6501': (1, 2),
    'd6502': (1,),
    'dfcb': (0, 1, 3, 4, 5),
    'l714e': (1, 2, 3, 4, 5, 6, 7),
    'l71a0': (1, 2, 3),
    'v1130': (1,),
    'v1c00': (0, 2, 3, 4),
    'm0016': (2,),
}


def part(key, value):
    if value is None:
        return None
    fields = value.split(',')
    if key == 'i440d60':
        fields[1] = fields[1][:8] if len(fields) > 1 else ''
    if key == 'd3800':
        fields[1] = fields[1][:36] if len(fields) > 1 else ''
    if key == 'd6502':
        fields[1] = fields[1][:2] if len(fields) > 1 else ''
    which = FIELDS.get(key)
    if which:
        fields = [fields[i] if i < len(fields) else '' for i in which]
    return ','.join(fields)


def dwords(value):
    return [int(v, 16) for v in (value or '').rstrip(',').split(',') if v]


def build_fixtures(out):
    subprocess.run(['nasm', '-f', 'bin', str(ROOT / 'tools/dos_dpmi_api_fixture.asm'), '-o', str(out / 'DPMIAPI.COM')],
                   check=True)
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', '-march=pentium', '-mno-sse', '-mno-mmx',
                    str(ROOT / 'tools/dos_dpmi_api_fixture.c'), '-ffreestanding', '-fno-builtin', '-nostartfiles',
                    '-nostdlib', '-Wl,-e,_mainCRTStartup', '-Wl,--major-subsystem-version,4',
                    '-Wl,--minor-subsystem-version,0', '-mwindows', '-luser32', '-lkernel32',
                    '-o', str(out / 'DOSAPI.EXE')], check=True)


def run(out, binary, only=None):
    # C: as Neo98 gives it: the Windows 98 tree with a folder of its own
    # above it that takes the writes (the provider's drive, which has the
    # long file names).
    tree, drive = out / 'tree', out / 'c'
    for folder in (tree, drive):
        shutil.rmtree(folder, ignore_errors=True)
    subprocess.run(['cp', '-a', '--reflink=auto', f'{win98_c.use_pristine()}/.', str(tree)], check=True)
    drive.mkdir()
    if tree.is_symlink() or drive.is_symlink():
        raise SystemExit(f'{tree} or {drive} is a link')
    for name in ('DOSAPI.EXE', 'DPMIAPI.COM'):
        shutil.copy(out / name, drive / name)
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='1200',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'), NEO98_KEYMAP='US')
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(key, None)
    log_path = out / 'log.txt'
    if only:
        (drive / 'DOSAPI.ONE').write_text(only)
    with log_path.open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\DOSAPI.EXE', '--quiet',
                        '--desktop', '800x600', '--system-tree', str(tree), '--drive-c', str(drive),
                        '--registry', str(out / 'c.registry'), '--crash-report-dir', str(out / 'reports')],
                       cwd=out, env=env, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=1500)
    written = win98_c.path('C:\\DOSAPI.TXT', drive)
    lines = written.read_text(errors='replace').splitlines() if written else []
    got = dict(line.split('=', 1) for line in lines if '=' in line)
    if '--keep' not in sys.argv:
        shutil.rmtree(drive, ignore_errors=True)
        shutil.rmtree(tree, ignore_errors=True)
    return got, lines, log_path


def main():
    out = neo98.output_directory('dos-dpmi-api')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    build_fixtures(out)
    only = next((a.split('=', 1)[1] for a in sys.argv if a.startswith('--only=')), None)
    got, lines, log = run(out, binary, only)
    if '--dump' in sys.argv:
        print('\n'.join(lines))
        print('    log:', log)
        return 0
    checks = {}

    def check(label, mine, value):
        checks[label if mine == value else f'{label}\n      got      {mine}\n      expected {value}'] = mine == value

    for case in ('api16', 'api32'):
        if only and only != case:
            continue
        check(f'{case}: the client ran to its end', got.get(f'{case}.complete'), None)
        for key, value in WINDOWS98.items():
            check(f'{case}.{key}: as in Windows 98', part(key, got.get(f'{case}.{key}')), part(key, value))
        # 0500h: a block takes linear memory but no pages until it is
        # locked; locking takes its pages from the free and the lockable
        # ones; freed, everything is as before.
        vm = [dwords(got.get(f'{case}.vm{i}')) for i in range(5)]
        if all(len(v) == 12 for v in vm):
            check(f'{case}: 0500h, the block of 4 MB takes the largest block and the free linear pages',
                  (vm[0][0] - vm[1][0], vm[0][7] - vm[1][7]), (0x400000, 0x400))
            check(f'{case}: 0500h, the block takes no free pages until it is locked', (vm[1][5], vm[2][5]), (vm[0][5], vm[0][5]))
            check(f'{case}: 0500h, locked, its pages are gone from the free, unlocked and lockable pages',
                  all(vm[2][i] - vm[3][i] >= 0x400 for i in (2, 4, 5)), True)
            check(f'{case}: 0500h, freed, as before', vm[4], vm[0])
            check(f'{case}: 0500h, the last three are -1', vm[0][9:], [0xffffffff] * 3)
        else:
            check(f'{case}: 0500h lines', [len(v) for v in vm], [12] * 5)
        # 440Dh 0866h: the media ID came into the buffer of protected mode.
        media = (got.get(f'{case}.i440d66') or ',').split(',')[1]
        check(f'{case}: 440Dh 0866h fills the buffer in protected mode', len(media) == 50 and '2323' not in media, True)
        # 34h, 52h, 32h: the pointer of real mode as a selector (16 bits:
        # the segment's, the offset as it was; 32 bits: base 0 and the
        # linear address).
        sel_ds = (got.get(f'{case}.pm_entry') or ',,').split(',')[1]
        ptrs = (got.get(f'{case}.d34_52') or ':,:').split(',')
        sels = [p.split(':')[0] for p in ptrs]
        check(f'{case}: 34h and 52h give ES a selector of their own', sels[0] != sel_ds and sels[1] != sel_ds, True)
        offset52 = int(ptrs[1].split(':')[1] or '0', 16) if ':' in ptrs[1] else -1
        if case == 'api16':
            check(f'{case}: 52h, the offset of real mode', offset52, 0x26)
        else:
            check(f'{case}: 52h, one selector of base 0 and the linear address', (sels[0] == sels[1], offset52 & 15), (True, 6))
        v1130 = (got.get(f'{case}.v1130') or ':').split(':')[0]
        check(f'{case}: 1130h keeps the client ES (no pointer comes back)', v1130, sel_ds)
        # The mouse's handler of protected mode (000Ch), called for real
        # mouse events: Windows called it three times with the client's DS
        # and a far return to the host's code selector 003Bh.
        events = (got.get(f'{case}.mouse_events') or '').split(',')
        if len(events) >= 14:
            check(f'{case}: the mouse calls the handler of protected mode', int(events[0], 16) >= 1, True)
            check(f'{case}: the handler gets the client DS', events[7], sel_ds)
            check(f'{case}: the handler returns far to the host (003Bh)', events[12 if case == 'api16' else 13], '003b')
        else:
            check(f'{case}: mouse events', events, '14 values')
        d32 = (got.get(f'{case}.d32') or ',:').split(',')[1].split(':')[0]
        check(f'{case}: 32h gives DS a selector of its own', d32 not in (sel_ds, ''), True)
    # EXEC in protected mode (a 16-bit client; Windows 98's DOSMGR faulted
    # for a 32-bit one): the child ran with the command tail, blank FCBs and
    # the parent's environment, also when the block gave none.
    if not only or only == 'api16':
        for name in ('exec_low', 'exec_env', 'exec'):
            check(f'api16: {name}, the child ran and ended with 5Ah', (got.get(f'api16.{name}') or ',').split(',')[1], '005a')
            check(f'api16: {name}, what the child got',
                  [got.get(f'api16.{name}_child.{k}') for k in ('tail', 'fcb', 'env')],
                  ['0008, C X.Y Z', '0000,           ,           ', 'TMP=C:\\WINDOWS\\TEMP'])
    # EMS (Windows 98 with EMM386 in CONFIG.SYS; without it a DOS box had
    # none, even with a PIF that asks for it): the PIF's 1024 KB are 64
    # pages in all and free, 60 after the test took 4; Auto at most 1024
    # pages free.
    if not only or only == 'emspif':
        check('emspif: 42h, the PIF\'s 1024 KB', got.get('emspif.ems_42'), '003d,0040,0040')
        check('emspif: 5901h after 4 pages were taken', (got.get('emspif.ems_59') or ',,,,').split(',')[3:5], ['003c', '0040'])
    if not only or only == 'ems':
        free = (got.get('ems.ems_42') or ',0').split(',')[1]
        check('ems: 42h, Auto has at most 1024 pages free', 0 < int(free or '0', 16) <= 0x400, True)
        check('ems: version 4.0', got.get('ems.ems_46'), '0040')
    for case in ('endN', 'endR', 'endS'):
        if only and only != case:
            continue
        code = {'endN': '0011', 'endR': '0012', 'endS': '0013'}[case]
        before = (got.get(f'{case}.before') or '').split(',')
        after = (got.get(f'{case}.after') or '').split(',')
        check(f'{case}: the child ended with its code', (got.get(f'{case}.child') or ',').split(',')[1], code)
        check(f'{case}: its vectors and memory are back, the one it set by 0201h stays', after,
              before[:4] + ['1234:5678'] + before[5:] if len(before) == 6 else None)
        check(f'{case}: a client after it gets the same selectors', (got.get(f'{case}.parent_pm') or '').split(',')[:5],
              ['0097', '008f', '00b7', '00bf', '00c7'])
        check(f'{case}: no descriptor is left of it', got.get(f'{case}.parent_lar'),
              '0000f200,' * 5 + '00000000,' * 4)
    for case in ('endZ', 'endT', 'endF'):
        if only and only != case:
            continue
        # Windows ended the DOS box ("This program has performed an illegal
        # operation"): the parent never went on.
        check(f'{case}: the DOS box ends with the child', (got.get(f'{case}.complete'), got.get(f'{case}.child')), ('0', None))
    log_text = log.read_text(errors='replace')
    for what in ('INT 21h AH=00h', 'INT 20h', 'exception 0d'):
        if not only:
            check(f'the machine ended for {what} in protected mode', f'dpmi {what}' in log_text, True)
    for label, passed in checks.items():
        print('ok  ' if passed else 'FAIL', label, flush=True)
    if not all(checks.values()):
        print('    log:', log)
    print(f'dos dpmi api host: {sum(checks.values())} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    sys.exit(main())
