/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The extended styles USER gives a dialog and a window, by the version
 * the module of their instance expects (tools/test_dialog_edge_host.py).
 *
 * The same dialogs (from templates in memory) and windows are made twice:
 * with the program's own instance (a module for 4.0) and with the instance
 * of DLGOLD.DLL, a library that expects Windows 3.10. Each line is the
 * extended style after the creation (GWL_EXSTYLE), and for the windows the
 * dwExStyle a WH_CBT hook sees.
 *
 *   N.box=     a pop-up dialog with a caption, DS_MODALFRAME and
 *              DS_CONTEXTHELP, without a system menu (a box of TAPI)
 *   N.boxmenu= the same with a system menu
 *   N.main=    an overlapped dialog with a caption, a system menu and a
 *              minimize box (a program's main window), then the same after
 *              SetWindowLong(GWL_EXSTYLE, old | WS_EX_APPWINDOW)
 *   N.KIND=    windows of CreateWindowEx: overlapped, overlapped with
 *              WS_EX_STATICEDGE, pop-ups with a caption (with and without
 *              WS_EX_STATICEDGE), a dialog frame, a border, no style
 *   reset=     GWL_EXSTYLE set to 0 on an overlapped window of each module
 *   N.restyle.KIND=BEFORE,AFTER,changing=E,changed=E
 *              a window made with one style and given another by
 *              SetWindowLong(GWL_STYLE): the extended style before and
 *              after, and what GetWindowLong(GWL_EXSTYLE) answered while
 *              WM_STYLECHANGING and WM_STYLECHANGED were sent (- when not)
 *
 * Every line goes into C:\DLGEDGE\RESULT.TXT and to COM1, the last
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
static char line[512];
static void put(const char *s)
{
    DWORD n;
    if (out != INVALID_HANDLE_VALUE)
        WriteFile(out, s, lstrlenA(s), &n, 0);
    if (serial != INVALID_HANDLE_VALUE)
        WriteFile(serial, s, lstrlenA(s), &n, 0);
}
static void addf(const char *format, ...)
{
    char piece[256];
    va_list list;
    va_start(list, format);
    wvsprintfA(piece, format, list);
    va_end(list);
    if (lstrlenA(line) + lstrlenA(piece) < (int)sizeof line - 3)
        lstrcatA(line, piece);
}
static void flush(void)
{
    lstrcatA(line, "\r\n");
    put(line);
    line[0] = 0;
}

static DWORD hooked_ex;
static int hooked;
static LRESULT CALLBACK hook(int code, WPARAM wp, LPARAM lp)
{
    if (code == HCBT_CREATEWND && !hooked)
    {
        hooked_ex = ((CBT_CREATEWNDA *)lp)->lpcs->dwExStyle;
        hooked = 1;
    }
    return CallNextHookEx(0, code, wp, lp);
}
static BOOL CALLBACK dialog_procedure(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    (void)h, (void)m, (void)wp, (void)lp;
    return FALSE;
}
static DWORD changing_ex, changed_ex;
static int changing_seen, changed_seen;
static LRESULT CALLBACK procedure(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_STYLECHANGING && w == (WPARAM)GWL_STYLE)
        changing_ex = (DWORD)GetWindowLongA(h, GWL_EXSTYLE), changing_seen = 1;
    if (m == WM_STYLECHANGED && w == (WPARAM)GWL_STYLE)
        changed_ex = (DWORD)GetWindowLongA(h, GWL_EXSTYLE), changed_seen = 1;
    return DefWindowProcA(h, m, w, l);
}

static WORD templ[64];
static LPCDLGTEMPLATEA dialog_template(DWORD style)
{
    WORD *p = templ;
    memset(templ, 0, sizeof templ);
    *(DWORD *)p = style;
    p += 2;
    *(DWORD *)p = 0;
    p += 2;
    *p++ = 0; /* no controls */
    *p++ = 10;
    *p++ = 10;
    *p++ = 100;
    *p++ = 60;
    *p++ = 0; /* menu */
    *p++ = 0; /* class */
    *p++ = 'D';
    *p++ = 0;
    if (style & DS_SETFONT)
    {
        *p++ = 8;
        *p++ = 'M', *p++ = 'S', *p++ = ' ', *p++ = 'S', *p++ = 'a', *p++ = 'n', *p++ = 's', *p++ = ' ';
        *p++ = 'S', *p++ = 'e', *p++ = 'r', *p++ = 'i', *p++ = 'f', *p++ = 0;
    }
    return (LPCDLGTEMPLATEA)templ;
}

