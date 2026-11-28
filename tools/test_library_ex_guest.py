#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Andreas Horvath
"""Focused guest using existing sanitized runtime objects; no assets are generated."""
from pathlib import Path
import ast,hashlib,json,subprocess,sys
import argparse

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


P=Path(__file__).resolve();ROOT=next(p for p in P.parents if(p/'neo98.py').exists()and(p/'build/analysis-venv').exists());sys.path.insert(0,str(ROOT));import neo98;sys.path.insert(0,str(P.parent));import runner_windows
parser=argparse.ArgumentParser();parser.add_argument('--source-root',type=Path,default=P.parents[1]);parser.add_argument('--out',type=Path,required=True);parser.add_argument('--objects',type=Path);parser.add_argument('--rebuild-affected',action='store_true');args=parser.parse_args();RUN=args.source_root.resolve();OUT=args.out.resolve();OUT.mkdir(parents=True,exist_ok=True);OBJECTS=args.objects.resolve() if args.objects else Path(_native_app().object_directory(content=True))
sha=lambda p:hashlib.sha256(p.read_bytes()).hexdigest();env=neo98.tool_environment();env['UBSAN_OPTIONS']='halt_on_error=1:print_stacktrace=1';FLAGS=['-std=c++17','-O1','-fsanitize=address,undefined', *_native_app().engine_flags(),*runner_windows.FLAGS];GUEST=OUT;GUEST.mkdir(exist_ok=True);windows,font=runner_windows.prepare(OUT);env.update(windows)
def run(name,args):
 p=subprocess.run(list(map(str,args)),env=env,capture_output=True,text=True);(GUEST/(name+'.log')).write_text(p.stdout+p.stderr)
 if p.returncode:print(p.stdout+p.stderr)
 p.check_returncode();return p.stdout.strip()
sys.path.insert(0,str(RUN/'tools'));from library_ex_components import IMPORTS as imports
libs=[]
for dll,entries in imports.items():
 d=GUEST/(dll+'.def');l=GUEST/(dll+'.lib');d.write_text('LIBRARY '+dll+'.DLL\nEXPORTS\n'+''.join(f'{n}@{b}'+(f' @{n[8:]} NONAME'if n.startswith('ordinal_')else'')+'\n'for n,b in entries.items()));run(dll,['llvm-dlltool','-m','i386','-k','-d',d,'-l',l]);libs.append(l)
run('fixture',['clang','--target=i686-pc-windows-msvc','-O1','-ffreestanding','-fno-builtin','-fno-stack-protector','-DLIBRARY_EX_STANDALONE','-c',RUN/'tools/library_ex_fixture.c','-o',GUEST/'fixture.obj'])
exe=GUEST/'LIBRARY.EXE';run('fixture-link',['lld-link','/entry:mainCRTStartup','/subsystem:console','/timestamp:0','/nodefaultlib','/machine:x86','/out:'+str(exe),GUEST/'fixture.obj',*libs])
# The two dependency DLLs have identical export names and different real code.
d=GUEST/'DEP.def';d.write_text('LIBRARY DEP.DLL\nEXPORTS\nDependency@0\n');run('dep-import',['llvm-dlltool','-m','i386','-k','-d',d,'-l',GUEST/'DEP.lib'])
for n,value in [('DEP3',3),('DEP7',7),('ENTRY',None)]:
 obj=GUEST/(n+'.obj');run(n+'-compile',['clang','--target=i686-pc-windows-msvc','-O1','-ffreestanding','-fno-builtin','-fno-stack-protector',*(['-DDEP_VALUE='+str(value)]if value else []),'-c',RUN/'tools/library_ex_dll.c','-o',obj])
 definition=GUEST/(n+'.def');definition.write_text('LIBRARY '+('DEP.DLL'if value else 'ENTRY.DLL')+'\nEXPORTS\n'+('Dependency=_Dependency@0\n'if value else 'Value=_Value@0\nAttached=_Attached@0\n'))
 run(n+'-link',['lld-link','/dll','/entry:DllMain@12','/nodefaultlib','/machine:x86','/timestamp:0','/base:'+('0x43000000'if value else'0x42000000'),'/def:'+str(definition),'/out:'+str(GUEST/(n+'.DLL')),obj,*([GUEST/'DEP.lib']if value is None else [])])

if OBJECTS is None:
 print('LoadLibraryExA guest compiled; native execution deferred to shared integration.');sys.exit(0)
tree=ast.parse((ROOT/'tools/native_app.py').read_text());names=next(_native_app().runtime_names(ast.literal_eval(n.value))for n in ast.walk(tree)if isinstance(n,ast.Assign)and any(isinstance(t,ast.Name)and t.id=='sources'for t in n.targets));objects=[OBJECTS/(n+'.cpp.o')for n in names]+[OBJECTS/('fiber_x86_64.S.o' if __import__('platform').machine() == 'x86_64' else 'fiber_aarch64.S.o')]
local_objects=OUT/'objects';local_objects.mkdir(exist_ok=True)
if args.rebuild_affected:
 for name in ['x86_app','x86_modules','registry']:
  target=local_objects/(name+'.cpp.o');run(name,['clang++',*FLAGS,'-I'+str(ROOT/'src'),'-c',RUN/'src'/(name+'.cpp'),'-o',target]);objects[objects.index(OBJECTS/(name+'.cpp.o'))]=target

library=ROOT/'build/analysis-venv/lib/python3.14/site-packages/unicorn/lib/libunicorn.2.dylib';binary=GUEST/'test-library-ex';run('guest-link',['clang++',*FLAGS,RUN/'tools/test_library_ex_guest.cpp',*objects,*_engine_link_extra(), *_native_app().unicorn_link(library),'-o',binary]);result=run('guest',[binary,exe,font,GUEST]);print(result)
(GUEST/'results.json').write_text(json.dumps({'status':'PASS','result':result,'runner_sha256':sha(binary),'guest_sha256':sha(exe),'font_sha256':sha(font),'runtime_sha256':{str(p.relative_to(RUN)):sha(p)for p in sorted((RUN/'src').iterdir())if p.name!='win98_class_public.h' and p.suffix in('.h','.cpp','.inc','.S')}},indent=2)+'\n')
