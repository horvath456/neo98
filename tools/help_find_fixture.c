/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The Find tab of Windows Help (tools/test_help_find_host.py).

   HLPFIND.EXE opens the Help Topics of IMGHELP.HLP, WINDOWS.HLP and
   MPLAYER2.HLP in turn (WinHelpA with HELP_FINDER), notes the controls of
   the dialog and goes to the next tab twice with the Right key of the tab
   control (Contents, Index if the file has keywords, Find), noting every
   dialog that comes up on the way: the Find Setup Wizard is noted and taken
   through Next and Finish (PSM_PRESSBUTTON), and waited for until it went
   or another dialog came, five minutes at most; other boxes are noted and
   closed with their default button. Before and after each file, whether its
   .FTS (the word list) and .GID were written.

   Lines, to C:\HLPFIND\OUT.TXT and to COM1, each after the file's name:

     STEP dialog "TITLE" CLASS
     STEP control CLASS ID visible=N x,y,w,h "TEXT"
   (x and y relative to the dialog's client area, controls in the order of
   EnumChildWindows). The same program measures the real Windows under QEMU. */
#include <windows.h>
#include <stdarg.h>

/* TCM_GETCURSEL is 130Bh. */


static HANDLE out = INVALID_HANDLE_VALUE, com = INVALID_HANDLE_VALUE;
static void say(const char *format, ...)
{
    char text[700];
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
static void rest(DWORD ms)
{
    MSG m;
    DWORD until = GetTickCount() + ms;
    while ((long)(until - GetTickCount()) > 0)
    {
        /* The time may be over by now: a negative wait would never end. */
        long left = (long)(until - GetTickCount());
        MsgWaitForMultipleObjects(0, 0, FALSE, left > 0 ? left : 0, QS_ALLINPUT);
        while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&m);
            DispatchMessageA(&m);
        }
    }
}

static HWND own, topics, found;
static HWND known[64];
static int knowns;
static BOOL CALLBACK find_dialog(HWND h, LPARAM l)
{
    char klass[32];
    int i;
    (void)l;
    GetClassNameA(h, klass, sizeof klass);
    if (!IsWindowVisible(h) || h == own || lstrcmpA(klass, "#32770"))
        return TRUE;
    for (i = 0; i < knowns; ++i)
        if (known[i] == h)
            return TRUE;
    found = h;
    return FALSE;
}
/* A dialog that came up since the last one noted, within ms. */
static HWND next_dialog(DWORD ms)
{
    DWORD until = GetTickCount() + ms;
    found = 0;
    while (!found && (long)(until - GetTickCount()) > 0)
    {
        rest(200);
        EnumWindows(find_dialog, 0);
    }
    if (found && knowns < 64)
        known[knowns++] = found;
    return found;
}

static const char *step;
static HWND noted;
static BOOL CALLBACK note_control(HWND h, LPARAM l)
{
    char klass[32], text[160];
    RECT r;
    POINT p;
    (void)l;
    GetClassNameA(h, klass, sizeof klass);
    GetWindowTextA(h, text, sizeof text);
    GetWindowRect(h, &r);
    p.x = r.left, p.y = r.top;
    ScreenToClient(noted, &p);
    say("%s control %s %d visible=%d %d,%d,%d,%d \"%s\"", step, klass, GetDlgCtrlID(h), IsWindowVisible(h) != 0, p.x,
        p.y, r.right - r.left, r.bottom - r.top, text);
    return TRUE;
}
static void note_dialog(HWND d)
{
    char title[160], klass[32];
    GetWindowTextA(d, title, sizeof title);
    GetClassNameA(d, klass, sizeof klass);
    say("%s dialog \"%s\" %s", step, title, klass);
    noted = d;
    EnumChildWindows(d, note_control, 0);
}
/* The dialogs that come up: noted, then closed with their default button;
   a wizard (a control 3024h, Next) is taken through Next and Finish. */
static void note_boxes(DWORD ms)
{
    HWND b;
    while ((b = next_dialog(ms)) != 0)
    {
        DWORD id;
        note_dialog(b);
        if (GetDlgItem(b, 0x3024))
        {
            const char *was = step;
            step = "wizard";
            say("wizard next %d", (int)SendMessageA(b, PSM_PRESSBUTTON, PSBTN_NEXT, 0));
            rest(3000);
            if (IsWindow(b) && IsWindowVisible(b))
                note_dialog(b);
            say("wizard finish %d", (int)SendMessageA(b, PSM_PRESSBUTTON, PSBTN_FINISH, 0));
            /* The word list takes its time (minutes under QEMU): until the
               wizard went or another dialog came, five minutes at most. */
            {
                DWORD until = GetTickCount() + 300000;
                do
                {
                    rest(1000);
                    found = 0;
                    EnumWindows(find_dialog, 0);
                } while (IsWindow(b) && IsWindowVisible(b) && (!found || found == b) &&
                         (long)(until - GetTickCount()) > 0);
            }
            rest(2000);
            say("wizard open=%d", IsWindow(b) && IsWindowVisible(b));
            step = was;
            continue;
        }
        id = (DWORD)SendMessageA(b, DM_GETDEFID, 0, 0);
        id = HIWORD(id) == DC_HASDEFID ? LOWORD(id) : IDOK;
        PostMessageA(b, WM_COMMAND, id, 0);
        rest(1500);
    }
}

