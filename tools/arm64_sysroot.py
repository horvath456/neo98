#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Andreas Horvath
"""The headers and libraries of a 64-bit ARM Linux, to build Neo98 for it on
another machine.

A Raspberry Pi Zero 2 W has 512 MB of memory, too little to compile Neo98, so
a Linux x64 PC does it (NEO98_CROSS=linux-arm64, docs/LINUX-ARM64.md). This
script downloads the arm64 packages of Debian 12 into build/arm64-sysroot and
unpacks them there. It needs no root and installs nothing. Debian 12 is the
older of the two systems Raspberry Pi OS is made from today; a program built
against it runs on both.

The list of packages is signed: gpgv checks it against the keys of the package
debian-archive-keyring, and every package is checked against its sha256 there.

    python3 tools/arm64_sysroot.py [--keyring FILE] [--force]
"""
import argparse
import hashlib
import json
import lzma
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import urllib.request

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / 'build/arm64-sysroot'
MIRROR = 'https://deb.debian.org/debian'
SUITE = 'bookworm'
KEYRINGS = ('/usr/share/keyrings/debian-archive-keyring.gpg', '/usr/share/keyrings/debian-archive-keyring.pgp')
WANTED = ('libc6-dev', 'libstdc++-12-dev', 'linux-libc-dev', 'zlib1g-dev', 'libsdl2-dev', 'libdrm-dev', 'libinput-dev',
          'libudev-dev', 'libgbm-dev', 'libwayland-dev', 'libegl-dev', 'libgles-dev', 'libgdk-pixbuf-2.0-dev',
          'libglib2.0-dev', 'libgtk-3-dev', 'libjpeg62-turbo-dev')
# Programs, services and data of the target that neither a compiler nor a
# linker reads.
LEFT_OUT = re.compile(r'^(adduser|adwaita-icon-theme|bash|binutils.*|bsdutils|ca-certificates|cmake|coreutils|cpp.*|dash|'
                      r'dbus.*|dconf.*|debconf.*|debianutils|default-dbus.*|dpkg.*|file|fontconfig.*|fonts-.*|gcc-1\d$|gcc|'
                      r'gir1\.2-.*|grep|gtk-update-icon-cache|hicolor-icon-theme|init-system-helpers|keyboard-configuration|'
                      r'libarchive.*|libgirepository.*|libglib2\.0-dev-bin|libpam.*|login|media-types|mount|passwd|perl.*|'
                      r'python3.*|readline-common|sed|sensible-utils|systemd.*|tar|tzdata|ucf|udev|'
                      r'util-linux.*|xdg-.*|xfonts-.*|xkb-data)$')


def fetch(url):
    with urllib.request.urlopen(url, timeout=120) as response:
        return response.read()


def release_hashes(keyring):
    """The sha256 of the package lists, from the signed InRelease."""
    signed = fetch(f'{MIRROR}/dists/{SUITE}/InRelease')
    with tempfile.TemporaryDirectory() as folder:
        source, clear = Path(folder) / 'InRelease', Path(folder) / 'Release'
        source.write_bytes(signed)
        subprocess.run(['gpgv', '--quiet', '--keyring', str(keyring), '--output', str(clear), str(source)], check=True)
        text = clear.read_text()
    section = text.split('\nSHA256:\n', 1)[1]
    result = {}
    for line in section.splitlines():
        if not line.startswith(' '):
            break
        digest, _, name = line.split()
        result[name] = digest
    return result


def packages(keyring):
    name = 'main/binary-arm64/Packages.xz'
    data = fetch(f'{MIRROR}/dists/{SUITE}/{name}')
    if hashlib.sha256(data).hexdigest() != release_hashes(keyring)[name]:
        raise RuntimeError('The package list does not match its signed sha256')
    found, provided = {}, {}
    for record in lzma.decompress(data).decode().split('\n\n'):
        fields = dict(re.findall(r'^([A-Za-z0-9-]+): ?(.*)$', record, re.M))
        if 'Package' not in fields:
            continue
        found[fields['Package']] = fields
        for virtual in fields.get('Provides', '').split(','):
            if virtual.strip():
                provided.setdefault(virtual.split('(')[0].strip(), fields['Package'])
    return found, provided


