#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Andreas Horvath
"""Exercise two independently owned applications on one native desktop."""
from pathlib import Path
import argparse,ast,hashlib,json,shutil,subprocess,sys

def _engine_link_extra():
    """The FEXCore provider for this runner when the host links it
    (tools/native_app.py, engine_link_extra), else nothing."""
    import sys as _sys
    from pathlib import Path as _Path
    _sys.path.insert(0, str(_Path(__file__).resolve().parent))
    import native_app as _native_app
    return [str(p) for p in _native_app.engine_link_extra()]

def _native_app():
    """tools/native_app.py beside this test: the engine of the runner per
    platform (runtime_names, engine_flags, unicorn_link)."""
    import sys as _sys
    from pathlib import Path as _Path
    _sys.path.insert(0, str(_Path(__file__).resolve().parent))
    import native_app as _native_app
    return _native_app


def _runner_windows():
    """tools/runner_windows.py beside this test: the sources are compiled as
    the hosts are (FLAGS), and the runner reads the tables of src/ out of
    setup's drive C: when it starts (tools/runner_windows_data.h)."""
    import sys as _sys
    from pathlib import Path as _Path
    _sys.path.insert(0, str(_Path(__file__).resolve().parent))
    import runner_windows as _runner_windows
    return _runner_windows


def _runner_font():
    """The runner's system font, Fixedsys of setup's drive C:, which the
    runner mounts too (win98_c.system_font)."""
    _runner_windows()
    import win98_c as _win98_c
    _win98_c.use_pristine()
    return _win98_c.system_font()


