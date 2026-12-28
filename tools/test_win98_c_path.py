#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""win98_c.path finds the accessories of an English and of a Spanish installation."""
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parent))
import win98_c  # noqa: E402

PAINT = '::/PROGRA~1/ACCESS~1/MSPAINT.EXE'


class AccessoriesPath(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.folder = Path(temporary.name)

    def add(self, name):
        file = self.folder / name
        file.parent.mkdir(parents=True)
        file.write_bytes(b'MZ')
        return file

    def test_plain_names(self):
        paint = self.add('PROGRA~1/ACCESS~1/MSPAINT.EXE')
        self.assertEqual(win98_c.path(PAINT, self.folder), paint)

    def test_spanish_names(self):
        self.add('PROGRA~1/Other/APP.EXE')  # an English program made its own folder
        paint = self.add('Archivos de programa/Accesorios/MSPAINT.EXE')
        self.assertEqual(win98_c.path(PAINT, self.folder), paint)

    def test_missing(self):
        self.assertIsNone(win98_c.path(PAINT, self.folder))


if __name__ == '__main__':
    unittest.main()
