/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The text messages of windows and controls, in their process and from
 * another (tools/test_window_text_host.py, docs/CONTROLS.md).
 *
 * First in its own process: WM_SETTEXT sent to a window of its own class
 * (DefWindowProc), a STATIC, a BUTTON, a LISTBOX, an EDIT and combo boxes
 * of the three kinds, SetWindowText on some of them, DefWindowProc itself,
 * and the texts GetWindowText reads back ("send", "set", "def").
 *
 * Then it starts itself as "server", which shows those controls and more
 * (an ES_NUMBER edit, a multi-line edit, an owner-drawn drop-down list, an
 * edit whose text it set after the creation) and FindText's dialog, and
 * sends them from its own process WM_GETTEXTLENGTH, WM_GETTEXT, then
 * WM_SETTEXT and WM_GETTEXT again: the answers, the texts, the byte after
 * the text, what GetWindowText of the other process's window reads ("gwt")
 * and what the server reads with GetWindowText in its process. The Print
 * dialog's edits only when a printer is installed.
 *
 * C:\WINTEXT.TXT and COM1 get the lines, the last on COM1 "MEASURE_DONE":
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
#include <commdlg.h>
static LRESULT CALLBACK own_procedure(HWND h,UINT m,WPARAM w,LPARAM l){return DefWindowProcA(h,m,w,l);}
static void own_process(void){WNDCLASSA c;HWND top,s,b,l,cb,ed,cd,cs;HINSTANCE i=GetModuleHandleA(0);char t[64];
 memset(&c,0,sizeof c);c.lpfnWndProc=own_procedure;c.hInstance=i;c.lpszClassName="STOwn";RegisterClassA(&c);
 top=CreateWindowExA(0,"STOwn","top",WS_OVERLAPPEDWINDOW|WS_VISIBLE,10,10,300,300,0,0,i,0);
 s=CreateWindowExA(0,"STATIC","s",WS_CHILD|WS_VISIBLE,0,0,50,20,top,0,i,0);b=CreateWindowExA(0,"BUTTON","b",WS_CHILD|WS_VISIBLE,0,20,50,20,top,0,i,0);
 l=CreateWindowExA(0,"LISTBOX","",WS_CHILD|WS_VISIBLE,0,40,50,50,top,0,i,0);ed=CreateWindowExA(0,"EDIT","e",WS_CHILD|WS_VISIBLE,60,0,50,20,top,0,i,0);
 cb=CreateWindowExA(0,"COMBOBOX","",WS_CHILD|WS_VISIBLE|CBS_DROPDOWNLIST,60,30,80,80,top,0,i,0);SendMessageA(cb,CB_ADDSTRING,0,(LPARAM)"one");SendMessageA(cb,CB_SETCURSEL,0,0);
 cd=CreateWindowExA(0,"COMBOBOX","",WS_CHILD|WS_VISIBLE|CBS_DROPDOWN,60,60,80,80,top,0,i,0);cs=CreateWindowExA(0,"COMBOBOX","init",WS_CHILD|WS_VISIBLE|CBS_SIMPLE,150,0,80,80,top,0,i,0);
 P("send top=%d static=%d button=%d listbox=%d edit=%d dropdownlist=%d dropdown=%d simple=%d",SendMessageA(top,WM_SETTEXT,0,(LPARAM)"T2"),SendMessageA(s,WM_SETTEXT,0,(LPARAM)"S2"),SendMessageA(b,WM_SETTEXT,0,(LPARAM)"B2"),
  SendMessageA(l,WM_SETTEXT,0,(LPARAM)"L2"),SendMessageA(ed,WM_SETTEXT,0,(LPARAM)"E2"),SendMessageA(cb,WM_SETTEXT,0,(LPARAM)"one"),SendMessageA(cd,WM_SETTEXT,0,(LPARAM)"D2"),SendMessageA(cs,WM_SETTEXT,0,(LPARAM)"C2"));
 P("set top=%d static=%d dropdownlist=%d",SetWindowTextA(top,"T3"),SetWindowTextA(s,"S3"),SetWindowTextA(cb,"two"));
 P("def=%d",DefWindowProcA(top,WM_SETTEXT,0,(LPARAM)"T4"));
 GetWindowTextA(cb,t,64);P("dropdownlist text=[%s] sel=%d",t,SendMessageA(cb,CB_GETCURSEL,0,0));
 GetWindowTextA(cd,t,64);P("dropdown text=[%s]",t);GetWindowTextA(cs,t,64);P("simple text=[%s]",t);
 DestroyWindow(top);}
