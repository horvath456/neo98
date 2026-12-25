#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Andreas Horvath
"""The archive of a pin comes from a mirror when its own server is away.

musl.libc.org did not answer for a while on 25 December 2026, and no build
without a filled third_party got past it. No network is used here.
"""
import hashlib
import sys
import unittest
import urllib.error
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parent))
import sdk_dependencies as sdk  # noqa: E402

GOOD = b'the archive'
PIN = {'url': 'https://own/a', 'mirrors': ['https://first/a', 'https://second/a'],
       'sha256': hashlib.sha256(GOOD).hexdigest()}


class Mirrors(unittest.TestCase):
    def take(self, answers, pin=PIN):
        """The archive and the addresses asked, with these answers."""
        asked = []

        def fetch(url, timeout=300):
            asked.append(url)
            answer = answers[url]
            if isinstance(answer, Exception):
                raise answer
            return answer
        with mock.patch.object(sdk, 'fetch', fetch), mock.patch('builtins.print'):
            try:
                return sdk.pinned_archive('a', pin), asked
            except (OSError, RuntimeError) as problem:
                return problem, asked

    def test_own_server_first(self):
        self.assertEqual(self.take({'https://own/a': GOOD}), (GOOD, ['https://own/a']))

    def test_server_away(self):
        away = urllib.error.URLError('timed out')
        self.assertEqual(self.take({'https://own/a': away, 'https://first/a': GOOD}),
                         (GOOD, ['https://own/a', 'https://first/a']))

    def test_checksum_decides(self):
        data, asked = self.take({'https://own/a': b'an error page', 'https://first/a': b'', 'https://second/a': GOOD})
        self.assertEqual((data, len(asked)), (GOOD, 3))
        problem, _ = self.take(dict.fromkeys(['https://own/a', 'https://first/a', 'https://second/a'], b'other'))
        self.assertIn('checksum mismatch', str(problem))

    def test_no_mirrors(self):
        away = urllib.error.URLError('timed out')
        problem, asked = self.take({'https://own/a': away}, {k: v for k, v in PIN.items() if k != 'mirrors'})
        self.assertIs(problem, away)
        self.assertEqual(asked, ['https://own/a'])

    def test_pins(self):
        for name, pin in sdk.PINS.items():
            for url in [pin.get('url') or pin['base'], *pin.get('mirrors', ())]:
                self.assertTrue(url.startswith('https://'), f'{name}: {url}')


if __name__ == '__main__':
    unittest.main()
