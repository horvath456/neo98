#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""What the DPMI host of an MS-DOS window translates and answers beyond the
functions of files and directories, compared with Windows 98 SE.

tools/dos_dpmi_api_fixture.c starts tools/dos_dpmi_api_fixture.asm in MS-DOS
windows: the EMS driver, a 16-bit and a 32-bit client (virtual memory, DPMI
1.0, INT 21h, INT 10h and INT 33h with pointers in protected mode, a mouse
event handler of protected mode), DOS's own answers and the mouse's
alternate handlers in real mode, the long file names on C: and on D: (a
plain host directory), and clients that end in other ways than INT 21h
AH=4Ch in protected mode, with the box Windows shows when it ends one
(docs/DOS-WINDOW-MEMORY.md).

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
    'm0024': '0024,0830,0400',
    'm0018': '0018,0019,0022,00bf:2126',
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
    'm0018': (0, 1, 2),
}

# Windows 98 SE in real mode (the case "dosrm"), measured on its own disk:
# the volume's serial number and label, its size and the segment of the
# program are the machine's and are left out (DOSRM_PARTS).
DOSRM = {
    'r6501': '01b5,0029,0126000100b501000024000000002c002e002d003a000002006b0dc9002c0000000000000000000000',
    'r65xx': '01b5,!0001,01b5,01b5,01b5,01b5,01b5,6541,41,0001,',
    'r6601': '6601,01b5,01b5',
    'r5e00': '0000,0000,20202020202020202020202020202000',
    'r4408': '0001,0000,0840',
    'r440d66': '440d,00004cb8a5604e454f39382020202020204641543332202020,440d,00004cb8a5604e454f39382020202020204641543332202020',
    'r440d60': '0000,0005010008020000020820000200020000f8f70f3f0080000008000000f83f00' + '23' * 48 +
               ',0000,0105010008020000020820000200020000f8f70f3f0080000008000000f83f00' + '23' * 48,
    'r440d4860': '0000,0105010008020000020820000200000000f800003f0080000008000000f83f00f70f0000000000000200000001000600'
                 '0000000000000000000000002323232323232323232323232323232323232323',
    'r7303': '7303,2c0000000800000000020000fc240700fefa0700e0273900f0d73f00fc240700fefa07000000000000000000',
    'r71a0': '0200,4006,00ff,0104,FAT32',
    'r3000': '!0a07,ff00,0000,!3306,0a07,1000',
}


def bytes_of(hex_text, keep):
    """The bytes of a dump at the offsets `keep` (ranges), as hex."""
    return ''.join(hex_text[2 * a:2 * b] for a, b in keep)


def dosrm_part(key, value):
    """What of a line of "dosrm" is compared."""
    if value is None:
        return None
    fields = value.split(',')
    if key == 'r6501' and len(fields) > 2:
        # The pointer of the table of capitals (at 25) is the machine's.
        fields[2] = bytes_of(fields[2], [(0, 25), (29, 41)])
    if key == 'r440d66':
        # The serial number is the volume's.
        fields = [f if i % 2 == 0 else f[:4] + f[12:] for i, f in enumerate(fields)]
    if key in ('r440d60', 'r440d4860'):
        # The cylinders, the sectors of a FAT and of the volume are its size.
        keep = [(0, 4), (6, 18), (20, 28)] + ([(36, 60)] if key == 'r440d4860' else [(32, 0x50)])
        fields = [f if i % 2 == 0 else bytes_of(f, keep) for i, f in enumerate(fields)]
    if key == 'r7303' and len(fields) > 1:
        fields[1] = bytes_of(fields[1], [(0, 12), (36, 44)])
    return ','.join(fields)


def handlers(value, program):
    """A line of the mouse with every far pointer of the program named by its
    handler: h the one of 0014h, a1 to a8 the alternate ones (one RETF each,
    in a row after h), 0000:0000 as it is."""
    base = program.find(b'\xcb' * 9) + 0x100

    def name(m):
        if m.group(0) == '0000:0000':
            return m.group(0)
        at = int(m.group(2), 16) - base
        return 'h' if at == 0 else f'a{at}' if 0 < at < 9 else 'SEG:' + m.group(2)
    return re.sub(r'([0-9a-f]{4}):([0-9a-f]{4})', name, value or '')


# The long file names in real mode on C: and on D:, as Windows 98 answered
# them on its drive (in protected mode, l7139 to l7156 above, and in real
# mode for the case "lfnC"): DRIVE is the letter.
LFN_DRIVE = {
    'ld71a0': '0200,4006,00ff,0104,FAT32',
    'ld7139': '3900,',
    'ld716c': '0006,0002',
    'ld714e': 'h,00000020,00000005,A Long File Name.text,ALONGF~1.TEX,',
    'ld7160': '6000,DRIVE:\\LONGFO~1\\ALONGF~1.TEX,6000,DRIVE:\\Long Folder Name\\A Long File Name.text,',
    'ld7143': '0020,0020',
    'ld7156': '5600,h,00000020,00000005,Another Long Name.text,ANOTHE~1.TEX,4100,3a00,',
}

# The box Windows 98 showed for a client it ended (endZ, endF), in the
# DOS window at 22,22 or 44,44: its place 52 and 75 from the window's,
# its size, styles and owner; after Details>> 256 high, the button kept.
# The mouse in real mode (dosrm): 0014h exchanged twice after a reset; the
# alternate handlers (r3318, filled in below). SEG is the program's segment.
DOSRM_MOUSE = {
    'r3314': 'ffff,0000:0000,0000,h,001f,',
    'r3318': '0018,0019/0022/a1,ffff/0000/0000:0000,0018,0018,0018,ffff,0018,0019/0022/a4,0018,0018,ffff,0018,'
             '0019/0030/a8,0019/0084/a6,0019/0030/a8,0019/0030/a8,',
}

