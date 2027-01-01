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

    def test_rejected_key_is_recognised_in_ocr_text(self):
        seen = ['The Product Key you entered is invalid.',
                'the product key you\nentered is invalid',
                'You cannot complete Setup without a valid Product Key.',
                'call the Microsoft Piracy Hotline at 1-800-RU-LEGIT']
        for text in seen:
            with self.subTest(text=text):
                with patch.object(setup, 'screen_text', return_value=text.lower()), \
                     self.assertRaises(setup.KeyRejected):
                    setup.handle_setup_dialog(None, None, {})
        with patch.object(setup, 'screen_text', return_value='windows product key'), \
             patch.object(setup, 'send_keys'), contextlib.redirect_stdout(io.StringIO()):
            setup.handle_setup_dialog(None, None, {})

    def test_spanish_pages_are_recognised(self):
        # The texts of SETUPX.DLL and TIMEDATE.CPL of the Spanish Windows 98
        # SE; the OCR model for English reads the accented letters differently.
        pages = {'Informaci\u00f3n del usuario': 'user information confirmed',
                 'Informacion del usuario': 'user information confirmed',
                 'Contrato de licencia': 'license accepted',
                 'Clave del producto Windows': 'product key confirmed',
                 'Windows 98 ha guardado toda la informaci\u00f3n.': 'start wizard finished',
                 'Cambiar la hora autom\u00e1ticamente seg\u00fan el horario de verano': 'date and time confirmed'}
        with patch.object(setup, 'language', 'ES'):
            for text, label in pages.items():
                with self.subTest(text=text):
                    output = io.StringIO()
                    with patch.object(setup, 'screen_text', return_value=text.lower()), \
                         patch.object(setup, 'send_keys') as keys, contextlib.redirect_stdout(output):
                        setup.handle_setup_dialog(None, None, {})
                    keys.assert_called_once()
                    self.assertEqual(output.getvalue().strip(), 'setup: ' + label)
            for text in ('La Clave del producto escrita no es v\u00e1lida.',
                         'No puede completar la instalaci\u00f3n sin una\nClave del producto v\u00e1lida.'):
                with self.subTest(text=text), patch.object(setup, 'screen_text', return_value=text.lower()), \
                     self.assertRaises(setup.KeyRejected):
                    setup.handle_setup_dialog(None, None, {})

    def test_french_pages_are_recognised(self):
        # The texts of SETUPX.DLL and TIMEDATE.CPL of the French Windows 98 SE.
        pages = {'Informations utilisateur': 'user information confirmed',
                 'Contrat de licence': 'license accepted',
                 'Cl\u00e9 de produit Windows': 'product key confirmed',
                 'Windows 98 a enregistr\u00e9 toutes les informations.': 'start wizard finished',
                 "Ajuster l'horloge pour l'observation automatique de l'heure d'\u00e9t\u00e9": 'date and time confirmed'}
        with patch.object(setup, 'language', 'FR'):
            for text, label in pages.items():
                with self.subTest(text=text):
                    output = io.StringIO()
                    with patch.object(setup, 'screen_text', return_value=text.lower()), \
                         patch.object(setup, 'send_keys') as keys, contextlib.redirect_stdout(output):
                        setup.handle_setup_dialog(None, None, {})
                    keys.assert_called_once()
                    self.assertEqual(output.getvalue().strip(), 'setup: ' + label)
            for text in ('La cl\u00e9 de produit entr\u00e9e est incorrecte.',
                         "Vous ne pouvez pas terminer l'installation sans\ncl\u00e9 correcte.",
                         'La cl\u00e9 de produit que vous avez entr\u00e9e ne peut pas \u00eatre utilis\u00e9e\npour les installations automatis\u00e9es.'):
                with self.subTest(text=text), patch.object(setup, 'screen_text', return_value=text.lower()), \
                     self.assertRaises(setup.KeyRejected):
                    setup.handle_setup_dialog(None, None, {})

    def test_dutch_pages_are_recognised(self):
        # The texts of SETUPX.DLL and TIMEDATE.CPL of the Dutch Windows 98 SE.
        pages = {'Gebruikersgegevens': 'user information confirmed',
                 'Gebruiksrechtovereenkomst': 'license accepted',
                 'Windows Productidentificatie': 'product key confirmed',
                 'Voer de Productidentificatie in zonder de streepjes\nWindows Productidentificatie': 'product key confirmed',
                 'Windows 98 heeft alle gegevens opgeslagen.': 'start wizard finished',
                 'Klok automatisch aanpassen aan zomertijd': 'date and time confirmed'}
        with patch.object(setup, 'language', 'NL'):
            for text, label in pages.items():
                with self.subTest(text=text):
                    output = io.StringIO()
                    with patch.object(setup, 'screen_text', return_value=text.lower()), \
                         patch.object(setup, 'send_keys') as keys, contextlib.redirect_stdout(output):
                        setup.handle_setup_dialog(None, None, {})
                    keys.assert_called_once()
                    self.assertEqual(output.getvalue().strip(), 'setup: ' + label)
            # The second one as the OCR model read it from the real box.
            for text in ('De ingevoerde Productidentificatie is ongeldig.',
                         'De ingevoerde Productidentficatie fs ongelg,\nU kunt Setup net voltooien zonder het Catiicaat van Echtheid',
                         'U kunt Setup niet voltooien zonder\nhet Certificaat van Echtheid.',
                         'De Microsoft-software of het Certificaat van Echtheid\nwaarover u beschikt, is wellicht illegaal.',
                         'De volgende ingevoerde Productidentificatie kan niet gebruikt\nworden voor geautomatiseerde installaties.'):
                with self.subTest(text=text), patch.object(setup, 'screen_text', return_value=text.lower()), \
                     self.assertRaises(setup.KeyRejected):
                    setup.handle_setup_dialog(None, None, {})

    def test_german_pages_are_recognised(self):
        # The texts as the German Windows 98 SE shows them on these pages.
        pages = {'Benutzerangaben': 'user information confirmed',
                 'Lizenzvertrag': 'license accepted',
                 'Windows Product ID': 'product key confirmed',
                 'Alle Informationen wurden gespeichert.': 'start wizard finished',
                 'Uhr automatisch auf Sommer-/Winterzeit umstellen': 'date and time confirmed'}
        with patch.object(setup, 'language', 'DE'):
            for text, label in pages.items():
                with self.subTest(text=text):
                    output = io.StringIO()
                    with patch.object(setup, 'screen_text', return_value=text.lower()), \
                         patch.object(setup, 'send_keys') as keys, contextlib.redirect_stdout(output):
                        setup.handle_setup_dialog(None, None, {})
                    keys.assert_called_once()
                    self.assertEqual(output.getvalue().strip(), 'setup: ' + label)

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
