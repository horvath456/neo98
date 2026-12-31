#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Insert a disk image mounted outside NEO98; retain it through errors/eject/quit.
An ISO file goes to the drive without a mount of macOS."""
if __name__ == '__main__':
    import sys as _sys
    if _sys.platform != 'darwin':
        print('SKIP: mounts images with hdiutil, which exists on macOS only')  # macOS only; skipped elsewhere
        _sys.exit(77)
import json
import os
from pathlib import Path
import plistlib
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
import neo98
import win98_c
import test_media_change_guest as media

OUT = ROOT / 'build/mounted-cd'

def mounted_images():
    return plistlib.loads(subprocess.check_output(['hdiutil', 'info', '-plist'])).get('images', [])

def disk_image(name, text):
    """An image in a format of macOS, which only macOS can open."""
    folder, image = OUT / name, OUT / f'{name}.dmg'
    folder.mkdir(exist_ok=True)
    (folder / 'README.TXT').write_bytes(text)
    subprocess.run(['hdiutil', 'create', '-quiet', '-ov', '-fs', 'HFS+', '-volname', name, '-format', 'UDZO',
                    '-srcfolder', str(folder), str(image)], check=True)
    return image

def main():
    OUT.mkdir(parents=True, exist_ok=True)
    media.OUT = OUT
    fixture = media.build_fixture(neo98.tool_environment())
    external = disk_image('neo98external', b'external disc\r\n')
    owned = disk_image('neo98owned', b'owned disc\r\n')
    plain = media.iso('neo98plain', {'README.TXT': b'plain disc\r\n'})
    first = OUT / 'first-disc'
    first.mkdir(exist_ok=True)
    (first / 'README.TXT').write_text('first disc\n')
    invalid = OUT / 'invalid.iso'
    invalid.write_bytes(b'not a disk image\n')
    bad_cue = OUT / 'invalid.cue'
    bad_cue.write_text('FILE "absent.bin" BINARY\n TRACK 01 MODE1/2048\n INDEX 01 00:00:00\n')
    win98_c.use_pristine()
    drive = OUT / 'drive-c'
    shutil.rmtree(drive, ignore_errors=True)
    subprocess.run(['cp', *(['-c'] if __import__('sys').platform == 'darwin' else ['--reflink=auto']), '-R', str(win98_c.FOLDER.resolve()), str(drive)], check=True)
    attached = plistlib.loads(subprocess.check_output([
        'hdiutil', 'attach', '-readonly', '-nobrowse', '-noverify', '-plist', str(external)]))
    mount = next(Path(e['mount-point']) for e in attached['system-entities'] if e.get('mount-point'))
    try:
        steps = [f'5:cdrom-insert={external}', f'1:cdrom-insert={invalid}',
                 f'1:cdrom-insert={OUT / "missing.iso"}', '1:describe',
                 f'1:cdrom-insert={external}', '1:cdrom-eject',
                 f'1:cdrom-insert={owned}', f'1:cdrom-insert={bad_cue}', '1:describe',
                 # The fixture quits after its eighth device event, so the
                 # reinsertion that produces it comes last.
                 f'1:cdrom-insert={owned}', '1:quit']
        env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
                   NEO98_HOST_MENU=';'.join(steps), NEO98_HOST_INPUT='')
        env.pop('NEO98_HOST_ATTACHED', None)
        result = subprocess.run([str(ROOT / 'build/native-app/neo98-host'), str(fixture), str(media.FONT),
                                 '--system-tree', '--quiet', '--drive-c', str(drive),
                                 '--no-registry-file', '--cdrom', str(first)],
                                cwd=ROOT, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                text=True, timeout=90)
        log = result.stdout
        (OUT / 'host.log').write_text(log)
        env['NEO98_HOST_MENU'] = f'5:cdrom-insert={plain};1:describe;1:quit'
        (drive / 'DEVCHG.LOG').rename(OUT / 'events.log')
        result_plain = subprocess.run(result.args, cwd=ROOT, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                      text=True, timeout=90)
        log_plain = result_plain.stdout
        (OUT / 'plain.log').write_text(log_plain)
        events = (OUT / 'events.log').read_text()
        plain_events = (drive / 'DEVCHG.LOG').read_text()
        arrivals = [line for line in events.splitlines() if line.startswith('event=00008000')]
        checks = {
            'an ISO file is read without a mount': 'label=NEO98PLAIN ' in plain_events and 'current-read=00000000 current-byte=00000070' in plain_events
                                                  and 'hdiutil' not in log_plain and result_plain.returncode == 0,
            'external image is readable in the guest': sum('label=NEO98EXTERN ' in line and 'current-read=00000000 current-byte=00000065' in line for line in arrivals) == 2,
            'owned image is readable after reinsertion': sum('label=NEO98OWNED ' in line and 'current-read=00000000 current-byte=0000006f' in line for line in arrivals) == 2,
            'external mount is reused twice': log.count(f'hdiutil reuse {external}') == 2,
            'owned mount is reused without losing ownership': f'hdiutil reuse {owned}' in log,
            'invalid ISO, missing file and bad CUE show notices': log.count('HOST notice Could not mount CD-ROM') == 3,
            'the notice of an invalid ISO has both reasons': 'Neo98: the data track has no ISO 9660 volume descriptor' in log and 'macOS: hdiutil: attach failed' in log,
            'failed inserts retain the menu medium': 'CD-ROM D: neo98external' in log and 'CD-ROM D: neo98owned' in log,
            'external mount remains readable after eject and quit': (mount / 'README.TXT').read_bytes() == b'external disc\r\n',
            'only the owned image is detached': log.count('HOST hdiutil detach ') == 1 and '(quit)' in log,
            'owned image is absent after quit': not any(Path(i['image-path']).resolve() == owned.resolve() for i in mounted_images()),
            'host ends normally': result.returncode == 0,
        }
        (OUT / 'results.json').write_text(json.dumps({'checks': checks, 'events': events.splitlines()}, indent=2) + '\n')
        for name, ok in checks.items():
            print(('ok   ' if ok else 'FAIL ') + name)
        assert all(checks.values()), str(OUT / 'host.log')
        print(f'MOUNTED CD PASS: {len(checks)} checks')
    finally:
        subprocess.run(['hdiutil', 'detach', '-force', str(mount)], check=True)

if __name__ == '__main__':
    main()
