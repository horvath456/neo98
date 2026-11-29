#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The environment of the session: CONFIG.SYS and AUTOEXEC.BAT.

tools/session_environment_fixture.c writes every string of its environment,
those of a DOS program started from it (tools/session_environment_dos_fixture.asm)
and those of a 16-bit program (tools/session_win16_fixture.asm). Windows 98
SE under QEMU, the drive as Setup leaves it (CONFIG.SYS and AUTOEXEC.BAT
empty), with chosen lines in both files, and with AUTOEXEC.BAT alone: the SET
lines of CONFIG.SYS first, then IO.SYS's TMP, TEMP, PROMPT, winbootdir, PATH
and COMSPEC (from SHELL=), AUTOEXEC.BAT's SET, PATH and PROMPT each at the
end with %NAME% expanded, CMDLINE=WIN when AUTOEXEC.BAT has lines, windir
last; a TEMP whose folder does not exist becomes x's. A 16-bit program gets
the environment of the program that starts it; an MS-DOS window the
session's, whatever its starter set or handed CreateProcess. Neo98 read
neither file: every program started with IO.SYS's defaults, and an MS-DOS
window with the machine's own environment.

The MS-DOS window gets the session's strings in their order and spelling;
the machine's shell keeps its own COMSPEC and BLASTER and has its own
programs on the path (docs/ENVIRONMENT.md).

    build/analysis-venv/bin/python tools/test_session_environment_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    _missing = [_t for _t in ['i686-w64-mingw32-gcc', 'nasm'] if not _shutil.which(_t)]
    if _missing:  # the fixtures are built with them; docs/BUILDING.md
        print(f'SKIP: needs {", ".join(_missing)}')
        _sys.exit(77)

import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import plain_fixture  # noqa: E402
import win16_fixture  # noqa: E402

LONG = ';'.join('C:\\NEOLONG\\DIRECTORY%02d' % i for i in range(1, 10))
CONFIG_A = ['DEVICE=C:\\WINDOWS\\HIMEM.SYS', 'DOS=HIGH,UMB', 'FILES=60', 'BUFFERS=30', 'SET NEOCFG=from config',
            'SET NEOCFGSPACE=config  value', 'SHELL=C:\\NEOSHELL\\COMMAND.COM C:\\NEOSHELL /E:4096 /P',
            'DEVICE=C:\\NOSUCH.SYS']
AUTOEXEC_A = ['@ECHO OFF', 'SET NEOSPACE=two words  and  more', 'SET NEOTRAIL=trailing   ',
              'SET NEOEXPAND=[%NEOSPACE%]', 'SET NEOFROMCONFIG=%NEOCFG%', 'SET NEOUNDEF=a%NEONOTHING%b',
              'SET Neolower=Mixed Case', 'SET NEOEQ=a=b', 'SET TEMP=C:\\WINDOWS\\TEMP2', 'SET NEOGONE=x',
              'SET NEOGONE=', 'PATH C:\\WINDOWS;C:\\WINDOWS\\COMMAND;' + LONG, 'SET PATH=%PATH%;C:\\NEOPATH',
              'PROMPT $p$g$g', 'NOSUCH.EXE', 'SET NEOLAST=last']
AUTOEXEC_C = ['SET TEMP=C:\\NEOTEMP', 'SET TMP=C:\\NOSUCHDIR', 'SET NEOEQ=a=b', 'SET NEOAFTER=after',
              'SET NEOSPC =space before equals', 'SET NEOPCT=100%%', 'set neolow=x']
# Windows 98 SE, measured with these files (and the folders C:\NEOSHELL and
# C:\NEOTEMP).
SETUP = ['TMP=C:\\WINDOWS\\TEMP', 'TEMP=C:\\WINDOWS\\TEMP', 'PROMPT=$p$g', 'winbootdir=C:\\WINDOWS',
         'PATH=C:\\WINDOWS;C:\\WINDOWS\\COMMAND', 'COMSPEC=C:\\WINDOWS\\COMMAND.COM', 'windir=C:\\WINDOWS']
BOTH = ['NEOCFG=from config', 'NEOCFGSPACE=config  value', 'TMP=C:\\WINDOWS\\TEMP', 'winbootdir=C:\\WINDOWS',
        'COMSPEC=C:\\NEOSHELL\\COMMAND.COM', 'NEOSPACE=two words  and  more', 'NEOTRAIL=trailing   ',
        'NEOEXPAND=[two words  and  more]', 'NEOFROMCONFIG=from config', 'NEOUNDEF=ab', 'NEOLOWER=Mixed Case',
        'x' * 21, 'PATH=C:\\WINDOWS;C:\\WINDOWS\\COMMAND;' + LONG + ';C:\\NEOPATH', 'PROMPT=$p$g$g',
        'NEOLAST=last', 'CMDLINE=WIN', 'windir=C:\\WINDOWS']
