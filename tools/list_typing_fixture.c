/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The list view's search by typing (tools/test_list_typing_host.py).

   LVTYPE.EXE makes a list view of eight items (Apple, Banana, Generic, gamma,
   Golf, Hello, Generic Two, Zeta) with the first focused and selected, and
   posts it characters (WM_CHAR) one by one, each after a pause of its own,
   so that the time of the message, which the search reads, moves on by that
   much. After each it writes the focused item and the selected ones, to
   C:\LVTYPE\OUT.TXT and to COM1:

     step N 'C' after=MS focus=F selected=A,B,...

   With the argument "native" it does not load COMCTL32: Neo98 then answers
   the class SysListView32 with its own list view, the one that serves the
   class SysListView of the 16-bit COMMCTRL. The same program measures the
   real Windows under QEMU (with COMCTL32). */
#include <windows.h>
#include <commctrl.h>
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
    char text[400];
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
static void pump(void)
{
    MSG m;
    while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE))
    {
        TranslateMessage(&m);
        DispatchMessageA(&m);
    }
}
static void rest(DWORD ms)
{
    DWORD until = GetTickCount() + ms;
    while ((long)(until - GetTickCount()) > 0)
    {
        /* The time may be over by now: a negative wait would never end. */
        long left = (long)(until - GetTickCount());
        MsgWaitForMultipleObjects(0, 0, FALSE, left > 0 ? left : 0, QS_ALLINPUT);
        pump();
    }
}

static const char *argument(void)
{
    const char *line = GetCommandLineA();
    if (*line == '"')
    {
        ++line;
        while (*line && *line != '"')
            ++line;
        if (*line)
            ++line;
    }
    else
        while (*line && *line != ' ')
            ++line;
    while (*line == ' ')
        ++line;
    return line;
}

static const struct
{
    int after;
    char c;
} steps[] = {
    /* One letter again and again: the items that begin with it in turn. */
    {0, 'g'}, {100, 'g'}, {100, 'g'}, {100, 'g'}, {100, 'g'},
    /* Letters in a row: the item that begins with them. */
    {1500, 'h'}, {100, 'e'}, {100, 'l'},
    {1500, 'g'}, {50, 'e'}, {50, 'n'}, {50, 'e'}, {50, 'r'}, {50, 'i'}, {50, 'c'}, {50, ' '}, {50, 't'},
    /* Nothing begins so. */
    {1500, 'x'}, {100, 'x'},
    /* The pause that still continues the search, and the one that starts a
       new one. */
    {1500, 'g'}, {600, 'a'}, {1400, 'a'}, {1500, 'b'}, {700, 'a'}, {1500, 'h'}, {1300, 'e'},
    /* Capitals. */
    {1500, 'G'}, {100, 'O'},
    /* Two of the same letter where one item begins so. */
    {1500, 'z'}, {100, 'z'}, {100, 'z'},
    /* Two letters that are the same, and an item that begins with both. */
    {1500, 'b'}, {100, 'b'},
    {1500, 'a'}, {100, 'p'}, {100, 'p'},
    /* A space alone selects the focused item (after the selection is
       cleared below). */
    {1500, ' '},
    /* A control character ends the search. */
    {1500, 'g'}, {100, 8}, {100, 'e'},
};

void mainCRTStartup(void)
{
    static const char *const names[] = {"Apple", "Banana", "Generic", "gamma", "Golf", "Hello", "Generic Two", "Zeta"};
    const int native = !lstrcmpiA(argument(), "native");
    HWND frame, list;
    LVCOLUMNA column;
    LVITEMA item;
    int i;
    CreateDirectoryA("C:\\LVTYPE", 0);
    out = CreateFileA("C:\\LVTYPE\\OUT.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    com = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    if (!native)
    {
        /* COMCTL32 by name, so that a run with "native" loads none. */
        HMODULE dll = LoadLibraryA("COMCTL32.DLL");
        void(WINAPI * init)(void) = dll ? (void(WINAPI *)(void))GetProcAddress(dll, "InitCommonControls") : 0;
        if (init)
            init();
    }
    {
        WNDCLASSA c;
        memset(&c, 0, sizeof c);
        c.lpfnWndProc = DefWindowProcA;
        c.hInstance = GetModuleHandleA(0);
        c.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
        c.lpszClassName = "TypingFrame";
        RegisterClassA(&c);
    }
    frame = CreateWindowExA(0, "TypingFrame", "Typing", WS_OVERLAPPED | WS_CAPTION | WS_VISIBLE, 100, 100, 300, 260, 0, 0,
                            GetModuleHandleA(0), 0);
    list = CreateWindowExA(WS_EX_CLIENTEDGE, "SysListView32", "",
                           WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SHOWSELALWAYS, 10, 10, 270, 200, frame,
                           (HMENU)100, GetModuleHandleA(0), 0);
    say("list %s %d", native ? "native" : "comctl32", list != 0);
    memset(&column, 0, sizeof column);
    column.mask = LVCF_WIDTH | LVCF_TEXT;
    column.cx = 200;
    column.pszText = "Name";
    SendMessageA(list, LVM_INSERTCOLUMNA, 0, (LPARAM)&column);
    for (i = 0; i < 8; ++i)
    {
        memset(&item, 0, sizeof item);
        item.mask = LVIF_TEXT;
        item.iItem = i;
        item.pszText = (char *)names[i];
        SendMessageA(list, LVM_INSERTITEMA, 0, (LPARAM)&item);
    }
    memset(&item, 0, sizeof item);
    item.stateMask = item.state = LVIS_FOCUSED | LVIS_SELECTED;
    SendMessageA(list, LVM_SETITEMSTATE, 0, (LPARAM)&item);
    SetFocus(list);
    rest(500);
    for (i = 0; i < (int)(sizeof steps / sizeof steps[0]); ++i)
    {
        char selected[64];
        int n, focus;
        if (steps[i].c == ' ')
        {
            /* Clear the selection, keep the focus. */
            memset(&item, 0, sizeof item);
            item.stateMask = LVIS_SELECTED;
            SendMessageA(list, LVM_SETITEMSTATE, (WPARAM)-1, (LPARAM)&item);
            pump();
        }
        rest(steps[i].after);
        PostMessageA(list, WM_CHAR, (WPARAM)(unsigned char)steps[i].c, 1);
        pump();
        focus = (int)SendMessageA(list, LVM_GETNEXTITEM, (WPARAM)-1, LVNI_FOCUSED);
        selected[0] = 0;
        for (n = -1; (n = (int)SendMessageA(list, LVM_GETNEXTITEM, (WPARAM)n, LVNI_SELECTED)) >= 0;)
            wsprintfA(selected + lstrlenA(selected), "%s%d", selected[0] ? "," : "", n);
        if (steps[i].c < ' ')
            say("step %d %d after=%d focus=%d selected=%s", i, steps[i].c, steps[i].after, focus, selected);
        else
            say("step %d '%c' after=%d focus=%d selected=%s", i, steps[i].c, steps[i].after, focus, selected);
    }
    DestroyWindow(frame);
    say("done");
    if (com != INVALID_HANDLE_VALUE)
        say("MEASURE_DONE");
    CloseHandle(out);
    ExitProcess(0);
}
