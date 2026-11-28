#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Andreas Horvath
"""Isolated GDI/USER integration test. No shared generators or product edits."""
from pathlib import Path
import argparse,json,shutil,subprocess,sys
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))
import native_app,runner_windows  # noqa: E402
OUT=ROOT/'build/gdi-coordinate'
def main():
    parser=argparse.ArgumentParser();parser.add_argument('--patch',type=Path);args=parser.parse_args()
    OUT.mkdir(parents=True,exist_ok=True)
    binary=OUT/'dc-map-native-asan'
    # Built against the runtime as the hosts are; the tables come from
    # setup's drive C: when the runner starts (tools/runner_windows.py). A
    # patch applies to a copy of src/: the sources it changes take the place
    # of their objects, and all of them do when it changes a header.
    replaced={}
    if args.patch:
        runtime=OUT/'native-runtime'
        if runtime.exists():shutil.rmtree(runtime)
        runtime.mkdir(parents=True)
        shutil.copytree(ROOT/'src',runtime/'src',ignore=shutil.ignore_patterns('*.o','*.d','*.img','*.elf','*.map','*.lst'))
        subprocess.run(['git','init','-q'],cwd=runtime,check=True)
        subprocess.run(['git','apply','-p2',str(args.patch.resolve())],cwd=runtime,check=True)
        changed=[p.relative_to(runtime/'src') for p in (runtime/'src').rglob('*') if p.is_file() and
                 (not (ROOT/'src'/p.relative_to(runtime/'src')).is_file() or
                  p.read_bytes()!=(ROOT/'src'/p.relative_to(runtime/'src')).read_bytes())]
        names=native_app.runtime_sources()
        headers=any(p.suffix!='.cpp' for p in changed)
        replaced={n:runtime/'src'/(n+'.cpp') for n in names if headers or Path(n+'.cpp') in changed}
        # The runner's own source beside the patched src/, as its includes
        # name it.
        (runtime/'tools').mkdir()
        shutil.copy2(ROOT/'tools/test_dc_map_native.cpp',runtime/'tools/test_dc_map_native.cpp')
    source=(OUT/'native-runtime' if args.patch else ROOT)/'tools/test_dc_map_native.cpp'
    environment,_=runner_windows.build(OUT,[source],binary,replaced=replaced,
                                       flags=['-I'+str(ROOT/'tools')] if args.patch else [])
    result=subprocess.run([str(binary)],capture_output=True,text=True,env=environment);(OUT/'native-test.log').write_text(result.stdout+result.stderr)
    print(result.stdout+result.stderr,end='');result.check_returncode()
    (OUT/'native-results.json').write_text(json.dumps({'ASan_UBSan':'PASS','shared_generators':False,
        'scope':'Actual GDI object state/raster/clip and USER retained canvas, including move and Save/Restore; x86 guest fixture is separate.'},indent=2)+'\n')
if __name__=='__main__':main()
