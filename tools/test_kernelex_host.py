#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""KernelEx stays off instead of stopping MPREXE.EXE at the start of Windows.

KernelEx changes the code of Microsoft's KERNEL32.DLL, which Neo98 does not
have (docs/KNOWN-GAPS.md). tools/kernelex_fixture.c loads a DLL with its name
and one of its exports, whose entry point faults as KernelEx's does; the
loader refuses it without calling the entry point.

    build/analysis-venv/bin/python tools/test_kernelex_host.py [--no-build]
"""
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if not _shutil.which('i686-w64-mingw32-gcc'):  # docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
        _sys.exit(77)

import argparse
import re
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import plain_fixture  # noqa: E402

SOURCE = 'kernelex_fixture.c'


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--no-build', action='store_true')
    parser.add_argument('--binary', type=Path)
    args = parser.parse_args()
    out = neo98.output_directory('kernelex')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = args.binary or (ROOT / 'build/native-app/neo98-host' if args.no_build else build_host())
    drive = plain_fixture.drive_for(out)
    plain_fixture.build(SOURCE, drive / 'KEXTEST.EXE')
    for name, defines in (('KERNELEX.DLL', ['-DFAULT']), ('OTHER.DLL', [])):
        subprocess.run(['i686-w64-mingw32-gcc', '-shared', '-Os', '-nostdlib', '-DLIBRARY', *defines,
                        str(ROOT / 'tools' / SOURCE), '-Wl,-e,_DllMain@12', '-o', str(drive / name)],
                       env=neo98.tool_environment(), check=True)
    _, log = plain_fixture.run(out, binary, drive, 'C:\\KEXTEST.EXE', 'C:\\KEXTEST.TXT', seconds=60)
    code = re.search(r'NEO98 HOST exited code=(\d+)', log)
    passed = bool(code) and code[1] == '0' and 'CRASHREPORT ' not in log
    print(f'KERNELEX {"PASS" if passed else "FAIL"}:', f'exit code {code[1]}' if code else log[-600:])
    return 0 if passed else 1


if __name__ == '__main__':
    raise SystemExit(main())
