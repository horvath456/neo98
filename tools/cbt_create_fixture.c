/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 Andreas Horvath
 *
 * What a WH_CBT hook sees at HCBT_CREATEWND, and an MB_OK box activated
 * again (tools/test_cbt_create_host.py).
 *
 * For windows of a class of the program (by name and by atom), of the
 * classes of the system by name, made by the dialog manager from a template
 * (the classes by ordinal, by name, the program's) and by MessageBox, the
 * hook writes the class of lpcs (a name in quotes, "#n" for an atom; "=reg"
 * when the atom is the one RegisterClass answered, "=find" when it is
 * GlobalFindAtom's for the name), lpcs->style and dwExStyle, and the style
 * GetWindowLong answers in the hook. The program's window procedure writes
 * the same of the CREATESTRUCT of WM_NCCREATE and WM_CREATE, and the style
 * after CreateWindowEx returned.
 *
 * Then an MB_OK box: a timer without a window writes the style and id of its
 * button and DM_GETDEFID, activates another window of the program, the box
 * again, writes them again and closes the box.
 *
 * Every line goes into C:\CBTC\RESULT.TXT and to COM1, the last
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
void *memcpy(void *to, const void *from, unsigned n)
{
    unsigned char *q = to;
    const unsigned char *p = from;
    while (n--)
        *q++ = *p++;
    return to;
}

static HANDLE out = INVALID_HANDLE_VALUE, serial = INVALID_HANDLE_VALUE;
static void put(const char *s)
{
    DWORD n;
    if (out != INVALID_HANDLE_VALUE)
        WriteFile(out, s, lstrlenA(s), &n, 0);
    if (serial != INVALID_HANDLE_VALUE)
        WriteFile(serial, s, lstrlenA(s), &n, 0);
}
static char line[512];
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

static const char *label;
static ATOM own_atom;
static int hooked;
static void add_class(LPCSTR klass)
{
    if (HIWORD((DWORD)klass))
    {
        addf("\"%s\"", klass);
        return;
    }
    addf("#%d", LOWORD((DWORD)klass));
}
static void add_create(const char *what, const CREATESTRUCTA *cs)
{
    addf("%s.%s=", label, what);
    add_class(cs->lpszClass);
    if (!HIWORD((DWORD)cs->lpszClass))
    {
        char name[64];
        if (LOWORD((DWORD)cs->lpszClass) == own_atom)
            addf("=reg");
        if (GlobalGetAtomNameA(LOWORD((DWORD)cs->lpszClass), name, sizeof name))
            addf("(%s)", name);
    }
    addf(",style=%08x,ex=%08x", (unsigned)cs->style, (unsigned)cs->dwExStyle);
}
static LRESULT CALLBACK hook(int code, WPARAM wp, LPARAM lp)
{
    if (code == HCBT_CREATEWND && label)
    {
        const CREATESTRUCTA *cs = ((CBT_CREATEWNDA *)lp)->lpcs;
        char name[32] = "";
        GetClassNameA((HWND)wp, name, sizeof name);
        add_create("cbt", cs);
        addf(",get=%08x,id=%d,classname=%s", (unsigned)GetWindowLongA((HWND)wp, GWL_STYLE), (int)(DWORD)cs->hMenu & 0xffff,
             name);
        flush();
        ++hooked;
    }
    return CallNextHookEx(0, code, wp, lp);
}
static LRESULT CALLBACK own(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    if ((m == WM_NCCREATE || m == WM_CREATE) && label)
    {
        add_create(m == WM_NCCREATE ? "nccreate" : "create", (const CREATESTRUCTA *)lp);
        addf(",get=%08x", (unsigned)GetWindowLongA(h, GWL_STYLE));
        flush();
    }
    return DefWindowProcA(h, m, wp, lp);
}
static HWND make(const char *what, DWORD ex, LPCSTR klass, DWORD style, HWND parent, int id)
{
    HWND h;
    label = what;
    h = CreateWindowExA(ex, klass, "w", style, 10, 10, 120, 60, parent, (HMENU)id, GetModuleHandleA(0), 0);
    addf("%s.after=%s,style=%08x,ex=%08x", what, h ? "made" : "failed", h ? (unsigned)GetWindowLongA(h, GWL_STYLE) : 0,
         h ? (unsigned)GetWindowLongA(h, GWL_EXSTYLE) : 0);
    flush();
    label = 0;
    return h;
}

/* A template in memory: the dialog, a button by ordinal, an edit by name,
   a control of the program's class. */
static WORD *align(WORD *p) { return (WORD *)(((DWORD)p + 3) & ~3u); }
static WORD *wide(WORD *p, const char *s)
{
    while ((*p++ = (WORD)(unsigned char)*s++))
        ;
    return p;
}
static WORD dialog_template[1024];
static WORD *item(WORD *p, DWORD style, short y, WORD id, WORD ordinal, const char *klass, const char *text)
{
    DLGITEMTEMPLATE *it = (DLGITEMTEMPLATE *)align(p);
    it->style = WS_CHILD | WS_VISIBLE | style;
    it->x = 10, it->y = y, it->cx = 80, it->cy = 12, it->id = id;
    p = (WORD *)(it + 1);
    if (ordinal)
        *p++ = 0xffff, *p++ = ordinal;
    else
        p = wide(p, klass);
    p = wide(p, text);
    *p++ = 0;
    return p;
}
static void build_template(void)
{
    DLGTEMPLATE *t = (DLGTEMPLATE *)dialog_template;
    WORD *p;
    t->style = WS_POPUP | WS_CAPTION | WS_SYSMENU | DS_MODALFRAME | DS_SETFONT;
    t->cdit = 14;
    t->cx = 160;
    t->cy = 280;
    p = (WORD *)(t + 1);
    *p++ = 0;               /* menu */
    *p++ = 0;               /* class: the dialog's */
    p = wide(p, "Template"); /* caption */
    *p++ = 8;
    p = wide(p, "MS Sans Serif");
    p = item(p, BS_PUSHBUTTON, 10, 101, 0x80, 0, "Push");
    p = item(p, WS_BORDER, 25, 102, 0x81, 0, "edit");
    p = item(p, SS_LEFT, 40, 103, 0x82, 0, "static");
    p = item(p, WS_BORDER | LBS_NOTIFY, 55, 104, 0x83, 0, "");
    p = item(p, SBS_HORZ, 85, 105, 0x84, 0, "");
    p = item(p, CBS_DROPDOWNLIST, 100, 106, 0x85, 0, "");
    p = item(p, WS_BORDER, 140, 107, 0, "EDIT", "text");
    p = item(p, 0, 155, 108, 0, "CbtOwn", "own");
    /* Which controls the dialog manager gives WS_EX_CLIENTEDGE without
       WS_BORDER, and which with it. */
    p = item(p, 0, 170, 109, 0x81, 0, "plain");
    p = item(p, 0, 185, 110, 0x83, 0, "");
    p = item(p, CBS_DROPDOWNLIST, 215, 111, 0, "COMBOBOX", "");
    p = item(p, CBS_DROPDOWNLIST | WS_BORDER, 230, 112, 0x85, 0, "");
    p = item(p, WS_BORDER, 245, 113, 0x82, 0, "framed");
    p = item(p, WS_BORDER, 260, 114, 0x80, 0, "framed");
}
static BOOL CALLBACK dialog_procedure(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    (void)h, (void)m, (void)wp, (void)lp;
    return FALSE;
}

/* The MB_OK box, from a timer of the thread. */
static HWND other;

/* A modeless dialog with OK (BS_DEFPUSHBUTTON, IDOK), Cancel and a field:
   the push buttons' styles and DM_GETDEFID while the focus is on Cancel or
   the field, the dialog deactivated and activated again. */
static WORD buttons_template[512];
static void build_buttons(void)
{
    DLGTEMPLATE *t = (DLGTEMPLATE *)buttons_template;
    WORD *p;
    t->style = WS_POPUP | WS_CAPTION | WS_VISIBLE | DS_MODALFRAME | DS_SETFONT;
    t->cdit = 3;
    t->x = 20, t->y = 20, t->cx = 160, t->cy = 70;
    p = (WORD *)(t + 1);
    *p++ = 0;
    *p++ = 0;
    p = wide(p, "Buttons");
    *p++ = 8;
    p = wide(p, "MS Sans Serif");
    p = item(p, WS_BORDER | WS_TABSTOP, 10, 100, 0x81, 0, "field");
    p = item(p, BS_DEFPUSHBUTTON | WS_TABSTOP, 30, IDOK, 0x80, 0, "OK");
    p = item(p, BS_PUSHBUTTON | WS_TABSTOP, 50, IDCANCEL, 0x80, 0, "Cancel");
}
static void buttons_line(const char *what, HWND d)
{
    addf("dlg.%s=ok=%08x,cancel=%08x,defid=%08x,active=%d", what, (unsigned)GetWindowLongA(GetDlgItem(d, IDOK), GWL_STYLE),
         (unsigned)GetWindowLongA(GetDlgItem(d, IDCANCEL), GWL_STYLE), (unsigned)SendMessageA(d, DM_GETDEFID, 0, 0),
         GetActiveWindow() == d);
    flush();
}
static void settle(int milliseconds)
{
    MSG msg;
    DWORD end = GetTickCount() + milliseconds;
    while ((int)(GetTickCount() - end) < 0)
    {
        while (PeekMessageA(&msg, 0, 0, 0, PM_REMOVE))
            DispatchMessageA(&msg);
        MsgWaitForMultipleObjects(0, 0, FALSE, 50, QS_ALLINPUT);
    }
}
static void run_buttons(void)
{
    HWND d;
    build_buttons();
    d = CreateDialogIndirectParamA(GetModuleHandleA(0), (LPCDLGTEMPLATEA)buttons_template, 0, dialog_procedure, 0);
    if (!d)
    {
        put("dlg.failed\r\n");
        return;
    }
    SetForegroundWindow(d);
    settle(300);
    SetFocus(GetDlgItem(d, IDCANCEL));
    settle(100);
    buttons_line("cancel", d);
    SetActiveWindow(other);
    settle(100);
    buttons_line("cancel-away", d);
    SetActiveWindow(d);
    settle(100);
    buttons_line("cancel-back", d);
    SetFocus(GetDlgItem(d, 100));
    settle(100);
    buttons_line("field", d);
    SetActiveWindow(other);
    settle(100);
    buttons_line("field-away", d);
    SetActiveWindow(d);
    settle(100);
    buttons_line("field-back", d);
    DestroyWindow(d);
}
static int stage;
static void button_line(const char *what, HWND box)
{
    HWND button = GetWindow(box, GW_CHILD);
    char klass[16] = "";
    while (button && (GetClassNameA(button, klass, sizeof klass), lstrcmpiA(klass, "Button")))
        button = GetWindow(button, GW_HWNDNEXT);
    addf("mb.%s=style=%08x,id=%d,defid=%08x,active=%d,focus=%d", what, button ? (unsigned)GetWindowLongA(button, GWL_STYLE) : 0,
         button ? GetDlgCtrlID(button) : -1, (unsigned)SendMessageA(box, DM_GETDEFID, 0, 0), GetActiveWindow() == box,
         button && GetFocus() == button);
    flush();
}
static void CALLBACK tick(HWND unused, UINT message, UINT_PTR id, DWORD time)
{
    HWND box = FindWindowA("#32770", "Plain");
    (void)unused, (void)message, (void)time;
    if (!box)
        return;
    switch (stage)
    {
    case 0:
        /* Once the box has its activation and its focus. A box that came
           up behind another program's window is brought to the front. */
        if (GetActiveWindow() != box || GetForegroundWindow() != box)
        {
            SetForegroundWindow(box);
            return;
        }
        button_line("shown", box);
        SetActiveWindow(other);
        button_line("other", box);
        break;
    case 1:
        button_line("later", box);
        SetActiveWindow(box);
        button_line("again", box);
        break;
    case 2:
        button_line("settled", box);
        SetForegroundWindow(other);
        button_line("front", box);
        break;
    case 3:
        SetForegroundWindow(box);
        button_line("back", box);
        break;
    case 4:
        button_line("end", box);
        KillTimer(0, id);
        PostMessageA(box, WM_CLOSE, 0, 0);
        break;
    }
    ++stage;
}

void mainCRTStartup(void)
{
    WNDCLASSA c;
    HWND top;
    HHOOK h;
    MSG msg;
    int result;
    CreateDirectoryA("C:\\CBTC", 0);
    out = CreateFileA("C:\\CBTC\\RESULT.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    serial = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    memset(&c, 0, sizeof c);
    c.lpfnWndProc = own;
    c.hInstance = GetModuleHandleA(0);
    c.hCursor = LoadCursorA(0, IDC_ARROW);
    c.hbrBackground = (HBRUSH)GetStockObject(WHITE_BRUSH);
    c.lpszClassName = "CbtOwn";
    own_atom = RegisterClassA(&c);
    addf("atom=%d,find=%d", own_atom, GlobalFindAtomA("CbtOwn"));
    flush();
    h = SetWindowsHookExA(WH_CBT, hook, 0, GetCurrentThreadId());

    top = make("overlapped", 0, "CbtOwn", WS_OVERLAPPEDWINDOW, 0, 0);
    make("overlapped0", 0, "CbtOwn", WS_OVERLAPPED, 0, 0);
    make("popup", 0, "CbtOwn", WS_POPUP | WS_BORDER, 0, 0);
    make("popupclip", 0, "CbtOwn", WS_POPUP | WS_CLIPSIBLINGS, 0, 0);
    make("tool", WS_EX_TOOLWINDOW, "CbtOwn", WS_POPUP | WS_CAPTION, 0, 0);
    make("child", 0, "CbtOwn", WS_CHILD | WS_VISIBLE, top, 5);
    make("childclip", 0, "CbtOwn", WS_CHILD | WS_CLIPSIBLINGS, top, 6);
    make("atom", 0, (LPCSTR)(DWORD)own_atom, WS_POPUP, 0, 0);
    make("button", 0, "BUTTON", WS_CHILD | BS_PUSHBUTTON, top, 7);
    make("edit", WS_EX_CLIENTEDGE, "Edit", WS_CHILD | WS_BORDER, top, 8);
    make("combo", 0, "combobox", WS_CHILD | CBS_DROPDOWNLIST, top, 9);
    make("dropdown", 0, "combobox", WS_CHILD | CBS_DROPDOWN, top, 10);
    make("simple", 0, "combobox", WS_CHILD | CBS_SIMPLE, top, 11);
    make("dialogclass", 0, "#32770", WS_POPUP | WS_CAPTION, 0, 0);
    make("dialogatom", 0, (LPCSTR)0x8002, WS_POPUP | WS_CAPTION, 0, 0);
    {
        static const char *const names[] = {"Button", "Edit", "Static", "ListBox", "ScrollBar", "ComboBox", "#32770"};
        int i;
        label = 0;
        lstrcpyA(line, "atoms=");
        for (i = 0; i < 7; ++i)
        {
            HWND w = CreateWindowExA(0, names[i], "", i < 6 ? WS_CHILD : WS_POPUP, 0, 0, 10, 10, i < 6 ? top : 0, 0,
                                     GetModuleHandleA(0), 0);
            addf("%s%s:%d", i ? "," : "", names[i], w ? (int)(WORD)GetClassLongA(w, GCW_ATOM) : -1);
            if (w)
                DestroyWindow(w);
        }
        /* The list a combo box makes for itself: a child of a CBS_SIMPLE
           one. */
        {
            HWND simple = CreateWindowExA(0, "ComboBox", "", WS_CHILD | CBS_SIMPLE, 0, 0, 60, 60, top, 0,
                                          GetModuleHandleA(0), 0);
            HWND list = simple ? FindWindowExA(simple, 0, "ComboLBox", 0) : 0;
            addf(",ComboLBox:%d", list ? (int)(WORD)GetClassLongA(list, GCW_ATOM) : -1);
            if (simple)
                DestroyWindow(simple);
        }
        flush();
    }

    build_template();
    label = "template";
    {
        HWND d = CreateDialogIndirectParamA(GetModuleHandleA(0), (LPCDLGTEMPLATEA)dialog_template, 0, dialog_procedure, 0);
        label = 0;
        addf("template.after=%s", d ? "made" : "failed");
        flush();
        if (d)
            DestroyWindow(d);
    }
    UnhookWindowsHookEx(h);

    other = CreateWindowExA(0, "CbtOwn", "Other", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 300, 60, 200, 120, 0, 0,
                            GetModuleHandleA(0), 0);
    /* In front for a second and a half first: the shell and its Welcome box
       may take the foreground while they start, under the real Windows. */
    {
        DWORD start = GetTickCount();
        int held = 0;
        while (held < 3 && GetTickCount() - start < 90000)
        {
            DWORD end = GetTickCount() + 500;
            if (GetForegroundWindow() != other)
            {
                held = 0;
                SetForegroundWindow(other);
            }
            while ((int)(GetTickCount() - end) < 0)
            {
                while (PeekMessageA(&msg, 0, 0, 0, PM_REMOVE))
                    DispatchMessageA(&msg);
                MsgWaitForMultipleObjects(0, 0, FALSE, 50, QS_ALLINPUT);
            }
            held = GetForegroundWindow() == other ? held + 1 : 0;
        }
    }
    run_buttons();
    SetForegroundWindow(other);
    settle(300);
    SetTimer(0, 0, 700, tick);
    result = MessageBoxA(0, "Saved.", "Plain", MB_OK);
    addf("mb.result=%d", result);
    flush();
    put("done\r\n");
    if (serial != INVALID_HANDLE_VALUE)
    {
        DWORD n;
        WriteFile(serial, "MEASURE_DONE\r\n", 14, &n, 0);
    }
    ExitProcess(0);
}
