#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Messages that leave the thread or the process of their sender.

tools/parent_thread_fixture.c: a child window tells a parent of another
thread of its creation, its end, its cursor and its text; the window
procedure of the parent runs in the parent's own thread (Hover! crashed).
tools/notify_string_fixture.c: a program announces a changed section of
WIN.INI with SendNotifyMessage and ends; the window of another process still
reads the name (Explorer crashed when a screen saver was applied).

    build/analysis-venv/bin/python tools/test_message_owner_host.py [--no-build] [--binary HOST]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixtures are built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
        _sys.exit(77)

import argparse
import re
import shutil
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import plain_fixture  # noqa: E402

FIXTURES = {'PARENT': 'parent_thread_fixture.c', 'NOTIFY': 'notify_string_fixture.c'}


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--no-build', action='store_true')
    parser.add_argument('--binary', type=Path)
    args = parser.parse_args()
    out = neo98.output_directory('message-owner')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = args.binary or (ROOT / 'build/native-app/neo98-host' if args.no_build else build_host())
    drive = plain_fixture.drive_for(out)
    failures = []
    for name, source in FIXTURES.items():
        plain_fixture.build(source, drive / f'{name}.EXE')
        _, log = plain_fixture.run(out, binary, drive, f'C:\\{name}.EXE', f'C:\\{name}.TXT', seconds=60)
        code = re.search(r'NEO98 HOST exited code=(\d+)', log)
        passed = bool(code) and code[1] == '0' and 'CRASHREPORT ' not in log
        print('ok  ' if passed else 'FAIL', source, f'exit code {code[1]}' if code else log[-600:], flush=True)
        if not passed:
            failures.append(name)
    print(f'MESSAGE OWNER {"FAIL" if failures else "PASS"}: {len(FIXTURES)} programs')
    return 1 if failures else 0


if __name__ == '__main__':
    raise SystemExit(main())