SOURCE=Path(__file__).resolve().parents[1];ROOT=Path(__file__).resolve().parents[4] if 'runtime' in str(Path(__file__).parent) else SOURCE;OUT=ROOT/'build/process-runtime'
IMPORTS={'KERNEL32':{'GetLastError':0,'ExitProcess':4,'GetCommandLineA':0,'GetCurrentProcessId':0,'GetCurrentThreadId':0,'GetModuleHandleA':4,'VirtualAlloc':16,'GlobalAlloc':8},'USER32':{'SetParent':8,'SendMessageA':16,'SetPropA':12,'GetPropA':8,'RegisterClassA':4,'CreateWindowExA':48,'DefWindowProcA':16,'SetWindowTextA':8,'GetWindowThreadProcessId':8,'GetMessageA':16,'TranslateMessage':4,'DispatchMessageA':4,'OpenClipboard':4,'CloseClipboard':0,'EmptyClipboard':0,'SetClipboardData':8,'GetClipboardData':4,'GetCursorPos':4,'SetCursorPos':8,'mouse_event':20,'ClipCursor':4}}
def test(source_root=SOURCE):
 sys.path.insert(0,str(ROOT));import neo98
 source_root=Path(source_root).resolve();OUT.mkdir(exist_ok=True);env=neo98.tool_environment();libs=[];dlltool=shutil.which('llvm-dlltool',path=env['PATH']);assert dlltool
 for dll,names in IMPORTS.items():
  d=OUT/(dll+'.def');lib=OUT/(dll+'.lib');d.write_text('LIBRARY '+dll+'.DLL\nEXPORTS\n'+''.join(n+'@'+str(b)+(' @'+n[1:]+' NONAME' if n.startswith('O')and n[1:].isdigit() else '')+'\n'for n,b in names.items()));subprocess.run([dlltool,'-m','i386','-k','-d',str(d),'-l',str(lib)],env=env,check=True);libs.append(str(lib))
 folder=source_root/'tools';obj=OUT/'fixture.obj';exe=OUT/'DUAL.EXE';subprocess.run(['clang','--target=i686-pc-windows-msvc','-O1','-ffreestanding','-fno-builtin','-fno-stack-protector','-c',str(folder/'process_runtime_fixture.c'),'-o',str(obj)],env=env,check=True);subprocess.run(['lld-link','/entry:mainCRTStartup','/subsystem:console','/timestamp:0','/nodefaultlib','/machine:x86','/out:'+str(exe),str(obj),*libs],env=env,check=True)
 tree=ast.parse((source_root/'tools/native_app.py').read_text());sources=next(_native_app().runtime_names(ast.literal_eval(n.value))for n in ast.walk(tree)if isinstance(n,ast.Assign)and any(isinstance(t,ast.Name)and t.id=='sources'for t in n.targets));package=Path(subprocess.check_output([str(neo98.analysis_python()),'-c','import unicorn;print(unicorn.__file__)'],text=True).strip()).parent;library=package/'lib'/('libunicorn.2.dylib'if sys.platform=='darwin'else'libunicorn.so.2');binary=OUT/'test-process-runtime-native'
 command=['clang++','-std=c++17','-O1','-g','-fsanitize=address,undefined', *_native_app().engine_flags(),*_runner_windows().FLAGS,str(folder/'test_process_runtime_native.cpp'),str(source_root/('src/fiber_x86_64.S' if __import__('platform').machine() == 'x86_64' else 'src/fiber_aarch64.S')),*[str(source_root/'src'/f'{s}.cpp')for s in sources],*_engine_link_extra(), *_native_app().unicorn_link(library),'-o',str(binary)]
 inputs=[source_root/('src/fiber_x86_64.S' if __import__('platform').machine() == 'x86_64' else 'src/fiber_aarch64.S'),folder/'test_process_runtime_native.cpp',folder/'process_runtime_fixture.c',source_root/'tools/native_app.py',*list((source_root/'src').glob('*.h')),*list((source_root/'src').glob('*.inc')),*[source_root/'src'/f'{s}.cpp'for s in sources],*list((source_root/'build/generated').glob('*.h')),source_root/'build/crt-locale/crt_locale_data.h',source_root/'build/image-resource/system_assets.h',*list((source_root/'third_party/unicorn/include').rglob('*.h'))]
 # Generated headers a checkout without the import tools has not made, and
 # the build as the hosts do does not read, stay out.
 inputs=[p for p in inputs if p.exists()]
 def hashes():return {str(p.relative_to(source_root)):hashlib.sha256(p.read_bytes()).hexdigest() for p in sorted(set(inputs))}
 assert all(not p.is_symlink()for p in inputs);before=hashes();(OUT/'snapshot-before.json').write_text(json.dumps(before,indent=2)+'\n')
 build=__import__('test_support').compile_native(command,env=env,capture_output=True,text=True);(OUT/'fixture-build.log').write_text(build.stdout+build.stderr);build.check_returncode();after=hashes();assert before==after;(OUT/'snapshot-after.json').write_text(json.dumps(after,indent=2)+'\n')
 run=subprocess.run([str(binary),str(exe),str(_runner_font())],env=env,capture_output=True,text=True);(OUT/'fixture-native.log').write_text(run.stdout+run.stderr);print(run.stdout+run.stderr,end='');run.check_returncode();report={'status':'PASS','sanitizers':['address','undefined'],'guest_sha256':hashlib.sha256(exe.read_bytes()).hexdigest(),'source_inputs':len(before),'source_hashes_unchanged':True,'checks':['two live private Unicorn engines and identical guest virtual addresses','same class and numeric HMODULE with separate owners','globally distinct PID/TID and matching window ownership','A Pump does not consume B target messages','cross-process parenting fails before mutation; a synchronous send is answered in the owning process','raw keyboard passed to A routes to focused B','session cursor crosses process routing, polling, relative movement and clipping','shared clipboard with independent process aliases','process-owned properties survive sibling destruction','A exit/cleanup leaves B windows and class registrations working']};(OUT/'fixture-results.json').write_text(json.dumps(report,indent=2)+'\n');return report
if __name__=='__main__':
 p=argparse.ArgumentParser();p.add_argument('--source-root',type=Path,default=SOURCE);test(p.parse_args().source_root)
