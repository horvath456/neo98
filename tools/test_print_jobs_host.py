#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The rarer parts of printing against Windows 98 SE.

tools/print_jobs_fixture.c runs, one process each, on Apple LaserWriter II NT
(PSCRIPT) and Generic / Text Only (UNIDRV with TTY.DRV): GetDeviceCaps of
every index and the page escapes; a document with QUERYESCSUPPORT of 130
numbers through Escape and ExtEscape and the escapes the drivers know (the
font block of GETEXTENDEDTEXTMETRICS, ENUMPAPERBINS, the PostScript
escapes, PASSTHROUGH recorded on the banding printer); ResetDC outside a
document, inside a page and between pages to landscape and back; a document
that bands itself (DI_APPBANDING, NEXTBAND). tools/print_jobs_windows98.txt
holds what Windows 98 SE answered (one boot under QEMU, 30 November 2026)
and the sha256 of each job without its %%CreationDate line; the answers and
the jobs must be the same, but for the lines KNOWN names.

    build/analysis-venv/bin/python tools/test_print_jobs_host.py [--no-build] [--keep]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if _sys.platform != 'linux':
        print('SKIP: this test requires the Linux host')
        _sys.exit(77)
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
        _sys.exit(77)

import argparse
import hashlib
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
import win98_c  # noqa: E402
from test_device_manager_host import failures, host  # noqa: E402

REFERENCE = ROOT / 'tools/print_jobs_windows98.txt'
PRINTERS = {'P': ('PSCRIPT', 'Apple LaserWriter II NT'), 'T': ('TTY', 'Generic / Text Only')}
PARTS = {'caps': None, 'esc': 'ESC', 'reset': 'RES', 'band': 'BND'}
# Lines that may differ, with the reason (docs/PRINTER-DRAWING.md).
KNOWN = {
    ('escP', 'ExtEscape GETEXTENDEDTEXTMETRICS 256'): 'GDI.EXE answers it itself for a TrueType font from the '
                                                      "font's outline metrics; Neo98 does not, and answers 0",
}


def reference():
    answers, jobs, key = {}, {}, None
    for line in REFERENCE.read_text().splitlines():
        if line.startswith('== job '):
            _, _, name, size, digest = line.split()
            jobs[name] = (int(size), digest)
        elif line.startswith('== '):
            key = line[3:]
            answers[key] = []
        elif key:
            answers[key].append(line)
    return answers, jobs


def undated(data: bytes):
    data = re.sub(rb'%%CreationDate:[^\n]*\n', b'', data)
    return len(data), hashlib.sha256(data).hexdigest()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--no-build', action='store_true')
    ap.add_argument('--keep', action='store_true')
    args = ap.parse_args()
    out = neo98.output_directory('print-jobs-host')
    out.mkdir(parents=True, exist_ok=True)
    binary = ROOT / 'build/native-app/neo98-host' if args.no_build else build_host()
    exe = out / 'PRJOBS.EXE'
    plain_fixture.build('print_jobs_fixture.c', exe, libraries=('kernel32', 'user32', 'gdi32', 'winspool'))
    pristine = win98_c.use_pristine()
    want, jobs = reference()
    checks = []

    def check(name, ok, detail=''):
        checks.append(ok)
        print(('ok  ' if ok else 'FAIL'), name, flush=True)
        if not ok and detail:
            print('    ', detail)

    for part, job in PARTS.items():
        for code, (driver, device) in PRINTERS.items():
            name = f'{part}{code}'

            def prepare(run):
                from test_support import require_printer_inputs
                require_printer_inputs()
                for model, port in (('Generic / Text Only', 'LPT1:'), ('Apple LaserWriter II NT', 'FILE:')):
                    subprocess.run([sys.executable, str(ROOT / 'tools/install_printer.py'), '--drive-c',
                                    str(run / 'c'), '--registry', str(run / 'c.registry'), '--tree', str(run / 'c'),
                                    '--model', model, '--port', port], check=True, stdout=subprocess.DEVNULL)
                (run / 'c' / 'MEAS').mkdir(exist_ok=True)
                shutil.copy(exe, run / 'c' / 'MEAS' / 'PRJOBS.EXE')
            command = f'C:\\MEAS\\PRJOBS.EXE {part}|{driver}|{device}|{code}'
            rc, text, folder = host(binary, out, name, 'C:\\MEAS\\PRJOBS.EXE', command, [], 90, pristine,
                                    win98_c.journal(pristine), prepare=prepare, keep=True)
            check(f'{name}: no crash or call the host does not carry', not failures(text) and 'CRASHREPORT' not in text,
                  failures(text)[:2])
            result = folder / 'c' / 'MEAS' / f'{name}.TXT'
            got = result.read_text(errors='replace').replace('\r', '').splitlines() if result.is_file() else []
            expected = want.get(name, [])
            known = [k for (n, k) in KNOWN if n == name]

            def keep(lines):
                kept, skip = [], False
                for line in lines:
                    if skip and line.startswith(' out '):
                        continue
                    skip = any(line.startswith(k) for k in known)
                    if not skip:
                        kept.append(line)
                return kept
            a, b = keep(expected), keep(got)
            check(f'{name}: {len(a)} answers as Windows 98 gave them', a == b and bool(a),
                  [(x, y) for x, y in zip(a, b) if x != y][:3] or (len(a), len(b)))
            if job:
                prn = folder / 'c' / 'MEAS' / f'{code}{job}.PRN'
                found = undated(prn.read_bytes()) if prn.is_file() else None
                check(f'{name}: the job is the bytes Windows 98 wrote', found == jobs.get(f'{code}{job}'), found)
            if not args.keep:
                shutil.rmtree(folder / 'c', ignore_errors=True)
    print(f'{sum(checks)}/{len(checks)} checks pass, {out}')
    return 0 if all(checks) else 1


if __name__ == '__main__':
    sys.exit(main())