static HINSTANCE inst; static HWND server; static char *shared; static HWND find_dlg; static FINDREPLACEA fr; static char find_what[80]="findme";
static UINT find_msg;
static HWND ctl(const char*cls,const char*text,DWORD style,int id,int x,int y,int cx,int cy){return CreateWindowExA(0,cls,text,WS_CHILD|WS_VISIBLE|style,x,y,cx,cy,server,(HMENU)id,inst,0);}
static DWORD WINAPI print_thread(void*p){PRINTDLGA pd;memset(&pd,0,sizeof pd);pd.lStructSize=sizeof pd;pd.hwndOwner=0;pd.Flags=PD_PAGENUMS|PD_NOSELECTION;pd.nFromPage=1;pd.nToPage=1;pd.nMinPage=1;pd.nMaxPage=9;pd.nCopies=1;
 {BOOL r=PrintDlgA(&pd);wsprintfA(shared+512,"printdlg=%d err=%x from=%d to=%d copies=%d",r,CommDlgExtendedError(),pd.nFromPage,pd.nToPage,pd.nCopies);}return 0;}
static LRESULT CALLBACK server_proc(HWND h,UINT m,WPARAM w,LPARAM l){
 if(m==WM_APP){HWND t=(HWND)w;int n=GetWindowTextA(t,shared,200);int len=GetWindowTextLengthA(t);wsprintfA(shared+256,"local=%d,%d",n,len);return 1;}
 if(m==WM_APP+1){find_dlg=0;memset(&fr,0,sizeof fr);fr.lStructSize=sizeof fr;fr.hwndOwner=h;fr.lpstrFindWhat=find_what;fr.wFindWhatLen=sizeof find_what;fr.Flags=FR_DOWN;find_dlg=FindTextA(&fr);return (LRESULT)find_dlg;}
 if(m==WM_APP+2){DWORD id;CloseHandle(CreateThread(0,0,print_thread,0,0,&id));return 1;}
 if(m==WM_APP+3){return lstrlenA(find_what)|(lstrcmpA(find_what,"2")==0?0x10000:0);}
 if(m==WM_DESTROY){PostQuitMessage(0);}
 return DefWindowProcA(h,m,w,l);}
