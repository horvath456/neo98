/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The order in which USER paints sibling windows that overlap without
 * WS_CLIPSIBLINGS (tools/test_sibling_paint_host.py, docs/WINDOW-ORDER.md).
 *
 * s1: three children A, B, C of their own class, created in this order and
 * each over the next, fill themselves red, green and blue; their parent has
 * no WS_CLIPCHILDREN. After the parent shows, after the parent or single
 * children are invalidated (also in another order), after RedrawWindow
 * with RDW_ALLCHILDREN (with and without RDW_UPDATENOW), after C goes to the
 * top and A to the bottom, after B moves a pixel and after A is hidden and
 * shown again: the order of the children (s1.z, GW_CHILD then GW_HWNDNEXT),
 * the order of WM_ERASEBKGND (e:) and WM_PAINT and the colour where A and B
 * and where B and C overlap.
 *
 * s2, s3: an EDIT and a child D of the class (yellow) that overlap, the EDIT
 * created first and then second; the colour where they overlap after the
 * creation, after the parent, the EDIT or D alone is invalidated, after
 * SetWindowText and after the focus. s4: COMCTL32's up-down with
 * UDS_ALIGNLEFT beside an EDIT: the order and its place.
 *
 * C:\SIBPAINT.TXT and COM1 get the lines, the last on COM1 "MEASURE_DONE":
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
#include <commctrl.h>
static HINSTANCE inst; static HWND parent; static char order[400]; static int ord_len;
static void note(const char*s){int n=lstrlenA(s);if(ord_len+n+2<(int)sizeof order){lstrcpyA(order+ord_len,s);ord_len+=n;order[ord_len++]=' ';order[ord_len]=0;}}
static const char* nameof(HWND h){static char n[32];GetWindowTextA(h,n,sizeof n);if(!n[0]){GetClassNameA(h,n,sizeof n);}return n;}
static LRESULT CALLBACK child_proc(HWND h,UINT m,WPARAM w,LPARAM l){
 if(m==WM_PAINT){PAINTSTRUCT ps;char t[40];HDC dc=BeginPaint(h,&ps);RECT r;GetClientRect(h,&r);
  FillRect(dc,&r,(HBRUSH)GetWindowLongA(h,GWL_USERDATA));wsprintfA(t,"%s",nameof(h));note(t);EndPaint(h,&ps);return 0;}
 if(m==WM_ERASEBKGND){char t[40];wsprintfA(t,"e:%s",nameof(h));note(t);return 1;}
 return DefWindowProcA(h,m,w,l);}
static LRESULT CALLBACK parent_proc(HWND h,UINT m,WPARAM w,LPARAM l){
 if(m==WM_PAINT){PAINTSTRUCT ps;BeginPaint(h,&ps);note("P");EndPaint(h,&ps);return 0;}
 if(m==WM_ERASEBKGND){note("e:P");}
 return DefWindowProcA(h,m,w,l);}
static HWND kid(const char*name,int x,int y,int cx,int cy,COLORREF c){HWND h=CreateWindowExA(0,"SibKid",name,WS_CHILD|WS_VISIBLE,x,y,cx,cy,parent,0,inst,0);SetWindowLongA(h,GWL_USERDATA,(LONG)CreateSolidBrush(c));return h;}
static void zorder(const char*tag){char t[300];int n=0;HWND h;t[0]=0;for(h=GetWindow(parent,GW_CHILD);h;h=GetWindow(h,GW_HWNDNEXT)){n+=wsprintfA(t+n,"%s ",nameof(h));}P("%s.z=%s",tag,t);}
static void flushorder(const char*tag){P("%s.order=%s",tag,order);ord_len=0;order[0]=0;}
static char who(int x,int y){HDC dc=GetDC(parent);COLORREF c=GetPixel(dc,x,y);ReleaseDC(parent,dc);
 if(c==RGB(255,0,0))return 'A';if(c==RGB(0,255,0))return 'B';if(c==RGB(0,0,255))return 'C';if(c==RGB(255,255,0))return 'D';if(c==GetSysColor(COLOR_WINDOW))return 'W';if(c==GetSysColor(COLOR_3DFACE))return '.';return '?';}
