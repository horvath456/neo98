#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""EM_FMTLINES of a multi-line edit, from a 32-bit and from a 16-bit program.

tools/fmtlines_fixture.c gives a wrapping edit 100 pixels wide a text of
several soft lines and writes, after each step, the answer, the text's length
(GetWindowTextLength and GetWindowText), the line count, the start and length
of line 1, the selection and the text. EXPECTED is the same program in
Windows 95 OSR2; Windows 98 SE answers every line the same.

- EM_FMTLINES(TRUE) puts CR CR LF into the text at each soft break as the
  edit has laid it out then and answers 1; the text's length and
  GetWindowText count the three characters, and the lines start behind them.
- It is no lasting mode: text typed or set afterwards, and text of an edit
  that got EM_FMTLINES(TRUE) while empty, gets no CR CR LF, and an edit made
  wider keeps the ones it has.
- EM_FMTLINES(FALSE) takes every CR CR LF out of the text, also one the
  program set itself, and answers 0.
- The selection keeps its numbers both ways, also where the text moved
  under it: EM_GETSEL answers what it answered before. Neo98 moved it with
  the text.
- EM_SETSEL and EM_GETSEL of a long text: Neo98 counted the line breaks in
  the first 4095 characters only, so a selection behind them came back
  wrong.
- A single-line edit answers 0 and keeps its text.

Neo98 failed the program on EM_FMTLINES (Notepad with Word Wrap on sends it
when it starts, tools/test_notepad_wrap_host.py).

tools/fmtlines_win16_fixture.asm does EM_FMTLINES(TRUE) and FALSE as
WM_USER+24 from a 16-bit program; Windows 95 and 98 have one edit control
for both kinds of program, so its records are those of the 32-bit lines
"on" and "removed".

    build/analysis-venv/bin/python tools/test_fmtlines_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    _missing = [_t for _t in ['i686-w64-mingw32-gcc', 'nasm'] if not _shutil.which(_t)]
    if _missing:  # this test builds its fixtures with them; docs/BUILDING.md
        print('SKIP: needs ' + ', '.join(_missing))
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
import win16_fixture  # noqa: E402
import win98_c  # noqa: E402

EXPECTED = r'''
before=answer 0|length 40,40|lines 3|line1 14,13|sel 0,0|text one two three four five six\r\nseven eight
on=answer 1|length 43,43|lines 3|line1 17,13|sel 0,0|text one two three \r\r\nfour five six\r\nseven eight
typed=answer 0|length 59,59|lines 5|line1 17,13|sel 59,59|text one two three \r\r\nfour five six\r\nseven eight nine ten eleven
wider=answer 0|length 59,59|lines 4|line1 17,13|sel 59,59|text one two three \r\r\nfour five six\r\nseven eight nine ten eleven
settext=answer 0|length 35,35|lines 2|line1 23,12|sel 0,0|text alpha beta gamma delta epsilon zeta
off=answer 0|length 35,35|lines 2|line1 23,12|sel 0,0|text alpha beta gamma delta epsilon zeta
created=answer 1|length 27,27|lines 2|line1 14,13|sel 0,0|text one two three four five six
single=answer 0|length 27,27|lines 1|line1 0,27|sel 0,0|text one two three four five six
removed=answer 0|length 40,40|lines 3|line1 14,13|sel 40,40|text one two three four five six\r\nseven eight
given=answer 0|length 16,16|lines 3|line1 6,3|sel 0,0|text one\r\r\ntwo\r\nthree
given.off=answer 0|length 13,13|lines 2|line1 8,5|sel 0,0|text onetwo\r\nthree
removed.range=answer 0|length 40,40|lines 3|line1 14,13|sel 20,25|text one two three four five six\r\nseven eight
removed.inside=answer 0|length 40,40|lines 3|line1 14,13|sel 15,15|text one two three four five six\r\nseven eight
inserted.range=answer 1|length 43,43|lines 3|line1 17,13|sel 20,25|text one two three \r\r\nfour five six\r\nseven eight
inserted.end=answer 1|length 43,43|lines 3|line1 17,13|sel 40,40|text one two three \r\r\nfour five six\r\nseven eight
long=length 5000|sel 4990,4995
done=1
'''

