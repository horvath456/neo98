/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The taskbar presses the button of the program that is active after a box
 * of the program closed (tools/test_taskbar_button_host.py).
 *
 * The program opens a folder window, whose button the taskbar presses,
 * and then starts Phone Dialer from Explorer's Run box, as Start > Run
 * does, and Phone Dialer shows its Location Information box the first time
 * it starts. The program waits for the box, writes the owner and
 * the extended style of the box and of Phone Dialer's window, clicks into
 * the box's field for the area code, types one and clicks the box's Close
 * button (mouse_event and keybd_event), and then writes
 * which window is the foreground and which button of the taskbar is drawn
 * pressed. Explorer draws the task buttons itself; a pressed one is
 * checkered with the highlight colour. Phone Dialer's button is the one the
 * taskbar added after the ones it had, the last, right of the folder's.
 *
 *   box=found,owner class,extended style
 *   dialer=found,owner class,extended style
 *   closed=box gone,front is Phone Dialer
 *   button=buttons added,buttons,one is pressed,its left,its right,the
 *          tab control's selection (the pressed button),how many stretches
 *          of 20 checkered pixels the row has (one per pressed button)
 *   later=the same six seconds later
 *
 * Then a box whose owner is a visible window: the program makes a window
 * First and a window Owner, both with a button, and a pop-up owned by
 * Owner, shows the pop-up without the activation while First is active,
 * and then activates it.
 *
 *   own.owner=..., own.first=...  the pressed button while Owner, while
 *                                 First is active (as in button=)
 *   own.front=front is the pop-up,its owner is Owner
 *   own.box=...                   the pressed button after the pop-up's
 *                                 activation
 *
 * Every line goes into C:\TASKBTN\RESULT.TXT and to COM1, the last
 * "MEASURE_DONE": the same program measures the real Windows under QEMU.
 * C:\TASKBTN\DONE.TXT marks the end.
 */
#include <windows.h>
#include <shellapi.h>

static int distance(int v)
{
    return v < 0 ? -v : v;
}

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

static DWORD dialer_process;
static HWND found;
static const char *wanted_class;
static int wanted_visible;
static BOOL CALLBACK top(HWND h, LPARAM lp)
{
    char name[64];
    DWORD process = 0;
    (void)lp;
    GetWindowThreadProcessId(h, &process);
    GetClassNameA(h, name, sizeof name);
    if (process == dialer_process && !lstrcmpiA(name, wanted_class) && (!wanted_visible || IsWindowVisible(h)))
    {
        found = h;
        return FALSE;
    }
    return TRUE;
}
static HWND dialer_window(const char *klass, int visible)
{
    found = 0;
    wanted_class = klass;
    wanted_visible = visible;
    EnumWindows(top, 0);
    return found;
}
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
static BOOL CALLBACK close_button(HWND h, LPARAM lp)
{
    char text[32];
    (void)lp;
    GetWindowTextA(h, text, sizeof text);
    if (!lstrcmpiA(text, "Close") || !lstrcmpiA(text, "OK"))
    {
        found = h;
        return FALSE;
    }
    return TRUE;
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
static void describe(const char *name, HWND h)
{
    char text[200], owner[64] = "none";
    if (h && GetWindow(h, GW_OWNER))
        GetClassNameA(GetWindow(h, GW_OWNER), owner, sizeof owner);
    wsprintfA(text, "%s=%d,%s,%08lx", name, h != 0, owner, h ? (unsigned long)GetWindowLongA(h, GWL_EXSTYLE) : 0ul);
    line(text);
}

static void pressed(const char *name, HWND tabs, int before)
{
    char text[100];
    {
        /* A pressed button of the taskbar is checkered: every other pixel
           of its face has the highlight colour. Along the middle row of
           the task buttons: the longest such stretch, where it starts and
           ends in the tab control, and how many buttons there are. */
        const int count = tabs ? (int)SendMessageA(tabs, TCM_GETITEMCOUNT, 0, 0) : -1;
        const COLORREF light = GetSysColor(COLOR_3DHILIGHT), face = GetSysColor(COLOR_3DFACE);
        /* Within a few steps of each channel: a display of 16 bits per
           pixel rounds the colours. */
#define NEAR_COLOUR(a, b) (distance((int)GetRValue(a) - GetRValue(b)) <= 12 && distance((int)GetGValue(a) - GetGValue(b)) <= 12 && \
                           distance((int)GetBValue(a) - GetBValue(b)) <= 12)
        RECT r;
        HDC screen = GetDC(0);
        int x, y, run = 0, best = 0, best_end = 0, stretches = 0;
        GetWindowRect(tabs, &r);
        y = (r.top + r.bottom) / 2;
        for (x = r.left; x + 1 < r.right; ++x)
        {
            const COLORREF a = GetPixel(screen, x, y), b = GetPixel(screen, x + 1, y);
            if ((NEAR_COLOUR(a, light) && NEAR_COLOUR(b, face)) || (NEAR_COLOUR(a, face) && NEAR_COLOUR(b, light)))
            {
                if (++run == 20)
                    ++stretches;
            }
            else
                run = 0;
            if (run > best)
            {
                best = run;
                best_end = x + 1 - r.left;
            }
        }
        ReleaseDC(0, screen);
        wsprintfA(text, "%s=%d,%d,%d,%d,%d,%d,%d", name, count - before, count, best >= 20, best >= 20 ? best_end - best : 0,
                  best >= 20 ? best_end : 0, tabs ? (int)SendMessageA(tabs, TCM_GETCURSEL, 0, 0) : -9, stretches);
        line(text);
    }
}

