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
that bands itself (DI_APPBANDING, NEXTBAND); on the text-only printer, whose
spool data type is EMF, on LPT1: a paused queue with a document of type
EMF, one of RAW and one with ResetDC between its pages (the spool journal of
the first is compared, the names of its page files masked), and the same
printed (the bytes that reach LPT1: and SPOOL32 playing the journal).
tools/print_jobs_windows98.txt holds what Windows 98 SE answered (boots under
QEMU, 30 November 2026) and the sha256 of each job without its
%%CreationDate line; the answers and the jobs must be the same, but for the
lines KNOWN names and those VARIABLE drops.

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
import socket
import subprocess
import sys
import threading
import time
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
PARTS = {'caps': None, 'esc': 'ESC', 'reset': 'RES', 'band': 'BND', 'spool': None, 'despool': None}
# The parts of the spooler run on the printer whose data type is EMF only.
ONLY = {'spool': 'T', 'despool': 'T'}
# Lines that change from run to run: the time a document took, and the
# queue while SPOOL32 prints (how far it got when the program looks); the
# queue has to end empty. The size of the spooler's shadow file (NNNNN.SHD)
# holds the logon and the computer name, which the machine of the
# measurement has and Neo98 leaves empty (docs/KNOWN-GAPS.md).
VARIABLE = [re.compile(r'T\d took \d+ ms$'), re.compile(r'T\d queue (?!empty$)'),
            re.compile(r'T\d spool file \d+\.SHD \d+ bytes')]
PAGE_FILE = re.compile(rb'~EMF[0-9A-F]{4}\.TMP')
# Lines that may differ, with the reason (docs/PRINTER-DRAWING.md).
KNOWN = {
    ('escP', 'ExtEscape GETEXTENDEDTEXTMETRICS 256'): 'GDI.EXE answers it itself for a TrueType font from the '
                                                      "font's outline metrics; Neo98 does not, and answers 0",
}


def reference():
    answers, jobs, key = {}, {}, None
    for line in REFERENCE.read_text().splitlines():
        if line.startswith(('== job ', '== journal ', '== lpt1 ')):
            _, kind, name, size, digest = line.split()
            jobs[name if kind == 'job' else f'{kind} {name}'] = (int(size), digest)
        elif line.startswith('== '):
            key = line[3:]
            answers[key] = []
        elif key:
            answers[key].append(line)
    return answers, jobs


def undated(data: bytes):
    data = re.sub(rb'%%CreationDate:[^\n]*\n', b'', data)
    return len(data), hashlib.sha256(data).hexdigest()


def masked(data: bytes):
    """A journal with the names of its page files, which Windows numbers
    from the time, as ~EMFxxxx.TMP."""
    data = PAGE_FILE.sub(b'~EMFxxxx.TMP', data)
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
            if ONLY.get(part, code) != code:
                continue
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
            rc, text, folder = host(binary, out, name, 'C:\\MEAS\\PRJOBS.EXE', command, [], 150, pristine,
                                    win98_c.journal(pristine), prepare=prepare, keep=True,
                                    extra=['--printer-output', '{out}/printed'])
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
                    if not skip and not any(v.match(line) for v in VARIABLE):
                        kept.append(line)
                return kept
            a, b = keep(expected), keep(got)
            check(f'{name}: {len(a)} answers as Windows 98 gave them', a == b and bool(a),
                  [(x, y) for x, y in zip(a, b) if x != y][:3] or (len(a), len(b)))
            if job:
                prn = folder / 'c' / 'MEAS' / f'{code}{job}.PRN'
                found = undated(prn.read_bytes()) if prn.is_file() else None
                check(f'{name}: the job is the bytes Windows 98 wrote', found == jobs.get(f'{code}{job}'), found)
            if part == 'spool':
                # The paused job of the EMF document: GDI's journal in the
                # spooler's NNNNN.SPL, with a metafile per page.
                spl = folder / 'c' / 'MEAS' / 'SPOOL' / f'{code}000001.SPL'
                data = spl.read_bytes() if spl.is_file() else b''
                check(f'{name}: the EMF job is a journal with a page file per page',
                      data.startswith(b'\x1a\x1b\x1bSpool') and len(PAGE_FILE.findall(data)) == 2,
                      data[:16])
                check(f'{name}: the journal is the bytes Windows 98 spooled',
                      masked(data) == jobs.get(f'journal {code}0'), masked(data))
            if part == 'despool':
                # SPOOL32 plays the journal (gdiPlaySpoolStream) into the
                # printer; what the driver writes there reaches LPT1:.
                played = [line for line in text.splitlines() if line.startswith('PRINT journal ')]
                pages = [line for line in played if line.startswith('PRINT journal FTM ')]
                check(f'{name}: SPOOL32 plays the journal, two pages',
                      len(pages) == 2 and any(line.startswith('PRINT journal END') for line in played), played[:8])
                printed = sorted((folder / 'printed').glob('lpt1-job*.prn'))
                found = undated(b''.join(p.read_bytes() for p in printed)) if printed else None
                check(f'{name}: {len(printed)} jobs reach LPT1: with the bytes Windows 98 printed',
                      len(printed) == 2 and found == jobs.get(f'lpt1 {name}'), found)
            if not args.keep:
                shutil.rmtree(folder / 'c', ignore_errors=True)
    # The same printed document with the printer on COM1:, whose bytes go to
    # a TCP endpoint of the host (NEO98_COM1): the spooler serves the port
    # as it serves LPT1:, and the bytes are the same.
    server = socket.socket()
    server.bind(('127.0.0.1', 0))
    server.listen(4)
    received = []

    def serve():
        while True:
            try:
                connection, _ = server.accept()
            except OSError:
                return
            data = b''
            while chunk := connection.recv(65536):
                data += chunk
            received.append(data)
    threading.Thread(target=serve, daemon=True).start()

    def prepare_com(run):
        for model, port in (('Generic / Text Only', 'COM1:'), ('Apple LaserWriter II NT', 'FILE:')):
            subprocess.run([sys.executable, str(ROOT / 'tools/install_printer.py'), '--drive-c', str(run / 'c'),
                            '--registry', str(run / 'c.registry'), '--tree', str(run / 'c'), '--model', model,
                            '--port', port], check=True, stdout=subprocess.DEVNULL)
        (run / 'c' / 'MEAS').mkdir(exist_ok=True)
        shutil.copy(exe, run / 'c' / 'MEAS' / 'PRJOBS.EXE')
    rc, text, folder = host(binary, out, 'despoolT-com1', 'C:\\MEAS\\PRJOBS.EXE',
                            'C:\\MEAS\\PRJOBS.EXE despool|TTY|Generic / Text Only|T', [], 150, pristine,
                            win98_c.journal(pristine), prepare=prepare_com, keep=args.keep,
                            environment={'NEO98_COM1': f'tcp:127.0.0.1:{server.getsockname()[1]}'})
    time.sleep(1)
    server.close()
    played = [line for line in text.splitlines() if line.startswith('PRINT journal FTM ')]
    found = undated(b''.join(received)) if received else None
    check(f'despoolT on COM1: SPOOL32 plays the journal and {len(received)} jobs reach the port with the bytes '
          'Windows 98 printed on LPT1:', len(played) == 2 and len(received) == 2 and found == jobs.get('lpt1 despoolT'),
          (len(played), found))
    print(f'{sum(checks)}/{len(checks)} checks pass, {out}')
    return 0 if all(checks) else 1


if __name__ == '__main__':
    sys.exit(main())
