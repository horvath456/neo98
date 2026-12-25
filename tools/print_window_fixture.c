/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 Andreas Horvath
 *
 * WM_PRINT and WM_PRINTCLIENT (tools/test_print_window_host.py).
 *
 * A frame with one control of each class of USER and a window of a class of
 * its own. The frame is printed into a bitmap with WM_PRINT and compared with
 * the screen, part by part. Then the messages and the origin the two windows
 * see for some of the flags. Every line goes into C:\PRINTWND.TXT.
 */
#include <windows.h>

#define F_CHECKVISIBLE 1
#define F_NONCLIENT 2
#define F_CLIENT 4
#define F_ERASE 8
#define F_CHILDREN 16
#define F_OWNED 32
#define WIDE 420
#define HIGH 300
#define KINDS 10

static HANDLE out;
static HWND frame, child, owned, controls[KINDS];
static HDC memory;
static int logging;
static DWORD *printed, *shown;

static const struct
{
    const char *type, *text;
    DWORD style, extended;
    int x, y, width, height;
} kind[KINDS] = {
    {"BUTTON", "Push", BS_PUSHBUTTON, 0, 10, 10, 80, 24},
    {"BUTTON", "Check", BS_AUTOCHECKBOX, 0, 100, 10, 80, 20},
    {"BUTTON", "Group", BS_GROUPBOX, 0, 190, 5, 90, 50},
    {"STATIC", "Label", SS_LEFT, 0, 10, 45, 80, 16},
    {"STATIC", "", SS_ETCHEDFRAME, 0, 100, 40, 80, 16},
    {"EDIT", "Text", ES_LEFT, WS_EX_CLIENTEDGE, 10, 70, 120, 22},
    {"EDIT", "One\r\nTwo", ES_MULTILINE | WS_VSCROLL | WS_BORDER, 0, 140, 70, 120, 50},
    {"LISTBOX", "", LBS_NOINTEGRALHEIGHT, WS_EX_CLIENTEDGE, 10, 130, 120, 60},
    {"COMBOBOX", "", CBS_DROPDOWNLIST, 0, 140, 130, 120, 100},
    {"SCROLLBAR", "", SBS_HORZ, 0, 10, 200, 250, 16},
};

