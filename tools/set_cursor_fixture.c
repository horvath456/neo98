/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * When USER sends WM_SETCURSOR (tools/test_set_cursor_host.py).
 *
 * Window W (I-beam class cursor) lies under the pointer, which the program
 * moves with mouse_event. For each step it writes what W, and the window V
 * (cross class cursor) where V is there, heard:
 *
 *   NAME=setcursor,mousemove,nchittest[,v.setcursor,v.mousemove,shape]
 *
 *   moves    five moves of one pixel inside W's client area
 *   same     three moves to the point the pointer is at already
 *   setpos   SetCursorPos one pixel further
 *   show     V shown under the still pointer (SW_SHOWNA): what V heard, and
 *            the cursor GetCursor answers then (1 the cross, 2 the I-beam)
 *   hide     V hidden again: what W heard, and the cursor
 *   elsewhere.show, elsewhere.hide
 *            a window away from the pointer shown and hidden: what W heard
 *   press    a left press and release: the messages of W's WM_SETCURSOR
 *   idle     half a second without input
 *
 * Every line goes into C:\SETCUR\RESULT.TXT and to COM1, the last
 * "MEASURE_DONE": the same program measures the real Windows under QEMU.
 */
#include <windows.h>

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
static void move(int x, int y)
{
    const int w = GetSystemMetrics(SM_CXSCREEN), h = GetSystemMetrics(SM_CYSCREEN);
    mouse_event(MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE, (x * 65536 + w / 2) / w, (y * 65536 + h / 2) / h, 0, 0);
}

struct counts
{
    int setcursor, mousemove, nchittest;
    char messages[100];
};
static struct counts w_counts, v_counts;
static HWND w, v, e;
static HCURSOR cross, beam;
static LRESULT CALLBACK procedure(HWND h, UINT message, WPARAM wp, LPARAM lp)
{
    struct counts *c = h == w ? &w_counts : h == v ? &v_counts : 0;
    if (c)
    {
        if (message == WM_SETCURSOR)
        {
            ++c->setcursor;
            if (lstrlenA(c->messages) < 80)
            {
                char one[12];
                wsprintfA(one, "%s%x", c->messages[0] ? "/" : "", HIWORD(lp));
                lstrcatA(c->messages, one);
            }
        }
        if (message == WM_MOUSEMOVE)
            ++c->mousemove;
        if (message == WM_NCHITTEST)
            ++c->nchittest;
    }
    return DefWindowProcA(h, message, wp, lp);
}
static void reset(void)
{
    ZeroMemory(&w_counts, sizeof w_counts);
    ZeroMemory(&v_counts, sizeof v_counts);
}
static int shape(void)
{
    const HCURSOR now = GetCursor();
    return now == cross ? 1 : now == beam ? 2 : 0;
}
static void report(const char *name, int with_v)
{
    char text[300];
    if (with_v)
        wsprintfA(text, "%s=%d,%d,%d,%d,%d,%d", name, w_counts.setcursor, w_counts.mousemove, w_counts.nchittest,
                  v_counts.setcursor, v_counts.mousemove, shape());
    else
        wsprintfA(text, "%s=%d,%d,%d", name, w_counts.setcursor, w_counts.mousemove, w_counts.nchittest);
    line(text);
}

void mainCRTStartup(void)
{
    WNDCLASSA c;
    char text[200];
    int i;
    CreateDirectoryA("C:\\SETCUR", 0);
    out = CreateFileA("C:\\SETCUR\\RESULT.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    serial = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    cross = LoadCursorA(0, IDC_CROSS);
    beam = LoadCursorA(0, IDC_IBEAM);
    ZeroMemory(&c, sizeof c);
    c.lpfnWndProc = procedure;
    c.hInstance = GetModuleHandleA(0);
    c.hCursor = beam;
    c.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    c.lpszClassName = "SetCursorW";
    RegisterClassA(&c);
    c.hCursor = cross;
    c.lpszClassName = "SetCursorV";
    RegisterClassA(&c);
    w = CreateWindowExA(0, "SetCursorW", "W", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 60, 60, 360, 260, 0, 0, c.hInstance,
                        0);
    v = CreateWindowExA(WS_EX_TOOLWINDOW, "SetCursorV", "V", WS_POPUP | WS_BORDER, 140, 140, 120, 90, w, 0,
                        c.hInstance, 0);
    e = CreateWindowExA(WS_EX_TOOLWINDOW, "SetCursorV", "E", WS_POPUP | WS_BORDER, 300, 240, 60, 40, w, 0,
                        c.hInstance, 0);
    SetForegroundWindow(w);
    pump(500);
    move(200, 180);
    pump(500);
    reset();
    for (i = 1; i <= 5; ++i)
    {
        move(200 + i, 180);
        pump(150);
    }
    report("moves", 0);
    reset();
    for (i = 0; i < 3; ++i)
    {
        move(205, 180);
        pump(150);
    }
    report("same", 0);
    reset();
    SetCursorPos(206, 180);
    pump(300);
    report("setpos", 0);
    reset();
    ShowWindow(v, SW_SHOWNA);
    pump(500);
    report("show", 1);
    reset();
    ShowWindow(v, SW_HIDE);
    pump(500);
    report("hide", 1);
    /* A window shown and hidden away from the pointer. */
    reset();
    ShowWindow(e, SW_SHOWNA);
    pump(500);
    report("elsewhere.show", 0);
    reset();
    ShowWindow(e, SW_HIDE);
    pump(500);
    report("elsewhere.hide", 0);
    reset();
    mouse_event(MOUSEEVENTF_LEFTDOWN, 0, 0, 0, 0);
    pump(200);
    mouse_event(MOUSEEVENTF_LEFTUP, 0, 0, 0, 0);
    pump(300);
    wsprintfA(text, "press=%d,%s", w_counts.setcursor, w_counts.messages[0] ? w_counts.messages : "none");
    line(text);
    reset();
    pump(500);
    report("idle", 0);
    line("done=1");
    if (serial != INVALID_HANDLE_VALUE)
    {
        DWORD n;
        WriteFile(serial, "MEASURE_DONE\r\n", 14, &n, 0);
    }
    CloseHandle(out);
    DestroyWindow(w);
    ExitProcess(0);
}