def closure(found, provided):
    chosen, open_names = {}, list(WANTED)
    while open_names:
        name = open_names.pop()
        name = name if name in found else provided.get(name, name)
        if name in chosen or LEFT_OUT.match(name):
            continue
        if name not in found:
            raise RuntimeError('No package ' + name)
        chosen[name] = fields = found[name]
        for relation in (fields.get('Pre-Depends', '') + ',' + fields.get('Depends', '')).split(','):
            names = [re.split(r'[ (:]', part.strip())[0] for part in relation.split('|') if part.strip()]
            known = [n for n in names if n in found or n in provided]
            if known:
                open_names.append(known[0])
    return chosen


def relative_links(root):
    """An absolute link of a package names a file of the target, not of this machine."""
    for folder, folders, files in os.walk(root):
        for name in folders + files:
            path = Path(folder) / name
            if path.is_symlink() and os.readlink(path).startswith('/'):
                target = root / os.readlink(path).lstrip('/')
                path.unlink()
                path.symlink_to(os.path.relpath(target, path.parent))


def build(keyring, force=False):
    stamp = OUT / 'neo98-sysroot.json'
    if stamp.is_file() and not force and json.loads(stamp.read_text())['wanted'] == list(WANTED):
        return OUT
    chosen = closure(*packages(keyring))
    print(f'{len(chosen)} packages, {sum(int(f["Size"]) for f in chosen.values()) >> 20} MB', flush=True)
    downloads = ROOT / 'build/arm64-debs'
    downloads.mkdir(parents=True, exist_ok=True)
    temporary = OUT.with_name(OUT.name + '.new')
    shutil.rmtree(temporary, ignore_errors=True)
    # Debian 12 keeps /lib and the like as links into /usr.
    for name in ('lib', 'bin', 'sbin'):
        (temporary / 'usr' / name).mkdir(parents=True)
        (temporary / name).symlink_to('usr/' + name)
    for name, fields in sorted(chosen.items()):
        path = downloads / Path(fields['Filename']).name
        if not path.is_file() or hashlib.sha256(path.read_bytes()).hexdigest() != fields['SHA256']:
            data = fetch(f'{MIRROR}/{fields["Filename"]}')
            if hashlib.sha256(data).hexdigest() != fields['SHA256']:
                raise RuntimeError(f'{name}: sha256 differs from the signed list')
            path.write_bytes(data)
        # dpkg-deb -x would replace the links above by folders.
        stream = subprocess.Popen(['dpkg-deb', '--fsys-tarfile', str(path)], stdout=subprocess.PIPE)
        subprocess.run(['tar', '-x', '--keep-directory-symlink', '--no-same-owner', '-C', str(temporary)],
                       stdin=stream.stdout, check=True)
        if stream.wait():
            raise RuntimeError('dpkg-deb failed for ' + name)
    relative_links(temporary)
    (temporary / 'neo98-sysroot.json').write_text(json.dumps(
        {'suite': SUITE, 'wanted': list(WANTED), 'packages': {n: f['Version'] for n, f in sorted(chosen.items())}}, indent=1) + '\n')
    shutil.rmtree(OUT, ignore_errors=True)
    temporary.rename(OUT)
    return OUT


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--keyring', type=Path, help='the keys of debian-archive-keyring, if that package is not installed')
    parser.add_argument('--force', action='store_true', help='make it again')
    args = parser.parse_args()
    keyring = args.keyring or next((Path(k) for k in KEYRINGS if Path(k).is_file()), None)
    if keyring is None:
        sys.exit('The keys of Debian are missing: install debian-archive-keyring or name the file with --keyring')
    print(build(keyring.resolve(), args.force))


if __name__ == '__main__':
    main()
