// SPDX-License-Identifier: GPL-2.0-or-later
#define private public
#include "../src/x86_app.h"
#undef private
#include "../src/win98_memory_status.h"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <vector>
#ifdef NEO98_RUNTIME_CONTENT
#include "runner_windows_data.h"
#endif
static std::vector<unsigned char> load(const char*p){FILE*f=fopen(p,"rb");assert(f);fseek(f,0,SEEK_END);long n=ftell(f);rewind(f);std::vector<unsigned char>b(n);assert(fread(b.data(),1,n,f)==size_t(n));fclose(f);return b;}
static void check_report(X86::Application &app, const char *setting, unsigned pages)
{
    assert(setenv("NEO98_RAM_MB", setting, 1) == 0);
    unsigned demand[14]{}, status[8]{}, dpmi[12]{};
    assert(app.GuestDemandInfo(demand) && app.DpmiFreeMemoryInfo(dpmi));
    assert(Win98MemoryStatus::Status(demand, status));
    assert(status[1] <= 100 && status[2] == pages * 4096 && status[3] <= status[2]);
    assert(status[4] == status[2] && status[5] <= status[4] && status[6] == 0x7fc00000);
    assert(dpmi[6] == pages && dpmi[8] == pages && dpmi[3] == 2 * pages);
    assert(dpmi[5] <= pages && dpmi[1] <= 2 * pages && dpmi[7] <= dpmi[1]);
}
int main(int argc,char**argv){
 assert(unsetenv("NEO98_RAM_MB") == 0);
#ifdef NEO98_RUNTIME_CONTENT
    // The tables of src/ out of setup's drive C:, which is mounted as well.
    if (!RunnerWindowsData::Load()) return 1;
#endif
assert(argc==3);unsigned baseline=0;assert(VirtualMemory::Space::GlobalMappedPages(baseline));{
 VirtualMemory::Space extra;assert(extra.MappedPages()==0&&extra.FreePrivatePages()==0x7fc00);assert(extra.Track(0x400000,12288,4));unsigned pages=0;assert(extra.MappedPages()==3&&VirtualMemory::Space::GlobalMappedPages(pages)&&pages==baseline+3);extra.Forget(0x400000,12288);assert(extra.FreePrivatePages()==0x7fc00&&extra.MappedPages()==0);
 }
 {auto exe=load(argv[1]),font=load(argv[2]);X86::Application app(nullptr);assert(app.Start(exe.data(),exe.size(),font.data(),font.size(),"MEMSTAT.EXE"));for(unsigned i=0;i<1000&&app.Status()!=X86::Application::Exited&&app.Status()!=X86::Application::Failed;++i)app.Pump(32);if(app.Status()!=X86::Application::Exited||app.ExitCode())fprintf(stderr,"Memory status state=%u exit=%u calls=%u error=%s\n",app.Status(),app.ExitCode(),app.ApiCalls(),app.Error());assert(app.Status()==X86::Application::Exited&&!app.ExitCode());// GlobalMemoryStatus and DPMI 0500h come from one demand report.
 unsigned demand[14]{},out[8]{},dpmi[12]{};assert(app.GuestDemandInfo(demand)&&app.DpmiFreeMemoryInfo(dpmi)&&Win98MemoryStatus::Status(demand,out));
 assert(dpmi[8]&&dpmi[8]!=0xffffffffu&&out[4]==dpmi[8]<<12&&out[2]==dpmi[6]<<12&&out[5]<=out[4]&&dpmi[3]==dpmi[6]+dpmi[8]&&dpmi[0]==dpmi[1]<<12&&dpmi[1]<=2*dpmi[6]&&dpmi[7]<=dpmi[1]);
 const unsigned usual = demand[1];
 assert(usual && usual <= 0x3ffff);
 check_report(app, "16", usual < 4096 ? usual : 4096);
 check_report(app, "256", usual < 65536 ? usual : 65536);
 check_report(app, "1023", usual < 1023 * 256 ? usual : 1023 * 256);
 for (const char *value : {"", "0", "15", "-64", " 64", "64MB", "1024", "1025", "4294967552"})
     check_report(app, value, usual);
 printf("Memory status PASS calls=%u callbacks=%u mapped_pages=%u free_private_pages=%u\n",app.ApiCalls(),app.Callbacks(),app.virtual_memory.MappedPages(),app.virtual_memory.FreePrivatePages());}
 unsigned after=0;assert(VirtualMemory::Space::GlobalMappedPages(after)&&after==baseline);
}
