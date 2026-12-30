#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The archives of the setup toolkit come from a mirror when their own server is down."""
import contextlib
import hashlib
import io
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch
import urllib.error

import setup_toolkit as toolkit

URL = 'https://ftp.gnu.org/gnu/thing/thing-1.tar.gz'
MIRROR = 'https://mirrors.kernel.org/gnu/thing/thing-1.tar.gz'
DATA = b'archive'


class Response(io.BytesIO):
    def __init__(self, data, length=None):
        super().__init__(data)
        self.headers = {'Content-Length': str(len(data) if length is None else length)}


class DownloadTest(unittest.TestCase):
    def fetch(self, answers, digest=hashlib.sha256(DATA).hexdigest()):
        """What fetch() leaves behind when the servers answer like this, and whom it asked."""
        asked = []

        def urlopen(url, timeout):
            asked.append(url)
            answer = answers(url, len(asked))
            if isinstance(answer, Exception):
                raise answer
            return answer

        with tempfile.TemporaryDirectory() as folder, contextlib.redirect_stdout(io.StringIO()), \
             patch.object(toolkit, 'DOWNLOADS', Path(folder)), patch.object(toolkit.time, 'sleep'), \
             patch.dict(toolkit.PINS, thing={'url': URL, 'version': '1', 'sha256': digest}), \
             patch.object(toolkit.urllib.request, 'urlopen', urlopen):
            try:
                return toolkit.fetch('thing').read_bytes(), asked
            except RuntimeError as error:
                self.assertFalse((Path(folder) / 'thing-1.tar.gz').exists())
                return str(error), asked

    def test_own_server_first(self):
        self.assertEqual(self.fetch(lambda url, n: Response(DATA)), (DATA, [URL]))

    def test_mirror(self):
        down = urllib.error.URLError('timed out')
        self.assertEqual(self.fetch(lambda url, n: down if url == URL else Response(DATA)), (DATA, [URL, MIRROR]))

    def test_cut_off(self):
        answers = lambda url, n: Response(DATA[:3], len(DATA)) if n == 1 else Response(DATA)
        self.assertEqual(self.fetch(answers), (DATA, [URL, MIRROR]))

    def test_another_round(self):
        everyone = toolkit.sources(URL)
        answers = lambda url, n: ConnectionResetError('reset') if n <= len(everyone) else Response(DATA)
        self.assertEqual(self.fetch(answers), (DATA, everyone + [URL]))

    def test_nobody(self):
        text, asked = self.fetch(lambda url, n: ConnectionResetError('reset'))
        self.assertIn('cannot be downloaded', text)
        self.assertEqual(asked, toolkit.sources(URL) * 3)

    def test_wrong_file(self):
        text, _ = self.fetch(lambda url, n: Response(b'something else'))
        self.assertIn('does not match the pin', text)

    def test_only_known_servers_have_mirrors(self):
        self.assertEqual(toolkit.sources('https://example.org/gnu/a.tgz'), ['https://example.org/gnu/a.tgz'])


if __name__ == '__main__':
    unittest.main()
