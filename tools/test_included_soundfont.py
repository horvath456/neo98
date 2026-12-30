#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The SoundFont of the packages (tools/included_soundfont.py): only the pinned file, and none without a network."""
import contextlib
import hashlib
import io
from pathlib import Path
import tarfile
import tempfile
import unittest
from unittest.mock import patch

import included_soundfont as included
import setup_toolkit


def archive(data):
    out = io.BytesIO()
    with tarfile.open(fileobj=out, mode='w:gz') as stream:
        info = tarfile.TarInfo(included.PIN['member'])
        info.size = len(data)
        stream.addfile(info, io.BytesIO(data))
    return out.getvalue()


class IncludedSoundFont(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.folder = Path(temporary.name)
        self.out = self.folder / 'build' / included.NAME
        self.sent, self.asked = archive(b'sounds'), []
        pin = dict(included.PIN, sha256=hashlib.sha256(self.sent).hexdigest(), file_sha256=hashlib.sha256(b'sounds').hexdigest())

        def download(url, path):
            self.asked.append(url)
            if self.sent is None:
                raise RuntimeError('cannot be downloaded')
            path.write_bytes(self.sent)
        for change in (patch.object(included, 'PIN', pin), patch.object(setup_toolkit, 'download', download),
                       patch.object(included.fetch, '__defaults__', (self.out,)),
                       contextlib.redirect_stdout(io.StringIO()), contextlib.redirect_stderr(io.StringIO())):
            change.__enter__()
            self.addCleanup(change.__exit__, None, None, None)

    def test_downloaded_once(self):
        for _ in range(2):
            included.install(self.folder / 'package', release=True)
        self.assertEqual((self.folder / 'package/soundfonts' / included.NAME).read_bytes(), b'sounds')
        self.assertEqual(self.asked, [included.PIN['url']])
        self.out.write_bytes(b'cut')
        included.install(self.folder / 'package', release=True)
        self.assertEqual(len(self.asked), 2)

    def test_another_file(self):
        self.sent = archive(b'something else')
        with self.assertRaisesRegex(RuntimeError, 'does not match its pin'):
            included.fetch()
        self.assertEqual(list(self.out.parent.iterdir()), [])

    def test_no_network(self):
        self.sent = None
        included.install(self.folder / 'package')
        self.assertFalse((self.folder / 'package').exists())
        with self.assertRaises(RuntimeError):
            included.install(self.folder / 'package', release=True)

    def test_mirrors(self):
        self.assertEqual(len(setup_toolkit.sources(included.PIN['url'])), 3)


if __name__ == '__main__':
    unittest.main()