/* The task buttons as they are on the screen, into C:\TASKBTN\name.BMP
   (24 bits, bottom-up), after each step of the owned box: OWN_OWNER,
   OWN_FIRST, OWN_BOX. */
static void capture(HWND tabs, const char *name)
{
    RECT r;
    HDC screen, memory;
    HBITMAP bitmap;
    BITMAPINFOHEADER info;
    BITMAPFILEHEADER file;
    char path[64];
    DWORD n;
    HANDLE f;
    int width, height, stride;
    void *bits;
    if (!tabs || !GetWindowRect(tabs, &r))
        return;
    width = r.right - r.left, height = r.bottom - r.top, stride = (width * 3 + 3) & ~3;
    ZeroMemory(&info, sizeof info);
    info.biSize = sizeof info, info.biWidth = width, info.biHeight = height, info.biPlanes = 1, info.biBitCount = 24;
    screen = GetDC(0);
    memory = CreateCompatibleDC(screen);
    bitmap = CreateDIBSection(screen, (BITMAPINFO *)&info, DIB_RGB_COLORS, &bits, 0, 0);
    if (bitmap && bits)
    {
        HGDIOBJ old = SelectObject(memory, bitmap);
        BitBlt(memory, 0, 0, width, height, screen, r.left, r.top, SRCCOPY);
        SelectObject(memory, old);
        GdiFlush();
        wsprintfA(path, "C:\\TASKBTN\\%s.BMP", name);
        f = CreateFileA(path, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
        if (f != INVALID_HANDLE_VALUE)
        {
            ZeroMemory(&file, sizeof file);
            file.bfType = 0x4d42, file.bfOffBits = sizeof file + sizeof info;
            file.bfSize = file.bfOffBits + stride * height;
            WriteFile(f, &file, sizeof file, &n, 0);
            WriteFile(f, &info, sizeof info, &n, 0);
            WriteFile(f, bits, stride * height, &n, 0);
            CloseHandle(f);
        }
    }
    if (bitmap)
        DeleteObject(bitmap);
    DeleteDC(memory);
    ReleaseDC(0, screen);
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

static void owned_box(HWND tabs)
{
    WNDCLASSA c;
    HWND first, owner, box;
    char text[100];
    int before;
    ZeroMemory(&c, sizeof c);
    c.lpfnWndProc = DefWindowProcA;
    c.hInstance = GetModuleHandleA(0);
    c.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    c.hCursor = LoadCursorA(0, IDC_ARROW);
    c.lpszClassName = "TaskButtonOwned";
    RegisterClassA(&c);
    before = tabs ? (int)SendMessageA(tabs, TCM_GETITEMCOUNT, 0, 0) : -1;
    first = CreateWindowExA(0, c.lpszClassName, "First", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 20, 20, 250, 150, 0, 0,
                            c.hInstance, 0);
    /* A click on it: the program's queue has the last input and may give
       the foreground to its windows. */
    pump(1000);
    click(first);
    SetForegroundWindow(first);
    pump(1500);
    owner = CreateWindowExA(0, c.lpszClassName, "Owner", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 300, 250, 250, 150, 0, 0,
                            c.hInstance, 0);
    SetForegroundWindow(owner);
    pump(2000);
    pressed("own.owner", tabs, before);
    capture(tabs, "OWN_OWNER");
    SetForegroundWindow(first);
    pump(2000);
    pressed("own.first", tabs, before);
    capture(tabs, "OWN_FIRST");
    box = CreateWindowExA(0, c.lpszClassName, "Box", WS_POPUP | WS_CAPTION | WS_SYSMENU, 330, 60, 220, 120, owner, 0,
                          c.hInstance, 0);
    ShowWindow(box, SW_SHOWNOACTIVATE);
    pump(1000);
    SetForegroundWindow(box);
    pump(2000);
    wsprintfA(text, "own.front=%d,%d", GetForegroundWindow() == box, GetWindow(box, GW_OWNER) == owner);
    line(text);
    pressed("own.box", tabs, before);
    capture(tabs, "OWN_BOX");
    DestroyWindow(box);
    DestroyWindow(owner);
    DestroyWindow(first);
    pump(500);
}

void mainCRTStartup(void)
{
    char text[300];
    HWND box = 0, dialer = 0, tabs, run = 0, folder = 0;
    int i, before;
    CreateDirectoryA("C:\\TASKBTN", 0);
    out = CreateFileA("C:\\TASKBTN\\RESULT.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    serial = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    /* The shell first, and quiet. */
    for (i = 0; i < 600 && !FindWindowA("Shell_TrayWnd", 0); ++i)
        Sleep(100);
    Sleep(5000);
    /* Windows 95's Welcome box is topmost (WS_EX_TOPMOST in its template;
       it stays in front of every window activated after it) and would
       cover Phone Dialer's box and take the clicks and keys meant for it.
       It goes first, as Esc closed it in the runs under QEMU. */
    {
        HWND welcome = FindWindowA("#32770", "Welcome");
        if (welcome)
        {
            PostMessageA(welcome, WM_COMMAND, IDCANCEL, 0);
            for (i = 0; i < 50 && IsWindow(welcome); ++i)
                Sleep(100);
            Sleep(1000);
        }
    }
    /* A folder window first, whose button is the pressed one. */
    ShellExecuteA(0, "open", "C:\\", 0, 0, SW_SHOWNORMAL);
    for (i = 0; i < 600 && !(folder = FindWindowA("CabinetWClass", 0)); ++i)
        Sleep(100);
    Sleep(3000);
    /* The taskbar adds the button of a new program after the others. */
    tabs = descendant(FindWindowA("Shell_TrayWnd", 0), "SysTabControl32");
    before = tabs ? (int)SendMessageA(tabs, TCM_GETITEMCOUNT, 0, 0) : -1;
    /* Start > Run... (the taskbar's command 401), the command in the
       field of the box's combo box, the box told of the change, and Enter. */
    PostMessageA(FindWindowA("Shell_TrayWnd", 0), WM_COMMAND, 401, 0);
    for (i = 0; i < 600 && !(run = FindWindowA("#32770", "Run")); ++i)
        Sleep(100);
    Sleep(1000);
    if (run)
    {
        HWND combo = FindWindowExA(run, 0, "ComboBox", 0);
        HWND field = combo ? FindWindowExA(combo, 0, "Edit", 0) : 0;
        SendMessageA(field ? field : combo, WM_SETTEXT, 0, (LPARAM) "dialer");
        SendMessageA(run, WM_COMMAND, MAKEWPARAM(GetDlgCtrlID(combo), CBN_EDITCHANGE), (LPARAM)combo);
        Sleep(500);
        keybd_event(VK_RETURN, (BYTE)MapVirtualKeyA(VK_RETURN, 0), 0, 0);
        Sleep(30);
        keybd_event(VK_RETURN, (BYTE)MapVirtualKeyA(VK_RETURN, 0), KEYEVENTF_KEYUP, 0);
    }
    for (i = 0; i < 1200 && !dialer_process; ++i)
    {
        if (FindWindowA("DialerClass", 0))
            GetWindowThreadProcessId(FindWindowA("DialerClass", 0), &dialer_process);
        Sleep(100);
    }
    if (!dialer_process)
    {
        line("started=0");
        goto done;
    }
    for (i = 0; i < 1200 && !(box = dialer_window("#32770", 1)); ++i)
        Sleep(100);
    Sleep(1500);
    dialer = dialer_window("DialerClass", 0);
    describe("box", box);
    describe("dialer", dialer);
    if (box)
    {
        HWND edit = descendant(box, "Edit"), button;
        const char *digit;
        found = 0;
        EnumChildWindows(box, close_button, 0);
        button = found;
        /* With the mouse and the keyboard, as a person does it. */
        click(edit);
        for (digit = "123"; *digit; ++digit)
        {
            keybd_event((BYTE)*digit, (BYTE)MapVirtualKeyA((BYTE)*digit, 0), 0, 0);
            keybd_event((BYTE)*digit, (BYTE)MapVirtualKeyA((BYTE)*digit, 0), KEYEVENTF_KEYUP, 0);
            Sleep(100);
        }
        Sleep(300);
        click(button);
        for (i = 0; i < 100 && IsWindow(box) && IsWindowVisible(box); ++i)
            Sleep(100);
        Sleep(2000);
    }
    wsprintfA(text, "closed=%d,%d", !box || !IsWindow(box) || !IsWindowVisible(box),
              dialer && GetForegroundWindow() == dialer);
    line(text);
    pressed("button", tabs, before);
    Sleep(6000);
    pressed("later", tabs, before);
    if (dialer)
        PostMessageA(dialer, WM_CLOSE, 0, 0);
    for (i = 0; i < 100 && FindWindowA("DialerClass", 0); ++i)
        Sleep(100);
    if (folder)
        PostMessageA(folder, WM_CLOSE, 0, 0);
    Sleep(1000);
    owned_box(tabs);
done:
    line("done=1");
    if (serial != INVALID_HANDLE_VALUE)
    {
        DWORD n;
        WriteFile(serial, "MEASURE_DONE\r\n", 14, &n, 0);
    }
    CloseHandle(out);
    /* The end, for a host that waits for it. */
    CloseHandle(CreateFileA("C:\\TASKBTN\\DONE.TXT", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0));
    ExitProcess(0);
}
