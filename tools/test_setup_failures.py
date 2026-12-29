#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Failed user installations retain useful logs after cleanup."""
import contextlib
import io
import os
import signal
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

import setup_win98 as setup


class SetupFailuresTest(unittest.TestCase):
    def test_failure_preserves_logs_and_reports_tail(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            work = root / 'work/run'
            work.mkdir(parents=True)
            qemu = work / 'qemu.log'
            qemu.write_text('\n'.join(f'diagnostic {i}' for i in range(50)) + '\njit buffer: Invalid argument\n')
            (work / 'serial.log').write_text('guest output')
            output = io.StringIO()
            with patch.dict(os.environ, XDG_STATE_HOME=str(root / 'state')), \
                 patch.object(sys, 'platform', 'linux'), \
                 patch.object(setup, 'setup', side_effect=RuntimeError(f'Setup stopped; see {qemu}')), \
                 patch.object(setup.win98_c, 'ready', return_value=False), \
                 patch.object(signal, 'signal'), \
                 contextlib.redirect_stdout(output):
                result = setup.main(['--user', '--target', str(root / 'target'), '--work', str(work.parent)])
            self.assertEqual(result, 1)
            self.assertFalse(work.exists())
            saved = list((root / 'state/neo98/logs').glob('*/qemu.log'))
            self.assertEqual(len(saved), 1)
            self.assertTrue(saved[0].with_name('serial.log').is_file())
            message = output.getvalue()
            self.assertIn(str(saved[0]), message)
            self.assertNotIn(str(qemu), message)
            self.assertNotIn('diagnostic 10\n', message)
            self.assertIn('diagnostic 11\n', message)
            self.assertIn('jit buffer: Invalid argument', message.splitlines()[-1])
            self.assertIn(str(saved[0]), message.splitlines()[-1])

    def test_macos_log_location_and_unique_runs(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            work = root / 'work'
            work.mkdir()
            (work / 'qemu.log').write_text('failure')
            with patch.object(sys, 'platform', 'darwin'), patch.object(Path, 'home', return_value=root):
                first = setup.preserve_failure_logs(work)
                second = setup.preserve_failure_logs(work)
            self.assertNotEqual(first, second)
            self.assertEqual(next(iter(first.values())).parent.parent, root / 'Library/Logs/Neo98')

    def test_copy_failure_keeps_original_logs(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            work = root / 'work/run'
            work.mkdir(parents=True)
            log = work / 'qemu.log'
            log.write_text('failure')
            output = io.StringIO()
            with patch.object(setup, 'setup', side_effect=RuntimeError(f'Setup stopped; see {log}')), \
                 patch.object(setup.win98_c, 'ready', return_value=False), \
                 patch.object(setup, 'preserve_failure_logs', side_effect=OSError('full disk')), \
                 contextlib.redirect_stdout(output):
                result = setup.main(['--user', '--target', str(root / 'target'), '--work', str(work.parent)])
            self.assertEqual(result, 1)
            self.assertTrue(log.is_file())
            self.assertIn('Logs kept at ' + str(work), output.getvalue())

    def test_rejected_key_starts_over_with_code_3(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            work = root / 'work/run'
            work.mkdir(parents=True)
            (work / 'qemu.log').write_text('setup ran')
            output = io.StringIO()
            with patch.dict(os.environ, XDG_STATE_HOME=str(root / 'state')), \
                 patch.object(sys, 'platform', 'linux'), \
                 patch.object(setup, 'setup', side_effect=setup.KeyRejected('not accepted')), \
                 patch.object(setup.win98_c, 'ready', return_value=False), \
                 patch.object(signal, 'signal'), \
                 contextlib.redirect_stdout(output):
                result = setup.main(['--user', '--target', str(root / 'target'), '--work', str(work.parent)])
            self.assertEqual(result, 3)
            self.assertFalse(work.exists())
            self.assertEqual(output.getvalue().strip(), 'setup: ERROR: not accepted')

    def run_setup(self, root, body, environment):
        with patch.dict(os.environ, environment), \
             patch.object(setup, 'setup', side_effect=body), \
             patch.object(setup.win98_c, 'ready', return_value=False), \
             patch.object(signal, 'signal'), patch.object(setup, 'preserve_failure_logs', return_value={}), \
             contextlib.redirect_stdout(io.StringIO()):
            return setup.main(['--user', '--target', str(root / 'target'), '--work', str(root / 'work')])

    def test_temporary_files_are_on_the_installation_disk(self):
        # /tmp may be a RAM disk with a few GB (issue #40).
        before = tempfile.tempdir
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            stale = root / 'work/temporary/of a killed setup'
            stale.mkdir(parents=True)
            seen = []

            def body(*arguments, **options):
                self.assertFalse(stale.exists())
                seen.append(tempfile.gettempdir())
                Path(tempfile.gettempdir(), 'copy').write_text('ISO')
                return 0
            with patch.dict(os.environ):
                os.environ.pop('TMPDIR', None)
                self.assertEqual(self.run_setup(root, body, {}), 0)
            self.assertEqual(seen, [str(root / 'work/temporary')])
            self.assertFalse((root / 'work/temporary').exists())
            self.assertEqual(self.run_setup(root, lambda *a, **k: seen.append(tempfile.tempdir) or 0,
                                            {'TMPDIR': temporary}), 0)
            self.assertEqual(seen[1:], [before])
        self.assertEqual(tempfile.tempdir, before)

    def test_space_for_the_installation(self):
        usage = setup.shutil.disk_usage('/')
        with tempfile.TemporaryDirectory() as temporary:
            missing = Path(temporary) / 'not/there/yet'
            with patch.object(setup.shutil, 'disk_usage', return_value=usage._replace(free=2 << 30)):
                setup.check_space(missing, missing)
            with patch.object(setup.shutil, 'disk_usage', return_value=usage._replace(free=(2 << 30) - 1)):
                with self.assertRaisesRegex(RuntimeError, '2048 MiB required, 2047 MiB available'):
                    setup.check_space(missing, missing)


if __name__ == '__main__':
    unittest.main()
