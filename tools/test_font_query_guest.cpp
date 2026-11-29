// SPDX-License-Identifier: GPL-2.0-or-later
#include "../src/x86_app.h"
#include <cassert>
#include <cstdio>
#include <vector>
#ifdef NEO98_RUNTIME_CONTENT
#include "runner_windows_data.h"
#endif
static std::vector<unsigned char> Load(const char*name){FILE*f=fopen(name,"rb");assert(f);fseek(f,0,SEEK_END);long n=ftell(f);rewind(f);std::vector<unsigned char>v(n);assert(fread(v.data(),1,n,f)==size_t(n));fclose(f);return v;}
int main(int argc,char**argv){
#ifdef NEO98_RUNTIME_CONTENT
    // The tables of src/ out of setup's drive C:, which is mounted as well.
    if (!RunnerWindowsData::Load()) return 1;
#endif
assert(argc==3);auto exe=Load(argv[1]),font=Load(argv[2]);for(unsigned round=0;round<2;++round){const unsigned before=Gdi::LiveObjects();{X86::Application app(nullptr);assert(!app.ConfigureKeyboardLayout("FR"));assert(app.ConfigureKeyboardLayout(round?"US":"DE"));assert(app.Start(exe.data(),exe.size(),font.data(),font.size(),"FONTQUERY.EXE"));assert(!app.ConfigureKeyboardLayout("US"));
 // Recycle real DCs before the guest so its handles exceed the old WORD range.
 // The original font core must receive a valid native provider after reuse.
 unsigned last=0;for(unsigned i=0;i<260;++i){last=Gdi::CreateCompatibleDC();assert(last&&Gdi::DeleteDC(last));}assert(last>65535);
 for(unsigned i=0;i<10000&&app.Status()!=X86::Application::Exited&&app.Status()!=X86::Application::Failed;++i)app.Pump(32);if(app.Status()!=X86::Application::Exited||app.ExitCode())fprintf(stderr,"Font query guest: status=%u code=%u error=%s\n",app.Status(),app.ExitCode(),app.Error());assert(app.Status()==X86::Application::Exited&&!app.ExitCode());printf("Font query guest PASS round=%u calls=%u callbacks=%u\n",round,app.ApiCalls(),app.Callbacks());}assert(Gdi::LiveObjects()==before);}return 0;}
