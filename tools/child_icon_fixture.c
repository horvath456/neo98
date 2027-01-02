/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Which child windows have an icon in their caption (tools/test_child_icon_host.py).

   CHLDICON.EXE makes MDI children and other child windows of classes with and
   without an icon. One line for each, to C:\CHLDICON.TXT and to COM1:

     NAME hit HIT icon POINTS extended STYLE small ICON large ICON

   HIT is WM_NCHITTEST where the icon would be, POINTS the number of points
   there that differ from the caption beside it: 0 is no icon. */
#include <windows.h>
#include <stdarg.h>

void *memset(void *p, int c, unsigned n)
{
    unsigned char *q = p;
    while (n--)
        *q++ = (unsigned char)c;
    return p;
}

static HANDLE out = INVALID_HANDLE_VALUE, com = INVALID_HANDLE_VALUE;
static void say(const char *format, ...)
{
    char text[300];
    DWORD n;
    va_list list;
    va_start(list, format);
    wvsprintfA(text, format, list);
    va_end(list);
    lstrcatA(text, "\r\n");
    WriteFile(out, text, lstrlenA(text), &n, 0);
    if (com != INVALID_HANDLE_VALUE)
        WriteFile(com, text, lstrlenA(text), &n, 0);
}
static HWND frame, client;
static LRESULT CALLBACK FrameProc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_CREATE)
    {
        CLIENTCREATESTRUCT c = {0, 100};
        client = CreateWindowA("MDICLIENT", "", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN, 0, 0, 0, 0, h, 0, 0, &c);
    }
    return DefFrameProcA(h, client, m, w, l);
}
static void pump(DWORD ms)
{
    MSG m;
    const DWORD until = GetTickCount() + ms;
    while ((long)(until - GetTickCount()) > 0)
    {
        MsgWaitForMultipleObjects(0, 0, FALSE, 50, QS_ALLINPUT);
        while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&m);
            DispatchMessageA(&m);
        }
    }
}
static void look(const char *name, HWND h)
{
    const int side = GetSystemMetrics(SM_CXFIXEDFRAME), edge = IsIconic(h) || !(GetWindowLongA(h, GWL_STYLE) & WS_THICKFRAME) ? side : GetSystemMetrics(SM_CXSIZEFRAME);
    RECT r;
    HDC dc;
    int x, y, points = 0;
    if (!h)
    {
        say("%s none", name);
        return;
    }
    pump(400);
    GetWindowRect(h, &r);
    dc = GetDC(0);
    for (y = 2; y < 16; ++y)
    {
        /* The caption is one colour or runs from left to right: the row above
           the icon is the caption alone. */
        for (x = 2; x < 17; ++x)
            points += GetPixel(dc, r.left + edge + x, r.top + edge + y) != GetPixel(dc, r.left + edge + x, r.top + edge);
    }
    ReleaseDC(0, dc);
    say("%s hit %d icon %s extended %lx small %s large %s", name,
        (int)SendMessageA(h, WM_NCHITTEST, 0, MAKELPARAM(r.left + edge + 8, r.top + edge + 8)),
        points > 20 ? "yes" : "no", GetWindowLongA(h, GWL_EXSTYLE) & 0xc1,
        SendMessageA(h, WM_GETICON, ICON_SMALL, 0) ? "yes" : "no", SendMessageA(h, WM_GETICON, ICON_BIG, 0) ? "yes" : "no");
#ifdef EXPLORE
    say("points %d class icon %lx small %lx", points, GetClassLongA(h, GCL_HICON), GetClassLongA(h, GCL_HICONSM));
#endif
}
static HWND mdi(const char *class_name, DWORD extended)
{
    MDICREATESTRUCTA c;
    if (extended)
        return CreateWindowExA(WS_EX_MDICHILD | extended, class_name, "", WS_CHILD | WS_VISIBLE | WS_OVERLAPPEDWINDOW,
                               10, 10, 200, 100, client, 0, GetModuleHandleA(0), 0);
    memset(&c, 0, sizeof c);
    c.szClass = class_name, c.szTitle = "", c.hOwner = GetModuleHandleA(0);
    c.x = 10, c.y = 10, c.cx = 200, c.cy = 100, c.style = 0;
    return (HWND)SendMessageA(client, WM_MDICREATE, 0, (LPARAM)&c);
}
static HWND styled(const char *class_name, DWORD extended, DWORD style)
{
    HWND h = CreateWindowExA(extended, class_name, "", WS_VISIBLE | WS_CLIPSIBLINGS | style, 10, 10, 200, 100,
                             style & WS_CHILD ? client : frame, style & WS_CHILD ? (HMENU)500 : 0, GetModuleHandleA(0), 0);
    SetWindowPos(h, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
    return h;
}
static HWND plain(const char *class_name, DWORD extended)
{
    return styled(class_name, extended, WS_CHILD | WS_OVERLAPPEDWINDOW);
}
/* A dialog box of USER's own class, from a template in memory. */
static BOOL CALLBACK DialogProc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    return FALSE;
}
static HWND dialog(DWORD style)
{
    static DWORD box[8];
    DLGTEMPLATE *t = (DLGTEMPLATE *)box;
    HWND h;
    memset(box, 0, sizeof box);
    t->style = WS_VISIBLE | WS_CLIPSIBLINGS | WS_CAPTION | WS_SYSMENU | style;
    t->x = 5, t->y = 5, t->cx = 90, t->cy = 40;
    h = CreateDialogIndirectParamA(GetModuleHandleA(0), t, style & WS_CHILD ? client : frame, DialogProc, 0);
    SetWindowPos(h, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
    return h;
}

void mainCRTStartup(void)
{
    WNDCLASSA c;
    HWND h;
    const HINSTANCE me = GetModuleHandleA(0);
    out = CreateFileA("C:\\CHLDICON.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    com = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    memset(&c, 0, sizeof c);
    c.hInstance = me;
    c.hCursor = LoadCursorA(0, IDC_ARROW);
    c.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    c.lpfnWndProc = FrameProc, c.lpszClassName = "IconFrame", RegisterClassA(&c);
    c.lpfnWndProc = DefMDIChildProcA, c.lpszClassName = "MdiWithout", RegisterClassA(&c);
    c.lpfnWndProc = DefWindowProcA, c.lpszClassName = "Without", RegisterClassA(&c);
    c.hIcon = LoadIconA(0, IDI_EXCLAMATION);
    c.lpfnWndProc = DefMDIChildProcA, c.lpszClassName = "MdiWith", RegisterClassA(&c);
    c.lpfnWndProc = DefWindowProcA, c.lpszClassName = "With", RegisterClassA(&c);
    c.hIcon = LoadIconA(0, IDI_APPLICATION);
    c.lpfnWndProc = DefMDIChildProcA, c.lpszClassName = "MdiDefault", RegisterClassA(&c);
    c.lpfnWndProc = DefWindowProcA, c.lpszClassName = "Default", RegisterClassA(&c);
    c.hIcon = LoadIconA(0, IDI_WINLOGO);
    c.lpszClassName = "Logo", RegisterClassA(&c);
    frame = CreateWindowExA(WS_EX_TOPMOST, "IconFrame", "", WS_OVERLAPPEDWINDOW | WS_VISIBLE | WS_CLIPCHILDREN, 0, 0, 500,
                            400, 0, 0, me, 0);
    look("frame without", frame);
    look("mdi with", mdi("MdiWith", 0));
    look("mdi without", h = mdi("MdiWithout", 0));
    ShowWindow(h, SW_MINIMIZE);
    look("mdi without, minimized", h);
    ShowWindow(h, SW_RESTORE);
    SendMessageA(h, WM_SETICON, ICON_SMALL, (LPARAM)LoadIconA(0, IDI_HAND));
    look("mdi without, given one", h);
    SendMessageA(h, WM_SETICON, ICON_SMALL, 0);
    look("mdi without, taken away", h);
    look("mdi the program icon", mdi("MdiDefault", 0));
    look("mdi without, dialog frame", mdi("MdiWithout", WS_EX_DLGMODALFRAME));
    look("mdi without, tool window", mdi("MdiWithout", WS_EX_TOOLWINDOW));
    look("child with", plain("With", 0));
    look("child without", h = plain("Without", 0));
    ShowWindow(h, SW_MINIMIZE);
    look("child without, minimized", h);
    look("child the program icon", plain("Default", 0));
    look("child with, dialog frame", plain("With", WS_EX_DLGMODALFRAME));
    look("child without, dialog frame", plain("Without", WS_EX_DLGMODALFRAME));
    look("child the program icon, dialog frame", plain("Default", WS_EX_DLGMODALFRAME));
    look("child the logo", plain("Logo", 0));
    look("child the logo, dialog frame", h = plain("Logo", WS_EX_DLGMODALFRAME));
    SendMessageA(h, WM_SETICON, ICON_BIG, (LPARAM)LoadIconA(0, IDI_HAND));
    look("child the logo, dialog frame, given a large one", h);
    SendMessageA(h, WM_SETICON, ICON_BIG, (LPARAM)LoadIconA(0, IDI_WINLOGO));
    look("child the logo, dialog frame, given the large logo", h);
    SendMessageA(h, WM_SETICON, ICON_SMALL, (LPARAM)LoadIconA(0, IDI_WINLOGO));
    look("child the logo, dialog frame, given the small logo", h);
    h = plain("With", WS_EX_DLGMODALFRAME);
    SendMessageA(h, WM_SETICON, ICON_SMALL, (LPARAM)LoadIconA(0, IDI_WINLOGO));
    look("child with, dialog frame, given the small logo", h);
    h = plain("Without", WS_EX_DLGMODALFRAME);
    SendMessageA(h, WM_SETICON, ICON_SMALL, (LPARAM)LoadIconA(0, IDI_APPLICATION));
    look("child without, dialog frame, given the small program icon", h);
    h = plain("Without", WS_EX_DLGMODALFRAME);
    SendMessageA(h, WM_SETICON, ICON_BIG, (LPARAM)LoadIconA(0, IDI_APPLICATION));
    look("child without, dialog frame, given the large program icon", h);
    look("child without, no sizing border", styled("Without", 0, WS_CHILD | WS_CAPTION | WS_SYSMENU));
    look("child without, minimize box", styled("Without", 0, WS_CHILD | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX));
    look("dialog inside", dialog(WS_CHILD));
    look("dialog inside, modal frame", dialog(WS_CHILD | DS_MODALFRAME));
    look("popup without, no sizing border", styled("Without", 0, WS_POPUP | WS_CAPTION | WS_SYSMENU));
    look("popup without, dialog frame", styled("Without", WS_EX_DLGMODALFRAME, WS_POPUP | WS_CAPTION | WS_SYSMENU));
    look("popup with, dialog frame", styled("With", WS_EX_DLGMODALFRAME, WS_POPUP | WS_CAPTION | WS_SYSMENU));
    look("dialog", dialog(WS_POPUP));
    look("dialog, modal frame", dialog(WS_POPUP | DS_MODALFRAME));
    DestroyWindow(frame);
    say("done");
    if (com != INVALID_HANDLE_VALUE)
        say("MEASURE_DONE");
    CloseHandle(out);
    ExitProcess(0);
}
