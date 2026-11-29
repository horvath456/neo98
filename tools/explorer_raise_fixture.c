/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * A window behind another one comes to the front when it is activated
 * (tools/test_explorer_raise_host.py).
 *
 * Part one, owned windows: window A, two hidden pop-ups A owns, made after
 * it (they stand right above A), and window B made last, in front of them.
 * SetWindowPos(A, HWND_TOP) brings A to the front with its pop-ups:
 *
 *   owned.before=b_above_a,p2_above_a,p1_above_a
 *   owned.after=a_above_b,p2_above_a,p1_above_a
 *
 * Part two, Explorer: C:\RAISE\ONE opens explored (with the folder tree)
 * and C:\RAISE\TWO as a folder window, each on its own thread of Explorer.
 * TWO covers the lower right of ONE. The program clicks with mouse_event:
 * the caption of TWO, then a part of ONE, and after each click it writes
 * whether ONE stands above TWO, which of them is the foreground window and
 * which has the active caption (WM_NCACTIVATE is not visible from here;
 * GetForegroundWindow is), for ONE's caption, the empty part of its file
 * list, an item of the list and the empty part of the folder tree. Before
 * each click on the list it writes what DefView answers WM_MOUSEACTIVATE
 * with the pointer at that place.
 *
 *   click.NAME=above,foreground_one,foreground_two
 *   probe.NAME=answer
 *
 * Every line goes into C:\RAISE\RESULT.TXT and to COM1, the last
 * "MEASURE_DONE": the same program measures the real Windows under QEMU.
 * C:\RAISE\DONE.TXT marks the end.
 */
#include <windows.h>
#include <shellapi.h>

#define LVM_GETITEMCOUNT 0x1004
#define LVM_GETSELECTEDCOUNT 0x1032

void *memset(void *p, int c, unsigned n)
{
    unsigned char *q = p;
    while (n--)
        *q++ = (unsigned char)c;
    return p;
}

