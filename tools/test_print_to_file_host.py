#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Print to the port FILE: through the native host.

Install Apple LaserWriter Plus on FILE: in a private copy of the setup drive
and print the test page of MSPRINT2.DLL. GDI.EXE asks for the name of the
file with COMMDLG's GetSaveFileName, titled "Print To File", as Windows 98
does (docs/PRINT-TO-FILE.md): type C:\\TESTPAGE.PRN and Enter. Verify the
dialog, the PostScript job of one page in that file with the text of the
test page, and the end of the test page. Neo98 stopped the program at
OpenJob: the dialog had not been built.

    python3 tools/test_print_to_file_host.py [--no-build] [--keep]
"""
from __future__ import annotations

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
import win98_c  # noqa: E402
from test_device_manager_host import failures, host  # noqa: E402

PRINTER = 'Apple LaserWriter Plus'
COMMAND = 'RUNDLL32.EXE MSPRINT2.DLL,RUNDLL_PrintTestPage ' + PRINTER
COMPLETED = 'Printer test page completed!'
FAILURE = 'Windows was unable to print the test page'


def main():
    parser = argparse.ArgumentParser(description=__doc__.split('\n', 1)[0])
    parser.add_argument('--no-build', action='store_true')
    parser.add_argument('--keep', action='store_true', help='keep the run folder with its clone of C:')
    arguments = parser.parse_args()
    pristine = win98_c.use_pristine()
    out = neo98.output_directory('print-to-file-host')
    out.mkdir(parents=True, exist_ok=True)
    binary = ROOT / 'build/native-app/neo98-host' if arguments.no_build else build_host()
    checks = {}

    def check(name, condition):
        checks[name] = bool(condition)
        print(('ok  ' if condition else 'FAIL'), name, flush=True)

    def prepare(run):
        from test_support import require_printer_inputs
        require_printer_inputs()
        subprocess.run([sys.executable, str(ROOT / 'tools/install_printer.py'), '--drive-c', str(run / 'c'),
                        '--registry', str(run / 'c.registry'), '--tree', str(run / 'c'), '--port', 'FILE:'],
                       check=True, stdout=subprocess.DEVNULL)

    # The dialog of the name, then the box of the test page with its Yes.
    steps = ['0:wait=#32770|Print To File', '1.0:type=C:\\TESTPAGE.PRN', '2.0:key=0d',
             '3.0:wait=#32770|' + PRINTER, '9.0:tops=2', '9.5:button=Yes', '12.0:tops=1']
    code, text, run = host(binary, out, 'to-file', 'C:\\WINDOWS\\RUNDLL32.EXE', COMMAND, steps, 90, pristine,
                           win98_c.journal(pristine), prepare=prepare, keep=True)
    shown = re.findall(r'^NEO98 HOST (?:top|child) id=\w+ visible=1 .*? title=(.*)$', text, re.M)
    boxes = re.findall(r'^MessageBox caption=.*? text=(.*)$', text, re.M)
    check('GDI asks for the name in "Print To File"',
          'NEO98 HOST input wait=#32770|Print To File reached' in text)
    check('the test page ends in "Printer test page completed!"', COMPLETED in shown)
    check('no "unable to print the test page"', not any(FAILURE in line for line in shown + boxes))
    check('no crash or call the host does not carry', not failures(text) and 'CRASHREPORT' not in text)
    files = [path for path in (run / 'c').iterdir() if path.name.upper() == 'TESTPAGE.PRN']
    check('the job is in C:\\TESTPAGE.PRN', len(files) == 1)
    if files:
        job = files[0].read_bytes().decode('latin-1')
        page = job.split('%%EndPageSetup', 1)[-1].split('%%PageTrailer', 1)[0]
        check('the file is PostScript of one page', job.lstrip('\x04').startswith('%!PS-Adobe')
              and re.findall(r'^%%Pages: (\d+)', job, re.M) == ['1'])
        shown_text = re.findall(r'\(((?:[^()\\]|\\.)*)\)A', page)
        check('the page carries the text of the test page, port FILE:', 'Congratulations!' in shown_text
              and any(line.startswith('Port name:') and line.rstrip().endswith('FILE:') for line in shown_text))
    print(f'{sum(checks.values())}/{len(checks)} checks pass, log {run / "log.txt"}')
    if not arguments.keep:
        shutil.rmtree(run / 'c', ignore_errors=True)
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    sys.exit(main())
