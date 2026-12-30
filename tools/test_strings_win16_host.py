#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The string functions of the 16-bit KERNEL and USER as Windows answers them.

tools/strings_win16_fixture.asm calls lstrcpy, lstrcat, lstrlen, lstrcpyn,
lstrcmp, lstrcmpi, AnsiUpper, AnsiLower, AnsiUpperBuff, AnsiLowerBuff,
AnsiNext and AnsiPrev: every character through the case functions, the sort
rank of every character under lstrcmp and lstrcmpi, pairs of strings, null
pointers and a selector that is none. Its lines were measured in Windows 98
SE and 95 OSR2 under QEMU (tools/measure_original.py) and are those below;
the run here, on a copy of drive C:, must give the same lines. Only the
bytes at linear 0, which a null pointer reads in Windows (the real mode
interrupt table, of another machine there), may differ.

KERNEL's and USER's functions of this kind run as 16-bit code of Neo98's own
(tools/win16_string_code.asm, docs/WIN16-STRINGS.md): the run must make
none of these calls through a gate (the host logs the first call of each
gate), and src/win16_string_code.h must be the assembly (when nasm is
there).

    build/analysis-venv/bin/python tools/test_strings_win16_host.py [--no-build]
"""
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
import win16_fixture  # noqa: E402
import win98_c  # noqa: E402

EXPECTED98 = [
    'upper='
    '000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f202122232425262728292a2b2c2d2e2f'
    '303132333435363738393a3b3c3d3e3f404142434445464748494a4b4c4d4e4f505152535455565758595a5b5c5d5e5f'
    '604142434445464748494a4b4c4d4e4f505152535455565758595a7b7c7d7e7f808182838485868788898a8b8c8d8e8f'
    '909192939495969798998a9b8c9d9e9fa0a1a2a3a4a5a6a7a8a9aaabacadaeafb0b1b2b3b4b5b6b7b8b9babbbcbdbebf'
    'c0c1c2c3c4c5c6c7c8c9cacbcccdcecfd0d1d2d3d4d5d6d7d8d9dadbdcdddedfc0c1c2c3c4c5c6c7c8c9cacbcccdcecf'
    'd0d1d2d3d4d5d6f7d8d9dadbdcddde9f,ax61=ab41,dx61=0000',
    'lower='
    '000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f202122232425262728292a2b2c2d2e2f'
    '303132333435363738393a3b3c3d3e3f406162636465666768696a6b6c6d6e6f707172737475767778797a5b5c5d5e5f'
    '606162636465666768696a6b6c6d6e6f707172737475767778797a7b7c7d7e7f808182838485868788899a8b9c8d8e8f'
    '909192939495969798999a9b9c9d9effa0a1a2a3a4a5a6a7a8a9aaabacadaeafb0b1b2b3b4b5b6b7b8b9babbbcbdbebf'
    'e0e1e2e3e4e5e6e7e8e9eaebecedeeeff0f1f2f3f4f5f6d7f8f9fafbfcfdfedfe0e1e2e3e4e5e6e7e8e9eaebecedeeef'
    'f0f1f2f3f4f5f6f7f8f9fafbfcfdfeff,ax61=ab61,dx61=0000',
    'ustr='
    '0102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f202122232425262728292a2b2c2d2e2f30'
    '3132333435363738393a3b3c3d3e3f404142434445464748494a4b4c4d4e4f505152535455565758595a5b5c5d5e5f60'
    '4142434445464748494a4b4c4d4e4f505152535455565758595a7b7c7d7e7f808182838485868788898a8b8c8d8e8f90'
    '9192939495969798998a9b8c9d9e9fa0a1a2a3a4a5a6a7a8a9aaabacadaeafb0b1b2b3b4b5b6b7b8b9babbbcbdbebfc0'
    'c1c2c3c4c5c6c7c8c9cacbcccdcecfd0d1d2d3d4d5d6d7d8d9dadbdcdddedfc0c1c2c3c4c5c6c7c8c9cacbcccdcecfd0'
    'd1d2d3d4d5d6f7d8d9dadbdcddde9f,pointer=1',
    'lstr='
    '0102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f202122232425262728292a2b2c2d2e2f30'
    '3132333435363738393a3b3c3d3e3f406162636465666768696a6b6c6d6e6f707172737475767778797a5b5c5d5e5f60'
    '6162636465666768696a6b6c6d6e6f707172737475767778797a7b7c7d7e7f808182838485868788899a8b9c8d8e8f90'
    '9192939495969798999a9b9c9d9effa0a1a2a3a4a5a6a7a8a9aaabacadaeafb0b1b2b3b4b5b6b7b8b9babbbcbdbebfe0'
    'e1e2e3e4e5e6e7e8e9eaebecedeeeff0f1f2f3f4f5f6d7f8f9fafbfcfdfedfe0e1e2e3e4e5e6e7e8e9eaebecedeeeff0'
    'f1f2f3f4f5f6f7f8f9fafbfcfdfeff,pointer=1',
    'ubuf='
    '0102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f202122232425262728292a2b2c2d2e2f30'
    '3132333435363738393a3b3c3d3e3f404142434445464748494a4b4c4d4e4f505152535455565758595a5b5c5d5e5f60'
    '4142434445464748494a4b4c4d4e4f505152535455565758595a7b7c7d7e7f808182838485868788898a8b8c8d8e8f90'
    '9192939495969798998a9b8c9d9e9fa0a1a2a3a4a5a6a7a8a9aaabacadaeafb0b1b2b3b4b5b6b7b8b9babbbcbdbebfc0'
    'c1c2c3c4c5c6c7c8c9cacbcccdcecfd0d1d2d3d4d5d6d7d8d9dadbdcdddedfc0c1c2c3c4c5c6c7c8c9cacbcccdcecfd0'
    'd1d2d3d4d5d6f7d8d9dadbdcddde9f,pointer=255',
    'lbuf='
    '0102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f202122232425262728292a2b2c2d2e2f30'
    '3132333435363738393a3b3c3d3e3f406162636465666768696a6b6c6d6e6f707172737475767778797a5b5c5d5e5f60'
    '6162636465666768696a6b6c6d6e6f707172737475767778797a7b7c7d7e7f808182838485868788899a8b9c8d8e8f90'
    '9192939495969798999a9b9c9d9effa0a1a2a3a4a5a6a7a8a9aaabacadaeafb0b1b2b3b4b5b6b7b8b9babbbcbdbebfe0'
    'e1e2e3e4e5e6e7e8e9eaebecedeeeff0f1f2f3f4f5f6d7f8f9fafbfcfdfedfe0e1e2e3e4e5e6e7e8e9eaebecedeeeff0'
    'f1f2f3f4f5f6f7f8f9fafbfcfdfeff,pointer=255',
    'rank='
    '000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f202122232425262728292a2b2c2d2ec1'
    'c2c3c4c5c6c7c8c9ca2f303132333435cbcdcfd1d3d5d7d9dbdddfe1e3e5e7e9ebedeff1f3f5f7f9fbfd363738393a3b'
    'ccced0d2d4d6d8dadcdee0e2e4e6e8eaeceef0f2f4f6f8fafcfe3c3d3e3f404142434445464748494a4b4c4d4e4f5051'
    '52535455565758595a5b5c5d5e5f606162636465666768696a6b6c6d6e6f707172737475767778797a7b7c7d7e7f8083'
    '8587898b8d8f91939597999b9d9fa1a3a5a7a9abadaf81b2b4b6b8babcbe828486888a8c8e90929496989a9c9ea0a2a4'
    'a6a8aaacaeb0b1b3b5b7b9bbbdbfc0',
    'equal='
    '010101010101010101010101010101010101010101010101010101010101010101010101010101010101010101010101'
    '010101010101010101010101010101010101010101010101010101010101010101010101010101010101010101010101'
    '010101010101010101010101010101010101010101010101010101010101010101010101010101010101010101010101'
    '010101010101010101010101010101010101010101010101010101010101010101010101010101010101010101010101'
    '010101010101010101010101010101010101010101010101010101010101010101010101010101010101010101010101'
    '010101010101010101010101010101',
    'ranki='
    '000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f202122232425262728292a2b2c2d2ec1'
    'c2c3c4c5c6c7c8c9ca2f303132333435cbcdcfd1d3d5d7d9dbdddfe1e3e5e7e9ebedeff1f3f5f7f9fbfd363738393a3b'
    'cbcdcfd1d3d5d7d9dbdddfe1e3e5e7e9ebedeff1f3f5f7f9fbfd3c3d3e3f404142434445464748494a4b4c4d4e4f5051'
    '52535455565758595a5b5c5d5e5f606162636465666768696a6b6c6d6e6f707172737475767778797a7b7c7d7e7f8083'
    '8587898b8d8f91939597999b9d9fa1a3a5a7a9abadaf81b2b4b6b8babcbe82838587898b8d8f91939597999b9d9fa1a3'
    'a5a7a9abadafb1b2b4b6b8babcbec0',
    'equali='
    '010101010101010101010101010101010101010101010101010101010101010101010101010101010101010101010101'
    '010101010101010101010101010101010202020202020202020202020202020202020202020202020202010101010101'
    '020202020202020202020202020202020202020202020202020201010101010101010101010101010101010101010101'
    '010101010101010101010101010101010101010101010101010101010101010101010101010101010101010101010102'
    '020202020202020202020202020202020202020202020102020202020202010202020202020202020202020202020202'
    '020202020202010202020202020201',
    'pair "a" "A" cmp=1 cmpi=0',
    'pair "A" "a" cmp=-1 cmpi=0',
    'pair "Ab" "aB" cmp=-1 cmpi=0',
    'pair "aB" "Ab" cmp=1 cmpi=0',
    'pair "abc" "ab" cmp=1 cmpi=1',
    'pair "ab" "abc" cmp=-1 cmpi=-1',
    'pair "" "" cmp=0 cmpi=0',
    'pair "" "a" cmp=-1 cmpi=-1',
    'pair "co-op" "coop" cmp=-1 cmpi=-1',
    'pair "A1" "a1" cmp=-1 cmpi=0',
    'pair "\xe9" "E" cmp=-1 cmpi=-1',
    'pair "Stra\xdfe" "STRASSE" cmp=-1 cmpi=-1',
    'pair "a_b" "aBc" cmp=-1 cmpi=-1',
    'pair "\xc4b" "\xe4B" cmp=-1 cmpi=0',
    'pair "x\xff" "x\x9f" cmp=1 cmpi=1',
    'pair "Z" "\xc0" cmp=1 cmpi=1',
    'null cmp(0,a)=-1 cmp(a,0)=1 cmp(0,0)=0 cmpi(0,a)=-1 cmpi(a,0)=1',
    'copy cpy=25df:0388 buffer=25df:0388 cat=25df:0388 len=10',
    'cpyn n=0 buffer=2323232323232323 answer=0000:0000',
    'cpyn n=1 buffer=0023232323232323 answer=25df:0388',
    'cpyn n=2 buffer=6800232323232323 answer=25df:0388',
    'cpyn n=5 buffer=68656c6c00232323 answer=25df:0388',
    'cpyn n=9 buffer=68656c6c6f002323 answer=25df:0388',
    'copy len(0)='
    '3 len(bad)=0 ax,dx: cpy(b,0)=0388,25df cpy(0,s)=0000,0000 cat(b,0)=0388,25df cpyn0=0000,0000',
    'copy after=9e0fc968656c6c6f',
    'null ax,dx: next(0)=0001,0000 cat(0,e)=0000,0000 cpyn(0,e,1)=0000,0000',
    'next s=0134 next=0135 atend=0136 prev(s,s)=0134 prev(s,s+2)=0135',
    'DONE16',
]

# The entries that run as 16-bit code; none of them may reach a gate, whose
# first call the host logs as "WIN16 KERNEL.88 ...".
CODE = ('WIN16 KERNEL.88 ', 'WIN16 KERNEL.89 ', 'WIN16 KERNEL.90 ', 'WIN16 KERNEL.353 ', 'WIN16 USER.430 ',
        'WIN16 USER.431 ', 'WIN16 USER.432 ', 'WIN16 USER.471 ', 'WIN16 USER.472 ', 'WIN16 USER.473 ')


def normal(line, selector):
    """The line with the selector of the program's data as DS."""
    return re.sub(r'\b' + selector + r'\b', 'DS', line) if selector else line


