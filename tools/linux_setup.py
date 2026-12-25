#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Import a Win98 folder or ZIP (tools/win98_import.py), or run the existing ISO installer."""
import argparse
from pathlib import Path
import sys
import zipfile
import win98_source
from win98_import import REQUIRED, import_machine, stop_on_terminate, validate


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('mode', choices=('import', 'iso', 'check', 'auto'))
    parser.add_argument('source', type=Path)
    parser.add_argument('--target', type=Path)
    parser.add_argument('--work', type=Path)
    parser.add_argument('--preview', type=Path)
    args = parser.parse_args(argv)
    try:
        if args.mode == 'auto':
            args.mode = ('import' if args.source.is_dir() or
                         (args.source.suffix.lower() == '.zip' and
                          not win98_source.zip_contains_iso(args.source, machine_files=REQUIRED)) else 'iso')
        if args.mode == 'check': validate(args.source)
        elif not args.target: raise RuntimeError('Destination folder missing.')
        elif args.mode == 'import':
            stop_on_terminate()
            import_machine(args.source, args.target)
        else:
            import setup_win98
            command = ['--user', '--iso', str(args.source), '--target', str(args.target), '--key-stdin']
            if args.work: command += ['--work', str(args.work)]
            if args.preview: command += ['--preview', str(args.preview)]
            return setup_win98.main(command)
        return 0
    except KeyboardInterrupt:
        print('setup: cancelled', flush=True)
        return 2
    except (RuntimeError, OSError, zipfile.BadZipFile) as error:
        print(f'setup: ERROR: {error}', flush=True)
        return 1

if __name__ == '__main__':
    sys.exit(main())
