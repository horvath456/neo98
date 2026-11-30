/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The lock of the foreground and the flash of a refused SetForegroundWindow
 * (tools/test_foreground_flash_host.py, docs/ACTIVATION-QUEUES.md).
 *
 * Process A shows its window in front, registers it with SHELL32's
 * RegisterShellHook (ordinal 181) and writes every "SHELLHOOK" message but
 * the window's creation, end and activation: "hook CODE WINDOW @ms". It
 * starts B, a copy of itself, with W1 and W2 (owned by W1) shown without
 * the activation, sets the lock time-out to 3000 ms (SPI 2001h) and, each
 * time after a key of its own (keybd_event), lets B call
 * SetForegroundWindow:
 *
 *   lock.w1   on W1 at once
 *   lock.w2   on W2 at once (W1's button still lit)
 *   t2500     on W1 2.5 s after the key, t3500 on W1 3.5 s after it
 *   a.self    A on its own window, from behind
 *   zero      the time-out 0, on W1 at once
 *   count1    the time-out 3000 and the flash count 1 (SPI 2005h), on W1
 *
 * B writes its messages (WM_NCACTIVATE, WM_ACTIVATE) and the answers into a
 * named mapping, A writes them after each case. Times are in ms since the
 * case began.
 *
 * C:\FGFLASH.TXT and COM1 get the lines, the last on COM1 "MEASURE_DONE"
 * (C:\FGFLASH.END says the program is through):
 * the same program measures the real Windows under QEMU.
 */
#include <windows.h>
#include <shellapi.h>
void *memset(void *p, int c, unsigned n){unsigned char*q=p;while(n--)*q++=(unsigned char)c;return p;}
void *memcpy(void *d,const void*s,unsigned n){unsigned char*q=d;const unsigned char*r=s;while(n--)*q++=*r++;return d;}
static HANDLE out_file=INVALID_HANDLE_VALUE, com_port=INVALID_HANDLE_VALUE;
static void put(const char*t){DWORD n;char row[1100];lstrcpynA(row,t,1000);lstrcatA(row,"\r\n");
 if(out_file!=INVALID_HANDLE_VALUE)WriteFile(out_file,row,lstrlenA(row),&n,0);
 if(com_port!=INVALID_HANDLE_VALUE)WriteFile(com_port,row,lstrlenA(row),&n,0);}
static char buf[1100];
#define P(...) do{wsprintfA(buf,__VA_ARGS__);put(buf);}while(0)
static void open_out(const char*path){out_file=CreateFileA(path,GENERIC_WRITE,FILE_SHARE_READ,0,CREATE_ALWAYS,0,0);
 com_port=CreateFileA("COM1",GENERIC_WRITE,0,0,OPEN_EXISTING,0,0);}
static void pump(DWORD ms){MSG m;DWORD end=GetTickCount()+ms;for(;;){while(PeekMessageA(&m,0,0,0,PM_REMOVE)){TranslateMessage(&m);DispatchMessageA(&m);}
 if((int)(GetTickCount()-end)>=0)break;MsgWaitForMultipleObjects(0,0,FALSE,10,QS_ALLINPUT);}}
static HINSTANCE inst; static HWND wa, w1, w2; static UINT shellmsg; static DWORD t0; static char *sh; /* shared: B's log */
static HWND bw1, bw2;
static void blog(const char*s){int n=lstrlenA(sh);if(n+lstrlenA(s)+2<4000){lstrcatA(sh,s);lstrcatA(sh," ");}}
static const char*nm(HWND h){if(!h)return "0";if(h==wa)return "A";if(h==bw1)return "W1";if(h==bw2)return "W2";{static char t[40];GetClassNameA(h,t,40);return t;}}
static LRESULT CALLBACK a_proc(HWND h,UINT m,WPARAM w,LPARAM l){
 if(m==shellmsg&&shellmsg){char t[80];if(w!=1&&w!=2&&w!=4&&w!=0x8004){wsprintfA(t,"hook %x %s @%d",w,nm((HWND)l),(int)(GetTickCount()-t0));put(t);}return 0;}
 return DefWindowProcA(h,m,w,l);}
static DWORD *bt0;
static LRESULT CALLBACK b_proc(HWND h,UINT m,WPARAM w,LPARAM l){char t[64];
 if(m==WM_NCACTIVATE){wsprintfA(t,"%s:nca%d@%d",h==w1?"W1":"W2",(int)w,(int)(GetTickCount()-*bt0));blog(t);}
 if(m==WM_ACTIVATE){wsprintfA(t,"%s:act%d@%d",h==w1?"W1":"W2",LOWORD(w),(int)(GetTickCount()-*bt0));blog(t);}
 if(m==WM_APP){HWND target=w==2?w2:w1;BOOL r;wsprintfA(t,"try%s@%d",w==2?"W2":"W1",(int)(GetTickCount()-*bt0));blog(t);r=SetForegroundWindow(target);
  wsprintfA(t,"=%d,fg=%s",r,GetForegroundWindow()==target?"self":(GetForegroundWindow()==w1?"W1":"other"));blog(t);return 0;}
 if(m==WM_APP+1){DestroyWindow(w2);DestroyWindow(w1);PostQuitMessage(0);return 0;}
 return DefWindowProcA(h,m,w,l);}
static void b_main(void){WNDCLASSA c;MSG msg;memset(&c,0,sizeof c);c.lpfnWndProc=b_proc;c.hInstance=inst;c.lpszClassName="FGB";c.hbrBackground=(HBRUSH)(COLOR_WINDOW+1);RegisterClassA(&c);
 w1=CreateWindowExA(0,"FGB","FGB1",WS_OVERLAPPEDWINDOW,400,100,300,200,0,0,inst,0);
 w2=CreateWindowExA(0,"FGB","FGB2",WS_OVERLAPPEDWINDOW,450,150,250,150,w1,0,inst,0);
 ShowWindow(w1,SW_SHOWNOACTIVATE);ShowWindow(w2,SW_SHOWNOACTIVATE);
 while(GetMessageA(&msg,0,0,0)>0){TranslateMessage(&msg);DispatchMessageA(&msg);}ExitProcess(0);}
static void key(void){keybd_event(VK_SHIFT,0x2a,0,0);keybd_event(VK_SHIFT,0x2a,KEYEVENTF_KEYUP,0);pump(200);}
static void show_b(const char*tag){P("%s.b=%s",tag,sh);sh[0]=0;P("%s.fg=%s",tag,nm(GetForegroundWindow()));}
void mainCRTStartup(void){char*cmd=GetCommandLineA();HANDLE map;WNDCLASSA c;DWORD v=0,count=0,orig=0;
 inst=GetModuleHandleA(0);map=CreateFileMappingA((HANDLE)0xffffffff,0,PAGE_READWRITE,0,8192,"FGLOCKSHARE");sh=MapViewOfFile(map,FILE_MAP_WRITE,0,0,0);bt0=(DWORD*)(sh+4096);
 if(lstrlenA(cmd)>3&&!lstrcmpA(cmd+lstrlenA(cmd)-3,"fgb"))b_main();
 open_out("C:\\FGFLASH.TXT");sh[0]=0;
 SystemParametersInfoA(0x2000,0,&v,0);SystemParametersInfoA(0x2004,0,&count,0);P("locktimeout=%d flashcount=%d blink=%d",v,count,GetCaretBlinkTime());orig=v;
 memset(&c,0,sizeof c);c.lpfnWndProc=a_proc;c.hInstance=inst;c.lpszClassName="FGA";c.hbrBackground=(HBRUSH)(COLOR_WINDOW+1);RegisterClassA(&c);
 wa=CreateWindowExA(0,"FGA","FGA",WS_OVERLAPPEDWINDOW|WS_VISIBLE,50,50,300,200,0,0,inst,0);SetForegroundWindow(wa);pump(300);
 {typedef BOOL(WINAPI*RSH)(HWND,DWORD);RSH r=(RSH)GetProcAddress(LoadLibraryA("SHELL32.DLL"),(LPCSTR)181);shellmsg=RegisterWindowMessageA("SHELLHOOK");P("registershellhook=%d",r?(int)(r(wa,1)&0xffff):-1);}
 {STARTUPINFOA si;PROCESS_INFORMATION pi;char me[MAX_PATH],line[MAX_PATH+20];int i;memset(&si,0,sizeof si);si.cb=sizeof si;GetModuleFileNameA(0,me,MAX_PATH);wsprintfA(line,"%s fgb",me);
  CreateProcessA(0,line,0,0,0,0,0,0,&si,&pi);for(i=0;i<100&&!(bw1=FindWindowA("FGB","FGB1"));++i)pump(100);bw2=FindWindowA("FGB","FGB2");}
 pump(500);P("start.fg=%s",nm(GetForegroundWindow()));sh[0]=0;
 SystemParametersInfoA(0x2001,0,(void*)3000,0);v=0;SystemParametersInfoA(0x2000,0,&v,0);P("set locktimeout=%d",v);
 /* refused, W1 */
 SetForegroundWindow(wa);key();t0=*bt0=GetTickCount();PostMessageA(bw1,WM_APP,1,0);pump(4000);show_b("lock.w1");
 /* refused, the owned W2 */
 SetForegroundWindow(wa);key();t0=*bt0=GetTickCount();PostMessageA(bw1,WM_APP,2,0);pump(4000);show_b("lock.w2");
 /* 2.5 s after the key: refused; 3.5 s: let through */
 SetForegroundWindow(wa);key();t0=*bt0=GetTickCount();pump(2500);PostMessageA(bw1,WM_APP,1,0);pump(1000);show_b("t2500");
 PostMessageA(bw1,WM_APP,1,0);pump(1500);show_b("t3500");
 /* the foreground is B's now: a key in A? A tries itself */
 t0=*bt0=GetTickCount();P("a.self=%d",SetForegroundWindow(wa));pump(1500);show_b("a.self");
 /* time-out 0 */
 SystemParametersInfoA(0x2001,0,(void*)0,0);SetForegroundWindow(wa);key();t0=*bt0=GetTickCount();PostMessageA(bw1,WM_APP,1,0);pump(1500);show_b("zero");
 /* flash count 1 */
 SystemParametersInfoA(0x2001,0,(void*)3000,0);SystemParametersInfoA(0x2005,0,(void*)1,0);v=0;SystemParametersInfoA(0x2004,0,&v,0);P("set flashcount=%d",v);
 SetForegroundWindow(wa);key();t0=*bt0=GetTickCount();PostMessageA(bw1,WM_APP,1,0);pump(3000);show_b("count1");
 SystemParametersInfoA(0x2005,0,(void*)count,0);SystemParametersInfoA(0x2001,0,(void*)orig,0);
 PostMessageA(bw1,WM_APP+1,0,0);pump(500);
 P("MEASURE_DONE");CloseHandle(CreateFileA("C:\\FGFLASH.END",GENERIC_WRITE,0,0,CREATE_ALWAYS,0,0));ExitProcess(0);}
