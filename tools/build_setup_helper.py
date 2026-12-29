# SPDX-License-Identifier: GPL-2.0-or-later
"""Build the Win32 program that runs during Windows 98 Setup."""
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
import neo98
from build_host_devices import import_libraries


def build(destination):
    env = neo98.tool_environment()
    source = ROOT / "tools/setup_helper.c"
    header = ROOT / "tools/host_devices/guest_win32.h"
    with tempfile.TemporaryDirectory() as temp:
        work = Path(temp)
        libs = import_libraries(work, env, [header, source])
        obj = work / "wizard.obj"
        subprocess.run(["clang", "--target=i686-pc-windows-msvc", "-march=pentium2", "-Os", "-ffreestanding",
                        "-fno-builtin", "-fno-stack-protector", "-Wall", "-Wextra",
                        "-c", source, "-o", obj], check=True, env=env)
        subprocess.run(["lld-link", "/entry:mainCRTStartup", "/subsystem:windows,4.0",
                        "/osversion:4.0", "/timestamp:0", "/nodefaultlib", "/machine:x86",
                        "/out:" + str(destination), obj, *libs], check=True, env=env)