AUTOEXEC_ONLY = ['PROMPT=$p$g', 'winbootdir=C:\\WINDOWS', 'PATH=C:\\WINDOWS;C:\\WINDOWS\\COMMAND',
                 'COMSPEC=C:\\WINDOWS\\COMMAND.COM', 'TEMP=C:\\NEOTEMP', 'TMP=C:\\NOSUCHDIR', 'NEOAFTER=after',
                 'NEOSPC =space before equals', 'NEOPCT=100%', 'NEOLOW=x', 'CMDLINE=WIN', 'windir=C:\\WINDOWS']
CASES = [('setup', None, None, SETUP), ('both', CONFIG_A, AUTOEXEC_A, BOTH),
         ('autoexec', None, AUTOEXEC_C, AUTOEXEC_ONLY)]


def dos_view(entries):
    """The variables as the machine's shell shows them."""
    out = {}
    for entry in entries:
        name, _, value = entry.partition('=')
        if name.upper() in ('COMSPEC', 'BLASTER') or set(entry) == {'x'}:
            continue
        out[name.rstrip().upper() if name.strip() else name] = value.rstrip()
    return out


def dos_order(entries):
    """The strings in their order and spelling, without what the machine keeps
    of its own (COMSPEC, BLASTER) and the x's of a TEMP without a folder."""
    return [entry for entry in entries
            if entry.partition('=')[0].upper() not in ('COMSPEC', 'BLASTER') and set(entry) != {'x'}]


def main():
    root = neo98.output_directory('session-environment')
    shutil.rmtree(root, ignore_errors=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    fixtures = root / 'fixtures'
    fixtures.mkdir(parents=True)
    plain_fixture.build('session_environment_fixture.c', fixtures / 'ENVFIX.EXE', ('kernel32', 'user32'))
    subprocess.run(['nasm', '-f', 'bin', '-o', str(fixtures / 'DOSENV.COM'),
                    str(ROOT / 'tools/session_environment_dos_fixture.asm')], check=True)
    win16_fixture.assemble(ROOT / 'tools/session_win16_fixture.asm', fixtures / 'W16.EXE', 'W16',
                           neo98.tool_environment(), ('KERNEL', 'USER'), stack=0x2000)
    checks = {}
    for name, config, autoexec, wanted in CASES:
        out = root / name
        out.mkdir()
        drive = plain_fixture.drive_for(out)
        (drive / 'MEAS').mkdir(exist_ok=True)
        for item in ('ENVFIX.EXE', 'DOSENV.COM', 'W16.EXE'):
            shutil.copy(fixtures / item, drive / 'MEAS' / item)
        for folder in ('NEOSHELL', 'NEOTEMP'):
            (drive / folder).mkdir(exist_ok=True)
        for file, lines in (('CONFIG.SYS', config), ('AUTOEXEC.BAT', autoexec)):
            for old in drive.iterdir():
                if old.name.upper() == file:
                    old.unlink()
            if lines is not None:
                (drive / file).write_bytes(('\r\n'.join(lines) + '\r\n').encode('latin-1'))
        got, log = plain_fixture.run(out, binary, drive, 'C:\\MEAS\\ENVFIX.EXE', 'C:\\MEAS\\ENV.TXT', 180)
        shutil.rmtree(drive, ignore_errors=True)
        environment = [line[4:] for line in got if line.startswith('env=')]
        checks[f'{name}: the environment, in order\n      ' + '\n      '.join(environment)] = environment == wanted
        dos = [line[8:] for line in got if line.startswith('dos.env=')]
        have, expected = dos_view(dos), dos_view(wanted)
        if 'PATH' in expected:
            expected['PATH'] += ';Z:\\'
        missing = {k: v for k, v in expected.items() if have.get(k) != v}
        checks[f'{name}: the MS-DOS window has the session\'s variables, not its starter\'s'
               + (f' (differs: {missing})' if missing else '')] = not missing and 'NEOSTART' not in have
        order = [entry + ';Z:\\' if entry.startswith('PATH=') else entry for entry in dos_order(wanted)]
        checks[f'{name}: the MS-DOS window has them in the session\'s order and spelling'
               + ('' if dos_order(dos) == order else f'\n      got      {dos_order(dos)}\n      expected {order}')] = \
            dos_order(dos) == order
        block = [line[13:] for line in got if line.startswith('dosblock.env=')]
        checks[f'{name}: CreateProcess\'s own block does not reach the MS-DOS window'] = \
            dos_view(block) == have and 'NEOBLOCK' not in dos_view(block)
        w16 = [line[8:] for line in got if line.startswith('w16.env=')]
        checks[f'{name}: a 16-bit program has its starter\'s environment'] = \
            w16 == wanted + ['NEOSTART=set by the starter']
        checks[f'{name}: no fault box'] = 'FAULT BOX' not in log
    for name, passed in checks.items():
        print('ok  ' if passed else 'FAIL', name, flush=True)
    if not all(checks.values()):
        print('    logs:', root)
    print(f'session environment host: {sum(map(bool, checks.values()))} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    raise SystemExit(main())