static void server_main(void){WNDCLASSA c;MSG msg;HWND cb;
 memset(&c,0,sizeof c);c.lpfnWndProc=server_proc;c.hInstance=inst;c.lpszClassName="XTServer";c.hbrBackground=(HBRUSH)(COLOR_3DFACE+1);RegisterClassA(&c);
 server=CreateWindowExA(0,"XTServer","XTServer",WS_OVERLAPPEDWINDOW|WS_VISIBLE,300,50,400,400,0,0,inst,0);
 cb=ctl("COMBOBOX","",CBS_DROPDOWNLIST|WS_VSCROLL,101,10,10,150,100);SendMessageA(cb,CB_ADDSTRING,0,(LPARAM)"alpha");SendMessageA(cb,CB_ADDSTRING,0,(LPARAM)"beta");SendMessageA(cb,CB_ADDSTRING,0,(LPARAM)"gamma");SendMessageA(cb,CB_SETCURSEL,1,0);
 cb=ctl("COMBOBOX","",CBS_DROPDOWN|WS_VSCROLL,102,10,40,150,100);SendMessageA(cb,CB_ADDSTRING,0,(LPARAM)"one");SetWindowTextA(cb,"typed");
 cb=ctl("COMBOBOX","",CBS_SIMPLE,103,170,10,150,80);SendMessageA(cb,CB_ADDSTRING,0,(LPARAM)"simple1");SetWindowTextA(cb,"simpletext");
 ctl("EDIT","edit",WS_BORDER,104,10,70,100,22);ctl("EDIT","5",WS_BORDER|ES_NUMBER,105,10,100,100,22);ctl("STATIC","static",0,106,10,130,100,20);ctl("BUTTON","button",BS_PUSHBUTTON,107,10,160,100,24);
 cb=ctl("LISTBOX","",WS_BORDER|LBS_NOTIFY,108,170,100,150,80);SendMessageA(cb,LB_ADDSTRING,0,(LPARAM)"l1");SendMessageA(cb,LB_ADDSTRING,0,(LPARAM)"l2");SendMessageA(cb,LB_SETCURSEL,1,0);
 cb=ctl("COMBOBOX","",CBS_DROPDOWNLIST|WS_VSCROLL,109,10,200,150,100);
 ctl("EDIT","multi\r\nline",WS_BORDER|ES_MULTILINE,110,170,200,150,50);
 cb=ctl("COMBOBOX","",CBS_DROPDOWNLIST|CBS_OWNERDRAWFIXED|CBS_HASSTRINGS|WS_VSCROLL,111,10,260,150,100);SendMessageA(cb,CB_ADDSTRING,0,(LPARAM)"owner");SendMessageA(cb,CB_SETCURSEL,0,0);
 {HWND e=ctl("EDIT","created",WS_BORDER,112,170,260,150,22);SetWindowTextA(e,"changed");}
 while(GetMessageA(&msg,0,0,0)>0){if(find_dlg&&IsDialogMessageA(find_dlg,&msg))continue;TranslateMessage(&msg);DispatchMessageA(&msg);}
 ExitProcess(0);}
static void probe(const char*name,HWND t,const char*set){char got[80],gw[80];LRESULT len,r,r2,rs;int i,g;
 if(!t){P("%s: no window",name);return;}
 len=SendMessageA(t,WM_GETTEXTLENGTH,0,0);for(i=0;i<80;++i)got[i]='#';got[79]=0;r=SendMessageA(t,WM_GETTEXT,64,(LPARAM)got);got[64]=0;
 gw[0]='#';gw[1]=0;g=GetWindowTextA(t,gw,64);
 {char cls[40];GetClassNameA(t,cls,40);P("%s(%s): len=%d get=%d [%s] after=%02x%02x gwt=%d [%s]",name,cls,len,r,got,(unsigned char)got[r>=0&&r<60?r+1:62],(unsigned char)got[63],g,gw);}
 if(set){rs=SendMessageA(t,WM_SETTEXT,0,(LPARAM)set);for(i=0;i<80;++i)got[i]='#';got[79]=0;r2=SendMessageA(t,WM_GETTEXT,64,(LPARAM)got);got[64]=0;
  gw[0]='#';gw[1]=0;g=GetWindowTextA(t,gw,64);
  SendMessageA(server,WM_APP,(WPARAM)t,0);P("%s: set=%d get=%d [%s] gwt=%d [%s] server=[%s] %s",name,rs,r2,got,g,gw,shared,shared+256);
  Sleep(400);for(i=0;i<80;++i)got[i]='#';got[79]=0;r2=SendMessageA(t,WM_GETTEXT,64,(LPARAM)got);got[64]=0;P("%s: later=%d [%s]",name,r2,got);}}
