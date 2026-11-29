/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 Andreas Horvath
 *
 * Controls of USER subclassed to draw their own border
 * (tools/test_control_frame_host.py), the way tools/edit_frame_fixture.c
 * does it for an edit: a list box, a combo box, a push button, a static,
 * a scroll bar and an edit with a scroll bar, each with a frame
 * (WS_EX_CLIENTEDGE, WS_BORDER or WS_EX_STATICEDGE). The subclass hands
 * WM_NCPAINT on to the control's procedure and then frames the window in red,
 * two pixels wide, through GetWindowDC. After each of: the first paint; a
 * popup laid over the controls and taken away again; the parent redrawn with
 * RDW_FRAME and RDW_ALLCHILDREN; a change of the control's content; the
 * control given the focus, the program reads the screen at the control's
 * left and top edge and writes whether the pixels are red and how many
 * WM_NCPAINT the control got:
 *
 *   <control>.<step>=left,top,ncpaint
 *
 * C:\CTLFRM.TXT (and COM1, when it opens) gets the lines; the last on COM1
 * is MEASURE_DONE: the same program measures the real Windows under QEMU,
 * and when C:\FRMDIR.EXE is there it runs it afterwards and passes its lines
 * on (one start of Windows for both).
 */
#include <windows.h>

void *memset(void *p, int c, unsigned n)
{
    unsigned char *q = p;
    while (n--)
        *q++ = (unsigned char)c;
    return p;
}

static HANDLE out = INVALID_HANDLE_VALUE, com = INVALID_HANDLE_VALUE;
enum { Count = 7 };
static const struct
{
    const char *name, *klass, *text;
    DWORD style, ex;
    int x, y, w, h;
} kinds[Count] = {
    {"listbox", "LISTBOX", "", WS_CHILD | WS_VISIBLE | LBS_NOINTEGRALHEIGHT, WS_EX_CLIENTEDGE, 10, 10, 120, 50},
    {"combo", "COMBOBOX", "", WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST, WS_EX_CLIENTEDGE, 140, 10, 120, 100},
    {"button", "BUTTON", "Push", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON | WS_BORDER, 0, 10, 70, 80, 26},
    {"static", "STATIC", "Label", WS_CHILD | WS_VISIBLE | SS_LEFT, WS_EX_STATICEDGE, 100, 70, 80, 22},
    {"bordered", "STATIC", "Label", WS_CHILD | WS_VISIBLE | SS_LEFT | WS_BORDER, 0, 190, 70, 80, 22},
    {"scrollbar", "SCROLLBAR", "", WS_CHILD | WS_VISIBLE | SBS_HORZ | WS_BORDER, 0, 10, 110, 120, 20},
    {"memo", "EDIT", "one\r\ntwo\r\nthree\r\nfour\r\nfive", WS_CHILD | WS_VISIBLE | ES_MULTILINE | WS_VSCROLL,
     WS_EX_CLIENTEDGE, 140, 110, 120, 50},
};
static HWND controls[Count];
static WNDPROC old_procedure[Count];
static int frames[Count];

static void put(const char *text)
{
    DWORD n;
    WriteFile(out, text, lstrlenA(text), &n, 0);
    if (com != INVALID_HANDLE_VALUE)
    {
        WriteFile(com, text, lstrlenA(text), &n, 0);
        FlushFileBuffers(com);
    }
}
static void pump(int milliseconds)
{
    MSG m;
    int i;
    for (i = 0; i < milliseconds / 50; ++i)
    {
        while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&m);
            DispatchMessageA(&m);
        }
        Sleep(50);
    }
}
static int index_of(HWND w)
{
    int i;
    for (i = 0; i < Count; ++i)
        if (controls[i] == w)
            return i;
    return -1;
}
static LRESULT CALLBACK subclass(HWND w, UINT message, WPARAM wp, LPARAM lp)
{
    const int i = index_of(w);
    LRESULT result = CallWindowProcA(old_procedure[i < 0 ? 0 : i], w, message, wp, lp);
    if (message == WM_NCPAINT && i >= 0)
    {
        HDC dc = GetWindowDC(w);
        RECT r;
        HBRUSH red = CreateSolidBrush(RGB(255, 0, 0));
        ++frames[i];
        GetWindowRect(w, &r);
        OffsetRect(&r, -r.left, -r.top);
        FrameRect(dc, &r, red);
        InflateRect(&r, -1, -1);
        FrameRect(dc, &r, red);
        DeleteObject(red);
        ReleaseDC(w, dc);
    }
    return result;
}
/* Whether the border shows red: a pixel of the left edge, half way down,
   and one of the top edge, half way across, both on the outer line. */
