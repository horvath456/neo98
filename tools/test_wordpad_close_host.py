#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""WordPad closed in the usual ways, with and without a document, a changed
document, and after the foreground went to another program and came back.

tools/wordpad_close_fixture.c starts WordPad (MFC 4.2) once per case under
Explorer, without a file, with a text file, with a letter typed, and with
CreateProcess(path, NULL), and closes it with a posted WM_CLOSE, File > Exit
(ID_APP_EXIT), a click on the close box or Alt+F4, after the foreground went
to another program and came back or not; it answers No when WordPad asks to
save. Windows 98 SE under QEMU ends WordPad with exit code 0 in every case
and asks only for the changed document. CreateProcess(path, NULL) hands the
child the path in quotes when it holds a space: Neo98 handed it over bare,
WordPad looked for the document "Files\\Accessories\\WORDPAD.EXE", said it
could not find it, and a WM_CLOSE posted under that message closed the
frame and crashed WordPad (exception C0000005 at 0000000A).

    build/analysis-venv/bin/python tools/test_wordpad_close_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
        _sys.exit(77)

import shutil
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import shell_fixture  # noqa: E402
import win98_c  # noqa: E402

CLOSES = ('post', 'exit', 'box', 'altf4')
DOCUMENTS = ('new', 'file', 'changed', 'noargs')
# The command line of CreateProcess in Windows 98 SE: lpApplicationName in
# quotes when it holds a space and lpCommandLine is NULL, as given otherwise.
COMMAND_LINES = [
    'cmdline=["C:\\WPCLOSE\\A B\\WPCLOSE.EXE"]',
    'cmdline.given=[x y]',
    'cmdline.empty=[]',
    'cmdline.plain=[C:\\WPCLOSE\\WPCLOSE.EXE]',
    'cmdline.short=[C:\\WPCLOSE\\AB~1\\WPCLOSE.EXE]',
]


def expected():
    rows = ['start=1', *COMMAND_LINES]
    for close in CLOSES:
        for document in DOCUMENTS:
            for switch in ('', '.switch'):
                rows.append(f'{close}.{document}{switch}=F,1,{int(document == "changed")},exit0')
    return rows + ['done=1']


def main():
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    win98_c.use_pristine()
    out = neo98.output_directory('wordpad-close')
    shutil.rmtree(out, ignore_errors=True)
    got, log = shell_fixture.run(out, binary, 'wordpad_close_fixture.c', 'WPCLOSE.EXE', 'WPCLOSE', seconds=420)
    reports = sorted(p.name for p in (out / 'reports').glob('*')) if (out / 'reports').is_dir() else []
    checks = {}
    want = expected()
    for i, row in enumerate(want):
        have = got[i] if i < len(got) else None
        checks[row + ('' if have == row else f'\n      got {have}')] = have == row
    checks[f'no more lines than in Windows ({len(got)} of {len(want)})'] = len(got) == len(want)
    checks['no crash report' if not reports else f'no crash report\n      got {", ".join(reports)}'] = not reports
    for check, passed in checks.items():
        print('ok  ' if passed else 'FAIL', check, flush=True)
    if not all(checks.values()):
        print('    result:', out / 'result.txt', ' log:', out / 'host.log')
    print(f'wordpad close host: {sum(map(bool, checks.values()))} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    raise SystemExit(main())