def selector_of(lines):
    for line in lines:
        found = re.match(r'copy cpy=([0-9a-f]{4}):', line)
        if found:
            return found.group(1)
    return None


def main():
    pristine = win98_c.use_pristine()
    out = neo98.output_directory('strings-win16')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    checks = {}
    if shutil.which('nasm'):
        check = subprocess.run([sys.executable, str(ROOT / 'tools/win16_string_code.py'), '--check'],
                               capture_output=True, text=True)
        checks['src/win16_string_code.h is tools/win16_string_code.asm'] = check.returncode == 0
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    win16_fixture.assemble(ROOT / 'tools/strings_win16_fixture.asm', out / 'STR16.EXE', 'STR16',
                           neo98.tool_environment(), modules=('KERNEL', 'USER'), stack=0x2000)
    drive = out / 'c'
    subprocess.run([*__import__('test_support').CLONE, f'{pristine}/.', str(drive)], check=True)
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    shutil.copyfile(out / 'STR16.EXE', drive / 'STR16.EXE')
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='120',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    for name in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(name, None)
    try:
        with (out / 'log.txt').open('wb') as log:
            subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\STR16.EXE', '--quiet',
                            '--system-tree', str(drive), '--drive-c', str(drive), '--registry',
                            str(out / 'c.registry'), '--crash-report-dir', str(out / 'reports')],
                           cwd=out, env=env, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL,
                           timeout=180)
        written = win98_c.path('C:\\STR16.TXT', drive)
        got = written.read_bytes().decode('latin1').replace('\r', '').splitlines() if written else []
    finally:
        shutil.rmtree(drive, ignore_errors=True)
    expected = EXPECTED98
    mine, theirs = selector_of(got), selector_of(expected)
    failed = 0
    for index, line in enumerate(expected):
        have = got[index] if index < len(got) else None
        want = normal(line, theirs)
        have = normal(have, mine) if have is not None else None
        if want.startswith('copy len(0)='):
            # lstrlen(NULL) counts the bytes at linear 0 of the machine.
            want, have = (re.sub(r'len\(0\)=\d+ ', '', x) if x else x for x in (want, have))
        if want.startswith('copy after='):
            # lstrcpy(buffer, NULL) put those bytes in front of "hello".
            okay = have is not None and have.startswith('copy after=') and '68656c6c6f' in have
        else:
            okay = have == want
        failed += not okay
        print(f"{'ok  ' if okay else 'FAIL'} {line[:100]}")
        if not okay:
            print(f'     Neo98: {have}')
    log = (out / 'log.txt').read_text(errors='replace').splitlines()
    gates = [line for line in log if any(line.startswith(entry) for entry in CODE)]
    checks['no call of these functions went through a gate'] = not gates and any(
        line.startswith('WIN16 KERNEL.') for line in log)
    for name, okay in checks.items():
        print(f"{'ok  ' if okay else 'FAIL'} {name}")
        failed += not okay
    if gates:
        print('     gates:', gates[:5])
    total = len(expected) + len(checks)
    if failed:
        print(f'16-bit strings: {failed} of {total} checks failed; logs in {out}')
        return 1
    print(f'16-bit strings: all {total} checks as Windows 98 SE answers them')
    return 0


if __name__ == '__main__':
    sys.exit(main())
