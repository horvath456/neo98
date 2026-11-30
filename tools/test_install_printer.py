#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""tools/install_printer.py on a drive whose names are not in capitals.

A program that wrote its profile with WritePrivateProfileString(..., "win.ini")
leaves windows/win.ini in lower case on a host drive, and a system folder may
be written as "system". The tool used to look for WINDOWS\\WIN.INI only and
copied the tree's WIN.INI beside the lower-case one; the printer was then in
a file Windows does not read first. The test installs each model into such a
drive and checks that the one win.ini there got the lines, that no WIN.INI
was added, and that the driver files went into the existing system folder;
then the registry journal of the model. No Windows is needed.

    python3 tools/test_install_printer.py
"""
from __future__ import annotations

import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import install_printer  # noqa: E402
from win98_folder import JOURNAL_SIGNATURE, journal_walk  # noqa: E402


def main():
    checks = {}

    def check(name, condition):
        checks[name] = bool(condition)
        print(('ok  ' if condition else 'FAIL'), name, flush=True)

    for model, spec in install_printer.MODELS.items():
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            drive, files, tree = root / 'c', root / 'files', root / 'tree'
            (drive / 'windows' / 'system').mkdir(parents=True)
            (drive / 'windows' / 'win.ini').write_bytes(b'[windows]\r\nload=\r\n')
            (tree / 'WINDOWS').mkdir(parents=True)
            (tree / 'WINDOWS' / 'WIN.INI').write_bytes(b'[windows]\r\nload=tree\r\n')
            files.mkdir()
            for name in spec['files']:
                (files / name).write_bytes(name.encode())
            registry = root / 'c.registry'
            install_printer.install(drive, registry, files, tree, 'FILE:', model)
            names = sorted(path.name for path in (drive / 'windows').iterdir())
            text = (drive / 'windows' / 'win.ini').read_bytes().decode('cp1252')
            driver = spec['driver'].rsplit('.', 1)[0]
            check(f'{model}: the lower-case win.ini has the device and no WIN.INI was added',
                  names == ['system', 'win.ini'] and f'device={model},{driver},FILE:' in text and
                  f'{model}={driver},FILE:' in text and 'load=\r\n' in text)
            check(f'{model}: the driver files are in the existing system folder',
                  sorted(path.name for path in (drive / 'windows' / 'system').iterdir()) == sorted(spec['files']))
            body = registry.read_bytes()
            records = list(journal_walk(body[len(JOURNAL_SIGNATURE):]))
            values = {(path.rsplit('\\', 1)[-1], name) for kind, path, name in records if kind == 3}
            check(f'{model}: the journal has the printer and its driver',
                  body.startswith(JOURNAL_SIGNATURE) and (model, 'Port') in values and
                  (model, 'Driver') in values and (model, 'Datatype') in values)
    print(f'{sum(checks.values())}/{len(checks)} checks pass')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    sys.exit(main())
