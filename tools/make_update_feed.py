#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Write latest.json, by which installed packages find a new release (docs/UPDATES.md).

    python3 tools/make_update_feed.py --version v0.2.40 --assets FOLDER

FOLDER holds the finished packages of all platforms, and for each platform the
update-PLATFORM.json that tools/make_release_assets.py wrote beside its
package: the file's name and the engines of the saved states of that build.
Those files go into latest.json with the size and checksum of the packages,
which notarization has changed since, and are removed.
"""
import argparse
import hashlib
import json
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
from update_app import FORMAT, PACKAGES, number  # noqa: E402


def feed(version, assets):
    version = version.removeprefix('v')
    if number(version) is None:
        raise RuntimeError(f'{version} is no version number')
    platforms = {}
    parts = sorted(assets.glob('update-*.json'))
    for part in parts:
        platform = part.stem.removeprefix('update-')
        entry = json.loads(part.read_text())
        if entry['version'] != version or entry['file'] != PACKAGES[platform]:
            raise RuntimeError(f'{part.name} describes {entry["file"]} {entry["version"]}, not {PACKAGES[platform]} {version}')
        if not entry['states']:
            raise RuntimeError(f'{part.name} names no engines of saved states')
        data = (assets / entry['file']).read_bytes()
        platforms[platform] = {'file': entry['file'], 'size': len(data), 'sha256': hashlib.sha256(data).hexdigest(),
                               'states': entry['states']}
    if missing := sorted(set(PACKAGES) - set(platforms)):
        raise RuntimeError('No package for ' + ', '.join(missing))
    (assets / 'latest.json').write_text(json.dumps({'format': FORMAT, 'version': version, 'platforms': platforms}, indent=2) + '\n')
    for part in parts:
        part.unlink()
    return platforms


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--version', required=True)
    parser.add_argument('--assets', type=Path, required=True)
    args = parser.parse_args()
    feed(args.version, args.assets)
    print((args.assets / 'latest.json').read_text(), end='')
    return 0


if __name__ == '__main__':
    sys.exit(main())