static void look(const char *step)
{
    int i;
    for (i = 0; i < Count; ++i)
    {
        char text[100];
        RECT r;
        HDC screen = GetDC(0);
        COLORREF left, top;
        GetWindowRect(controls[i], &r);
        left = GetPixel(screen, r.left, (r.top + r.bottom) / 2);
        top = GetPixel(screen, (r.left + r.right) / 2, r.top);
        ReleaseDC(0, screen);
        wsprintfA(text, "%s.%s=%d,%d,%d\r\n", kinds[i].name, step, left == RGB(255, 0, 0), top == RGB(255, 0, 0),
                  frames[i]);
        put(text);
        frames[i] = 0;
    }
}

void mainCRTStartup(void)
{
    static WNDCLASSA klass;
    HWND parent, popup;
    DWORD n;
    int i;
    out = CreateFileA("C:\\CTLFRM.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    com = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    SetCursorPos(639, 479);
    klass.lpfnWndProc = DefWindowProcA;
    klass.hInstance = GetModuleHandleA(0);
    klass.lpszClassName = "ControlFrame";
    klass.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    klass.hCursor = LoadCursorA(0, IDC_ARROW);
    RegisterClassA(&klass);
    parent = CreateWindowExA(WS_EX_TOPMOST, "ControlFrame", "ControlFrame", WS_POPUP | WS_CAPTION | WS_VISIBLE |
                             WS_CLIPCHILDREN, 40, 40, 300, 200, 0, 0, klass.hInstance, 0);
    for (i = 0; i < Count; ++i)
    {
        controls[i] = CreateWindowExA(kinds[i].ex, kinds[i].klass, kinds[i].text, kinds[i].style, kinds[i].x,
                                      kinds[i].y, kinds[i].w, kinds[i].h, parent, (HMENU)(100 + i), klass.hInstance, 0);
        old_procedure[i] = (WNDPROC)SetWindowLongA(controls[i], GWL_WNDPROC, (LONG)subclass);
        SetWindowPos(controls[i], 0, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
    }
    SendMessageA(controls[0], LB_ADDSTRING, 0, (LPARAM)"One");
    SendMessageA(controls[1], CB_ADDSTRING, 0, (LPARAM)"One");
    SetForegroundWindow(parent);
    pump(2500);
    look("first");
    /* A popup over the controls, and away again. */
    popup = CreateWindowExA(WS_EX_TOPMOST, "ControlFrame", "", WS_POPUP | WS_BORDER | WS_VISIBLE, 40, 60, 300, 200, 0,
                            0, klass.hInstance, 0);
    pump(800);
    DestroyWindow(popup);
    pump(1500);
    look("uncovered");
    RedrawWindow(parent, 0, 0, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN | RDW_UPDATENOW);
    pump(1500);
    look("redrawn");
    /* The content: a new item, a selection, new text, a scroll position. */
    SendMessageA(controls[0], LB_ADDSTRING, 0, (LPARAM)"Two");
    SendMessageA(controls[1], CB_SETCURSEL, 0, 0);
    SetWindowTextA(controls[2], "Pushed");
    SetWindowTextA(controls[3], "Other");
    SetWindowTextA(controls[4], "Other");
    SetScrollPos(controls[5], SB_CTL, 50, TRUE);
    SendMessageA(controls[6], EM_LINESCROLL, 0, 2);
    pump(1500);
    look("content");
    for (i = 0; i < Count; ++i)
    {
        SetFocus(controls[i]);
        pump(200);
    }
    SetFocus(parent);
    pump(1000);
    look("focus");
    put("done=1\r\n");
    DestroyWindow(parent);
    /* Under QEMU one start measures tools/frame_direct_fixture.c as well:
       it runs after this program, and its lines follow these on COM1. */
    if (com != INVALID_HANDLE_VALUE && GetFileAttributesA("C:\\FRMDIR.EXE") != INVALID_FILE_ATTRIBUTES)
    {
        STARTUPINFOA si;
        PROCESS_INFORMATION pi;
        memset(&si, 0, sizeof si);
        si.cb = sizeof si;
        if (CreateProcessA("C:\\FRMDIR.EXE", 0, 0, 0, FALSE, 0, 0, 0, &si, &pi))
        {
            static char lines[32768];
            HANDLE in;
            WaitForSingleObject(pi.hProcess, 180000);
            in = CreateFileA("C:\\FRMDIR.TXT", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, 0, OPEN_EXISTING, 0, 0);
            if (in != INVALID_HANDLE_VALUE && ReadFile(in, lines, sizeof lines, &n, 0))
                WriteFile(com, lines, n, &n, 0);
        }
    }
    if (com != INVALID_HANDLE_VALUE)
        WriteFile(com, "MEASURE_DONE\r\n", 14, &n, 0);
    CloseHandle(out);
    ExitProcess(0);
}
