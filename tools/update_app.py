#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Look for a new Neo98 release, prepare it, and put it in place (docs/UPDATES.md).

    update_app.py check   --app PACKAGE --release FILE --work FOLDER [--force] [--skip VERSION]
    update_app.py install --app PACKAGE --release FILE --work FOLDER
    update_app.py clean   --app PACKAGE --release FILE --work FOLDER

The host runs it with the Python of the setup toolkit (tools/host_update.h).
PACKAGE is Neo98.app on the Mac, the AppImage file on Linux, or the unpacked
folder of the Linux archive, which cannot replace itself. FILE is the
release.json of the running package. Only the release workflow writes one, so
nothing built from a checkout ever updates itself.

check downloads latest.json of the newest release, and when that is newer the
package it names. The package is unpacked into FOLDER, verified, and started
once with --version: what does not start here is never installed. install
verifies it again and exchanges it for PACKAGE. The previous version stays
until clean, or the next check, runs in the new one.

What is known stands in FOLDER/status, one `name = value` per line:

    state      none, ready (install can run) or available (a person has to)
    version    the new release, page: its page on GitHub
    file       the prepared package
    reason     why this copy cannot replace itself
    states.K   the engine of saved states of kind K in the new release
    checked    when GitHub was last asked, seconds since 1970
    failed     a release that could not be prepared or installed, why: the
               reason; it is only offered for a download by hand then
    previous   the version that was replaced, until clean
    error      what went wrong this time

The Mac app has to carry the Developer ID signature of the team that signed
the running app. The Linux packages are not signed: there the checksum from
latest.json and the connection to GitHub are what is checked.

