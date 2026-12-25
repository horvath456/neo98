#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""How a package of Neo98 updates itself (docs/UPDATES.md), without Windows,
without GitHub and without a real package.

    python3 tools/test_update_app.py [-v] [Helper.test_newer ...]

A server on this machine stands in for GitHub. The packages are small: on the
Mac an app in a disk image, on Linux a file that starts like an AppImage. The
program in them is tools/test_update_host.cpp, which does with
tools/host_update.h what the hosts do.

Helper  tools/update_app.py by itself: what it finds, checks, prepares,
        refuses and installs.
Host    the start and the main loop around it, up to the start that goes on
        in the new version.

The packages have no Developer ID signature. On the Mac the tests therefore
replace the two functions that ask for the signer; the signature itself is
still verified, and one test checks that an app without a signer is refused.
tools/test_update_package.py does the same with real packages.
"""
from __future__ import annotations

import contextlib
import fcntl
import functools
import hashlib
import http.server
import io
import json
import os
from pathlib import Path
import plistlib
import shutil
import subprocess
import sys
import tempfile
import threading
import time
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import neo98  # noqa: E402
import make_update_feed  # noqa: E402
import update_app  # noqa: E402
from native_app import FLAGS, ROOT  # noqa: E402

MACOS = sys.platform == 'darwin'
PLATFORM = 'macos-arm64' if MACOS else 'linux-x64'
PACKAGE = update_app.PACKAGES[PLATFORM]
ENGINES = {'dos': 'dos-3-core', 'windows': 'windows-1', 'dos-ui': 'dos-ui-1'}
# The start of an AppImage: it goes on in the program of its mounted folder.
RUNTIME = r'''
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
int main(int argc, char **argv) {
    char self[PATH_MAX], program[PATH_MAX];
    (void)argc;
    if (!realpath("/proc/self/exe", self)) return 1;
    setenv("APPIMAGE", self, 1); setenv("APPDIR", MOUNT, 1);
    snprintf(program, sizeof program, "%s/usr/bin/neo98-host", MOUNT);
    execv(program, argv);
    return 1;
}
'''


def compile_c(*arguments):
    subprocess.run([str(word) for word in arguments], cwd=ROOT, env=neo98.tool_environment(), check=True)


class Packages:
    """The stand-in packages, one per version, made once."""

    def __init__(self, work):
        self.work, self.made = work, {}
        self.host = work / 'test-update-host'
        # Of the runtime only the volumes, which need nothing of Windows.
        compile_c('clang++', *FLAGS, 'tools/test_update_host.cpp', '-Isrc', 'src/volume.cpp', '-lz', '-o', self.host)

    def python(self, path):
        path.parent.mkdir(parents=True)
        path.write_text(f'#!/bin/sh\nexec "{sys.executable}" "$@"\n')
        path.chmod(0o755)

    def helper(self, folder):
        """update_app.py, on the Mac with a signer the stand-in app can have."""
        folder.mkdir(parents=True)
        if not MACOS:
            shutil.copy2(ROOT / 'tools/update_app.py', folder)
            return
        shutil.copy2(ROOT / 'tools/update_app.py', folder / 'real_update_app.py')
        (folder / 'update_app.py').write_text(
            'import sys\nfrom pathlib import Path\nsys.path.insert(0, str(Path(__file__).parent))\n'
            'import real_update_app as real\nreal.team = lambda app: "TESTTESTTE"\n'
            f'real.requirement = lambda app: {self.requirement()!r}\nsys.exit(real.main())\n')

    @staticmethod
    def requirement():
        return f'identifier "{update_app.IDENTIFIER}"'

    def make(self, version, runs=True):
        """(package to publish, package as it is installed) of a version."""
        if (version, runs) in self.made:
            return self.made[version, runs]
        folder = self.work / f'package-{version}{"" if runs else "-broken"}'
        release = json.dumps({'version': version, 'platform': PLATFORM})
        if MACOS:
            app = folder / 'Neo98.app'
            contents = app / 'Contents'
            (contents / 'MacOS').mkdir(parents=True)
            # Not copy2: macOS protects its own programs with a flag nobody may set.
            shutil.copy(self.host if runs else '/usr/bin/false', contents / 'MacOS/Neo98')
            with (contents / 'Info.plist').open('wb') as stream:
                plistlib.dump({'CFBundleIdentifier': update_app.IDENTIFIER, 'CFBundleShortVersionString': version,
                               'CFBundleExecutable': 'Neo98', 'CFBundlePackageType': 'APPL'}, stream)
            self.python(contents / 'Resources/toolkit/python/bin/python3')
            self.helper(contents / 'Resources/setup/tools')
            (contents / 'Resources/release.json').write_text(release)
            subprocess.run(['codesign', '--force', '--sign', '-', str(app)], check=True, capture_output=True)
            package = folder / PACKAGE
            self.image(app, package)
            self.made[version, runs] = package, app
            return package, app
        mount = folder / 'mount'
        (mount / 'usr/bin').mkdir(parents=True)
        shutil.copy2(self.host if runs else '/bin/false', mount / 'usr/bin/neo98-host')
        self.python(mount / 'usr/lib/neo98/toolkit/python/bin/python3')
        self.helper(mount / 'usr/share/neo98/setup/tools')
        (mount / 'usr/share/neo98/release.json').write_text(release)
        (folder / 'runtime.c').write_text(RUNTIME)
        package = folder / PACKAGE
        compile_c('clang', '-O1', f'-DMOUNT="{mount}"', folder / 'runtime.c', '-o', package)
        with package.open('r+b') as stream:
            stream.seek(8)
            stream.write(b'AI\x02')
        self.made[version, runs] = package, package
        return package, package

    @staticmethod
    def image(app, package):
        """A disk image with this app; hdiutil is busy at times on a runner.
        As in a release the app in it has the Finder's flag for a hidden
        ".app". The app itself does not keep it: nothing signs it then."""
        flag = 'com.apple.FinderInfo'
        subprocess.run(['xattr', '-wx', flag, '00' * 8 + '0010' + '00' * 22, str(app)], check=True)
        try:
            for attempt in range(5):
                made = subprocess.run(['hdiutil', 'create', '-quiet', '-ov', '-volname', 'Neo98', '-srcfolder', str(app.parent),
                                       '-format', 'UDZO', str(package.with_suffix('.new.dmg'))], capture_output=True, text=True)
                if not made.returncode:
                    package.with_suffix('.new.dmg').replace(package)
                    return
                time.sleep(2)
        finally:
            subprocess.run(['xattr', '-d', flag, str(app)], check=True)
        raise RuntimeError('hdiutil create: ' + made.stderr)


class Server(http.server.ThreadingHTTPServer):
    """The newest release: latest.json and its packages."""
    daemon_threads = True

    def __init__(self, folder):
        self.folder, self.asked, self.status, self.cut, self.slow = folder, [], None, False, 0
        super().__init__(('127.0.0.1', 0), functools.partial(Handler, directory=str(folder)))
        self.address = f'http://127.0.0.1:{self.server_port}'
        threading.Thread(target=self.serve_forever, args=(0.02,), daemon=True).start()

    def publish(self, package, version, states=ENGINES, **changes):
        data = package.read_bytes()
        shutil.copy2(package, self.folder / PACKAGE)
        entry = {'file': PACKAGE, 'size': len(data), 'sha256': hashlib.sha256(data).hexdigest(), 'states': states} | changes
        self.feed({'format': 1, 'version': version, 'platforms': {PLATFORM: entry}})

    def feed(self, content):
        (self.folder / 'latest.json').write_text(content if isinstance(content, str) else json.dumps(content))


class Handler(http.server.SimpleHTTPRequestHandler):
    def log_message(self, *arguments):
        pass

    def do_GET(self):
        self.server.asked.append(self.path)
        time.sleep(self.server.slow)
        if self.server.status:
            self.send_error(self.server.status)
        elif self.server.cut and self.path.endswith(PACKAGE):
            self.send_response(200)
            self.send_header('Content-Length', str((self.server.folder / PACKAGE).stat().st_size))
            self.end_headers()
            self.wfile.write((self.server.folder / PACKAGE).read_bytes()[:5000])
            self.close_connection = True
        else:
            super().do_GET()


class Case(unittest.TestCase):
    """One installed copy of 0.2.9 and a server without a release."""

    @classmethod
    def setUpClass(cls):
        cls.maxDiff = None

    def setUp(self):
        self.folder = Path(tempfile.mkdtemp(prefix='case-', dir=WORK))
        (self.folder / 'www').mkdir()
        self.server = Server(self.folder / 'www')
        self.addCleanup(self.server.server_close)
        self.addCleanup(self.server.shutdown)
        self.place = self.folder / 'installed'
        self.place.mkdir()
        self.settings = self.folder / 'settings'
        self.work = self.settings / 'Updates'
        self.app = self.put('0.2.9')

    def put(self, version):
        installed = PACKAGES.make(version)[1]
        app = self.place / installed.name
        if MACOS:
            subprocess.run(['ditto', str(installed), str(app)], check=True)
        else:
            shutil.copy2(installed, app)
        return app

    def version(self):
        """The version of the package that is in place now, from itself."""
        program = self.app / 'Contents/MacOS/Neo98' if MACOS else self.app
        return subprocess.run([str(program), '--version'], capture_output=True, text=True, check=True).stdout.strip()

    def left(self):
        """What lies beside the package and in the work folder."""
        beside = sorted(path.name for path in self.place.iterdir() if path != self.app)
        inside = sorted(path.name for path in self.work.iterdir()) if self.work.exists() else []
        return beside + inside


class Helper(Case):
    def setUp(self):
        super().setUp()
        if MACOS:
            for name, value in (('team', lambda app: 'TESTTESTTE'), ('requirement', lambda app: Packages.requirement())):
                self.addCleanup(setattr, update_app, name, getattr(update_app, name))
                setattr(update_app, name, value)

    def run_helper(self, command='check', *options, running='0.2.9', code=0):
        release = self.folder / 'release.json'
        release.write_text(json.dumps({'version': running, 'platform': PLATFORM}))
        with contextlib.redirect_stdout(io.StringIO()):
            got = update_app.main([command, '--app', str(self.app), '--release', str(release), '--work', str(self.work),
                                   '--feed', self.server.address, *options])
        self.assertEqual(got, code)
        return update_app.read_status(self.work)

    def test_versions(self):
        self.assertTrue(update_app.newer('0.2.10', '0.2.9'))
        self.assertTrue(update_app.newer('1.0', '0.9.9'))
        for version in ('0.2.9', '0.2.8', '0.2', '', None, 'v0.2.10', '0.2.10-beta', '0.2.10\n', '../0.3'):
            self.assertFalse(update_app.newer(version, '0.2.9'), version)

    def test_addresses(self):
        for address in ('https://github.com/x', 'http://127.0.0.1:1/x', 'http://localhost/x'):
            self.assertTrue(update_app.allowed(address), address)
        for address in ('http://github.com/x', 'file:///etc/passwd', 'ftp://127.0.0.1/x', 'http://127.0.0.1.example.com/'):
            self.assertFalse(update_app.allowed(address), address)
        self.assertEqual(update_app.package_address(update_app.FEED, '0.3', 'a'),
                         'https://github.com/horvath456/neo98/releases/download/v0.3/a')

    def test_no_release_yet(self):
        status = self.run_helper()
        self.assertEqual((status['state'], 'error' in status), ('none', False))
        self.assertEqual(self.server.asked, ['/latest.json'])

    def test_nothing_newer(self):
        for version in ('0.2.9', '0.2.8'):
            self.server.publish(PACKAGES.make('0.2.10')[0], version)
            self.assertEqual(self.run_helper('check', '--force')['state'], 'none')
        self.assertNotIn('/' + PACKAGE, self.server.asked)

    def test_prepare_and_install(self):
        self.server.publish(PACKAGES.make('0.2.10')[0], '0.2.10')
        status = self.run_helper()
        self.assertEqual((status['state'], status.get('reason'), status['version'], status['states.dos']),
                         ('ready', None, '0.2.10', 'dos-3-core'))
        self.assertEqual(status['page'], update_app.REPOSITORY + '/releases/tag/v0.2.10')
        self.assertEqual(self.version(), 'Neo98 0.2.9')
        # Prepared once, not again with every look.
        asked = self.server.asked.count('/' + PACKAGE)
        self.assertEqual(self.run_helper('check', '--force')['state'], 'ready')
        self.assertEqual(self.server.asked.count('/' + PACKAGE), asked)
        mode = self.app.stat().st_mode
        status = self.run_helper('install')
        self.assertEqual((status['state'], self.version()), ('none', 'Neo98 0.2.10'))
        self.assertEqual(self.app.stat().st_mode, mode)
        previous = Path(status['previous'])
        self.assertTrue(previous.exists())
        program = previous / 'Contents/MacOS/Neo98' if MACOS else previous
        self.assertEqual(subprocess.run([str(program), '--version'], capture_output=True, text=True).stdout, 'Neo98 0.2.9\n')
        # The new version removes the old one, and keeps nothing else.
        self.assertNotIn('previous', self.run_helper('clean', running='0.2.10'))
        self.assertFalse(previous.exists())
        self.assertEqual(self.left(), ['lock', 'status'])

    def test_next_look_removes_the_previous_version(self):
        self.server.publish(PACKAGES.make('0.2.10')[0], '0.2.10')
        self.run_helper()
        previous = Path(self.run_helper('install')['previous'])
        self.assertNotIn('previous', self.run_helper('check', running='0.2.10'))
        self.assertFalse(previous.exists())

    def test_clean_removes_nothing_else(self):
        other = self.folder / 'other'
        other.mkdir()
        self.work.mkdir(parents=True)
        update_app.write_status(self.work, {'state': 'none', 'previous': other})
        self.run_helper('clean')
        self.assertTrue(other.is_dir())

    def test_once_a_day(self):
        self.run_helper()
        self.run_helper()
        self.assertEqual(len(self.server.asked), 1)
        self.run_helper('check', '--force')
        self.assertEqual(len(self.server.asked), 2)
        for age, asks in ((21 * 3600, 3), (-3600, 4)):  # a day later, and a clock that went back
            status = update_app.read_status(self.work)
            update_app.write_status(self.work, status | {'checked': int(time.time()) - age})
            self.run_helper()
            self.assertEqual(len(self.server.asked), asks)

    def test_skipped(self):
        self.server.publish(PACKAGES.make('0.2.10')[0], '0.2.10')
        self.assertEqual(self.run_helper('check', '--skip', '0.2.10')['state'], 'none')
        self.assertNotIn('/' + PACKAGE, self.server.asked)
        self.assertEqual(self.run_helper('check', '--skip', '0.2.10', '--force')['state'], 'ready')

    def test_offline_keeps_what_is_ready(self):
        self.server.publish(PACKAGES.make('0.2.10')[0], '0.2.10')
        self.run_helper()
        self.server.status = 503
        status = self.run_helper('check', '--force')
        self.assertEqual((status['state'], status['error']), ('ready', 'GitHub answered with error 503.'))

    def test_a_newer_one_replaces_what_is_ready(self):
        self.server.publish(PACKAGES.make('0.2.10')[0], '0.2.10')
        self.run_helper()
        self.server.publish(PACKAGES.make('0.2.11')[0], '0.2.11')
        self.assertEqual(self.run_helper('check', '--force')['version'], '0.2.11')
        self.run_helper('install')
        self.assertEqual(self.version(), 'Neo98 0.2.11')

    def test_damaged_download(self):
        package = PACKAGES.make('0.2.10')[0]
        size = package.stat().st_size
        for changes in ({'sha256': '0' * 64}, {'size': size - 1}):
            self.server.publish(package, '0.2.10', **changes)
            status = self.run_helper('check', '--force')
            self.assertEqual((status['state'], status['reason']),
                             ('available', 'The download is damaged: its checksum is wrong.'), changes)
            self.assertFalse((self.work / 'new').exists())
        self.assertEqual(self.version(), 'Neo98 0.2.9')

    def test_cut_download_is_tried_again(self):
        self.server.publish(PACKAGES.make('0.2.10')[0], '0.2.10')
        self.server.cut = True
        status = self.run_helper()
        self.assertEqual((status['state'], 'failed' in status), ('none', False))
        self.assertTrue(status['error'].startswith('The download failed'), status['error'])
        self.server.cut = False
        self.assertEqual(self.run_helper('check', '--force')['state'], 'ready')

    def test_unreadable_feed(self):
        self.server.publish(PACKAGES.make('0.2.10')[0], '0.2.10')
        good = json.loads((self.server.folder / 'latest.json').read_text())
        entry = good['platforms'][PLATFORM]
        for bad in ('', '[]', '{', good | {'format': 2}, good | {'version': '../../x'}, good | {'version': 3},
                    good | {'platforms': {PLATFORM: entry | {'file': '../' + PACKAGE}}},
                    good | {'platforms': {PLATFORM: entry | {'size': update_app.LARGEST + 1}}},
                    good | {'platforms': {PLATFORM: entry | {'sha256': 'x'}}}):
            self.server.feed(bad)
            with contextlib.suppress(AssertionError):
                self.run_helper('check', '--force')
            status = update_app.read_status(self.work)
            self.assertEqual((status['state'], status.get('error')),
                             ('none', 'The description of the newest release cannot be read.'), bad)
        self.server.feed(good | {'platforms': {}})
        self.assertEqual(self.run_helper('check', '--force').get('error'), None)

    def test_redirect_without_encryption(self):
        with self.assertRaises(update_app.Problem):
            update_app.Redirects().redirect_request(None, None, 302, '', {}, 'http://example.com/latest.json')

    def test_new_version_that_does_not_start(self):
        self.server.publish(PACKAGES.make('0.2.10', runs=False)[0], '0.2.10')
        status = self.run_helper()
        self.assertEqual((status['state'], status['reason'], status['failed']),
                         ('available', 'The new version does not start on this system.', '0.2.10'))
        # It is not downloaded every day, only when the person asks.
        count = self.server.asked.count('/' + PACKAGE)
        update_app.write_status(self.work, status | {'checked': 1})
        self.assertEqual(self.run_helper()['state'], 'available')
        self.assertEqual(self.server.asked.count('/' + PACKAGE), count)
        self.server.publish(PACKAGES.make('0.2.10')[0], '0.2.10')
        status = self.run_helper('check', '--force')
        self.assertEqual((status['state'], 'failed' in status), ('ready', False))

    def test_another_version_than_announced(self):
        self.server.publish(PACKAGES.make('0.2.10')[0], '0.2.12')
        self.assertEqual(self.run_helper()['state'], 'available')
        self.assertFalse((self.work / 'new').exists())

    def test_folder_that_cannot_change(self):
        self.server.publish(PACKAGES.make('0.2.10')[0], '0.2.10')
        self.place.chmod(0o555)
        self.addCleanup(self.place.chmod, 0o755)
        if os.access(self.place, os.W_OK):
            self.skipTest('this user may change every folder')
        status = self.run_helper()
        self.assertEqual((status['state'], status['reason']), ('available', f'You may not change the folder {self.app.parent}.'))
        self.assertNotIn('/' + PACKAGE, self.server.asked)

    def test_folder_that_no_longer_can_change(self):
        self.server.publish(PACKAGES.make('0.2.10')[0], '0.2.10')
        self.run_helper()
        self.place.chmod(0o555)
        self.addCleanup(self.place.chmod, 0o755)
        if os.access(self.place, os.W_OK):
            self.skipTest('this user may change every folder')
        self.assertEqual(self.run_helper('install', code=1)['state'], 'available')
        self.assertEqual(self.version(), 'Neo98 0.2.9')

    def test_prepared_package_changed(self):
        self.server.publish(PACKAGES.make('0.2.10')[0], '0.2.10')
        new = Path(self.run_helper()['file'])
        with (new / 'Contents/Resources/release.json' if MACOS else new).open('ab') as stream:
            stream.write(b' ')
        status = self.run_helper('install', code=1)
        self.assertEqual((status['state'], status['failed']), ('available', '0.2.10'))
        self.assertIn('The last try to install it failed: The ', status['reason'])
        self.assertEqual((self.version(), self.left()), ('Neo98 0.2.9', ['lock', 'status']))

    def test_install_without_anything_prepared(self):
        self.assertEqual(self.run_helper('install', code=1)['error'], 'No update is prepared.')
        self.work.mkdir(exist_ok=True)
        for status in ({'state': 'ready', 'version': '0.2.8', 'file': self.work / 'new/x'},
                       {'state': 'ready', 'version': '0.2.10', 'file': self.folder / 'x'}):
            update_app.write_status(self.work, status)
            self.run_helper('install', code=1)
        self.assertEqual(self.version(), 'Neo98 0.2.9')

    def test_one_at_a_time(self):
        self.work.mkdir(parents=True)
        with (self.work / 'lock').open('w') as lock:
            fcntl.flock(lock, fcntl.LOCK_EX)
            self.run_helper(code=3)
        self.assertEqual(self.server.asked, [])

    def test_install_waits_for_a_look(self):
        self.server.publish(PACKAGES.make('0.2.10')[0], '0.2.10')
        self.run_helper()
        lock = (self.work / 'lock').open('w')
        fcntl.flock(lock, fcntl.LOCK_EX)
        self.addCleanup(setattr, update_app, 'PATIENCE', update_app.PATIENCE)
        update_app.PATIENCE = 0.2
        self.run_helper('install', code=3)
        update_app.PATIENCE = 60
        threading.Timer(0.3, lock.close).start()
        self.run_helper('install')
        self.assertEqual(self.version(), 'Neo98 0.2.10')

    @unittest.skipIf(MACOS, 'the unpacked folder of the Linux archive')
    def test_archive_folder(self):
        self.server.publish(PACKAGES.make('0.2.10')[0], '0.2.10')
        self.app = PACKAGES.make('0.2.9')[0].parent / 'mount'
        status = self.run_helper()
        self.assertEqual((status['state'], status['reason']), ('available', 'Only the AppImage of Neo98 can update itself.'))

    @unittest.skipUnless(MACOS, 'signatures are of the Mac')
    def test_app_without_signer(self):
        self.doCleanups_team()
        self.server.publish(PACKAGES.make('0.2.10')[0], '0.2.10')
        status = self.run_helper()
        self.assertEqual((status['state'], status['reason']), ('available', 'This copy of Neo98 is not signed for updates.'))
        with self.assertRaises(update_app.Problem):
            update_app.requirement(self.app)

    @unittest.skipUnless(MACOS, 'signatures are of the Mac')
    def test_new_version_of_another_signer(self):
        # The requirement for a real team, and a package signed ad hoc.
        self.doCleanups_team()
        real, update_app.team = update_app.team, lambda app: 'ABCDE12345'
        self.addCleanup(setattr, update_app, 'team', real)
        self.server.publish(PACKAGES.make('0.2.10')[0], '0.2.10')
        status = self.run_helper()
        self.assertEqual((status['state'], status['reason']), ('available', 'The signature of the new version is not valid.'))

    @staticmethod
    def doCleanups_team():
        update_app.team, update_app.requirement = REAL

    @unittest.skipUnless(MACOS, 'the disk image is of the Mac')
    def test_mount_of_a_look_that_was_cut_off(self):
        package = PACKAGES.make('0.2.10')[0]
        mount = self.work / 'new/image'
        mount.mkdir(parents=True)
        subprocess.run(['hdiutil', 'attach', '-quiet', '-readonly', '-nobrowse', '-mountpoint', str(mount), str(package)], check=True)
        self.server.publish(package, '0.2.10')
        self.assertEqual(self.run_helper()['state'], 'ready')
        self.assertFalse(mount.exists())

    @unittest.skipUnless(MACOS, 'an app is a folder')
    def test_without_the_swap(self):
        self.addCleanup(setattr, update_app, 'exchange', update_app.exchange)
        update_app.exchange = lambda new, app: False
        self.server.publish(PACKAGES.make('0.2.10')[0], '0.2.10')
        self.run_helper()
        previous = self.run_helper('install')['previous']
        self.assertEqual((self.version(), Path(previous).exists(), self.left()),
                         ('Neo98 0.2.10', True, ['lock', 'previous', 'status']))


class Feed(unittest.TestCase):
    """tools/make_update_feed.py, whose latest.json the helper reads."""

    def setUp(self):
        self.assets = Path(tempfile.mkdtemp(prefix='feed-', dir=WORK))
        for platform, name in update_app.PACKAGES.items():
            (self.assets / name).write_bytes(platform.encode())
            (self.assets / f'update-{platform}.json').write_text(json.dumps({'version': '0.3', 'file': name, 'states': ENGINES}))

    def test_written(self):
        make_update_feed.feed('v0.3', self.assets)
        latest = json.loads((self.assets / 'latest.json').read_text())
        for platform, name in update_app.PACKAGES.items():
            entry = update_app.package_of(latest, platform)
            self.assertEqual((entry['size'], entry['sha256']), (len(platform), update_app.checksum(self.assets / name)))
        self.assertEqual(sorted(path.name for path in self.assets.iterdir()), sorted(['latest.json', *update_app.PACKAGES.values()]))

    def test_refused(self):
        with self.assertRaises(RuntimeError):
            make_update_feed.feed('0.4', self.assets)
        with self.assertRaises(RuntimeError):
            make_update_feed.feed('main', self.assets)
        (self.assets / 'update-linux-x64.json').unlink()
        with self.assertRaises(RuntimeError):
            make_update_feed.feed('0.3', self.assets)
        self.assertFalse((self.assets / 'latest.json').exists())


class Host(Case):
    def environment(self, **more):
        env = {name: value for name, value in os.environ.items() if not name.startswith(('NEO98_', 'TEST_', 'APP'))}
        return env | {'NEO98_SETTINGS_DIR': str(self.settings), 'NEO98_UPDATE_FEED': self.server.address, 'NEO98_UPDATE_DELAY': '0',
                      'TEST_ENGINES': ','.join(f'{kind}={engine}' for kind, engine in ENGINES.items()),
                      'TEST_MACHINE': str(self.folder / 'machine')} | more

    def command(self, *arguments):
        return [str(self.app / 'Contents/MacOS/Neo98' if MACOS else self.app), *arguments]

    def start(self, *arguments, **more):
        result = subprocess.run(self.command(*arguments), env=self.environment(**more), capture_output=True, text=True, timeout=120)
        self.assertEqual((result.returncode, result.stderr), (0, ''), result.stdout)
        return result.stdout

    def look(self, until='state=', **more):
        """A session in which the helper looks for an update, up to a line of
        its output: the one of the helper, which has written the status then."""
        process = subprocess.Popen(self.command(), env=self.environment(TEST_LOOP='60', **more), stdout=subprocess.PIPE, text=True)
        lines = []
        for line in process.stdout:
            lines.append(line)
            if line.startswith(until):
                break
        process.terminate()
        lines += process.stdout.readlines()
        process.wait()
        process.stdout.close()
        return ''.join(lines)

    def publish(self, version='0.2.10', **changes):
        self.server.publish(PACKAGES.make(version)[0], version, **changes)

    def state(self, game, name, kind, engine):
        subprocess.run([str(PACKAGES.host), '--make-state', str(self.folder / 'machine'), game, name, kind, engine],
                       env=self.environment(), check=True)

    def choices(self):
        return update_app.read_status(self.settings) if not (self.settings / 'updates.ini').exists() else dict(
            tuple(word.strip() for word in line.split('=', 1)) for line in (self.settings / 'updates.ini').read_text().splitlines()
            if '=' in line)

    def test_command_line(self):
        self.assertEqual(self.start('--version'), 'Neo98 0.2.9\n')
        self.assertEqual(self.start('--state-engines'), ''.join(f'{kind} = {engine}\n' for kind, engine in ENGINES.items()))
        self.assertFalse(self.settings.exists())

    def test_silent_update(self):
        self.publish()
        said = self.look('MENU Install')
        self.assertIn('MENU Check for updates … automatic=1', said)
        self.assertIn('MENU Install Neo98 0.2.10 … automatic=1', said)
        self.assertNotIn('NEO98 HOST ask', said)
        said = self.start('--exe', 'C:\\with space.exe')
        self.assertEqual(said.splitlines()[-2:], ['NEO98 HOST updated from=0.2.9 to=0.2.10', 'RUN 0.2.10 [--exe] [C:\\with space.exe]'])
        self.assertEqual(self.version(), 'Neo98 0.2.10')
        # The first look of the new version removes the old one.
        self.assertIn('RUN 0.2.10', self.look())
        self.assertEqual(self.left(), ['lock', 'status'])

    def test_waits_for_another_host(self):
        self.publish()
        self.look()
        other = subprocess.Popen(self.command(), env=self.environment(NEO98_HOST_SESSION='1', NEO98_UPDATE_DELAY='30', TEST_LOOP='60'),
                                 stdout=subprocess.PIPE, text=True)
        try:
            for line in other.stdout:
                if line.startswith('MENU'):
                    break
            said = self.start()
            self.assertIn('NEO98 HOST update 0.2.10 waits: another Neo98 runs', said)
            self.assertIn('RUN 0.2.9', said)
        finally:
            other.terminate()
            other.stdout.close()
            other.wait()
        self.assertIn('RUN 0.2.10', self.start())

    def test_two_starts_at_once(self):
        """The second waits for the first to install, and goes on in the new version."""
        self.publish()
        self.look()
        starts = [subprocess.Popen(self.command(str(i)), env=self.environment(), stdout=subprocess.PIPE, text=True) for i in range(4)]
        said = [process.communicate(timeout=60)[0] for process in starts]
        self.assertEqual([process.returncode for process in starts], [0] * 4, said)
        self.assertEqual(sum('updated from=' in text for text in said), 1, said)
        self.assertTrue(all(text.count('RUN ') == 1 for text in said), said)
        self.assertEqual(self.version(), 'Neo98 0.2.10')

    def test_restart_of_the_machine_is_no_start(self):
        self.publish()
        self.look()
        self.assertIn('RUN 0.2.9', self.start(NEO98_HOST_SESSION='1'))

    def test_turned_off(self):
        self.publish()
        said = self.start(TEST_LOOP='0.5', TEST_DO='automatic-off', NEO98_UPDATE_DELAY='30')
        self.assertIn('automatic=0', said)
        self.assertEqual(self.choices()['automatic'], '0')
        self.start(TEST_LOOP='1')
        self.assertEqual(self.server.asked, [])
        # What was prepared before stays where it is.
        self.settings.joinpath('updates.ini').unlink()
        self.look()
        self.start(TEST_LOOP='0.5', TEST_DO='automatic-off', NEO98_HOST_SESSION='1')
        self.assertIn('RUN 0.2.9', self.start())

    def test_from_the_menu(self):
        self.publish()
        said = self.look('NEO98 HOST ask', TEST_DO='update', NEO98_UPDATE_ANSWER='2')
        self.assertIn('MENU Checking for updates … (busy) automatic=1', said)
        self.assertIn('ask Neo98 0.2.10 is ready: Windows closes and starts again in the new version. Save your work first. '
                      '[Restart and install] [Install at the next start] [Cancel]', said)
        self.assertEqual(self.version(), 'Neo98 0.2.9')
        said = self.start('--exe', 'x', TEST_LOOP='60', TEST_DO='update-ready', NEO98_UPDATE_ANSWER='0', NEO98_HOST_SESSION='1')
        self.assertIn('RESTART\n', said)
        self.assertEqual(said.splitlines()[-2:], ['NEO98 HOST updated from=0.2.9 to=0.2.10', 'RUN 0.2.10 [--exe] [x]'])

    def test_restart_during_a_look(self):
        """The answer comes while the helper has the folder: the restart waits for it."""
        self.publish()
        self.look()
        update_app.write_status(self.work, update_app.read_status(self.work) | {'checked': 1})
        self.server.slow = 1.5
        said = self.start(TEST_LOOP='60', TEST_DO='update-ready', NEO98_UPDATE_ANSWER='0', NEO98_HOST_SESSION='1').splitlines()
        self.assertLess(said.index('state=ready version=0.2.10'), said.index('RESTART'))
        self.assertEqual(said[-1], 'RUN 0.2.10')

    def test_menu_without_an_update(self):
        self.assertIn('NOTICE Neo98 is up to date: Version 0.2.9 is the newest one.', self.look('NOTICE', TEST_DO='update'))
        self.server.status = 500
        self.assertIn('NOTICE No update was installed: GitHub answered with error 500.', self.look('NOTICE', TEST_DO='update'))

    def test_saved_states(self):
        for game, name, kind, engine in (('One', 'a', 'dos', 'dos-3-core'), ('One', 'b', 'dos', 'dos-2-core'),
                                         ('One', 'old', 'dos', 'dos-3-older'), ('Two', 'w', 'windows', 'windows-1'),
                                         ('Two', 'files', 'off', '')):
            self.state(game, name, kind, engine)
        self.publish(states=ENGINES | {'dos': 'dos-3-other'})
        self.look()
        # Not without a question, and the question comes at the next start.
        self.assertIn('RUN 0.2.9', self.start())
        said = self.start(TEST_LOOP='1', NEO98_UPDATE_ANSWER='1')
        self.assertIn('NEO98 HOST ask Neo98 0.2.10 is ready: 2 saved states of game machines do not load in the new version any more.', said)
        self.assertIn('[Restart and install] [Later] [Skip this version]', said)
        self.assertGreater(int(self.choices()['asked']), time.time() - 60)
        # Later is a week. A game machine never asks.
        self.assertNotIn('ask', self.start(TEST_LOOP='1', NEO98_UPDATE_ANSWER='0'))
        (self.settings / 'updates.ini').unlink()
        self.assertNotIn('ask', self.start(TEST_LOOP='1', TEST_GAME='1', NEO98_UPDATE_ANSWER='0'))
        said = self.start(TEST_LOOP='1', NEO98_UPDATE_ANSWER='0')
        self.assertEqual(said.splitlines()[-1], 'RUN 0.2.10')

    def test_saved_states_that_still_load(self):
        self.state('One', 'a', 'dos', 'dos-2-core')
        self.state('Two', 'w', 'windows', 'windows-0')
        self.publish(states=ENGINES | {'windows': 'windows-2'})
        self.look()
        self.assertIn('RUN 0.2.10', self.start())

    def test_skip(self):
        self.state('One', 'a', 'dos', 'dos-3-core')
        self.publish(states=ENGINES | {'dos': 'dos-3-other'})
        self.look()
        self.start(TEST_LOOP='1', NEO98_UPDATE_ANSWER='2')
        self.assertEqual(self.choices()['skip'], '0.2.10')
        self.assertNotIn('ask', self.start(TEST_LOOP='1', NEO98_UPDATE_ANSWER='0'))
        self.publish('0.2.11')
        update_app.write_status(self.work, update_app.read_status(self.work) | {'checked': 1})
        self.look()
        self.assertIn('RUN 0.2.11', self.start())

    def test_only_a_page(self):
        self.publish(sha256='0' * 64)
        self.look()
        said = self.start(TEST_LOOP='1', NEO98_UPDATE_ANSWER='0')
        self.assertIn('MENU Download Neo98 0.2.10 … automatic=1', said)
        self.assertIn('ask Neo98 0.2.10 is available: The download is damaged: its checksum is wrong. '
                      '[Open the download page] [Later] [Skip this version]', said)
        self.assertIn(f'PAGE {update_app.REPOSITORY}/releases/tag/v0.2.10', said)

    def test_failed_install(self):
        self.publish()
        self.look()
        new = Path(update_app.read_status(self.work)['file'])
        with (new / 'Contents/Resources/release.json' if MACOS else new).open('ab') as stream:
            stream.write(b' ')
        said = self.start()
        self.assertIn('NEO98 HOST update 0.2.10 failed: The ', said)
        self.assertIn('RUN 0.2.9', said)

    def test_a_build_from_a_checkout(self):
        said = subprocess.run([str(PACKAGES.host)], env=self.environment(TEST_LOOP='1', TEST_DO='update'), capture_output=True,
                              text=True, check=True).stdout
        self.assertEqual(said, 'RUN \nMENU  automatic=1\n')
        said = subprocess.run([str(PACKAGES.host), '--version'], env=self.environment(), capture_output=True, text=True).stdout
        self.assertEqual((said, self.server.asked), ('Neo98 development build\n', []))


REAL = update_app.team, update_app.requirement
if __name__ == '__main__':
    WORK = neo98.output_directory('update-app')
    shutil.rmtree(WORK, ignore_errors=True)
    WORK.mkdir(parents=True)
    PACKAGES = Packages(WORK)
    unittest.main()