static void dialog(const char *name, const char *what, HINSTANCE module, DWORD style, int appwindow)
{
    HWND d = CreateDialogIndirectParamA(module, dialog_template(style), 0, dialog_procedure, 0);
    addf("%s.%s=", name, what);
    if (!d)
    {
        addf("failed,%lu", GetLastError());
        flush();
        return;
    }
    addf("%08lx", (unsigned long)GetWindowLongA(d, GWL_EXSTYLE));
    if (appwindow)
    {
        SetWindowLongA(d, GWL_EXSTYLE, GetWindowLongA(d, GWL_EXSTYLE) | WS_EX_APPWINDOW);
        addf(",app=%08lx", (unsigned long)GetWindowLongA(d, GWL_EXSTYLE));
    }
    flush();
    DestroyWindow(d);
}

static void window(const char *name, const char *what, HINSTANCE module, DWORD ex, DWORD style)
{
    HWND h;
    hooked = 0;
    hooked_ex = 0;
    h = CreateWindowExA(ex, "DlgEdge", "w", style, 10, 10, 200, 100, 0, 0, module, 0);
    addf("%s.%s=", name, what);
    if (!h)
        addf("failed,%lu", GetLastError());
    else
        addf("%08lx,cbt=%08lx", (unsigned long)GetWindowLongA(h, GWL_EXSTYLE), (unsigned long)hooked_ex);
    flush();
    if (h)
        DestroyWindow(h);
}

static void restyle(const char *name, const char *what, HINSTANCE module, DWORD ex, DWORD style, DWORD changed)
{
    HWND h = CreateWindowExA(ex, "DlgEdge", "w", style, 10, 10, 200, 100, 0, 0, module, 0);
    addf("%s.restyle.%s=", name, what);
    if (!h)
        addf("failed,%lu", GetLastError());
    else
    {
        addf("%08lx", (unsigned long)GetWindowLongA(h, GWL_EXSTYLE));
        changing_seen = changed_seen = 0;
        SetWindowLongA(h, GWL_STYLE, changed);
        addf(",%08lx", (unsigned long)GetWindowLongA(h, GWL_EXSTYLE));
        if (changing_seen)
            addf(",changing=%08lx", (unsigned long)changing_ex);
        else
            addf(",changing=-");
        if (changed_seen)
            addf(",changed=%08lx", (unsigned long)changed_ex);
        else
            addf(",changed=-");
        DestroyWindow(h);
    }
    flush();
}

static void restyle_cases(const char *name, HINSTANCE module)
{
    restyle(name, "overlapped-popup", module, 0, WS_OVERLAPPEDWINDOW, WS_POPUP);
    restyle(name, "popup-caption", module, 0, WS_POPUP, WS_POPUP | WS_CAPTION);
    restyle(name, "popup-thick", module, 0, WS_POPUP, WS_POPUP | WS_THICKFRAME);
    restyle(name, "popup-frame", module, 0, WS_POPUP, WS_POPUP | WS_DLGFRAME);
    restyle(name, "popup-border", module, 0, WS_POPUP, WS_POPUP | WS_BORDER);
    restyle(name, "caption-popup", module, 0, WS_POPUP | WS_CAPTION, WS_POPUP);
    restyle(name, "thick-border", module, 0, WS_POPUP | WS_THICKFRAME, WS_POPUP | WS_BORDER);
    restyle(name, "frame-caption", module, 0, WS_POPUP | WS_DLGFRAME, WS_POPUP | WS_CAPTION);
    restyle(name, "static-thick", module, WS_EX_STATICEDGE, WS_POPUP, WS_POPUP | WS_THICKFRAME);
    restyle(name, "modal-popup", module, WS_EX_DLGMODALFRAME, WS_POPUP | WS_CAPTION, WS_POPUP);
    restyle(name, "overlapped-same", module, 0, WS_OVERLAPPEDWINDOW, WS_OVERLAPPEDWINDOW);
}

