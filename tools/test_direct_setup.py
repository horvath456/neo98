#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Setup installs from an ISO without QEMU where the build has a neo98-cli, and in QEMU only otherwise or when asked."""
import contextlib
import io
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import time
import unittest
from pathlib import Path
from unittest.mock import patch

import direct_setup
import win98_iso
import linux_setup
import setup_win98

RECORD = {'name': 'CD', 'size': 1, 'sha256': '0' * 64}
KEY = '-'.join(letter * 5 for letter in 'ABCDE')   # the form of a product key, and none


class DirectSetupTest(unittest.TestCase):
    def setup(self, temporary, installed=True, cli='/neo98-cli', product='9', **options):
        """setup_win98.setup on an image file, with the installation itself and QEMU's tools replaced."""
        iso = Path(temporary) / 'cd.iso'; iso.write_bytes(b'')
        with patch.object(setup_win98, 'check_iso', return_value=RECORD), patch.object(direct_setup, 'cli', return_value=cli), \
             patch.object(win98_iso, 'product_type', return_value=product), \
             patch.object(direct_setup, 'install', **({'side_effect': installed} if isinstance(installed, Exception) else {'return_value': installed})) as direct, patch.object(setup_win98, 'finish_folder') as finish, \
             patch.object(setup_win98, 'require_commands', side_effect=RuntimeError('QEMU setup')) as qemu, \
             contextlib.redirect_stdout(io.StringIO()):
            try:
                result = setup_win98.setup(iso, folder=Path(temporary) / 'c', work_root=Path(temporary) / 'w', product_key=KEY, user=True, **options)
            except RuntimeError as error:
                result = error
        return result, direct, finish, qemu

    def test_without_qemu_where_the_runner_is(self):
        with tempfile.TemporaryDirectory() as temporary:
            result, direct, finish, qemu = self.setup(temporary)
            self.assertEqual(result, 0)
            self.assertEqual(direct.call_args.args[3:], (KEY, RECORD))
            finish.assert_called_once(); qemu.assert_not_called()

    def test_qemu_when_asked_or_without_the_runner(self):
        for options in ({'qemu': True}, {'cli': None}):
            with tempfile.TemporaryDirectory() as temporary:
                result, direct, _, qemu = self.setup(temporary, **options)
                self.assertEqual(str(result), 'QEMU setup')
                direct.assert_not_called(); qemu.assert_called_once()

    def test_the_cd_of_a_shop_too_and_qemu_for_another_kind(self):
        with tempfile.TemporaryDirectory() as temporary:
            result, direct, _, qemu = self.setup(temporary, product='1')
            self.assertEqual(result, 0); direct.assert_called_once(); qemu.assert_not_called()
        with tempfile.TemporaryDirectory() as temporary:
            result, direct, _, qemu = self.setup(temporary, product='5')
            self.assertEqual(str(result), 'QEMU setup'); direct.assert_not_called(); qemu.assert_called_once()

    def test_no_qemu_for_the_russian_cd(self):
        # Its pages cannot be read there: the reason is the answer, not a setup that waits for ever.
        with patch.dict(RECORD, language='RU'):
            for options in ({'installed': RuntimeError('stopped')}, {'cli': None}, {'qemu': True}):
                with tempfile.TemporaryDirectory() as temporary:
                    result, _, finish, qemu = self.setup(temporary, **options)
                    self.assertIsInstance(result, RuntimeError); self.assertNotEqual(str(result), 'QEMU setup')
                    finish.assert_not_called(); qemu.assert_not_called()

    def test_qemu_after_a_failure(self):
        with tempfile.TemporaryDirectory() as temporary:
            result, direct, finish, qemu = self.setup(temporary, installed=RuntimeError('stopped'))
            self.assertEqual(str(result), 'QEMU setup')
            direct.assert_called_once(); finish.assert_not_called(); qemu.assert_called_once()

    def percent(self, shown=True):
        """A Progress on a clock of its own and what it prints."""
        clock, out = [0.0], io.StringIO()
        for patched in (patch.object(direct_setup.time, 'monotonic', lambda: clock[0]), patch.object(sys, 'stdout', out),
                        patch.object(direct_setup.threading, 'Thread')):
            patched.start(); self.addCleanup(patched.stop)
        return direct_setup.Progress(shown), clock, lambda: out.getvalue().splitlines()

    def test_percentage_counts_what_the_program_has_done(self):
        progress, clock, lines = self.percent()
        with tempfile.TemporaryDirectory() as temporary:
            ini = Path(temporary) / 'NEOSEC.INI'
            progress.step(10, 60, 'installing', (ini, lambda text: int(text.split('=')[1]), lambda: 100), 50)
            progress.tick(); clock[0] = 15; progress.tick()       # the program has not written its file yet: a little by time
            self.assertEqual(lines(), ['setup: installing', 'progress: 10', 'progress: 15'])
            for done in ('last=25', 'last=', 'last=50', 'last=50', 'last=20'):
                clock[0] += 10; ini.write_text(done); progress.tick()
            self.assertEqual(lines(), ['setup: installing', 'progress: 10', 'progress: 15', 'progress: 20', 'progress: 30'])   # never back
            ini.write_text('last=100'); progress.tick()
            self.assertEqual(lines()[-1], 'progress: 50')         # the rest of the step goes by time
            for _ in range(1000): clock[0] += 1; progress.tick()
            self.assertEqual(lines()[-1], 'progress: 59')
            progress.step(100, 100, 'done')
            self.assertEqual(lines()[-2:], ['setup: done', 'progress: 100'])

    def test_percentage_goes_by_the_speed_of_the_computer(self):
        progress, clock, lines = self.percent()
        progress.step(0, 20, 'first'); clock[0] = 60              # 3 s for one percent
        progress.step(20, 40, 'second'); clock[0] += 30; progress.tick()
        self.assertEqual(lines()[-1], 'progress: 30')

    def test_no_percentage_in_a_terminal(self):
        progress, clock, lines = self.percent(shown=False)
        progress.step(0, 50, 'first'); clock[0] = 5; progress.tick(); progress.close()
        self.assertEqual(lines(), ['setup: first'])

    def test_time_zone_job_in_the_language_of_the_cd(self):
        sys.path.insert(0, str(direct_setup.SCRIPTS))
        import install
        with tempfile.TemporaryDirectory() as temporary:
            work = Path(temporary); (work / 'flat').mkdir(); shutil.copytree(direct_setup.SCRIPTS / 'tools', work / 'tools')
            job = 'HKLM, %K%\\Setup,"%Zone%",,"RUNDLL32.EXE SHELL32.DLL,Control_RunDLL TIMEDATE.CPL,,/f"\n'
            other = 'HKLM, %K%\\Setup,"%Menu%",,"grpconv.exe -t"\nHKLM, %K%,"%Later%",,"RUNDLL32.EXE SHELL32.DLL,Control_RunDLL TIMEDATE.CPL,,/s"\n'
            strings = '[Strings]\nK="Software\\Microsoft\\Windows\\CurrentVersion\\RunOnce"\nZone="Zona horaria"\nMenu="Men\u00fa"\nLater="Despu\u00e9s"\n'
            for name, text in (('setupc.inf', '[A]\n' + job + other), ('winver.inf', '[B]\n' + job)):
                (work / 'flat' / name).write_text(text + strings, encoding='latin-1')
            class Steps: pass
            steps = Steps(); steps.work = work
            self.assertEqual(install.Steps.time_zone_jobs(steps), ['Zona horaria'])
            for name in ('setupc.inf', 'winver.inf'): (work / 'flat' / name).write_text('[A]\n' + other + strings, encoding='latin-1')
            with self.assertRaises(install.Failed): install.Steps.time_zone_jobs(steps)

    def test_keyboard_files(self):
        sys.path.insert(0, str(direct_setup.SCRIPTS / 'tools'))
        import finish
        layouts = 'hkey_local_machine\\system\\currentcontrolset\\control\\keyboard layouts\\'
        registry = {layouts + '00000407': {'layout file': '"kbdgr.kbd"'}, layouts + '0000080a': {'layout file': '"kbdla.kbd"'},
                    layouts + '0000040c': {'layout file': '"kbdfr.kbd"'}}
        with tempfile.TemporaryDirectory() as temporary:
            flat, system = Path(temporary) / 'flat', Path(temporary) / 'SYSTEM'; flat.mkdir(); system.mkdir()
            for name in ('kbdfr.kbd', 'kbdgr.kbd', 'kbdla.kbd', 'kbdus.kbd'): (flat / name).write_text(name)
            (flat / 'kbdus.txt').write_text('no layout')
            (system / 'KBDUS.KBD').write_text('of Setup')
            for locale, name in (('00000407', 'kbdgr.kbd'), ('0000080A', 'kbdla.kbd'), ('0000040C', 'kbdfr.kbd')):
                registry['hkey_users\\.default\\control panel\\international'] = {'locale': f'"{locale}"'}
                self.assertEqual(finish.keyboard(registry, flat, system), name)
                self.assertEqual((system / name.upper()).read_text(), name)
            self.assertEqual(sorted(p.name for p in system.iterdir()), ['KBDFR.KBD', 'KBDGR.KBD', 'KBDLA.KBD', 'KBDUS.KBD'])
            self.assertEqual((system / 'KBDUS.KBD').read_text(), 'of Setup')
            registry['hkey_users\\.default\\control panel\\international'] = {}
            self.assertEqual(finish.keyboard(registry, flat, system), '')

    def test_keyboard_of_the_locale_is_installed(self):
        sys.path.insert(0, str(direct_setup.SCRIPTS / 'tools'))
        import collections
        import direct
        class Empty:
            name = 'empty.inf'
            def items(self, section): return []
        for locale in ('L0409', 'L0407', 'L080A', 'L040C', 'L0413'):
            plan = direct.Plan.__new__(direct.Plan)
            plan.setup, plan.infs = Empty(), collections.defaultdict(Empty)
            plan.sections, plan.missing, plan.files, plan.ldid = [], [], {}, {11: 'WINDOWS/SYSTEM', 25: 'WINDOWS'}
            with patch.dict(os.environ, NEO98_DIRECT_LOCALE=locale):
                plan.select()
            self.assertIn('KEYBOARD_0000' + locale[1:], [section for _, section in plan.sections])
            self.assertEqual(setup_win98.LANGUAGES[{'L0409': 'EN', 'L0407': 'DE', 'L080A': 'ES', 'L040C': 'FR', 'L0413': 'NL'}[locale]]['keyboard'], 'KEYBOARD_0000' + locale[1:])

    def test_cd_known_by_its_checksum_and_by_its_files(self):
        with patch.object(win98_iso, 'product_type', return_value='9'):
            known = [direct_setup.of_the_cd('cd.iso', dict(entry, validation='sha256')) for entry in setup_win98.win98_c.supported_isos()]
            russian = direct_setup.of_the_cd('cd.iso', dict(RECORD, language='RU', product_type='1'))
        self.assertEqual([cd['NEO98_DIRECT_LOCALE'] for cd in known], ['L0409', 'L0407'])
        for cd in known: self.assertEqual((cd['NEO98_DIRECT_PRODUCT'], cd['NEO98_DIRECT_PAGES']), ('9', '1252 850'))
        self.assertEqual(russian, {'NEO98_DIRECT_LOCALE': 'L0419', 'NEO98_DIRECT_PRODUCT': '1', 'NEO98_DIRECT_PAGES': '1251 866'})

    def test_refused_key_is_exit_code_3_and_keeps_the_tree_before_the_key(self):
        with tempfile.TemporaryDirectory() as temporary:
            result, _, finish, _ = self.setup(temporary, installed=False)
            self.assertIsInstance(result, setup_win98.KeyRejected); finish.assert_not_called()
            # main(): the work folder of a refused key stays for the next run, an unfinished one of QEMU goes.
            work = Path(temporary) / 'w'; (work / 'direct-0/flat').mkdir(parents=True); (work / 'direct-0/seeded').touch(); (work / 'qemu-0').mkdir()
            iso = Path(temporary) / 'cd.iso'
            # main() changes PATH and the SIGTERM handler: neither may stay for the tests after this one.
            with patch.dict(os.environ), patch('signal.signal'), \
                 patch.object(setup_win98, 'setup', side_effect=setup_win98.KeyRejected('no')), patch.object(setup_win98.sys, 'stdin', io.StringIO(KEY + '\n')), \
                 contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(setup_win98.main(['--user', '--iso', str(iso), '--target', temporary + '/c', '--work', str(work), '--key-stdin']), 3)
            self.assertTrue((work / 'direct-0/flat').is_dir()); self.assertFalse((work / 'qemu-0').exists())

    def test_linux_setup_passes_the_choice_on(self):
        with patch.object(setup_win98, 'main', return_value=0) as main:
            linux_setup.main(['iso', 'cd.iso', '--target', 'c']); self.assertNotIn('--qemu', main.call_args.args[0])
            linux_setup.main(['iso', 'cd.iso', '--target', 'c', '--qemu']); self.assertIn('--qemu', main.call_args.args[0])

    def test_times_of_the_cd_are_read_as_local_time(self):
        def record(name, lba, size, flags, date=(99, 4, 23, 22, 22, 0, 0)):
            body = struct.pack('<BIIII7BBBBHHB', 0, lba, 0, size, 0, *date, flags, 0, 0, 1, 0, len(name)) + name
            body += b'\0' * (len(name) % 2 == 0)
            return bytes([len(body) + 1]) + body
        with tempfile.TemporaryDirectory() as temporary:
            iso = Path(temporary) / 'cd.iso'
            image = bytearray(2048 * 21)
            image[16 * 2048] = 0; image[17 * 2048] = 1   # a boot record first, then the primary volume descriptor
            image[17 * 2048 + 156:17 * 2048 + 190] = record(b'\0', 18, 2048, 2)
            image[18 * 2048:18 * 2048 + 40] = record(b'WIN98', 19, 2048, 2).ljust(40, b'\0')
            folder = record(b'SUB', 20, 2048, 2) + record(b'SETUP.EXE;1', 20, 5, 0)
            image[19 * 2048:19 * 2048 + len(folder)] = folder
            iso.write_bytes(image)
            self.assertEqual(direct_setup.win98_times(iso), {'setup.exe': time.mktime((1999, 4, 23, 22, 22, 0, 0, 0, -1))})


    def test_runner_is_built_here_and_writes_a_hive(self):
        """neo98-cli on Linux x64 and on macOS; --write-hive needs no drive C:, so this runs without Windows."""
        import native_app
        if not (native_app.native_x64() or sys.platform == 'darwin'): self.skipTest('no neo98-cli on this platform')
        binary = native_app.ROOT / 'build/native-app/neo98-cli'
        if not binary.exists():
            (native_app.ROOT / 'build').mkdir(exist_ok=True)   # a checkout nothing was built in yet
            binary = native_app.build_fast('neo98_cli.cpp', 'neo98-cli')
        with tempfile.TemporaryDirectory() as temporary:
            hive = Path(temporary) / 'SYSTEM.DAT'
            subprocess.run([str(binary), '--write-hive', str(hive)], input='K 1 536f667477617265\nV 1 6e616d65 7800\n', text=True, capture_output=True, check=True)
            self.assertEqual(hive.read_bytes()[:4], b'CREG')
            self.assertIn(b'Software', hive.read_bytes())


if __name__ == '__main__':
    unittest.main()