static HANDLE out = INVALID_HANDLE_VALUE, serial = INVALID_HANDLE_VALUE;
static void line(const char *text)
{
    DWORD n;
    char row[200];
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
    DWORD end = GetTickCount() + milliseconds;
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
/* Whether a stands in front of b among the top-level windows. */
static int above(HWND a, HWND b)
{
    HWND h;
    for (h = GetTopWindow(0); h; h = GetWindow(h, GW_HWNDNEXT))
    {
        if (h == a)
            return 1;
        if (h == b)
            return 0;
    }
    return -1;
}
static void mouse(int x, int y, DWORD buttons)
{
    const int w = GetSystemMetrics(SM_CXSCREEN), h = GetSystemMetrics(SM_CYSCREEN);
    mouse_event(MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE, (x * 65536 + w / 2) / w, (y * 65536 + h / 2) / h, 0, 0);
    pump(150);
    if (buttons)
    {
        mouse_event(buttons, 0, 0, 0, 0);
        pump(100);
        mouse_event(buttons << 1, 0, 0, 0, 0);
    }
}
static LRESULT CALLBACK procedure(HWND w, UINT message, WPARAM wp, LPARAM lp)
{
    return DefWindowProcA(w, message, wp, lp);
}
static void owned(void)
{
    WNDCLASSA c;
    HWND a, p1, p2, b;
    char text[160];
    ZeroMemory(&c, sizeof c);
    c.lpfnWndProc = procedure;
    c.hInstance = GetModuleHandleA(0);
    c.hCursor = LoadCursorA(0, IDC_ARROW);
    c.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    c.lpszClassName = "RaiseOwned";
    RegisterClassA(&c);
    a = CreateWindowExA(0, c.lpszClassName, "A", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 420, 300, 150, 100, 0, 0,
                        c.hInstance, 0);
    p1 = CreateWindowExA(WS_EX_TOOLWINDOW, c.lpszClassName, "P1", WS_POPUP, 0, 0, 10, 10, a, 0, c.hInstance, 0);
    p2 = CreateWindowExA(WS_EX_TOOLWINDOW, c.lpszClassName, "P2", WS_POPUP, 0, 0, 10, 10, a, 0, c.hInstance, 0);
    b = CreateWindowExA(0, c.lpszClassName, "B", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 440, 320, 150, 100, 0, 0,
                        c.hInstance, 0);
    pump(300);
    wsprintfA(text, "owned.before=%d,%d,%d", above(b, a), above(p2, a), above(p1, a));
    line(text);
    SetWindowPos(a, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
    pump(300);
    wsprintfA(text, "owned.after=%d,%d,%d", above(a, b), above(p2, a), above(p1, a));
    line(text);
    DestroyWindow(b);
    DestroyWindow(a);
    pump(200);
}

static HWND found;
static const char *wanted;
static BOOL CALLBACK child(HWND h, LPARAM lp)
{
    char name[64];
    (void)lp;
    GetClassNameA(h, name, sizeof name);
    if (!lstrcmpiA(name, wanted) && IsWindowVisible(h))
    {
        found = h;
        return FALSE;
    }
    return TRUE;
}
static HWND descendant(HWND parent, const char *klass)
{
    found = 0;
    wanted = klass;
    EnumChildWindows(parent, child, 0);
    return found;
}
static HWND wait_window(const char *klass)
{
    int i;
    for (i = 0; i < 150; ++i)
    {
        HWND h = FindWindowA(klass, 0);
        if (h && IsWindowVisible(h))
            return h;
        pump(200);
    }
    return 0;
}
static HWND one, two;
static void state(const char *name)
{
    char text[160];
    pump(1500);
    wsprintfA(text, "click.%s=%d,%d,%d", name, above(one, two), GetForegroundWindow() == one,
              GetForegroundWindow() == two);
    line(text);
}
static void back(void)
{
    RECT r;
    GetWindowRect(two, &r);
    mouse((r.left + r.right) / 2, r.top + GetSystemMetrics(SM_CYCAPTION) / 2 + 4, MOUSEEVENTF_LEFTDOWN);
    pump(1500);
}
static void probe(const char *name, HWND list, int x, int y)
{
    char text[160];
    LRESULT answer;
    SetCursorPos(x, y);
    pump(200);
    answer = SendMessageA(list, WM_MOUSEACTIVATE, (WPARAM)one, MAKELPARAM(HTCLIENT, WM_LBUTTONDOWN));
    wsprintfA(text, "probe.%s=%d", name, (int)answer);
    line(text);
}
static BOOL CALLBACK close_welcome(HWND w, LPARAM unused)
{
    char text[64];
    (void)unused;
    if (IsWindowVisible(w) && GetWindowTextA(w, text, sizeof text) >= 7 && text[0] == 'W' && text[1] == 'e' &&
        text[2] == 'l' && text[3] == 'c' && text[4] == 'o' && text[5] == 'm' && text[6] == 'e')
        PostMessageA(w, WM_CLOSE, 0, 0);
    return TRUE;
}

static void explorer(void)
{
    RECT r, l, t;
    HWND list, tree;
    char text[160];
    int x, y, i;
    /* The Welcome box of the first start, which Windows 95 shows in the
       middle of the screen, would take the clicks. */
    for (i = 0; i < 6; ++i)
    {
        EnumWindows(close_welcome, 0);
        pump(500);
    }
    CreateDirectoryA("C:\\RAISE\\ONE", 0);
    CreateDirectoryA("C:\\RAISE\\TWO", 0);
    CloseHandle(CreateFileA("C:\\RAISE\\ONE\\FIRST.TXT", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0));
    CloseHandle(CreateFileA("C:\\RAISE\\ONE\\SECOND.TXT", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0));
    ShellExecuteA(0, "explore", "C:\\RAISE\\ONE", 0, 0, SW_SHOWNORMAL);
    one = wait_window("ExploreWClass");
    ShellExecuteA(0, "open", "C:\\RAISE\\TWO", 0, 0, SW_SHOWNORMAL);
    two = wait_window("CabinetWClass");
    wsprintfA(text, "windows=%d,%d,%d", one != 0, two != 0,
              one && two && GetWindowThreadProcessId(one, 0) != GetWindowThreadProcessId(two, 0));
    line(text);
    if (!one || !two)
        return;
    MoveWindow(one, 0, 0, 440, 340, TRUE);
    MoveWindow(two, 220, 190, 400, 280, TRUE);
    pump(2500);
    list = descendant(one, "SysListView32");
    tree = descendant(one, "SysTreeView32");
    GetWindowRect(list, &l);
    GetWindowRect(tree, &t);
    wsprintfA(text, "parts=%d,%d,%d", list != 0, tree != 0, (int)SendMessageA(list, LVM_GETITEMCOUNT, 0, 0));
    line(text);
    back();
    state("start");
    /* The caption of ONE. */
    GetWindowRect(one, &r);
    mouse(r.left + 80, r.top + GetSystemMetrics(SM_CYCAPTION) / 2 + 4, MOUSEEVENTF_LEFTDOWN);
    state("caption");
    back();
    /* The empty part of the list, right of the items, above TWO. */
    x = l.right - 20;
    y = l.top + 90 < 180 ? l.top + 90 : 180;
    probe("empty", list, x, y);
    back();
    mouse(x, y, MOUSEEVENTF_LEFTDOWN);
    state("empty");
    back();
    /* The first item (large icons: its icon). */
    probe("item", list, l.left + 37, l.top + 20);
    back();
    mouse(l.left + 37, l.top + 20, MOUSEEVENTF_LEFTDOWN);
    wsprintfA(text, "selected=%d", (int)SendMessageA(list, LVM_GETSELECTEDCOUNT, 0, 0));
    state("item");
    line(text);
    back();
    /* The empty part of the folder tree, near its bottom. */
    mouse(t.left + 100 < t.right - 10 ? t.left + 100 : t.right - 10, t.bottom - 12, MOUSEEVENTF_LEFTDOWN);
    state("tree");
    PostMessageA(one, WM_CLOSE, 0, 0);
    PostMessageA(two, WM_CLOSE, 0, 0);
    pump(2000);
}

void mainCRTStartup(void)
{
    CreateDirectoryA("C:\\RAISE", 0);
    out = CreateFileA("C:\\RAISE\\RESULT.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    serial = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    owned();
    explorer();
    line("done=1");
    if (serial != INVALID_HANDLE_VALUE)
    {
        DWORD n;
        WriteFile(serial, "MEASURE_DONE\r\n", 14, &n, 0);
    }
    CloseHandle(out);
    /* The end, for a host that waits for it. */
    CloseHandle(CreateFileA("C:\\RAISE\\DONE.TXT", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0));
    ExitProcess(0);
}
