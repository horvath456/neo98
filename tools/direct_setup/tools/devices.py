#!/usr/bin/env python3
"""devices.py TREE [SECONDS]: the devices of the machine, installed by Windows' own device installer.

machine.reg (tools/machine.py) puts what hardware detection finds below HKLM\\Enum; then one program
(tools/mkpid.py devices) has SETUPX.DLL install every one: the two software devices the INFs entered first
(Processor support, the software device enumerator), then the detected ones in the order detection found them,
which is the order of the driver keys (System\\0000, System\\0001, ...)."""
import os, re, shutil, subprocess, sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).parent)); import mkpid
def run(tree, exe, command, limit):
    env = dict(os.environ, NEO98_SETTINGS_DIR=str(tree / 'cfg'), NEO98_LOG_TO_FILE='0', SDL_AUDIODRIVER='dummy', SDL_VIDEODRIVER='dummy')
    done = subprocess.run([os.environ['NEO98_DIRECT_CLI'], '--drive-c', str(tree / 'C'), '--cdrom', os.environ['NEO98_DIRECT_ISO'],
                           '--exe', exe, '--command', command, '--time-limit', str(limit), '--screenshot', str(tree / 'devices.png')],
                          env=env, capture_output=True, text=True, errors='replace', timeout=limit + 60)
    if done.returncode: sys.exit(f'{command}: neo98-cli ended with {done.returncode}\n{done.stdout[-2000:]}{done.stderr[-2000:]}')
    return done
def main():
    tree = Path(sys.argv[1]); drive = tree / 'C'; limit = int(sys.argv[2]) if len(sys.argv) > 2 else 180
    machine = Path(__file__).parent.parent / 'machine.reg'
    ids = ['Root\\Processor_Update\\0000', 'Root\\SwEnum\\0000'] + [m for m in re.findall(r'^\[HKEY_LOCAL_MACHINE\\Enum\\([^\]]+)\]', machine.read_text('latin-1'), re.M) if not m.lower().endswith('\\logconfig')]
    # The names of Setup's page "Identification" (Neo98's answer file: NEO98, WORKGROUP): the network installer asks for them otherwise.
    names = ('[HKEY_LOCAL_MACHINE\\System\\CurrentControlSet\\Services\\VxD\\VNETSUP]\r\n"ComputerName"="NEO98"\r\n"Workgroup"="WORKGROUP"\r\n"Comment"="NEO98"\r\n\r\n'
             '[HKEY_LOCAL_MACHINE\\System\\CurrentControlSet\\Control\\ComputerName\\ComputerName]\r\n"ComputerName"="NEO98"\r\n\r\n'
             # Setup's own code makes this devnode, with the ID in MACHINE.INF's spelling.
             '[HKEY_LOCAL_MACHINE\\Enum\\Root\\Processor_Update\\0000]\r\n"HardwareID"="PROCESSOR_UPDATE"\r\n\r\n')
    # What the network installer left for the second boot when Setup called it (NETLOG.TXT of an installation: NetSetupFlags=7
    # after its "first time setup"), and the boot's number; and Setup's answer file, which it reads its [Network] from.
    names += ('[HKEY_LOCAL_MACHINE\\Software\\Microsoft\\Windows\\CurrentVersion]\r\n"BootCount"="2"\r\n\r\n'
              '[HKEY_LOCAL_MACHINE\\Software\\Microsoft\\Windows\\CurrentVersion\\Setup\\NetSetup]\r\n"NetSetupFlags"=hex:07,00,00,00\r\n"FirstBootUpgrade"=hex:01,00,00,00\r\n\r\n'
              # Setup's mark "the hardware is still to be set up" (SYSTEM.1ST has it): with it NETDI leaves the protocol and the client to EnumComplete.
              '[HKEY_LOCAL_MACHINE\\Software\\Microsoft\\Windows\\CurrentVersion\\Setup]\r\n"HWSetup"="1"\r\n\r\n')
    (drive / 'WINDOWS/MSBATCH.INF').write_bytes(b'[Setup]\r\nExpress=1\r\n\r\n[Network]\r\nComputerName="NEO98"\r\nWorkgroup="WORKGROUP"\r\nDisplay=0\r\n')
    (drive / 'NEOMACH.REG').write_bytes(machine.read_bytes() + b'\r\n' + names.encode('ascii'))
    run(tree, 'C:\\WINDOWS\\REGEDIT.EXE', 'REGEDIT.EXE /S C:\\NEOMACH.REG', 30)
    (tree / 'devices.count').write_text(str(len(ids)))   # for the percentage (install.py)
    (drive / 'NEODEV.EXE').write_bytes(mkpid.devices(ids))
    log = run(tree, 'C:\\NEODEV.EXE', 'NEODEV.EXE', limit); (tree / 'devices.log').write_text(log.stdout + log.stderr)
    ini = drive / 'NEODEV.INI'; found = re.search(r'^r=(\w+)', ini.read_text('latin-1'), re.M) if ini.exists() else None
    letters = found.group(1) if found else ''
    bad = [(ids[i], letters[3 * i:3 * i + 3] or 'not reached') for i in range(len(ids)) if letters[3 * i:3 * i + 3] != 'AAA']
    print(f'{len(ids)} devices: {len(ids) - len(bad)} installed' + (f'; NOT: {bad}' if bad else ''))
    # machine.reg once more: the installer puts the name of its INF over the name detection gave a device.
    # (not the adapter's key: that one is the state before its installation, with the mark "to be installed")
    again = re.sub(rb'\[HKEY_LOCAL_MACHINE\\Enum\\Root\\Net\\0000\]\r\n(?:[^\r\[].*\r\n)*', b'', machine.read_bytes())
    assert again != machine.read_bytes()
    (drive / 'NEOMACH.REG').write_bytes(again)
    run(tree, 'C:\\WINDOWS\\REGEDIT.EXE', 'REGEDIT.EXE /S C:\\NEOMACH.REG', 30)
    for name in ('NEODEV.EXE', 'NEODEV.INI', 'NEOMACH.REG', 'WINDOWS/MSBATCH.INF'): (drive / name).unlink(missing_ok=True)
    return 1 if bad else 0
if __name__ == '__main__': sys.exit(main())
