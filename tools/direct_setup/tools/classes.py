#!/usr/bin/env python3
"""classes.py TREE [SECONDS]: install the device classes of every INF in TREE/C/WINDOWS/INF that has a [ClassInstall]
section, with SETUPX.DLL's own DiInstallClass (tools/mkpid.py classes). Without the class keys below
Services\\Class, SYSDM.CPL's DMFirstTimeSetup finds no class to send DIF_FIRSTTIMESETUP to."""
import os, re, subprocess, sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).parent)); import mkpid; from inf import Inf
def names_class(inf):
    """Setup takes every INF that names a class: one without [ClassInstall] still gets the keys that tie the
    name of its class to the GUID (SBP2.INF; NETHPPCI.INF with a GUID of its own for Net; CXPDFGO.INF's bare key)."""
    return 'classinstall' in inf.sections or any(k and k.lower() == 'class' and f and f[0] for k, f in inf.items('Version'))
def main():
    tree = Path(sys.argv[1]); drive = tree / 'C'; limit = sys.argv[2] if len(sys.argv) > 2 else '240'
    folder = next(p for p in (drive / 'WINDOWS').iterdir() if p.name.lower() == 'inf')
    # Only the INFs Setup itself loads (SETUPPP.INF [load_inf]): one the CD merely brings along (MWDSP420.INF) keeps its class for the day its device is installed.
    loaded = [f[0].upper() for k, f in Inf(next(p for p in (drive / 'NEOINF').iterdir() if p.name.lower() == 'setuppp.inf')).items('load_inf') if f and f[0]]
    infs = sorted(p.name.upper() for p in folder.iterdir() if p.suffix.lower() == '.inf' and p.name.upper() in loaded and names_class(Inf(p)))
    infs.sort(key=loaded.index)   # Setup's order: where two INFs write the key of one class (Media's Icon), the later one stays
    (tree / 'classes.count').write_text(str(len(infs)))   # for the percentage (install.py)
    (drive / 'NEOCLASS.EXE').write_bytes(mkpid.classes(['C:\\NEOINF\\' + name for name in infs]))   # from the folder that holds every file of the CD: SETUPX asks for no disk
    env = dict(os.environ, NEO98_SETTINGS_DIR=str(tree / 'cfg'), NEO98_LOG_TO_FILE='0', SDL_AUDIODRIVER='dummy', SDL_VIDEODRIVER='dummy')
    log = subprocess.run([os.environ['NEO98_DIRECT_CLI'], '--drive-c', str(drive), '--cdrom', os.environ['NEO98_DIRECT_ISO'], '--exe', 'C:\\NEOCLASS.EXE',
                          '--command', 'NEOCLASS.EXE', '--time-limit', limit, '--screenshot', str(tree / 'classes.png')],
                         env=env, capture_output=True, text=True, errors='replace', timeout=int(limit) + 60)
    (tree / 'classes.log').write_text(log.stdout + log.stderr)
    ini = drive / 'NEOCLASS.INI'
    answer = dict(re.findall(r'^(\d+)=(\w)', ini.read_text('latin-1'), re.M)) if ini.exists() else {}
    done = [infs[int(i)] for i, v in answer.items() if v == 'A']; failed = [(infs[int(i)], v) for i, v in answer.items() if v != 'A']
    print(f'{len(infs)} INFs with [ClassInstall]: {len(done)} installed, {len(failed)} refused {failed[:8]}, {len(infs) - len(answer)} not reached')
    for name in ('NEOCLASS.EXE', 'NEOCLASS.INI'): (drive / name).unlink(missing_ok=True)
    if len(answer) < len(infs): sys.exit('the class installer stopped early (classes.log)')
if __name__ == '__main__': main()
