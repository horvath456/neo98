/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Which button of the taskbar USER has pressed when an owned window is
 * activated, by its top owner (tools/test_top_owner_host.py).
 *
 * USER tells the shell of an activation only when the top owner of the
 * activated window belongs to the queue in front; for a top owner of a
 * module for Windows 3.x it goes by the owner's caption and system menu,
 * or else by the owner's last active pop-up. Each case makes its windows,
 * activates the program's window A (with a button), then the case's
 * window, and writes the taskbar's buttons and its selection (the pressed
 * button) after each step:
 *
 *   N.a=count,selection,who        A active
 *   N.owner=count,selection,who    the top owner active (when it has a button)
 *   N.win=count,selection,front,who   the owned window active; front 1
 *                              when it is the foreground
 *
 * who names the window of the selected button: A, O the owner, W the
 * owned window, N none selected, ? another one.
 *
 *   thread    owner in another thread of the program, both for 4.0
 *   setowner  the same owner given after the creation
 *             (SetWindowLong(GWL_HWNDPARENT)), which joins no input queues
 *   process   owner in another process (a second copy of the program)
 *   oldbare   a pop-up of DLGOLD.DLL (3.10) without caption, owning a
 *             captioned window of the program
 *   oldframe  an overlapped window of DLGOLD.DLL owning a pop-up
 *   oldlast   both of DLGOLD.DLL: a bare pop-up owning a captioned one
 *   parked    an overlapped window of DLGOLD.DLL 100 pixels right of and
 *             below the screen, owning a pop-up of the program
 *
 * Every line goes into C:\TOPOWNER\RESULT.TXT and to COM1, the last
 * "MEASURE_DONE": the same program measures the real Windows under QEMU.
 * C:\TOPOWNER\DONE.TXT marks the end.
 */
#include <windows.h>

void *memset(void *p, int c, unsigned n)
{
    unsigned char *q = p;
    while (n--)
        *q++ = (unsigned char)c;
    return p;
}

#define TCM_GETITEMCOUNT 0x1304
#define TCM_GETCURSEL 0x130b

static HANDLE out = INVALID_HANDLE_VALUE, serial = INVALID_HANDLE_VALUE;
static void line(const char *text)
{
    DWORD n;
    char row[300];
    lstrcpyA(row, text);
    lstrcatA(row, "\r\n");
    if (out != INVALID_HANDLE_VALUE)
        WriteFile(out, row, lstrlenA(row), &n, 0);
    if (serial != INVALID_HANDLE_VALUE)
        WriteFile(serial, row, lstrlenA(row), &n, 0);
}
static void pump(DWORD milliseconds)
{
    MSG m;
    const DWORD end = GetTickCount() + milliseconds;
    while ((int)(GetTickCount() - end) < 0)
    {
        while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&m);
            DispatchMessageA(&m);
        }
        MsgWaitForMultipleObjects(0, 0, FALSE, 20, QS_ALLINPUT);
    }
}

static HWND found;
static BOOL CALLBACK child(HWND h, LPARAM lp)
{
    char name[64];
    GetClassNameA(h, name, sizeof name);
    if (!lstrcmpiA(name, (const char *)lp))
    {
        found = h;
        return FALSE;
    }
    return TRUE;
}
static HWND descendant(HWND parent, const char *klass)
{
    found = 0;
    EnumChildWindows(parent, child, (LPARAM)klass);
    return found;
}
static void click(HWND h)
{
    const int w = GetSystemMetrics(SM_CXSCREEN), v = GetSystemMetrics(SM_CYSCREEN);
    RECT r;
    if (!h || !GetWindowRect(h, &r))
        return;
    mouse_event(MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE, ((r.left + r.right) / 2 * 65536 + w / 2) / w,
                ((r.top + r.bottom) / 2 * 65536 + v / 2) / v, 0, 0);
    Sleep(150);
    mouse_event(MOUSEEVENTF_LEFTDOWN, 0, 0, 0, 0);
    Sleep(100);
    mouse_event(MOUSEEVENTF_LEFTUP, 0, 0, 0, 0);
    Sleep(300);
}

static HWND tabs, a_window;
static HINSTANCE own, old;
static const char klass[] = "TopOwner";

/* The window of the selected button: the taskbar keeps it in the item's
 * lParam. TCM_GETITEM fills a TCITEM in the caller's memory, which for a
 * window of Explorer has to be memory Explorer can write: a view of a
 * mapping, at the same address in every process. */
