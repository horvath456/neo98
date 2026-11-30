/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * A console program's console and its window (tools/test_console_window_host.py,
 * docs/KNOWN-GAPS.md): the title it starts with, the window FindWindow finds
 * by that title and by the class "tty" (class, title, styles, place, client
 * size, whether it is of this process, parent and owner), then the same after
 * SetConsoleTitleA, and GetLargestConsoleWindowSize with
 * GetConsoleScreenBufferInfo as the buffer and the window grow, and after
 * changing the display to 800 by 600, 1024 by 768 and back to 640 by 480.
 * Built as a console program; started as C:\MEAS\CONS.EXE.
 *
 * C:\CONS.TXT (and COM1 when it opens) gets the lines.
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
static void window_line(const char*tag,HWND h){char cls[64],title[128];RECT r,c;DWORD pid=0,tid;
 if(!h){P("%s=none",tag);return;}GetClassNameA(h,cls,64);GetWindowTextA(h,title,128);GetWindowRect(h,&r);GetClientRect(h,&c);tid=GetWindowThreadProcessId(h,&pid);
 P("%s class=%s title=[%s] style=%x ex=%x rect=%d,%d,%d,%d client=%d,%d visible=%d mypid=%d parent=%x owner=%x",tag,cls,title,GetWindowLongA(h,GWL_STYLE),GetWindowLongA(h,GWL_EXSTYLE),
  r.left,r.top,r.right,r.bottom,c.right,c.bottom,IsWindowVisible(h),pid==GetCurrentProcessId(),(unsigned)GetParent(h),(unsigned)GetWindow(h,GW_OWNER));}
static void sizes(const char*tag){HANDLE o=GetStdHandle(STD_OUTPUT_HANDLE);CONSOLE_SCREEN_BUFFER_INFO i;COORD l=GetLargestConsoleWindowSize(o);memset(&i,0,sizeof i);GetConsoleScreenBufferInfo(o,&i);
 P("%s largest=%d,%d buffer=%d,%d window=%d,%d,%d,%d max=%d,%d screen=%d,%d",tag,l.X,l.Y,i.dwSize.X,i.dwSize.Y,i.srWindow.Left,i.srWindow.Top,i.srWindow.Right,i.srWindow.Bottom,i.dwMaximumWindowSize.X,i.dwMaximumWindowSize.Y,GetSystemMetrics(SM_CXSCREEN),GetSystemMetrics(SM_CYSCREEN));}
void mainCRTStartup(void){char title[200];HWND h;DEVMODEA dm;int i;
 open_out("C:\\CONS.TXT");Sleep(1500);
 title[0]=0;P("title=%d [%s]",GetConsoleTitleA(title,200),title);
 window_line("bytitle",FindWindowA(0,title));
 window_line("bytty",FindWindowA("tty",0));
 P("settitle=%d",SetConsoleTitleA("U10 Console Title"));Sleep(1000);
 window_line("bynew",FindWindowA(0,"U10 Console Title"));
 window_line("byclassnew",FindWindowA("tty","U10 Console Title"));
 title[0]=0;P("title2=%d [%s]",GetConsoleTitleA(title,200),title);
 sizes("s0");
 {COORD b={100,50};P("setbuffer=%d",SetConsoleScreenBufferSize(GetStdHandle(STD_OUTPUT_HANDLE),b));sizes("s1");}
 {SMALL_RECT r={0,0,79,29};P("setwindow=%d",SetConsoleWindowInfo(GetStdHandle(STD_OUTPUT_HANDLE),TRUE,&r));Sleep(500);sizes("s2");window_line("after",FindWindowA(0,"U10 Console Title"));}
 for(i=0;i<3;++i){static const int w[]={800,1024,640},hh[]={600,768,480};memset(&dm,0,sizeof dm);dm.dmSize=sizeof dm;dm.dmPelsWidth=w[i];dm.dmPelsHeight=hh[i];dm.dmFields=DM_PELSWIDTH|DM_PELSHEIGHT;
  {LONG r=ChangeDisplaySettingsA(&dm,0);char t[20];Sleep(2500);P("mode %dx%d=%d",w[i],hh[i],r);wsprintfA(t,"m%d",w[i]);sizes(t);window_line(t,FindWindowA(0,"U10 Console Title"));}}
 P("MEASURE_DONE");CloseHandle(out_file);ExitProcess(0);}
