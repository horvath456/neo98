#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""A view of a file mapping lies at the same address in every process.

tools/shared_view_fixture.c: process A maps a named and an unnamed mapping
of the paging file, a named mapping of a file and a part of a larger mapping,
writes a word into each view and starts B, which first reads A's addresses
as they are, without mapping anything, then maps the same objects (by name,
the unnamed one by its inherited handle). Windows 98 SE and 95 OSR2 under
QEMU: every view lies in the shared arena above 80000000h, B reads every
one of A's views at A's address before it maps anything, and B's views lie
at A's addresses; a second view of the named mapping in A is at the same
address as the first. Neo98 put a view of an unnamed mapping in memory of
its own process, where another process could not read it: a pointer into it
that a program handed to Explorer's tab control (TCM_GETITEM) crashed
Explorer.

    build/analysis-venv/bin/python tools/test_shared_view_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
        _sys.exit(77)

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import plain_fixture  # noqa: E402

KINDS = ('named', 'unnamed', 'file', 'offset')
WORDS = {'named': '41414141', 'unnamed': '41414142', 'file': '41414143', 'offset': '41414144'}


def main():
    out = neo98.output_directory('shared-view')
    out.mkdir(parents=True, exist_ok=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = plain_fixture.drive_for(out)
    (drive / 'SHVIEW').mkdir(exist_ok=True)
    plain_fixture.build('shared_view_fixture.c', drive / 'SHVIEW' / 'SHVIEW.EXE', ('kernel32', 'user32'))
    got, log = plain_fixture.run(out, binary, drive, 'C:\\SHVIEW\\SHVIEW.EXE', 'C:\\SHVIEW\\RESULT.TXT')
    lines = dict(line.split('=', 1) for line in got if '=' in line)
    def arena(value):
        return value.isdigit() and 0x80000000 <= int(value) < 0xc0000000
    checks = {}
    for kind in KINDS:
        a = lines.get(f'a.{kind}', '')
        checks[f'A\'s view of the {kind} mapping lies in the shared arena: {a}'] = arena(a)
        checks[f'B reads it at A\'s address before mapping anything: {lines.get(f"b.direct.{kind}")}'] = \
            lines.get(f'b.direct.{kind}') == f'1,{WORDS[kind]}'
        checks[f'B\'s view is at A\'s address with A\'s word: {lines.get(f"b.{kind}")}'] = \
            lines.get(f'b.{kind}') == f'{a},1,{WORDS[kind]},0'
    checks[f'a second view of the named mapping is the first: {lines.get("a.again")}'] = \
        lines.get('a.again') == f'{lines.get("a.named")},1,41414141'
    checks[f'B\'s own mapping lies in the shared arena: {lines.get("b.own")}'] = arena(lines.get('b.own', ''))
    checks[f'VirtualAlloc memory does not: {lines.get("a.private")}'] = \
        lines.get('a.private', 'x').isdigit() and int(lines['a.private']) < 0x80000000
    checks[f'what B wrote is in A\'s view: {lines.get("a.back")}'] = lines.get('a.back') == '42424242'
    checks['shared=1'] = lines.get('shared') == '1'
    checks['no crash report'] = not any((out / 'reports').glob('*')) if (out / 'reports').is_dir() else True
    for name, passed in checks.items():
        print('ok  ' if passed else 'FAIL', name, flush=True)
    if not all(checks.values()):
        print('    result:', out / 'result.txt', ' log:', out / 'log.txt')
    print(f'shared view host: {sum(map(bool, checks.values()))} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    raise SystemExit(main())
