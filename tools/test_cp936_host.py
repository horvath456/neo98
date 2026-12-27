#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise macOS text events and the private pasteboard on a Chinese test C:."""
import argparse
import os
from pathlib import Path
import subprocess
import sys
import tempfile

import test_support
import win98_c

ROOT = Path(__file__).resolve().parents[1]


def check(host, work):
    if sys.platform != "darwin":
        test_support.skip("The macOS host uses the native Mac pasteboard.")
    source = win98_c.pristine_folder()
    if not source.is_dir():
        raise SystemExit(win98_c.NOT_READY.format(folder=source))
    if win98_c.ansi_encoding(source) != "gbk":
        test_support.skip("Requires the Simplified Chinese setup snapshot.")
    drive = work / "c"
    journal = win98_c.journal(drive)
    subprocess.run(["cp", "-cR", source, drive], check=True)
    subprocess.run(["cp", "-c", win98_c.journal(source), journal], check=True)
    env = dict(os.environ, NEO98_WIN98_ROOT=str(drive), NEO98_CPU="unicorn",
               NEO98_DOCK_HELPERS="off", SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy",
               NEO98_HOST_PASTEBOARD="unique")

    def run(exe, script):
        env["NEO98_HOST_INPUT"] = script.replace("@WORK@", str(work))
        args = [host, "-", r"C:\WINDOWS\FONTS\VGAFIX.FON", "--exe", exe, "--drive-c", drive,
                "--registry", journal, "--desktop", "800x600", "--offline", "--no-microphone",
                "--quiet", "--crash-report-dir", work / "reports"]
        result = subprocess.run(args, cwd=ROOT, env=env, timeout=60, check=True,
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        if b"FAULT BOX" in result.stdout or b"menu-script quit ok" not in result.stdout:
            raise AssertionError(f"{exe} did not complete without a fault")

    def expect(name, expected):
        dump = (work / name).read_text().strip()
        if dump != "text " + expected.encode().hex():
            raise AssertionError(f"Unexpected private clipboard contents after {name}")

    note = r"C:\WINDOWS\NOTEPAD.EXE"
    # No raw 'n', interim 'ni', or candidate-selection space may leak through.
    run(note, "0:waitchild=Edit;0.3:sdlkey=17,1;0.32:sdledit=ni;0.34:sdlkey=17,0;"
        "0.36:sdlkey=44,1;0.38:sdlkey=44,0;0.4:sdledit=;0.42:sdltext=你好，世界！;"
        "0.55:key=0d;0.7:sdltext=Neo98 中文;0.9:key=25;1:key=08;1.1:sdltext=国;"
        "1.4:click=26,32;1.7:click=58,85;2:wait=#32770;2.8:sdltext=C:\\中文测试.txt;"
        "3.1:key=0d;4.6:menu=quit")
    text = "你好，世界！\nNeo98 国文"
    saved = drive / "中文测试.txt"
    if not saved.is_file():
        raise AssertionError(f"Missing saved file. Matching files: {list(drive.rglob('*测试*'))}")
    if saved.read_bytes() != text.replace("\n", "\r\n").encode("gbk"):
        raise AssertionError("Saved bytes differ from the CP936 text")
    (work / "input").write_text("简体中文输入，你好！ABC123", encoding="utf-8")
    run(note, "0:waitchild=Edit;0.4:click=24,32;0.6:click=58,67;1:wait=#32770;"
        "1.7:sdltext=C:\\中文测试.txt;2:key=0d;3.5:keydown=a2;3.6:key=41;3.7:key=43;"
        "3.8:keyup=a2;4.1:pbdump=@WORK@/open;4.3:pbtext=@WORK@/input;4.8:keydown=a2;"
        "4.9:key=56;5.1:key=41;5.2:key=43;5.3:keyup=a2;5.7:pbdump=@WORK@/paste;6:menu=quit")
    expect("open", text)
    expect("paste", (work / "input").read_text(encoding="utf-8"))
    run(r"C:\Program Files\Accessories\WORDPAD.EXE",
        "0:waitchild=RichEdit20A;1:sdltext=写字板测试ABC;1.5:keydown=a2;1.6:key=41;"
        "1.8:key=43;2:keyup=a2;2.4:pbdump=@WORK@/rich;2.6:menu=quit")
    expect("rich", "写字板测试ABC")
    print("PASS: IME commit, editing, CP936 save/reopen, private clipboard and RichEdit")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--host", type=Path, default=ROOT / "build/native-app/neo98-host")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(dir=ROOT / "build") as folder:
        check(args.host.resolve(), Path(folder))