static HWND case_owner, case_window;
static DWORD *item;
static char selected(int index)
{
    HWND h;
    if (!tabs || index < 0)
        return 'N';
    if (!item)
    {
        HANDLE mapping = CreateFileMappingA(INVALID_HANDLE_VALUE, 0, PAGE_READWRITE, 0, 4096, 0);
        item = mapping ? (DWORD *)MapViewOfFile(mapping, FILE_MAP_ALL_ACCESS, 0, 0, 0) : 0;
        if (!item)
            return '!';
    }
    memset(item, 0, 64);
    item[0] = 8; /* TCIF_PARAM */
    if (!SendMessageA(tabs, 0x1305 /* TCM_GETITEMA */, (WPARAM)index, (LPARAM)item))
        return '-';
    h = (HWND)item[6];
    return h == a_window ? 'A' : h && h == case_owner ? 'O' : h && h == case_window ? 'W' : '?';
}
static void state(const char *name, const char *step, HWND front)
{
    char text[120];
    const int sel = tabs ? (int)SendMessageA(tabs, TCM_GETCURSEL, 0, 0) : -9;
    wsprintfA(text, "%s.%s=%d,%d", name, step, tabs ? (int)SendMessageA(tabs, TCM_GETITEMCOUNT, 0, 0) : -9, sel);
    if (front)
        wsprintfA(text + lstrlenA(text), ",%d", GetForegroundWindow() == front);
    wsprintfA(text + lstrlenA(text), ",%c", selected(sel));
    line(text);
}
static void activate(HWND h)
{
    SetForegroundWindow(h);
    pump(1500);
}

/* The case's steps: A, the owner (when asked), the owned window. */
static void steps(const char *name, HWND owner, HWND window)
{
    case_owner = owner ? owner : GetWindow(window, GW_OWNER);
    case_window = window;
    activate(a_window);
    state(name, "a", 0);
    if (owner)
    {
        activate(owner);
        state(name, "owner", 0);
        activate(a_window);
        state(name, "a2", 0);
    }
    activate(window);
    state(name, "win", window);
}

static HWND other_owner;
static HANDLE other_ready, other_done;
static DWORD WINAPI other_thread(void *parameter)
{
    MSG m;
    (void)parameter;
    other_owner = CreateWindowExA(0, klass, "Other", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 330, 40, 220, 120, 0, 0, own, 0);
    SetEvent(other_ready);
    while (WaitForSingleObject(other_done, 0) == WAIT_TIMEOUT)
    {
        while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE))
            DispatchMessageA(&m);
        MsgWaitForMultipleObjects(1, &other_done, FALSE, 50, QS_ALLINPUT);
    }
    DestroyWindow(other_owner);
    return 0;
}

static HWND make(HINSTANCE module, DWORD style, int x, int y, HWND owner, const char *title)
{
    return CreateWindowExA(0, klass, title, style, x, y, 220, 110, owner, 0, module, 0);
}

/* The second copy: a window of its own, its handle in OWNER.TXT, until
   the event TopOwnerDone is set. */
static void run_owner_process(void)
{
    HANDLE done = CreateEventA(0, TRUE, FALSE, "TopOwnerDone"), file;
    HWND h = make(own, WS_OVERLAPPEDWINDOW | WS_VISIBLE, 330, 40, 0, "Process");
    char text[32];
    DWORD n;
    MSG m;
    wsprintfA(text, "%lu", (unsigned long)h);
    file = CreateFileA("C:\\TOPOWNER\\OWNER.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    WriteFile(file, text, lstrlenA(text), &n, 0);
    CloseHandle(file);
    while (WaitForSingleObject(done, 0) == WAIT_TIMEOUT)
    {
        while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE))
            DispatchMessageA(&m);
        MsgWaitForMultipleObjects(1, &done, FALSE, 50, QS_ALLINPUT);
    }
    DestroyWindow(h);
    ExitProcess(0);
}

