// SPDX-License-Identifier: GPL-2.0-or-later
#include "../src/x86_app.h"
#include <cassert>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <thread>
#include <vector>
#ifdef NEO98_RUNTIME_CONTENT
#include "runner_windows_fonts.h"
#endif
static std::vector<unsigned char>load(const char*p){FILE*f=fopen(p,"rb");assert(f);fseek(f,0,SEEK_END);auto n=ftell(f);rewind(f);std::vector<unsigned char>b(n);assert(fread(b.data(),1,n,f)==size_t(n));fclose(f);return b;}
static User::MetadataTask tasks[2];static unsigned selected,clock_value;
static unsigned pos(int x,int y){return Win98MessageMetadata::Pack(x,y);}
static void native(){using namespace User;assert(Initialize());SetMetadataProvider(nullptr,[](void*){return &tasks[selected];},[](void*){return clock_value;});RegisterClass("Meta",0x401000,0,0);auto h=CreateWindow("Meta","metadata",0x90000000,10,10,200,160,0,0,0);assert(h);CompleteCreation(h);SetFocus(h);CaptureOperation(1,h);Message m{},old{};
 clock_value=100;CaptureMouse(-100,40000,0,91);assert(MessageMetadata(3,0xaaaa)==0);assert(PostMessage(h,0x8000,1,2));clock_value=150;CaptureMouse(42,61,0,141);assert(PostMessage(h,0x8001,3,4));clock_value=999;
 assert(PeekMessage(&m,h,0x8000,0x8000,false)&&m.time==100&&m.x==-100&&m.y==(short)40000);assert(MessageMetadata(0)==100&&MessageMetadata(1)==pos(-100,40000)&&!MessageMetadata(2));old=m;assert(PeekMessage(&m,h,0x8001,0x8001,true)&&m.time==150);assert(MessageMetadata(0)==150);assert(PeekMessage(&m,h,0x8000,0x8000,true)&&!memcmp(&m,&old,sizeof m));assert(!PeekMessage(&m,h,0x8000,0x8001,true)&&MessageMetadata(0)==100);
 clock_value=0xfffffff0;auto key=CaptureKey('A','a',true,0,false);key.extra_info=0x12345678;auto mouse=CaptureMouse(90,110,0,77);mouse.extra_info=0x87654321;clock_value=23;RouteInput(key);RouteInput(mouse);assert(PostMessage(h,0x8010,0,0));assert(PeekMessage(&m,0,0,0,true)&&m.message==0x8010&&m.time==23);
 assert(PeekMessage(&m,h,0x100,0x100,false)&&m.time==0xfffffff0&&m.x==0&&m.y==0&&MessageMetadata(2)==0x12345678);assert(!(GetKeyState('A')&0x8000));old=m;assert(PeekMessage(&m,h,0x100,0x100,true)&&!memcmp(&m,&old,sizeof m)&&(GetKeyState('A')&0x8000));assert(TranslateMessage(&m));assert(PeekMessage(&m,h,0x102,0x102,true)&&m.time==23&&m.wparam=='a'&&!MessageMetadata(2));
 assert(PeekMessage(&m,h,0x200,0x200,false)&&m.time==77&&m.x==90&&m.y==110&&MessageMetadata(2)==0x87654321);clock_value=500;assert(PeekMessage(&m,h,0x200,0x200,true)&&m.time==77&&MessageMetadata(0)==77);
 clock_value=0;auto zero=CaptureKey('B','b',true,0,false);clock_value=701;RouteInput(zero);assert(PeekMessage(&m,h,0x100,0x100,true)&&m.time==701&&MessageMetadata(0)==0&&MessageMetadata(1)==pos(90,110));assert(TranslateMessage(&m));assert(PeekMessage(&m,h,0x102,0x102,true)&&m.wparam=='b'&&m.time==701);
 MessageMetadata(3,0xaaaabbbb);selected=1;assert(!MessageMetadata(0)&&!MessageMetadata(1)&&!MessageMetadata(2));MessageMetadata(3,0xccccdddd);selected=0;assert(MessageMetadata(2)==0xaaaabbbb);selected=1;assert(MessageMetadata(2)==0xccccdddd);selected=0;
 struct MenuCheck{HMENU menu;HWND owner;bool injecting=false,seen=false;}menu{CreateMenu(true),h};assert(menu.menu&&AppendMenu(menu.menu,0,15,"metadata item",0));
 SetMenuCallbacks(&menu,[](void*p,unsigned,unsigned message,unsigned wp,unsigned){auto&m=*static_cast<MenuCheck*>(p);if(m.injecting&&message==0x11f&&(wp&65535)!=65535){assert(MessageMetadata(0)==1777&&MessageMetadata(2)==0xabcd);m.seen=true;}return 0u;},[](void*p){auto&m=*static_cast<MenuCheck*>(p);Gdi::RECT r{};assert(MenuItemRect(m.owner,m.menu,0,&r));auto packet=CaptureMouse((r.left+r.right)/2,(r.top+r.bottom)/2,0,1777);packet.extra_info=0xabcd;m.injecting=true;RouteInput(packet);EndMenu();return 0u;},[](void*){return 1u;});
 TrackPopup(menu.menu,0,300,200,h);assert(menu.seen);SetMenuCallbacks(nullptr,nullptr,nullptr,nullptr);DestroyMenu(menu.menu);
 CaptureOperation(2);DestroyWindow(h);Shutdown();assert(!Gdi::LiveObjects());puts("Message metadata native PASS posted/hardware ordering, packet timestamps, zero-time fallback, PM_NOREMOVE, signed position, ExtraInfo and two task contexts");}
int main(int argc,char**argv){
#ifdef NEO98_RUNTIME_CONTENT
    // The tables of src/ out of setup's drive C:, which is mounted as well,
    // and its fonts: the native part starts USER before any program.
    if (!RunnerWindowsData::LoadWithFonts()) return 1;
#endif
assert(argc==3);native();auto exe=load(argv[1]),font=load(argv[2]);for(unsigned round=0;round<3;++round){unsigned before=Gdi::LiveObjects();{X86::Application app(nullptr);assert(app.Start(exe.data(),exe.size(),font.data(),font.size(),"MSGMETA.EXE"));unsigned stage=0,h=0;for(unsigned n=0;n<20000&&app.Status()!=X86::Application::Failed&&app.Status()!=X86::Application::Exited;++n){app.Pump(32);if(!stage&&(h=User::FindWindow("MessageMetadata98","metadata input ready"))){stage=1;app.RawKey('A','a',true);app.RawKey('A',0,false);app.MouseButtons(100,150,0);app.MouseButtons(100,150,1);app.MouseButtons(100,150,0);}if(stage==1&&User::FindWindow("MessageMetadata98","metadata input passed")){stage=2;User::PostMessage(h,0x8010,0,0);}if(app.Status()==X86::Application::Idle)std::this_thread::sleep_for(std::chrono::milliseconds(1));}
 if(app.Status()!=X86::Application::Exited||app.ExitCode())fprintf(stderr,"METADATA status=%u code=%u stage=%u error=%s\n",app.Status(),app.ExitCode(),stage,app.Error());assert(app.Status()==X86::Application::Exited&&!app.ExitCode()&&stage==2);printf("Message metadata guest PASS round=%u calls=%u callbacks=%u\n",round,app.ApiCalls(),app.Callbacks());}assert(Gdi::LiveObjects()==before);}return 0;}