static void put(const char *format, ...)
{
    char line[256];
    DWORD n;
    va_list list;
    va_start(list, format);
    wvsprintfA(line, format, list);
    va_end(list);
    WriteFile(out, line, lstrlenA(line), &n, 0);
    WriteFile(out, "\r\n", 2, &n, 0);
}
static void draw(HDC dc)
{
    RECT box = {4, 4, 60, 30};
    HBRUSH red = CreateSolidBrush(RGB(255, 0, 0));
    FillRect(dc, &box, red);
    DeleteObject(red);
}
static LRESULT CALLBACK proc(HWND window, UINT message, WPARAM wp, LPARAM lp)
{
    if (logging && (message == WM_ERASEBKGND || message == 0x317 || message == 0x318 || message == WM_NCPAINT ||
                    message == WM_PAINT))
    {
        POINT origin = {0, 0};
        RECT clip = {0, 0, 0, 0};
        if (message != WM_NCPAINT && message != WM_PAINT)
        {
            GetWindowOrgEx((HDC)wp, &origin);
            GetClipBox((HDC)wp, &clip);
        }
        put(" %s %s dc=%d flags=%d origin=%d,%d clip=%d,%d,%d,%d",
            window == frame ? "frame" : window == child ? "child" : "owned",
            message == WM_ERASEBKGND ? "erase" : message == 0x317 ? "print" : message == 0x318 ? "client" : "other",
            (HDC)wp == memory, (int)lp, origin.x, origin.y, clip.left, clip.top, clip.right, clip.bottom);
    }
    if (message == WM_PAINT)
    {
        PAINTSTRUCT paint;
        draw(BeginPaint(window, &paint));
        EndPaint(window, &paint);
        return 0;
    }
    if (message == 0x318)
    {
        draw((HDC)wp);
        return 0;
    }
    return DefWindowProcA(window, message, wp, lp);
}
static void pump(DWORD time)
{
    const DWORD start = GetTickCount();
    MSG message;
    while (GetTickCount() - start < time)
    {
        while (PeekMessageA(&message, 0, 0, 0, PM_REMOVE))
            DispatchMessageA(&message);
        Sleep(10);
    }
}
static int differ(int left, int top, int right, int bottom)
{
    int x, y, n = 0;
    for (y = top; y < bottom; ++y)
        for (x = left; x < right; ++x)
            n += ((printed[y * WIDE + x] ^ shown[y * WIDE + x]) & 0xffffff) != 0;
    return n;
}
static int differ_window(HWND window)
{
    RECT all, part;
    GetWindowRect(frame, &all);
    GetWindowRect(window, &part);
    return differ(part.left - all.left, part.top - all.top, part.right - all.left, part.bottom - all.top);
}
static HBITMAP sheet(HDC dc, DWORD **bits)
{
    BITMAPINFO info;
    info.bmiHeader.biSize = sizeof info.bmiHeader;
    info.bmiHeader.biWidth = WIDE;
    info.bmiHeader.biHeight = -HIGH;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    info.bmiHeader.biSizeImage = info.bmiHeader.biXPelsPerMeter = info.bmiHeader.biYPelsPerMeter = 0;
    info.bmiHeader.biClrUsed = info.bmiHeader.biClrImportant = 0;
    return CreateDIBSection(dc, &info, DIB_RGB_COLORS, (void **)bits, 0, 0);
}
static void print(const char *name, HWND window, LPARAM flags)
{
    POINT origin;
    LRESULT answer;
    put("%s", name);
    logging = 1;
    answer = SendMessageA(window, 0x317, (WPARAM)memory, flags);
    logging = 0;
    GetWindowOrgEx(memory, &origin);
    put(" answer=%d origin=%d,%d", (int)answer, origin.x, origin.y);
}
void mainCRTStartup(void)
{
    WNDCLASSA c;
    HDC window_dc, copy;
    HGDIOBJ old;
    HWND list;
    int i;
    out = CreateFileA("C:\\PRINTWND.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    c.style = 0;
    c.lpfnWndProc = proc;
    c.cbClsExtra = c.cbWndExtra = 0;
    c.hInstance = GetModuleHandleA(0);
    c.hIcon = 0;
    c.hCursor = 0;
    c.hbrBackground = (HBRUSH)(COLOR_3DFACE + 1);
    c.lpszMenuName = 0;
    c.lpszClassName = "PrintWnd";
    RegisterClassA(&c);
    frame = CreateWindowExA(0, "PrintWnd", "Print", WS_OVERLAPPEDWINDOW, 20, 20, WIDE, HIGH, 0, 0,
                            c.hInstance, 0);
    for (i = 0; i < KINDS; ++i)
        controls[i] = CreateWindowExA(kind[i].extended, kind[i].type, kind[i].text, WS_CHILD | WS_VISIBLE | kind[i].style,
                                      kind[i].x, kind[i].y + 40, kind[i].width, kind[i].height, frame, 0, c.hInstance, 0);
    child = CreateWindowExA(WS_EX_CLIENTEDGE, "PrintWnd", "", WS_CHILD | WS_VISIBLE, 300, 60, 90, 60, frame, 0,
                            c.hInstance, 0);
    list = controls[7];
    SendMessageA(list, LB_ADDSTRING, 0, (LPARAM) "Alpha");
    SendMessageA(list, LB_ADDSTRING, 0, (LPARAM) "Beta");
    SendMessageA(controls[8], CB_ADDSTRING, 0, (LPARAM) "Choice");
    SendMessageA(controls[8], CB_SETCURSEL, 0, 0);
    ShowWindow(frame, SW_SHOWNORMAL);
    UpdateWindow(frame);
    pump(500);
    window_dc = GetWindowDC(frame);
    memory = CreateCompatibleDC(window_dc);
    copy = CreateCompatibleDC(window_dc);
    SelectObject(memory, sheet(window_dc, &printed));
    old = SelectObject(copy, sheet(window_dc, &shown));
    (void)old;
    BitBlt(copy, 0, 0, WIDE, HIGH, window_dc, 0, 0, SRCCOPY);
    ReleaseDC(frame, window_dc);
    i = (int)SendMessageA(frame, 0x317, (WPARAM)memory, F_NONCLIENT | F_CLIENT | F_ERASE | F_CHILDREN);
    GdiFlush();
    put("all=%d differ=%d", i, differ(0, 0, WIDE, HIGH));
    for (i = 0; i < KINDS; ++i)
        put("%s%d=%d", kind[i].type, i, differ_window(controls[i]));
    put("child=%d", differ_window(child));
    {
        /* Both pictures, for the one who has to find out why they differ. */
        DWORD n;
        HANDLE raw = CreateFileA("C:\\PRINTWND.RAW", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
        WriteFile(raw, printed, WIDE * HIGH * 4, &n, 0);
        WriteFile(raw, shown, WIDE * HIGH * 4, &n, 0);
        CloseHandle(raw);
    }

    print("frame only", frame, F_NONCLIENT);
    print("client", frame, F_CLIENT);
    print("client erase", child, F_CLIENT | F_ERASE);
    print("nonclient client", child, F_NONCLIENT | F_CLIENT);
    ShowWindow(child, SW_HIDE);
    print("hidden checked", child, F_CLIENT | F_CHECKVISIBLE);
    print("hidden", child, F_CLIENT);
    ShowWindow(child, SW_SHOWNA);
    print("children", frame, F_CLIENT | F_CHILDREN | F_CHECKVISIBLE);
    owned = CreateWindowExA(0, "PrintWnd", "", WS_POPUP | WS_VISIBLE, 60, 90, 80, 40, frame, 0, c.hInstance, 0);
    pump(100);
    print("owned", frame, F_CLIENT | F_OWNED);
    put("done");
    CloseHandle(out);
    ExitProcess(0);
}