void WINAPI mainCRTStartup(void)
{
    WNDCLASSA c;
    HWND o, w;
    HANDLE thread;
    DWORD id;
    int i;
    own = GetModuleHandleA(0);
    {
        const char *p;
        for (p = GetCommandLineA(); *p; ++p)
            if (p[0] == ' ' && p[1] == '-' && p[2] == 'o')
            {
                WNDCLASSA oc;
                memset(&oc, 0, sizeof oc);
                oc.lpfnWndProc = DefWindowProcA;
                oc.hInstance = own;
                oc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
                oc.lpszClassName = klass;
                RegisterClassA(&oc);
                run_owner_process();
            }
    }
    CreateDirectoryA("C:\\TOPOWNER", 0);
    out = CreateFileA("C:\\TOPOWNER\\RESULT.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    serial = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    old = LoadLibraryA("DLGOLD.DLL");
    for (i = 0; i < 600 && !FindWindowA("Shell_TrayWnd", 0); ++i)
        Sleep(100);
    Sleep(3000);
    tabs = descendant(FindWindowA("Shell_TrayWnd", 0), "SysTabControl32");
    memset(&c, 0, sizeof c);
    c.style = CS_GLOBALCLASS;
    c.lpfnWndProc = DefWindowProcA;
    c.hInstance = own;
    c.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    c.hCursor = LoadCursorA(0, IDC_ARROW);
    c.lpszClassName = klass;
    RegisterClassA(&c);
    {
        char text[60];
        wsprintfA(text, "setup=%d,%d", tabs != 0, old != 0);
        line(text);
    }
    a_window = make(own, WS_OVERLAPPEDWINDOW | WS_VISIBLE, 20, 20, 0, "A");
    pump(1000);
    click(a_window);
    activate(a_window);
    state("start", "a", a_window);

    /* The top owner in another thread. */
    other_ready = CreateEventA(0, TRUE, FALSE, 0);
    other_done = CreateEventA(0, TRUE, FALSE, 0);
    thread = CreateThread(0, 0, other_thread, 0, 0, &id);
    WaitForSingleObject(other_ready, 10000);
    pump(1000);
    w = make(own, WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE, 360, 90, other_owner, "Thread");
    pump(1000);
    steps("thread", other_owner, w);
    DestroyWindow(w);
    /* The owner given later: no input queues joined. */
    w = make(own, WS_POPUP | WS_CAPTION | WS_SYSMENU, 360, 90, 0, "SetOwner");
    SetWindowLongA(w, GWL_HWNDPARENT, (LONG)other_owner);
    ShowWindow(w, SW_SHOWNA);
    pump(1000);
    {
        char text[60];
        wsprintfA(text, "setowner.owner=%d", GetWindow(w, GW_OWNER) == other_owner);
        line(text);
    }
    steps("setowner", 0, w);
    DestroyWindow(w);
    SetEvent(other_done);
    WaitForSingleObject(thread, 10000);
    pump(500);

    /* The owner in another process. */
    {
        char path[MAX_PATH + 8], text[32];
        STARTUPINFOA info;
        PROCESS_INFORMATION process;
        HANDLE done = CreateEventA(0, TRUE, FALSE, "TopOwnerDone"), file;
        HWND owner = 0;
        DWORD n = 0;
        DeleteFileA("C:\\TOPOWNER\\OWNER.TXT");
        GetModuleFileNameA(0, path, MAX_PATH);
        lstrcatA(path, " -o");
        memset(&info, 0, sizeof info);
        info.cb = sizeof info;
        if (CreateProcessA(0, path, 0, 0, FALSE, 0, 0, 0, &info, &process))
        {
            for (i = 0; i < 100 && !owner; ++i)
            {
                pump(100);
                file = CreateFileA("C:\\TOPOWNER\\OWNER.TXT", GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
                if (file != INVALID_HANDLE_VALUE)
                {
                    const char *p = text;
                    n = 0;
                    ReadFile(file, text, sizeof text - 1, &n, 0);
                    CloseHandle(file);
                    text[n] = 0;
                    while (*p >= '0' && *p <= '9')
                        owner = (HWND)((DWORD)owner * 10 + (DWORD)(*p++ - '0'));
                }
            }
            pump(1000);
            w = make(own, WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE, 360, 90, owner, "Foreign");
            pump(1000);
            steps("process", owner, w);
            DestroyWindow(w);
            SetEvent(done);
            WaitForSingleObject(process.hProcess, 10000);
            CloseHandle(process.hThread);
            CloseHandle(process.hProcess);
            pump(500);
        }
        else
            line("process=failed");
    }

    if (old)
    {
        o = make(old, WS_POPUP | WS_VISIBLE, 560, 300, 0, "OldBare");
        w = make(own, WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_VISIBLE, 300, 200, o, "Captioned");
        pump(1000);
        steps("oldbare", 0, w);
        DestroyWindow(w);
        DestroyWindow(o);
        pump(500);

        o = make(old, WS_OVERLAPPEDWINDOW | WS_VISIBLE, 300, 200, 0, "OldFrame");
        w = make(own, WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE, 330, 230, o, "Box");
        pump(1000);
        steps("oldframe", o, w);
        DestroyWindow(w);
        DestroyWindow(o);
        pump(500);

        o = make(old, WS_POPUP | WS_VISIBLE, 560, 300, 0, "OldBare");
        w = make(old, WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE, 300, 200, o, "OldBox");
        pump(1000);
        steps("oldlast", 0, w);
        DestroyWindow(w);
        DestroyWindow(o);
        pump(500);

        o = make(old, WS_OVERLAPPEDWINDOW | WS_VISIBLE, GetSystemMetrics(SM_CXSCREEN) + 100,
                 GetSystemMetrics(SM_CYSCREEN) + 100, 0, "Parked");
        w = make(own, WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE, 300, 200, o, "Parked box");
        pump(1000);
        steps("parked", 0, w);
        DestroyWindow(w);
        DestroyWindow(o);
        pump(500);
    }
    DestroyWindow(a_window);
    pump(500);
    line("done");
    if (serial != INVALID_HANDLE_VALUE)
    {
        DWORD n;
        WriteFile(serial, "MEASURE_DONE\r\n", 14, &n, 0);
        CloseHandle(serial);
    }
    if (out != INVALID_HANDLE_VALUE)
        CloseHandle(out);
    {
        HANDLE done = CreateFileA("C:\\TOPOWNER\\DONE.TXT", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
        if (done != INVALID_HANDLE_VALUE)
            CloseHandle(done);
    }
    ExitProcess(0);
}