void mainCRTStartup(void){char *cmd=GetCommandLineA();HANDLE map;inst=GetModuleHandleA(0);
 map=CreateFileMappingA((HANDLE)0xffffffff,0,PAGE_READWRITE,0,4096,"XTEXTSHARE");shared=MapViewOfFile(map,FILE_MAP_WRITE,0,0,0);
 if(lstrlenA(cmd)>6&&!lstrcmpA(cmd+lstrlenA(cmd)-6,"server")){server_main();}
 open_out("C:\\WINTEXT.TXT");own_process();
 {STARTUPINFOA si;PROCESS_INFORMATION pi;char me[MAX_PATH],line[MAX_PATH+20];int i;memset(&si,0,sizeof si);si.cb=sizeof si;GetModuleFileNameA(0,me,MAX_PATH);wsprintfA(line,"%s server",me);
  CreateProcessA(0,line,0,0,0,0,0,0,&si,&pi);for(i=0;i<100&&!(server=FindWindowA("XTServer",0));++i)Sleep(100);}
 Sleep(500);
 probe("dropdownlist",GetDlgItem(server,101),"gamma");
 probe("dropdownlist.missing",GetDlgItem(server,101),"zzz");
 probe("dropdown",GetDlgItem(server,102),"2");
 probe("simple",GetDlgItem(server,103),"3");
 probe("edit",GetDlgItem(server,104),"2");
 probe("number",GetDlgItem(server,105),"3");
 probe("static",GetDlgItem(server,106),"st2");
 probe("button",GetDlgItem(server,107),"bt2");
 probe("listbox",GetDlgItem(server,108),"lb2");
 probe("emptylist",GetDlgItem(server,109),"x");
 probe("multiline",GetDlgItem(server,110),"m2");
 probe("ownerdraw",GetDlgItem(server,111),"owner");
 probe("dropdown.edit",GetWindow(GetDlgItem(server,102),GW_CHILD),"4");
 probe("edit.changed",GetDlgItem(server,112),"2");
 probe("server",server,"XTServer2");
 {HWND f=(HWND)SendMessageA(server,WM_APP+1,0,0);Sleep(300);P("find=%x",f!=0);probe("find.edt1",GetDlgItem(f,0x480),"2");{LRESULT x=SendMessageA(server,WM_APP+3,0,0);P("find.buffer=%x",x);}
  probe("find.title",f,0);}
 {DWORD need=0,count=0;EnumPrintersA(PRINTER_ENUM_LOCAL,0,2,0,0,&need,&count);P("printers need=%d",need);if(!need)goto noprint;}
 SendMessageA(server,WM_APP+2,0,0);
 {HWND p=0;int i;for(i=0;i<50&&!p;++i){Sleep(200);p=FindWindowA("#32770","Print");}
  P("print=%d [%s]",p!=0,shared+512);
  if(p){probe("print.edt1",GetDlgItem(p,0x480),"2");probe("print.edt2",GetDlgItem(p,0x481),"3");probe("print.edt3",GetDlgItem(p,0x482),"2");probe("print.cmb1",GetDlgItem(p,0x470),0);
   {char cls[40];HWND c;for(c=GetWindow(p,GW_CHILD);c;c=GetWindow(c,GW_HWNDNEXT)){GetClassNameA(c,cls,40);if(GetDlgCtrlID(c)>=0x470&&GetDlgCtrlID(c)<0x490){char t[64];GetWindowTextA(c,t,64);P("print.child %x %s style=%x [%s]",GetDlgCtrlID(c),cls,GetWindowLongA(c,GWL_STYLE),t);}}}
   PostMessageA(p,WM_COMMAND,IDCANCEL,0);Sleep(500);}
  else{HWND b=FindWindowA("#32770",0);if(b){char t[100];GetWindowTextA(b,t,100);P("box=[%s]",t);PostMessageA(b,WM_COMMAND,IDOK,0);}}
 }
 noprint:
 PostMessageA(server,WM_CLOSE,0,0);Sleep(300);
 P("MEASURE_DONE");ExitProcess(0);}