# The 16-bit program's two records: answer, length, lines, start of line 1,
# text; the values of "on" and "removed" above.
EXPECTED16 = [
    ('on', 1, 43, 3, 17, b'one two three \r\r\nfour five six\r\nseven eight'),
    ('off', 0, 40, 3, 14, b'one two three four five six\r\nseven eight'),
]


def run(binary, out, drive, program, deadline):
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE=str(deadline),
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(key, None)
    name = program.split('\\')[-1].split('.')[0].lower()
    with (out / f'log-{name}.txt').open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', program, '--quiet',
                        '--system-tree', str(drive), '--drive-c', str(drive), '--registry', str(out / 'c.registry'),
                        '--crash-report-dir', str(out / 'reports')], cwd=out, env=env, stdout=log,
                       stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=deadline + 120)


def main():
    pristine = win98_c.use_pristine()
    out = neo98.output_directory('fmtlines')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = out / 'c'
    subprocess.run([*__import__('test_support').CLONE, f'{pristine}/.', str(drive)], check=True)
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    # Built as for the real Windows under QEMU: no SSE, subsystem 4.0.
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/fmtlines_fixture.c'), '-ffreestanding',
                    '-fno-builtin', '-nostartfiles', '-nostdlib', '-Wl,-e,_mainCRTStartup', '-mwindows',
                    '-march=pentium', '-mno-sse', '-mno-mmx', '-Wl,--major-subsystem-version,4',
                    '-lkernel32', '-luser32', '-lgdi32', '-o', str(drive / 'FMTL.EXE')], check=True)
    win16_fixture.assemble(ROOT / 'tools/fmtlines_win16_fixture.asm', out / 'FMTL16.EXE', 'FMTL16')
    shutil.copyfile(out / 'FMTL16.EXE', drive / 'FMTL16.EXE')
    run(binary, out, drive, 'C:\\FMTL.EXE', 60)
    run(binary, out, drive, 'C:\\FMTL16.EXE', 30)
    written = win98_c.path('C:\\FMTL\\RESULT.TXT', drive)
    got = written.read_text(errors='replace').splitlines() if written else []
    written16 = win98_c.path('C:\\FMTL16.TXT', drive)
    data16 = written16.read_bytes() if written16 else b''
    (out / 'result.txt').write_text('\n'.join(got) + '\n')
    shutil.rmtree(drive, ignore_errors=True)
    want = EXPECTED.strip().splitlines()
    checks = {'the 32-bit program ran to its end': 'done=1' in got}
    for i, line in enumerate(want):
        if line == 'done=1':
            continue
        have = got[i] if i < len(got) else None
        name = line.split('=', 1)[0]
        checks[name if have == line else f'{name}\n      got      {have}\n      expected {line}'] = have == line
    checks[f'no more lines than in Windows ({len(got)} of {len(want)})'] = len(got) == len(want)
    checks['the 16-bit program wrote its records'] = len(data16) == 144
    for index, (name, *values) in enumerate(EXPECTED16):
        record = data16[index * 72:index * 72 + 72]
        have = list(struct.unpack_from('<4H', record)) + [record[8:].split(b'\0')[0]] if len(record) == 72 else None
        label = f'16-bit {name}'
        checks[label if have == values else f'{label}\n      got      {have}\n      expected {values}'] = have == values
    for name, passed in checks.items():
        print('ok  ' if passed else 'FAIL', name, flush=True)
    if not all(checks.values()):
        print('    result:', out / 'result.txt', ' logs:', out)
    print(f'fmtlines host: {sum(map(bool, checks.values()))} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    raise SystemExit(main())
