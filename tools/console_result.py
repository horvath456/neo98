"""Runs a console program of a test and answers its exit code: on the command-line
host of Linux, on the Mac on its host, whose log names the code."""
import re
import shutil
import subprocess
import sys

import native_app
import win98_c
from native_app import ROOT


def run(out, stage, program, env, timeout=120):
    """(exit code or None, output) of E:\\PROGRAM, with `stage` as drive E:."""
    drive = win98_c.use_pristine()
    if sys.platform != 'darwin':
        binary = ROOT / 'build/native-app/neo98-cli'
        if not binary.exists():
            binary = native_app.build_fast('neo98_cli.cpp', 'neo98-cli')
        command = [str(binary), '--drive-c', str(drive), '--drive', 'E=' + str(stage), '--ram-drive', '--no-registry-file']
    else:
        copy = out / 'drive-c'
        shutil.rmtree(copy, ignore_errors=True)
        subprocess.run([*__import__('test_support').CLONE, str(drive), str(copy)], check=True)
        registry = out / 'session.registry'
        shutil.copyfile(win98_c.journal(drive), registry)
        command = [str(native_app.build_host()), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--system-tree', '--drive-c', str(copy),
                   '--registry', str(registry), '--drive', 'E=' + str(stage)]
        env = dict(env, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE=str(timeout - 20))
    result = subprocess.run([*command, '--exe', 'E:\\' + program], env=env, input=b'', capture_output=True, timeout=timeout)
    text = (result.stdout + result.stderr).decode('utf-8', 'replace')
    (out / 'host.log').write_text(text)
    if sys.platform != 'darwin':
        return result.returncode, text
    shutil.rmtree(copy, ignore_errors=True)
    ended = re.findall(r'exited code=(-?\d+)', text)
    return int(ended[-1]) if ended else None, text
