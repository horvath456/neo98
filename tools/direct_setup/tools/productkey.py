#!/usr/bin/env python3
"""productkey.py TREE: check the product key on standard input with Windows 98's own code, and enter it as Setup does.

TREE/C is a drive on which SETUPX.DLL runs. WINDOWS\\PIDGEN.DLL lies there when the CD came with a PC; the one of a CD
from a shop is copied there from TREE/../flat for the check. The key is asked without echo, or read from
a pipe. It goes into C:\\NEOPID.INI for NEOPID.EXE (tools/mkpid.py) and into C:\\NEOPID.REG for REGEDIT; both are
deleted before this returns, and the key is in no argument, log or message. A key that is not valid is asked for again; exit code 3 when the input ends without a valid one (1 is a failure of this script)."""
import getpass, os, re, shutil, subprocess, sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).parent)); import mkpid
KEY = r'HKEY_LOCAL_MACHINE\Software\Microsoft\Windows\CurrentVersion'
def run(tree, exe, command):
    env = dict(os.environ, NEO98_SETTINGS_DIR=str(tree / 'cfg'), NEO98_LOG_TO_FILE='0', SDL_AUDIODRIVER='dummy', SDL_VIDEODRIVER='dummy')
    args = [os.environ['NEO98_DIRECT_CLI'], '--drive-c', str(tree / 'C'), '--exe', exe,
            '--command', command, '--time-limit', '60']
    done = subprocess.run(args, env=env, capture_output=True, text=True, timeout=120)
    if done.returncode:
        output = '\n'.join(part for part in (done.stdout, done.stderr) if part).strip()
        if output:
            output = re.sub(r'\b[0-9A-Z]{5}(?:-[0-9A-Z]{5}){4}\b', '<redacted-key>', output, flags=re.I)
            print(output, file=sys.stderr)
        raise subprocess.CalledProcessError(done.returncode, args)
def check(tree, key):
    """True when Windows accepts the key; it is then in the registry of the tree."""
    drive = tree / 'C'
    temporary = [drive / name for name in ('NEOPID.EXE', 'NEOPID.INI', 'NEOPID.BIN', 'NEOPID.REG')]
    library = next((p for p in (drive / 'WINDOWS').iterdir() if p.name.lower() == 'pidgen.dll'), None)
    if not library:
        temporary.append(drive / 'WINDOWS/PIDGEN.DLL'); shutil.copyfile(tree.parent / 'flat/pidgen.dll', temporary[-1])
    try:
        # flags1 = 1: the key of an OEM CD, 0: the one of a CD from a shop.
        temporary[0].write_bytes(mkpid.build(int(os.environ.get('NEO98_DIRECT_PRODUCT', '9') == '9'), 0))
        temporary[1].write_bytes(f'[k]\r\nkey={key}\r\n'.encode('ascii'))
        run(tree, 'C:\\NEOPID.EXE', 'NEOPID.EXE')
        answer = dict(re.findall(r'^(\w+)=(.*?)\r?$', temporary[1].read_text('latin-1'), re.M)) if temporary[1].exists() else {}
        if answer.get('result') != '0' or not temporary[2].exists(): return False
        digital = temporary[2].read_bytes(); digital = digital[:int.from_bytes(digital[:4], 'little')] or digital
        lines = ['REGEDIT4', '', f'[{KEY}]', f'"ProductId"="{answer["pid"]}"', f'"ProductKey"="{key}"',
                 '"DigitalProductId"=hex:' + ',\\\r\n  '.join(','.join(f'{b:02x}' for b in digital[i:i + 20]) for i in range(0, len(digital), 20)), '']
        temporary[3].write_bytes('\r\n'.join(lines).encode('ascii'))
        run(tree, 'C:\\WINDOWS\\REGEDIT.EXE', 'REGEDIT.EXE /S C:\\NEOPID.REG')
        print('product key accepted, product ID', re.sub(r'\d', '9', answer['pid'])); return True
    finally:
        for path in temporary: path.unlink(missing_ok=True)
def main():
    # A key Windows does not accept is asked for again: what is installed so far stays. An empty line or the end of
    # the input gives up.
    tree = Path(sys.argv[1])
    while True:
        try: key = (getpass.getpass('Product key: ') if sys.stdin.isatty() else sys.stdin.readline()).strip().upper()
        except EOFError: key = ''
        if not key: print('No product key: nothing more is installed.'); return 3
        if not re.fullmatch(r'[0-9A-Z]{5}(-[0-9A-Z]{5}){4}', key): print('The product key has five groups of five characters. Try again.'); continue
        if check(tree, key): return 0
        print('Windows 98 does not accept this product key. Try again.')
if __name__ == '__main__': sys.exit(main())
