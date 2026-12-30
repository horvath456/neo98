#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""New DOS sessions see drives mounted while an earlier session runs."""
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(ROOT / 'tools'))
import neo98
from build_dosbox_pure import core_dylib
from test_win98_iso import iso_bytes

out = ROOT / 'build/dos-drive-refresh'
out.mkdir(parents=True, exist_ok=True)
first, second = out / 'first', out / 'second'
first.mkdir(exist_ok=True)
second.mkdir(exist_ok=True)
# DISC.COM asks MSCDEX about D: (INT 2Fh AX=150Bh, CX=3). Expect
# AX=5AD8h and BX=ADADh. WRITE.COM returns the DOS create error, or 0.
entries = [('DISC.COM', bytes.fromhex('b80b15b90300cd2f3dd85a750b81fbadad7505b82c4ccd21b8014ccd21')),
           ('WRITE.COM', bytes.fromhex('ba110131c9b43ccd21720231c0b44ccd21') + b'NEW.TXT\0')]
# PAIR.COM asks MSCDEX about both F: and G: and exits with 46 only if
# both calls return the same exact signature checked by DISC.COM.
entries.append(('PAIR.COM', bytes.fromhex('b80b15b90500cd2f3dd85a751e81fbadad7518'
                                         'b80b15b90600cd2f3dd85a750b81fbadad7505'
                                         'b82e4ccd21b8014ccd21')))
# COMMAND.COM uses the Windows 98 long-name search even for 8.3 files.
# INT 21h AX=714Eh: find the on-disc program from another drive.
(first / 'FIND.COM').write_bytes(bytes.fromhex('b84e71b93700ba1e01be0100bf0002f9cd217205b82d4ccd21b8014ccd21')
                                 + b'D:\\WIN98\\DISC.COM\0')
(first / 'DISC.COM').write_bytes(entries[0][1])
broken = out / 'broken.iso'
broken.write_bytes(b'not a disc')
disc = out / 'disc.img'
contents = iso_bytes(entries)
disc.write_bytes(contents)
selected = out / 'game.IsO'
selected.unlink(missing_ok=True)
selected.symlink_to(disc.name)
cue = out / 'tracks.cue'
cue.unlink(missing_ok=True)
cue.symlink_to(broken.name)
folder = out / 'cd.iso'
(folder / 'WIN98').mkdir(parents=True, exist_ok=True)
for name, data in entries:
    (folder / 'WIN98' / name).write_bytes(data)
# Close an invalid handle (error 6), then probe a missing destination as
# COMMAND.COM's COPY does (AX=716Ch, BX=1040h, DX=0101h). Expect carry and
# error 2, then 2 again from AH=59h, not the preceding error 6.
(first / 'EXTERR.COM').write_bytes(bytes.fromhex('bbffffb43ecd21732c83f8067527'
                                               'bb401031c9ba0101be3a01b86c71cd21731583f8027510'
                                               '31dbb459cd2183f8027505b82f4ccd21b8014ccd21')
                                  + b'G:\\ABSENT.BIN\0')
# AX=7141h with and without wildcard matching on a read-only CD. Return
# zero on success, the DOS error on carry, or 255 if AH=59h disagrees.
for name, si, target in [('EXACT', 0, 'DISC.COM'), ('MATCH', 1, 'DISC*.COM'), ('NOMATCH', 1, 'NONE*.COM')]:
    code = bytes.fromhex(f'be{si:02x}00 b90100 b84171 f9 cd21 7205 b8004c cd21'
                         ' 50 31db b459 cd21 59 39c8 7402 b0ff b44c cd21')
    # MOV DX, address of the filename after the code (COM starts at 100h).
    dx = b'\xba' + (0x100 + 3 + len(code)).to_bytes(2, 'little')
    (first / (name + '.COM')).write_bytes(dx + code + b'D:\\WIN98\\' + target.encode('ascii') + b'\0')
(first / 'WAIT.COM').write_bytes(bytes.fromhex('b400cd16b8074ccd21'))
(first / 'DONE.COM').write_bytes(bytes.fromhex('b82a4ccd21'))
(second / 'DONE.COM').write_bytes(bytes.fromhex('b82b4ccd21'))
# INT 21h: create MARK.TXT, exit with the carry flag as the status.
(second / 'CREATE.COM').write_bytes(bytes.fromhex('ba110131c9b43ccd2119c0f7d8b44ccd21') + b'MARK.TXT\0')
(second / 'MARK.TXT').unlink(missing_ok=True)
core = core_dylib()
binary = out / 'test-dos-drive-refresh'
flags = ['-std=c++17', '-O1', '-g', '-fsanitize=address,undefined', '-pthread', f'-DNEO98_DOSBOX_CORE="{core}"']
subprocess.run(['clang++', *flags, str(ROOT / 'tools/test_dos_drive_refresh.cpp'),
                str(ROOT / 'tools/host_dos_vm.cpp'), str(ROOT / 'src/dos_vm.cpp'), str(ROOT / 'src/sound_synth.cpp'),
                    str(ROOT / 'src/sound_microphone.cpp'), str(ROOT / 'src/sound_mixer.cpp'),
                    str(ROOT / 'src/pc_speaker.cpp'), str(ROOT / 'src/volume.cpp'),
                '-o', str(binary)], check=True, env=neo98.tool_environment(), cwd=ROOT)
result = subprocess.run([str(binary), str(first), str(second), str(selected), str(folder), str(broken), str(cue)],
                        cwd=ROOT, capture_output=True, text=True, timeout=90)
(out / 'native.log').write_text(result.stdout + result.stderr)
print(result.stdout)
if result.returncode:
    print(result.stderr[-6000:])
assert result.returncode == 0, result.returncode
assert disc.read_bytes() == contents
assert not (folder / 'WIN98/NEW.TXT').exists()
assert (folder / 'WIN98/DISC.COM').read_bytes() == entries[0][1]