static void kill_children(void){HWND h;while((h=GetWindow(parent,GW_CHILD)))DestroyWindow(h);pump(100);ord_len=0;order[0]=0;}
void mainCRTStartup(void){WNDCLASSA c;HWND a,b,cc,d,e,u;inst=GetModuleHandleA(0);open_out("C:\\SIBPAINT.TXT");InitCommonControls();
 memset(&c,0,sizeof c);c.lpfnWndProc=child_proc;c.hInstance=inst;c.lpszClassName="SibKid";c.hCursor=LoadCursorA(0,IDC_ARROW);RegisterClassA(&c);
 c.lpfnWndProc=parent_proc;c.lpszClassName="SibParent";c.hbrBackground=(HBRUSH)(COLOR_3DFACE+1);RegisterClassA(&c);
 parent=CreateWindowExA(0,"SibParent","SibParent",WS_OVERLAPPEDWINDOW,20,20,400,300,0,0,inst,0);
 a=kid("A",10,10,100,60,RGB(255,0,0));b=kid("B",60,30,100,60,RGB(0,255,0));cc=kid("C",110,50,100,60,RGB(0,0,255));
 zorder("s1");ShowWindow(parent,SW_SHOW);UpdateWindow(parent);pump(300);flushorder("s1.show");
 P("s1.px ab=%c bc=%c",who(80,50),who(130,70));
 InvalidateRect(parent,0,TRUE);pump(300);flushorder("s1.inval");P("s1.inval.px ab=%c bc=%c",who(80,50),who(130,70));
 InvalidateRect(parent,0,TRUE);UpdateWindow(parent);pump(300);flushorder("s1.invupd");P("s1.invupd.px ab=%c bc=%c",who(80,50),who(130,70));
 InvalidateRect(a,0,TRUE);InvalidateRect(cc,0,TRUE);InvalidateRect(b,0,TRUE);pump(300);flushorder("s1.acb");P("s1.acb.px ab=%c bc=%c",who(80,50),who(130,70));
 InvalidateRect(cc,0,TRUE);InvalidateRect(a,0,TRUE);pump(300);flushorder("s1.ca");P("s1.ca.px ab=%c bc=%c",who(80,50),who(130,70));
 InvalidateRect(b,0,TRUE);pump(300);flushorder("s1.b");P("s1.b.px ab=%c bc=%c",who(80,50),who(130,70));
 RedrawWindow(parent,0,0,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN);pump(300);flushorder("s1.rdw");P("s1.rdw.px ab=%c bc=%c",who(80,50),who(130,70));
 RedrawWindow(parent,0,0,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN|RDW_UPDATENOW);flushorder("s1.rdwnow");P("s1.rdwnow.px ab=%c bc=%c",who(80,50),who(130,70));
 SetWindowPos(cc,HWND_TOP,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE);pump(300);zorder("s1.ctop");flushorder("s1.ctop");P("s1.ctop.px ab=%c bc=%c",who(80,50),who(130,70));
 SetWindowPos(a,HWND_BOTTOM,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE);pump(300);zorder("s1.abot");flushorder("s1.abot");P("s1.abot.px ab=%c bc=%c",who(80,50),who(130,70));
 InvalidateRect(parent,0,TRUE);pump(300);flushorder("s1.inval2");P("s1.inval2.px ab=%c bc=%c",who(80,50),who(130,70));
 MoveWindow(b,61,30,100,60,TRUE);pump(300);flushorder("s1.moveb");P("s1.moveb.px ab=%c bc=%c",who(80,50),who(130,70));
 ShowWindow(a,SW_HIDE);pump(100);ShowWindow(a,SW_SHOW);pump(300);flushorder("s1.showa");P("s1.showa.px ab=%c bc=%c",who(80,50),who(130,70));
 kill_children();
 /* an edit and a custom child: which covers which */
 e=CreateWindowExA(WS_EX_CLIENTEDGE,"EDIT","edit",WS_CHILD|WS_VISIBLE,10,10,100,24,parent,0,inst,0);d=kid("D",100,10,30,24,RGB(255,255,0));
 zorder("s2");pump(300);flushorder("s2.create");P("s2.px=%c",who(105,20));
 InvalidateRect(parent,0,TRUE);pump(300);flushorder("s2.inval");P("s2.inval.px=%c",who(105,20));
 InvalidateRect(e,0,TRUE);pump(300);flushorder("s2.invedit");P("s2.invedit.px=%c",who(105,20));
 SetWindowTextA(e,"edit2");pump(300);flushorder("s2.settext");P("s2.settext.px=%c",who(105,20));
 SetFocus(e);pump(300);flushorder("s2.focus");P("s2.focus.px=%c",who(105,20));SetFocus(parent);pump(100);
 kill_children();
 d=kid("D",100,10,30,24,RGB(255,255,0));e=CreateWindowExA(WS_EX_CLIENTEDGE,"EDIT","edit",WS_CHILD|WS_VISIBLE,10,10,100,24,parent,0,inst,0);
 zorder("s3");pump(300);flushorder("s3.create");P("s3.px=%c",who(105,20));
 InvalidateRect(parent,0,TRUE);pump(300);flushorder("s3.inval");P("s3.inval.px=%c",who(105,20));
 InvalidateRect(d,0,TRUE);pump(300);flushorder("s3.invd");P("s3.invd.px=%c",who(105,20));
 kill_children();
 /* the up-down: left aligned, which in front, z order */
 e=CreateWindowExA(WS_EX_CLIENTEDGE,"EDIT","7",WS_CHILD|WS_VISIBLE,20,40,100,24,parent,(HMENU)100,inst,0);
 u=CreateWindowExA(0,UPDOWN_CLASSA,"",WS_CHILD|WS_VISIBLE|UDS_ALIGNLEFT|UDS_AUTOBUDDY|UDS_SETBUDDYINT,0,0,0,0,parent,(HMENU)101,inst,0);
 zorder("s4");pump(300);{RECT r;GetWindowRect(u,&r);MapWindowPoints(0,parent,(POINT*)&r,2);P("s4.ud=%d,%d,%d,%d",r.left,r.top,r.right,r.bottom);}
 kill_children();
 P("MEASURE_DONE");ExitProcess(0);}