/* The next tab; the tab control's selection after. */
static HWND tabs;
static BOOL CALLBACK find_tabs(HWND h, LPARAM l)
{
    char klass[32];
    (void)l;
    GetClassNameA(h, klass, sizeof klass);
    if (!lstrcmpA(klass, "SysTabControl32"))
        tabs = h;
    return TRUE;
}
static void next_tab(void)
{
    tabs = 0;
    EnumChildWindows(topics, find_tabs, 0);
    /* The tab control's own key: Right selects the next tab and tells the
       dialog (TCN_SELCHANGE). */
    PostMessageA(tabs, WM_KEYDOWN, VK_RIGHT, 0x014d0001);
    PostMessageA(tabs, WM_KEYUP, VK_RIGHT, 0xc14d0001);
    rest(500);
    say("%s tab=%d", step, tabs ? (int)SendMessageA(tabs, 0x130b, 0, 0) : -1);
}

static LRESULT CALLBACK procedure(HWND h, UINT m, WPARAM w, LPARAM l)
{
    return DefWindowProcA(h, m, w, l);
}

/* The steps for one help file; each line starts with the file's name. */
static char step_text[64];
static const char *named(const char *name, const char *what)
{
    wsprintfA(step_text, "%s %s", name, what);
    return step_text;
}
static void files_written(const char *name)
{
    char fts[MAX_PATH], gid[MAX_PATH];
    int n = lstrlenA(name) - 4;
    wsprintfA(fts, "C:\\WINDOWS\\HELP\\%s", name);
    lstrcpyA(gid, fts);
    lstrcpyA(fts + lstrlenA("C:\\WINDOWS\\HELP\\") + n, ".FTS");
    lstrcpyA(gid + lstrlenA("C:\\WINDOWS\\HELP\\") + n, ".GID");
    say("%s files fts=%d gid=%d", name, GetFileAttributesA(fts) != 0xffffffff, GetFileAttributesA(gid) != 0xffffffff);
}
static void help_file(const char *name)
{
    files_written(name);
    say("%s winhelp %d", name, WinHelpA(own, name, HELP_FINDER, 0));
    step = named(name, "open");
    topics = next_dialog(30000);
    if (!topics)
    {
        say("%s no dialog", step);
        note_boxes(2000);
        WinHelpA(own, name, HELP_QUIT, 0);
        rest(2000);
        return;
    }
    rest(2000);
    note_dialog(topics);
    /* The tabs one after the other (Contents, Index if the file has
       keywords, Find), each page noted, and the dialogs on the way. */
    {
        int i;
        static const char *const names[3] = {"tab1", "tab2", "tab3"};
        for (i = 0; i < 2; ++i)
        {
            step = named(name, names[i]);
            next_tab();
            rest(3000);
            note_boxes(3000);
            rest(2000);
            if (!IsWindow(topics) || !IsWindowVisible(topics))
            {
                say("%s topics gone", step);
                break;
            }
            note_dialog(topics);
        }
    }
    files_written(name);
    if (IsWindow(topics))
        PostMessageA(topics, WM_COMMAND, IDCANCEL, 0);
    rest(1000);
    WinHelpA(own, name, HELP_QUIT, 0);
    rest(2000);
    note_boxes(1000);
}

void mainCRTStartup(void)
{
    WNDCLASSA c;
    static const char *const files[] = {"IMGHELP.HLP", "WINDOWS.HLP", "MPLAYER2.HLP"};
    unsigned file;
    CreateDirectoryA("C:\\HLPFIND", 0);
    out = CreateFileA("C:\\HLPFIND\\OUT.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    com = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    c.style = 0;
    c.cbClsExtra = c.cbWndExtra = 0;
    c.hInstance = GetModuleHandleA(0);
    c.hIcon = 0;
    c.hCursor = LoadCursorA(0, IDC_ARROW);
    c.lpfnWndProc = procedure;
    c.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    c.lpszMenuName = 0;
    c.lpszClassName = "HelpFind";
    RegisterClassA(&c);
    own = CreateWindowExA(0, "HelpFind", "Help find", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 0, 0, 200, 100, 0, 0,
                          c.hInstance, 0);
    rest(1000);
    for (file = 0; file < sizeof files / sizeof *files; ++file)
        help_file(files[file]);
    DestroyWindow(own);
    say("done");
    if (com != INVALID_HANDLE_VALUE)
    {
        say("MEASURE_DONE");
        CloseHandle(com);
    }
    CloseHandle(out);
    ExitProcess(0);
}