BOX_TEXTS = ('|This program has performed an illegal operation and will be terminated.  Quit all programs, and then '
             'restart your computer.|If the program consistently encounters problems, click the Start button, then '
             "select Help, Troubleshooting, and 'If you have trouble running MS-DOS programs'.|OK|&Details>>|")
BOX_REASONS = {'endZ': 'The program encountered a general protection exception.',
               'endF': 'The program encountered a general protection exception.',
               'endU': 'The program tried to execute an invalid instruction.'}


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
    tree, drive, other = out / 'tree', out / 'c', out / 'd'
    for folder in (tree, drive, other):
        shutil.rmtree(folder, ignore_errors=True)
    subprocess.run([*__import__('test_support').CLONE, f'{win98_c.use_pristine()}/.', str(tree)], check=True)
    drive.mkdir()
    # D: a plain host directory, which DOSBox's drive keeps (long names too).
    other.mkdir()
    if tree.is_symlink() or drive.is_symlink() or other.is_symlink():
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
                        '--drive', f'D={other}',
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
    # Windows 98 was measured on German time; the host turns UTC into the time of its own zone (71A7h).
    os.environ['TZ'] = 'Europe/Berlin'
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
        # 0018h keeps the client's selector and offset as they are; 0019h
        # gives them back (Windows 98: those of 0014h).
        alternate = (got.get(f'{case}.m0018') or ',,,').split(',')[3:4]
        check(f'{case}: 0019h gives back the selector and offset of 0018h',
              alternate, (got.get(f'{case}.m0014') or ',,,').split(',')[3:4])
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
    program = (out / 'DPMIAPI.COM').read_bytes()
    # DOS's own answers in real mode.
    if not only or only == 'dosrm':
        for key, value in DOSRM.items():
            check(f'dosrm.{key}: as in Windows 98', dosrm_part(key, got.get(f'dosrm.{key}')), dosrm_part(key, value))
        # Windows 98 gave 029Ah, 029Bh, 029Ch, 029Dh, 029Eh in one boot and
        # 02FDh, 02FEh, 0206h, 0208h, 021Ch in another: large numbers, none
        # used again after 71A1h ended it.
        handles = [v for v in (got.get('dosrm.r714e') or '').split(',') if v]
        numbers = [int(v.lstrip('!'), 16) for v in handles if v != '71a1']
        check('dosrm.r714e: search handles are large numbers, none used again',
              (len(numbers) == 5 and min(numbers) >= 0x200 and len(set(numbers)) == 5, handles[3:4]), (True, ['71a1']))
        for key, value in DOSRM_MOUSE.items():
            mine = got.get(f'dosrm.{key}')
            check(f'dosrm.{key}: as in Windows 98', handlers(mine, program), value)
    # The long file names on C: and on D:.
    for letter in 'CD':
        case = f'lfn{letter}'
        if only and only != case:
            continue
        for key, value in LFN_DRIVE.items():
            check(f'{case}.{key}: as in Windows 98', got.get(f'{case}.{key}'), value.replace('DRIVE', letter))
    # The box of a client Windows ends: its texts, the reason and the place,
    # where it stands, its owner, Details>>.
    places = {'endZ': program.find(b'\xb4\x00\xcd\x21') + 0x104,   # after INT 21h AH=00h
              'endF': program.find(b'\xb8\xff\x0f\x8e\xc0') + 0x103,  # MOV ES,AX
              'endU': program.find(b'\x0f\x0b\xb8\x25\x4c') + 0x100}  # UD2
    for case, reason in BOX_REASONS.items():
        if only and only != case:
            continue
        box = got.get(f'{case}.box') or ''
        check(f'{case}: the box of Windows 98', box,
              f'DPMIAPI{BOX_TEXTS}{reason}|Fault location:|Interrupts in service:|0097:{places[case]:04X}|None')
        geometry = got.get(f'{case}.box_rect') or ''
        tty = got.get(f'{case}.box_tty') or ''
        at = [int(v) for v in re.findall(r'-?\d+', geometry.split(' ')[0])[:2]]
        tty_at = [int(v) for v in re.findall(r'-?\d+', tty.split(' ')[0])[:2]]
        check(f'{case}: the box stands at 52,75 from the window, 366 x 171',
              ([a - b for a, b in zip(at, tty_at)] if len(at) == 2 and len(tty_at) == 2 else None,
               geometry.split(' ')[0].split(',')[-1] if geometry else None), ([52, 75], '366x171'))
        check(f'{case}: its styles, owned by the window',
              ' '.join(geometry.split(' ')[1:11]), 'style 94c800c4 ex 10101 owned 1 by_tty 1 parent 1')
        check(f'{case}: the window stays, disabled', tty.split(' title')[0].split(' ', 1)[-1], 'visible 1 iconic 0 enabled 0')
        details = got.get(f'{case}.box_details') or ''
        check(f'{case}: Details>> makes it 256 high, the button stays',
              (details.split(' ')[0].split(',')[-1] if details else None, details.endswith('button &Details>>')),
              ('366x256', True))
    for case in ('endZ', 'endT', 'endF', 'endU'):
        if only and only != case:
            continue
        # Windows ended the DOS box ("This program has performed an illegal
        # operation"): the parent never went on.
        check(f'{case}: the DOS box ends with the child', (got.get(f'{case}.complete'), got.get(f'{case}.child')), ('0', None))
    log_text = log.read_text(errors='replace')
    for what in ('INT 21h AH=00h', 'INT 20h', 'exception 0d', 'exception 06'):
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
