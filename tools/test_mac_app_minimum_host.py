#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Andreas Horvath
"""The oldest macOS the Mac app names is the one its files were made for.

README.md and Info.plist said macOS 13 while the release machine and the
libraries of Homebrew made every file for macOS 15, so an older Mac tried to
start the app instead of saying what is missing. tools/mac_app.py reads the
version from the files now, and a release whose README names another one is
not built. Runs on every system, with Mach-O files made here.

    python3 tools/test_mac_app_minimum_host.py
"""
import struct
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import mac_app  # noqa: E402


def macho(version, *, old=False, platform=1):
    """A Mach-O header with an LC_UUID and the command that names `version`."""
    major, minor, patch = version
    packed = major << 16 | minor << 8 | patch
    build = struct.pack('<4I', 0x24, 16, packed, 99 << 16) if old else \
        struct.pack('<6I', 0x32, 24, platform, packed, 99 << 16, 0)
    commands = struct.pack('<2I', 0x1b, 24) + bytes(16) + build
    return struct.pack('<8I', 0xfeedfacf, 0x0100000c, 0, 2, 2, len(commands), 0, 0) + commands


def universal(*parts):
    data, at = b'', 4096
    table = struct.pack('>2I', 0xcafebabe, len(parts))
    for part in parts:
        table += struct.pack('>5I', 0x0100000c, 0, at, len(part), 12)
        data += part.ljust(4096, b'\0')
        at += 4096
    return table.ljust(4096, b'\0') + data


class MinimumTest(unittest.TestCase):
    def setUp(self):
        self.folder = tempfile.TemporaryDirectory()
        self.root = Path(self.folder.name)

    def tearDown(self):
        self.folder.cleanup()

    def put(self, name, data):
        path = self.root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
        return path

    def test_one_file(self):
        for name, data, want in (('build', macho((15, 8, 2)), (15, 8, 2)), ('old', macho((11, 0, 0), old=True), (11, 0, 0)),
                                 ('fat', universal(macho((11, 0, 0)), macho((14, 4, 0))), (14, 4, 0)),
                                 ('other platform', macho((18, 0, 0), platform=2), None),
                                 ('text', b'#!/bin/sh\n', None), ('empty', b'', None)):
            self.assertEqual(mac_app.minimum_macos(self.put(name, data)), want, name)

    def test_app(self):
        with self.assertRaises(RuntimeError):
            mac_app.app_minimum(self.root)
        self.put('MacOS/Neo98', macho((14, 0, 0)))
        self.put('Resources/python', macho((11, 0, 0)))
        self.assertEqual(mac_app.app_minimum(self.root), '14.0')
        self.put('Resources/toolkit/bin/qemu-system-i386', macho((15, 8, 2)))
        self.assertEqual(mac_app.app_minimum(self.root), '15.0')
        self.assertEqual(mac_app.info_plist('1.0', 'x', '15.0')['LSMinimumSystemVersion'], '15.0')

    def test_readme(self):
        self.assertRegex(mac_app.documented_minimum(), r'^\d+\.0$')


if __name__ == '__main__':
    unittest.main()