static void module_cases(const char *name, HINSTANCE module)
{
    dialog(name, "box", module, WS_POPUP | WS_CAPTION | DS_MODALFRAME | DS_CONTEXTHELP | DS_SETFONT | DS_3DLOOK, 0);
    dialog(name, "boxmenu", module,
           WS_POPUP | WS_CAPTION | WS_SYSMENU | DS_MODALFRAME | DS_CONTEXTHELP | DS_SETFONT | DS_3DLOOK, 0);
    dialog(name, "boxplain", module, WS_POPUP | WS_CAPTION | WS_SYSMENU | DS_CONTEXTHELP | DS_SETFONT, 0);
    dialog(name, "main", module, WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | DS_SETFONT | DS_3DLOOK, 1);
    window(name, "overlapped", module, 0, WS_OVERLAPPEDWINDOW);
    window(name, "overlappedstatic", module, WS_EX_STATICEDGE, WS_OVERLAPPEDWINDOW);
    window(name, "overlappedbare", module, 0, WS_OVERLAPPED);
    window(name, "popupcaption", module, 0, WS_POPUP | WS_CAPTION);
    window(name, "popupcaptionstatic", module, WS_EX_STATICEDGE, WS_POPUP | WS_CAPTION);
    window(name, "popupframe", module, 0, WS_POPUP | WS_DLGFRAME);
    window(name, "popupthick", module, 0, WS_POPUP | WS_THICKFRAME);
    window(name, "popupborder", module, 0, WS_POPUP | WS_BORDER);
    window(name, "popupmodal", module, WS_EX_DLGMODALFRAME, WS_POPUP);
}

void WINAPI mainCRTStartup(void)
{
    HINSTANCE own = GetModuleHandleA(0), old;
    WNDCLASSA wc;
    HHOOK h;
    int i;
    CreateDirectoryA("C:\\DLGEDGE", 0);
    out = CreateFileA("C:\\DLGEDGE\\RESULT.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    serial = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    memset(&wc, 0, sizeof wc);
    wc.style = CS_GLOBALCLASS;
    wc.lpfnWndProc = procedure;
    wc.hInstance = own;
    wc.lpszClassName = "DlgEdge";
    RegisterClassA(&wc);
    old = LoadLibraryA("C:\\DLGEDGE\\DLGOLD.DLL");
    if (!old)
        old = LoadLibraryA("DLGOLD.DLL");
    addf("old=%d", old != 0);
    flush();
    h = SetWindowsHookExA(WH_CBT, hook, 0, GetCurrentThreadId());
    module_cases("new", own);
    if (old)
        module_cases("old", old);
    UnhookWindowsHookEx(h);
    for (i = 0; i < 2; ++i)
    {
        HINSTANCE module = i ? old : own;
        HWND w;
        if (!module)
            continue;
        w = CreateWindowExA(0, "DlgEdge", "w", WS_OVERLAPPEDWINDOW, 10, 10, 200, 100, 0, 0, module, 0);
        addf("reset.%s=%08lx", i ? "old" : "new", w ? (unsigned long)GetWindowLongA(w, GWL_EXSTYLE) : 0ul);
        if (w)
        {
            SetWindowLongA(w, GWL_EXSTYLE, 0);
            addf(",%08lx", (unsigned long)GetWindowLongA(w, GWL_EXSTYLE));
            SetWindowLongA(w, GWL_EXSTYLE, WS_EX_STATICEDGE);
            addf(",%08lx", (unsigned long)GetWindowLongA(w, GWL_EXSTYLE));
            DestroyWindow(w);
        }
        flush();
    }
    restyle_cases("new", own);
    if (old)
        restyle_cases("old", old);
    put("done\r\n");
    if (serial != INVALID_HANDLE_VALUE)
    {
        DWORD n;
        WriteFile(serial, "MEASURE_DONE\r\n", 14, &n, 0);
        CloseHandle(serial);
    }
    ExitProcess(0);
}
