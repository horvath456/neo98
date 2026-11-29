/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * What a button does with BM_CLICK (tools/test_button_click_host.py): the
 * messages it sends itself and its parent while the call runs, its state
 * afterwards, and whether the check box shows its new state on the screen
 * before any paint.
 *
 *   KIND.CASE=b:MSG(WP,LP) ... p:MSG(WP) ...   in the order they came
 *   KIND.CASE.after=check=N state=S focus=F capture=C update=U dark=D painted=P
 *       the check (BM_GETCHECK), BM_GETSTATE, whether the button has the
 *       focus and the capture, whether an update region is pending, the dark
 *       pixels (black and dark grey) of the check square read from the
 *       screen before any paint (GetDC of the button) and after UpdateWindow
 *
 * The window is a pop-up with a caption at 100,100, its buttons 160 by 20 at
 * 10,10. Every line goes into C:\MEAS\CLICK.TXT and, when it opens, to COM1.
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
static char log_text[2048];
static int logging;
static WNDPROC button_procedure;
static HWND button;

static void line(const char *text)
{
    DWORD n;
    if (out != INVALID_HANDLE_VALUE)
        WriteFile(out, text, lstrlenA(text), &n, 0), WriteFile(out, "\r\n", 2, &n, 0);
    if (serial != INVALID_HANDLE_VALUE)
        WriteFile(serial, text, lstrlenA(text), &n, 0), WriteFile(serial, "\r\n", 2, &n, 0);
}
static void note(const char *text)
{
    if (lstrlenA(log_text) + lstrlenA(text) < (int)sizeof log_text - 2)
        lstrcatA(log_text, text);
}

static LRESULT CALLBACK subclass(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (logging && m != WM_GETTEXT && m != WM_GETTEXTLENGTH)
    {
        char piece[64];
        wsprintfA(piece, "b:%x(%x,%lx) ", m, (unsigned)w, (unsigned long)l);
        note(piece);
    }
    return CallWindowProcA(button_procedure, h, m, w, l);
}
static LRESULT CALLBACK parent_procedure(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (logging && (m == WM_COMMAND || (m >= WM_CTLCOLORMSGBOX && m <= WM_CTLCOLORSTATIC) || m == WM_DRAWITEM))
    {
        char piece[64];
        wsprintfA(piece, "p:%x(%x) ", m, (unsigned)w);
        note(piece);
    }
    return DefWindowProcA(h, m, w, l);
}

static int dark(HWND h)
{
    RECT r;
    HDC dc = GetDC(h);
    int x, y, count = 0, top;
    GetClientRect(h, &r);
    top = (r.bottom - 13) / 2;
    for (y = top; y < top + 13; ++y)
        for (x = 0; x < 13; ++x)
        {
            COLORREF c = GetPixel(dc, x, y);
            if (c == RGB(0, 0, 0) || c == RGB(128, 128, 128))
                ++count;
        }
    ReleaseDC(h, dc);
    return count;
}

static void pump(void)
{
    MSG msg;
    while (PeekMessageA(&msg, 0, 0, 0, PM_REMOVE))
        DispatchMessageA(&msg);
}

static void click(HWND window, const char *kind, const char *name, DWORD style, int posted, int disabled)
{
    char text[2300];
    RECT update;
    int before;
    if (!button || (GetWindowLongA(button, GWL_STYLE) & 0xf) != (style & 0xf))
    {
        if (button)
            DestroyWindow(button);
        button = CreateWindowExA(0, "BUTTON", "Check", WS_CHILD | WS_VISIBLE | WS_TABSTOP | style, 10, 10, 160, 20,
                                 window, (HMENU)100, GetModuleHandleA(0), 0);
        button_procedure = (WNDPROC)SetWindowLongA(button, GWL_WNDPROC, (LONG)subclass);
    }
    EnableWindow(button, !disabled);
    SetFocus(window);
    UpdateWindow(window);
    pump();
    before = dark(button);
    log_text[0] = 0;
    logging = 1;
    if (posted)
    {
        PostMessageA(button, BM_CLICK, 0, 0);
        pump();
    }
    else
        SendMessageA(button, BM_CLICK, 0, 0);
    logging = 0;
    wsprintfA(text, "%s.%s=%s", kind, name, log_text);
    line(text);
    wsprintfA(text, "%s.%s.after=check=%d state=%x focus=%d capture=%d update=%d dark=%d,%d", kind, name,
              (int)SendMessageA(button, BM_GETCHECK, 0, 0), (unsigned)SendMessageA(button, BM_GETSTATE, 0, 0),
              GetFocus() == button, GetCapture() == button, GetUpdateRect(button, &update, FALSE) != 0, before,
              dark(button));
    UpdateWindow(button);
    wsprintfA(text + lstrlenA(text), " painted=%d", dark(button));
    line(text);
}

void WINAPI mainCRTStartup(void)
{
    WNDCLASSA wc;
    HWND window;
    CreateDirectoryA("C:\\MEAS", 0);
    out = CreateFileA("C:\\MEAS\\CLICK.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    serial = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = parent_procedure;
    wc.hInstance = GetModuleHandleA(0);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = "ClickTest";
    RegisterClassA(&wc);
    window = CreateWindowExA(0, "ClickTest", "Click", WS_POPUP | WS_CAPTION | WS_VISIBLE, 100, 100, 300, 120, 0, 0,
                             GetModuleHandleA(0), 0);
    SetForegroundWindow(window);
    pump();
    click(window, "auto", "first", BS_AUTOCHECKBOX, 0, 0);
    click(window, "auto", "second", BS_AUTOCHECKBOX, 0, 0);
    click(window, "auto", "posted", BS_AUTOCHECKBOX, 1, 0);
    click(window, "auto", "disabled", BS_AUTOCHECKBOX, 0, 1);
    click(window, "plain", "first", BS_CHECKBOX, 0, 0);
    click(window, "three", "first", BS_AUTO3STATE, 0, 0);
    click(window, "three", "second", BS_AUTO3STATE, 0, 0);
    click(window, "radio", "first", BS_AUTORADIOBUTTON, 0, 0);
    click(window, "push", "first", BS_PUSHBUTTON, 0, 0);
    DestroyWindow(window);
    line("done");
    if (serial != INVALID_HANDLE_VALUE)
        CloseHandle(serial);
    CloseHandle(out);
    ExitProcess(0);
}