The exit code is 0 when the command ran, 1 when it could not do its work and
3 when another process has the folder. Standard library only.
"""
from __future__ import annotations

import argparse
import fcntl
import hashlib
import json
import os
from pathlib import Path
import plistlib
import re
import shutil
import ssl
import stat
import subprocess
import sys
import time
import urllib.error
import urllib.parse
import urllib.request

REPOSITORY = 'https://github.com/horvath456/neo98'
FEED = REPOSITORY + '/releases/latest/download'
FORMAT = 1
IDENTIFIER = 'at.andreas-horvath.neo98'
PACKAGES = {'macos-arm64': 'Neo98.dmg', 'linux-x64': 'Neo98-x86_64.AppImage'}
INTERVAL = 20 * 3600
# How long an install waits for a look that a Neo98 left behind when it ended.
PATIENCE = 5
LARGEST = 1 << 30
MACOS = sys.platform == 'darwin'
# What stays known when a prepared package is dropped.
KEPT = ('checked', 'failed', 'why', 'previous')
# Where the certificate authorities are when the bundled OpenSSL, built for
# another system, does not find them by itself. macOS has the first one.
AUTHORITIES = ('/etc/ssl/cert.pem', '/etc/ssl/certs/ca-certificates.crt', '/etc/pki/tls/certs/ca-bundle.crt',
               '/etc/ssl/ca-bundle.pem', '/etc/pki/ca-trust/extracted/pem/tls-ca-bundle.pem')


class Problem(Exception):
    """What went wrong, as a sentence for the person."""


# --- Versions and the status file -------------------------------------------

def number(version):
    """0.2.10 as (0, 2, 10); None for anything that is no plain release number."""
    if not isinstance(version, str) or not re.fullmatch(r'\d{1,6}(\.\d{1,6}){1,3}', version):
        return None
    parts = [int(part) for part in version.split('.')]
    return tuple(parts + [0] * (4 - len(parts)))


def newer(version, than):
    a, b = number(version), number(than)
    return a is not None and b is not None and a > b


def read_status(work):
    status = {}
    try:
        text = (work / 'status').read_text()
    except (OSError, UnicodeDecodeError):
        return status
    for line in text.splitlines():
        name, equals, value = line.partition('=')
        if equals and not line.startswith('#'):
            status[name.strip()] = value.strip()
    return status


def write_status(work, status):
    text = ''.join(f'{name} = {" ".join(str(value).splitlines())}\n' for name, value in sorted(status.items())
                   if value not in (None, ''))
    temporary = work / f'status.{os.getpid()}'
    temporary.write_text(text)
    temporary.replace(work / 'status')


def seconds(text):
    return int(text) if str(text).isdigit() else 0


def remove(path):
    """A file or a folder, also one with folders somebody made read-only."""
    path = Path(path)
    if path.is_symlink() or path.is_file():
        path.unlink()
    elif path.is_dir():
        for folder, _, _ in os.walk(path):
            os.chmod(folder, 0o755)
        shutil.rmtree(path)


# --- Downloads ---------------------------------------------------------------

def allowed(address):
    """HTTPS, or a server on this machine (the tests)."""
    parts = urllib.parse.urlsplit(address)
    return parts.scheme == 'https' or (parts.scheme == 'http' and parts.hostname in ('127.0.0.1', 'localhost'))


class Redirects(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, request, file, code, message, headers, address):
        if not allowed(address):
            raise Problem('The download was redirected to an address without encryption.')
        return super().redirect_request(request, file, code, message, headers, address)


def opener():
    context = ssl.create_default_context()
    if not context.cert_store_stats().get('x509_ca'):
        for path in AUTHORITIES:
            if os.path.isfile(path):
                context.load_verify_locations(cafile=path)
                break
    return urllib.request.build_opener(Redirects, urllib.request.HTTPSHandler(context=context))


def request(address):
    if not allowed(address):
        raise Problem('Updates are only downloaded over HTTPS.')
    # No version and nothing about this machine: GitHub only wants a name.
    return opener().open(urllib.request.Request(address, headers={'User-Agent': 'Neo98'}), timeout=60)


def fetch_feed(feed):
    """latest.json of the newest release, or None when it has none (yet)."""
    try:
        with request(feed + '/latest.json') as response:
            data = response.read(1 << 20)
    except urllib.error.HTTPError as error:
        error.close()
        if error.code == 404:
            return None
        raise Problem(f'GitHub answered with error {error.code}.')
    except (OSError, ValueError) as error:
        raise Problem(f'GitHub could not be reached: {getattr(error, "reason", None) or error}')
    try:
        latest = json.loads(data)
    except ValueError:
        latest = None
    if not isinstance(latest, dict) or latest.get('format') != FORMAT or number(latest.get('version')) is None:
        raise Problem('The description of the newest release cannot be read.')
    return latest


def package_of(latest, platform):
    """The entry of this platform; None when the release has no package for it."""
    entry = (latest.get('platforms') or {}).get(platform)
    if entry is None:
        return None
    if (not isinstance(entry, dict) or entry.get('file') != PACKAGES[platform] or
            not isinstance(entry.get('size'), int) or not 0 < entry['size'] <= LARGEST or
            not re.fullmatch(r'[0-9a-f]{64}', str(entry.get('sha256')))):
        raise Problem('The description of the newest release cannot be read.')
    return entry


def package_address(feed, version, name):
    # The files of exactly this release: "latest" may have moved on meanwhile.
    return f'{REPOSITORY}/releases/download/v{version}/{name}' if feed == FEED else f'{feed}/{name}'


def download(address, target, entry):
    if shutil.disk_usage(target.parent).free < entry['size'] * 6:
        raise Problem('There is not enough free disk space for the update.')
    digest, size = hashlib.sha256(), 0
    try:
        with request(address) as response, target.open('wb') as out:
            while block := response.read(1 << 18):
                size += len(block)
                if size > entry['size']:
                    break
                digest.update(block)
                out.write(block)
            out.flush()
            os.fsync(out.fileno())
    except (OSError, ValueError) as error:
        raise Problem(f'The download failed: {getattr(error, "reason", None) or error}')
    if size < entry['size']:
        raise Problem('The download failed: the connection ended too early.')
    if size > entry['size'] or digest.hexdigest() != entry['sha256']:
        raise Problem('The download is damaged: its checksum is wrong.')


def checksum(path):
    digest = hashlib.sha256()
    with open(path, 'rb') as stream:
        while block := stream.read(1 << 20):
            digest.update(block)
    return digest.hexdigest()


# --- The package that runs ----------------------------------------------------

def is_appimage(path):
    try:
        with open(path, 'rb') as stream:
            head = stream.read(11)
    except OSError:
        return False
    return head[:4] == b'\x7fELF' and head[8:11] == b'AI\x02'


def why_not(app, platform):
    """Why this copy cannot be exchanged for another, as a sentence; '' when it can."""
    if platform == 'macos-arm64':
        # Started from the disk image, or from the Downloads folder, which
        # macOS shows a new app only through a read-only copy.
        if '/AppTranslocation/' in str(app) or os.statvfs(app).f_flag & os.ST_RDONLY:
            return 'Move Neo98 to the Applications folder first, so that it can update itself.'
        if not team(app):
            return 'This copy of Neo98 is not signed for updates.'
    elif not is_appimage(app):
        return 'Only the AppImage of Neo98 can update itself.'
    if not os.access(app.parent, os.W_OK) or (app.is_dir() and not os.access(app, os.W_OK)):
        return f'You may not change the folder {app.parent}.'
    return ''


# --- macOS: disk image, signature, exchange -----------------------------------

def tool(*command, timeout=600):
    return subprocess.run([str(word) for word in command], capture_output=True, text=True, errors='replace',
                          stdin=subprocess.DEVNULL, timeout=timeout)


def team(app):
    """The team identifier in the signature of an app, '' for an ad hoc one."""
    match = re.search(r'^TeamIdentifier=([A-Z0-9]{10})$', tool('/usr/bin/codesign', '-dvv', app).stderr, re.M)
    return match[1] if match else ''


def requirement(app):
    """What a new version has to satisfy: this app, signed with the Developer
    ID of the team that signed the copy that runs."""
    signer = team(app)
    if not signer:
        raise Problem('This copy of Neo98 is not signed for updates.')
    return (f'anchor apple generic and identifier "{IDENTIFIER}" and '
            'certificate 1[field.1.2.840.113635.100.6.2.6] exists and '
            f'certificate leaf[field.1.2.840.113635.100.6.1.13] exists and certificate leaf[subject.OU] = "{signer}"')


def app_version(app):
    try:
        with (app / 'Contents/Info.plist').open('rb') as stream:
            info = plistlib.load(stream)
    except (OSError, ValueError, plistlib.InvalidFileException):
        return ''
    return info.get('CFBundleShortVersionString', '') if info.get('CFBundleIdentifier') == IDENTIFIER else ''


def verify_app(new, app, version):
    result = tool('/usr/bin/codesign', '--verify', '--deep', '--strict', f'-R={requirement(app)}', new)
    if result.returncode:
        raise Problem('The signature of the new version is not valid.')
    # After the signature, which covers Info.plist.
    if app_version(new) != version:
        raise Problem('The download holds another version than announced.')


def unpack_image(image, folder):
    """Neo98.app out of the disk image, which the Finder never shows."""
    mount, new = folder / 'image', folder / 'Neo98.app'
    mount.mkdir()
    result = tool('/usr/bin/hdiutil', 'attach', '-readonly', '-nobrowse', '-noautoopen', '-mountpoint', mount, image)
    if result.returncode:
        raise Problem('The disk image could not be opened: ' + result.stderr.strip())
    try:
        copied = tool('/usr/bin/ditto', mount / 'Neo98.app', new)
        if copied.returncode:
            raise Problem('The new version could not be unpacked: ' + copied.stderr.strip())
    finally:
        for attempt in range(5):
            if not tool('/usr/bin/hdiutil', 'detach', *(['-force'] if attempt > 1 else []), mount).returncode:
                break
            time.sleep(1)
    mount.rmdir()
    # The disk image hides the ".app" in its window with a flag of the Finder
    # on the bundle (tools/dmg_layout.py), which a strict check of the
    # signature refuses. The signature does not cover it, and an app on the
    # disk shows without ".app" anyway.
    tool('/usr/bin/xattr', '-d', 'com.apple.FinderInfo', new)
    return new


def exchange(new, app):
    """Swap two folders of one volume in a single step where the file system
    can. True when `new` then holds the old app."""
    try:
        import ctypes
        libc = ctypes.CDLL(None, use_errno=True)
        return libc.renamex_np(os.fsencode(new), os.fsencode(app), 2) == 0  # RENAME_SWAP
    except Exception:
        return False


def install_app(new, app, work):
    previous = work / 'previous' / app.name
    remove(previous.parent)
    beside = None
    if os.stat(new).st_dev != os.stat(app.parent).st_dev:
        # Renaming does not cross volumes: a copy beside the app first.
        beside = app.with_name(f'.{app.name}.update')
        remove(beside)
        if tool('/usr/bin/ditto', new, beside).returncode:
            remove(beside)
            raise Problem(f'The new version could not be copied to {app.parent}.')
        remove(new)
        new = beside
    if not exchange(new, app):
        aside = app.with_name(f'.{app.name}.previous')
        remove(aside)
        app.rename(aside)
        try:
            new.rename(app)
        except OSError:
            aside.rename(app)
            raise
        aside.rename(new)
    if beside:
        return beside
    previous.parent.mkdir()
    new.rename(previous)
    return previous


# --- Linux: one file for another ----------------------------------------------

def install_image(new, app):
    beside, previous = app.with_name(f'.{app.name}.update'), app.with_name(f'.{app.name}.previous')
    remove(beside)
    remove(previous)
    try:
        shutil.copyfile(new, beside)
        beside.chmod(stat.S_IMODE(app.stat().st_mode) | 0o700)
        with beside.open('rb') as stream:
            os.fsync(stream.fileno())
        if checksum(beside) != checksum(new):
            raise Problem('The new version could not be copied.')
        try:
            os.link(app, previous)
        except OSError:
            shutil.copy2(app, previous)
        # A running AppImage keeps the file it was started from.
        beside.replace(app)
    except BaseException:
        remove(beside)
        raise
    remove(new)
    return previous


# --- The commands -------------------------------------------------------------

def starts(new, platform, version):
    """Whether the new version runs on this system at all: it says its number."""
    program = new / 'Contents/MacOS/Neo98' if platform == 'macos-arm64' else new
    env = {name: value for name, value in os.environ.items()
           if not name.startswith('NEO98_') and name not in ('APPIMAGE', 'APPDIR', 'ARGV0', 'OWD')}
    try:
        result = subprocess.run([str(program), '--version'], capture_output=True, text=True, errors='replace',
                                stdin=subprocess.DEVNULL, timeout=120, env=env)
    except (OSError, subprocess.TimeoutExpired):
        return False
    return result.returncode == 0 and f'Neo98 {version}' in result.stdout.splitlines()


def forget(work, status):
    """Drop a prepared package, but not what else is known."""
    mount = work / 'new/image'
    if MACOS and mount.is_dir() and os.path.ismount(mount):
        # A check that was cut off left it.
        tool('/usr/bin/hdiutil', 'detach', '-force', mount)
    remove(work / 'new')
    return {name: value for name, value in status.items() if name in KEPT} | {'state': 'none'}


def forget_failure(status):
    return {name: value for name, value in status.items() if name not in ('failed', 'why')}


def clean(arguments, status):
    """The version before the last update, once the new one runs."""
    previous = status.pop('previous', '')
    if previous:
        path = Path(previous)
        # Only what install left there: the status file is no reason to remove anything else.
        if path == arguments.work / 'previous' / arguments.app.name or (
                path.parent == arguments.app.parent and path.name in (f'.{arguments.app.name}.previous',
                                                                      f'.{arguments.app.name}.update')):
            remove(path)
    remove(arguments.work / 'previous')
    return status


def check(arguments, release):
    work, app, platform = arguments.work, arguments.app, release['platform']
    status = clean(arguments, read_status(work))
    status.pop('error', None)
    if status.get('state') != 'none' and not newer(status.get('version'), release['version']):
        status = forget(work, status)
    now = int(time.time())
    if not arguments.force and 0 <= now - seconds(status.get('checked', '0')) < INTERVAL:
        return status
    try:
        latest = fetch_feed(arguments.feed)
    except Problem as problem:
        return status | {'error': str(problem)}
    status['checked'] = now
    entry = package_of(latest, platform) if latest else None
    if entry is None or not newer(latest['version'], release['version']):
        return forget(work, status)
    version = latest['version']
    if not arguments.force and version == arguments.skip:
        return forget(work, status)
    found = {'checked': now, 'version': version, 'page': f'{REPOSITORY}/releases/tag/v{version}'}
    engines = entry.get('states') if isinstance(entry.get('states'), dict) else {}
    found |= {f'states.{kind}': engine for kind, engine in engines.items()
              if re.fullmatch(r'[a-z-]{1,20}', str(kind)) and isinstance(engine, str)}
    if version == status.get('failed') and not arguments.force:
        return forget(work, status) | found | {'state': 'available', 'reason': status.get('why', '')}
    if reason := why_not(app, platform):
        return forget(work, status) | found | {'state': 'available', 'reason': reason}
    if (status.get('state') == 'ready' and status.get('version') == version and
            status.get('sha256') == entry['sha256'] and Path(status.get('file', '')).exists()):
        return status
    status = forget(work, status)
    folder = work / 'new'
    folder.mkdir()
    try:
        package = folder / entry['file']
        download(package_address(arguments.feed, version, entry['file']), package, entry)
        if platform == 'macos-arm64':
            new = unpack_image(package, folder)
            package.unlink()
            verify_app(new, app, version)
        else:
            new = package
            new.chmod(0o755)
        if not starts(new, platform, version):
            raise Problem('The new version does not start on this system.')
    except (Problem, OSError, subprocess.SubprocessError) as problem:
        # A broken connection is tried again tomorrow, a release that does
        # not run here is not.
        final = not str(problem).startswith(('The download failed', 'There is not enough'))
        return forget(work, status) | {'error': str(problem)} | (
            found | {'state': 'available', 'reason': str(problem), 'failed': version, 'why': str(problem)} if final else {})
    return forget_failure(status) | found | {'state': 'ready', 'file': new, 'sha256': entry['sha256']}


def install(arguments, release):
    work, app, platform = arguments.work, arguments.app, release['platform']
    status = read_status(work)
    version, new = status.get('version'), Path(status.get('file', ''))
    if status.get('state') != 'ready' or not newer(version, release['version']) or new.parent != work / 'new':
        return forget(work, status) | {'error': 'No update is prepared.'}, 1
    if reason := why_not(app, platform):
        return status | {'state': 'available', 'reason': reason, 'error': reason}, 1
    try:
        if platform == 'macos-arm64':
            verify_app(new, app, version)
            previous = install_app(new, app, work)
        else:
            if checksum(new) != status.get('sha256'):
                raise Problem('The prepared update is damaged.')
            previous = install_image(new, app)
    except (Problem, OSError, subprocess.SubprocessError) as problem:
        reason = f'The last try to install it failed: {problem}'
        return forget(work, status) | {name: value for name, value in status.items() if name in ('version', 'page')} | {
            'state': 'available', 'error': str(problem), 'failed': version, 'why': reason, 'reason': reason}, 1
    print(f'installed {version} over {release["version"]}')
    return forget(work, status) | {'previous': previous}, 0


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('command', choices=('check', 'install', 'clean'))
    parser.add_argument('--app', type=Path, required=True)
    parser.add_argument('--release', type=Path, required=True)
    parser.add_argument('--work', type=Path, required=True)
    parser.add_argument('--feed', default=FEED, help='another place of latest.json and the packages (tests)')
    parser.add_argument('--skip', default='', metavar='VERSION', help='a release the person does not want')
    parser.add_argument('--force', action='store_true', help='ask now, also for a release that was skipped or failed')
    arguments = parser.parse_args(argv)
    arguments.app, arguments.work = arguments.app.resolve(), Path(os.path.abspath(arguments.work))
    arguments.feed = arguments.feed.rstrip('/')
    release = json.loads(arguments.release.read_text())
    if number(release.get('version')) is None or release.get('platform') not in PACKAGES:
        parser.error(f'{arguments.release} describes no release')
    arguments.work.mkdir(parents=True, exist_ok=True)
    with (arguments.work / 'lock').open('w') as lock:
        until = time.monotonic() + (PATIENCE if arguments.command == 'install' else 0)
        while True:
            try:
                fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
                break
            except OSError:
                if time.monotonic() >= until:
                    print('Another Neo98 is updating.')
                    return 3
                time.sleep(0.05)
        code = 0
        if arguments.command == 'install':
            status, code = install(arguments, release)
        elif arguments.command == 'clean':
            status = clean(arguments, read_status(arguments.work))
        else:
            try:
                status = check(arguments, release)
            except (Problem, OSError) as problem:
                status, code = forget(arguments.work, read_status(arguments.work)) | {'error': str(problem)}, 1
        write_status(arguments.work, status)
    print(' '.join(f'{name}={status[name]}' for name in ('state', 'version', 'error') if status.get(name)))
    return code


if __name__ == '__main__':
    sys.exit(main())
