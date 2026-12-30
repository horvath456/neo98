/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The update region of a window that gets smaller while it is invalid
 * (tools/test_shrink_update_host.py). The window procedure answers WM_PAINT
 * with ValidateRect alone, as RollerCoaster Tycoon does, which draws with
 * DirectDraw. Each line: the update rectangle after the step (GetUpdateRect
 * and its answer) and how many of the next eight messages were WM_PAINT.
 *
 * C:\SHRINK.TXT and COM1 get the lines, the last on COM1 "MEASURE_DONE":
 * the same program measures the real Windows under QEMU.
 */
#include <windows.h>

static HANDLE out = INVALID_HANDLE_VALUE, serial = INVALID_HANDLE_VALUE;
static void line(const char *text)
{
    DWORD n;
    char row[300];
    lstrcpynA(row, text, sizeof row - 2);
    lstrcatA(row, "\r\n");
    if (out != INVALID_HANDLE_VALUE)
        WriteFile(out, row, lstrlenA(row), &n, 0);
    if (serial != INVALID_HANDLE_VALUE)
        WriteFile(serial, row, lstrlenA(row), &n, 0);
}

static LRESULT CALLBACK procedure(HWND w, UINT message, WPARAM a, LPARAM b)
{
    if (message == WM_PAINT)
    {
        ValidateRect(w, 0);
        return 0;
    }
    if (message == WM_ERASEBKGND)
        return 1;
    return DefWindowProcA(w, message, a, b);
}

/* The paints among the next eight messages, fewer when the queue is empty. */
static int paints(void)
{
    MSG m;
    int i, count = 0;
    for (i = 0; i < 8 && PeekMessageA(&m, 0, 0, 0, PM_REMOVE); ++i)
    {
        count += m.message == WM_PAINT;
        DispatchMessageA(&m);
    }
    return count;
}

static void report(const char *name, HWND w)
{
    char text[200];
    RECT r = {-1, -1, -1, -1};
    BOOL invalid = GetUpdateRect(w, &r, FALSE);
    int count = paints();
    wsprintfA(text, "%s invalid=%d %d,%d,%d,%d paints=%d", name, invalid, (int)r.left, (int)r.top, (int)r.right,
              (int)r.bottom, count);
    line(text);
}

static void steps(const char *kind, UINT class_style, DWORD style)
{
    WNDCLASSA c = {0};
    RECT side = {250, 0, 300, 100};
    char name[64];
    HWND w;
    c.style = class_style;
    c.lpfnWndProc = procedure;
    c.hInstance = GetModuleHandleA(0);
    c.lpszClassName = kind;
    RegisterClassA(&c);
    w = CreateWindowExA(0, kind, "", style | WS_POPUP | WS_VISIBLE, 40, 40, 400, 300, 0, 0, c.hInstance, 0);
    while (paints())
        ;
    InvalidateRect(w, 0, FALSE);
    SetWindowPos(w, 0, 0, 0, 200, 150, SWP_NOMOVE | SWP_NOZORDER);
    wsprintfA(name, "%s.whole", kind);
    report(name, w);
    MoveWindow(w, 40, 40, 400, 300, TRUE);
    while (paints())
        ;
    /* What is invalid lies beyond the new edge. */
    InvalidateRect(w, &side, FALSE);
    MoveWindow(w, 40, 40, 200, 150, FALSE);
    wsprintfA(name, "%s.side", kind);
    report(name, w);
    /* Smaller and larger again: the part that comes back is invalid. */
    MoveWindow(w, 40, 40, 400, 300, TRUE);
    while (paints())
        ;
    InvalidateRect(w, 0, FALSE);
    MoveWindow(w, 40, 40, 200, 150, TRUE);
    MoveWindow(w, 40, 40, 400, 300, TRUE);
    wsprintfA(name, "%s.back", kind);
    report(name, w);
    DestroyWindow(w);
}

void mainCRTStartup(void)
{
    out = CreateFileA("C:\\SHRINK.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    serial = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    steps("keeps", 0, 0);
    steps("redraws", CS_HREDRAW | CS_VREDRAW, 0);
    line("MEASURE_DONE");
    ExitProcess(0);
}
