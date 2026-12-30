/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The look of a menu bar item and DrawMenuBarTemp
   (tools/test_menu_bar_look_host.py).

   BARLOOK.EXE opens a window with the bar "&File", "&Edit" and a greyed
   "Disabled" and takes the bar off the screen in each state:

     plain    nothing selected
     hilite   HiliteMenuItem on Edit, no menu open
     open     Alt+F has opened File
     click    a click has opened File
     hot      the pointer rests over Edit, nothing open
     left     the pointer has left the bar again
     hotgrey  the pointer rests over the greyed item
     inactive the pointer rests over Edit while another window is active
     inactivegrey the same over the greyed item
     alt      Alt alone has put the bar into menu mode
     after    the menu mode has ended

   For each item it writes "item STATE N edge=TLBR inside=C ink=L,T,R,B": the
   colour class of the item's top row, left column, bottom row and right
   column (M menu, S button shadow, H button highlight, L highlight, X
   other), of the pixel one in from its top left corner, the box of what is
   not the menu colour inside the item's border, relative to the item, -1
   when there is nothing, and the system colours of the label ("colours=":
   T menu text, G grey text, S button shadow, H button highlight, W
   highlight text, X other).

   Then DrawMenuBarTemp draws the bar into a 300 by 20 strip with the menu
   font and into a 300 by 40 strip with Arial of 24 pixels, Edit hilited,
   over magenta: "temp N answer=A filled=R shadow=X0,X1 light=Y:X0,X1
   ink=L,T,R,B": the answer, the rows the menu colour covers at the right
   end, the run of button shadow on the first row, the longest unbroken run
   of button highlight below it, and the ink box of the first item. Then
   into strips too narrow for the items in one row (wrap lines, below).

   Lines go to C:\BARLOOK.TXT and to COM1, the last "MEASURE_DONE", for the
   same program in Windows under QEMU. */
#include <windows.h>
#include <stdarg.h>

static HANDLE out = INVALID_HANDLE_VALUE, com = INVALID_HANDLE_VALUE;
static HWND owner;
static HMENU bar;
static const char *picture_name;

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
typedef struct { int w, h, stride; BYTE *bits; HBITMAP bmp; HDC dc; HGDIOBJ old; } Cap;
static int cap_init(Cap *c, int w, int h)
{
    BITMAPINFO info;
    ZeroMemory(&info, sizeof info);
    info.bmiHeader.biSize = sizeof info.bmiHeader;
    info.bmiHeader.biWidth = w;
    info.bmiHeader.biHeight = -h;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 24;
    c->w = w; c->h = h; c->stride = (w * 3 + 3) & ~3;
    c->dc = CreateCompatibleDC(0);
    c->bmp = CreateDIBSection(c->dc, &info, DIB_RGB_COLORS, (void **)&c->bits, 0, 0);
    if (!c->bmp || !c->bits) return 0;
    c->old = SelectObject(c->dc, c->bmp);
    return 1;
}
static void cap_free(Cap *c)
{
    SelectObject(c->dc, c->old);
    DeleteDC(c->dc);
    DeleteObject(c->bmp);
}
static COLORREF pixel(const Cap *c, int x, int y)
{
    const BYTE *p;
    if (x < 0 || y < 0 || x >= c->w || y >= c->h) return 0xffffffff;
    p = c->bits + y * c->stride + x * 3;
    return RGB(p[2], p[1], p[0]);
}
static char kind(COLORREF c)
{
    if (c == GetSysColor(COLOR_MENU)) return 'M';
    if (c == GetSysColor(COLOR_BTNSHADOW)) return 'S';
    if (c == GetSysColor(COLOR_BTNHIGHLIGHT)) return 'H';
    if (c == GetSysColor(COLOR_HIGHLIGHT)) return 'L';
    return 'X';
}
/* The colours of the label: T menu text, G grey text, S button shadow,
   H button highlight, W highlight text, X other; each once, in that order. */
static void label_colours(const Cap *c, int l, int t, int r, int b, char *out)
{
    static const char names[] = "TGSHWX";
    int seen[6] = {0}, x, y, n = 0, i;
    COLORREF menu = GetSysColor(COLOR_MENU), hilite = GetSysColor(COLOR_HIGHLIGHT);
    for (y = t + 2; y < b - 2; ++y)
        for (x = l + 2; x < r - 2; ++x)
        {
            const COLORREF p = pixel(c, x, y);
            if (p == menu || p == hilite) continue;
            if (p == GetSysColor(COLOR_MENUTEXT)) seen[0] = 1;
            else if (p == GetSysColor(COLOR_GRAYTEXT)) seen[1] = 1;
            else if (p == GetSysColor(COLOR_BTNSHADOW)) seen[2] = 1;
            else if (p == GetSysColor(COLOR_BTNHIGHLIGHT)) seen[3] = 1;
            else if (p == GetSysColor(COLOR_HIGHLIGHTTEXT)) seen[4] = 1;
            else seen[5] = 1;
        }
    for (i = 0; i < 6; ++i)
        if (seen[i]) out[n++] = names[i];
    if (!n) out[n++] = '-';
    out[n] = 0;
}
/* the class of a run when all its pixels share one, else X */
static char run(const Cap *c, int x, int y, int dx, int dy, int n)
{
    char first = kind(pixel(c, x, y));
    int i;
    for (i = 1; i < n; ++i)
        if (kind(pixel(c, x + i * dx, y + i * dy)) != first) return 'X';
    return first;
}
static void ink(const Cap *c, int l, int t, int r, int b, RECT *box)
{
    COLORREF menu = GetSysColor(COLOR_MENU);
    int x, y;
    box->left = box->top = 9999;
    box->right = box->bottom = -1;
    for (y = t + 1; y < b - 1; ++y)
        for (x = l + 1; x < r - 1; ++x)
            if (pixel(c, x, y) != menu && kind(pixel(c, x, y)) != 'L')
            {
                if (x < box->left) box->left = x;
                if (y < box->top) box->top = y;
                if (x > box->right) box->right = x;
                if (y > box->bottom) box->bottom = y;
            }
    if (box->right < 0)
        box->left = box->top = box->right = box->bottom = -1 + l;
}
static void describe(const char *state)
{
    RECT w, item, box;
    Cap c;
    int i;
    GetWindowRect(owner, &w);
    if (!cap_init(&c, w.right - w.left, 70)) return;
    {
        HDC screen = GetDC(0);
        BitBlt(c.dc, 0, 0, c.w, c.h, screen, w.left, w.top, SRCCOPY);
        ReleaseDC(0, screen);
        GdiFlush();
    }
    for (i = 0; i < 3; ++i)
    {
        int l, t, r, b;
        GetMenuItemRect(owner, bar, i, &item);
        l = item.left - w.left; t = item.top - w.top; r = item.right - w.left; b = item.bottom - w.top;
        char colours[8];
        ink(&c, l, t, r, b, &box);
        label_colours(&c, l, t, r, b, colours);
        say("item %s %d rect=%d,%d,%d,%d edge=%c%c%c%c inside=%c ink=%d,%d,%d,%d colours=%s", state, i, l, t, r, b,
            run(&c, l, t, 1, 0, r - l - 1), run(&c, l, t, 0, 1, b - t - 1), run(&c, l, b - 1, 1, 0, r - l - 1),
            run(&c, r - 1, t, 0, 1, b - t), kind(pixel(&c, l + 1, t + 1)), box.left - l, box.top - t,
            box.right - l, box.bottom - t, colours);
    }
    cap_free(&c);
}
/* A menu loop runs in the owner's thread: its picture is taken from here,
   and the loop is ended with Esc. */
static DWORD WINAPI watcher(LPVOID unused)
{
    int tries;
    (void)unused;
    Sleep(900);
    describe(picture_name);
    for (tries = 0; tries < 3; ++tries)
    {
        keybd_event(VK_ESCAPE, 0, 0, 0);
        keybd_event(VK_ESCAPE, 0, KEYEVENTF_KEYUP, 0);
        Sleep(250);
    }
    return 0;
}
static void in_loop(const char *name, void (*start)(void))
{
    DWORD id;
    HANDLE thread;
    picture_name = name;
    SetForegroundWindow(owner);
    rest(300);
    thread = CreateThread(0, 0, watcher, 0, 0, &id);
    start();
    rest(2200);
    WaitForSingleObject(thread, 5000);
    CloseHandle(thread);
    rest(300);
}
static void press_alt_f(void)
{
    keybd_event(VK_MENU, 0, 0, 0);
    keybd_event('F', 0, 0, 0);
    keybd_event('F', 0, KEYEVENTF_KEYUP, 0);
    keybd_event(VK_MENU, 0, KEYEVENTF_KEYUP, 0);
}
static void press_alt(void)
{
    keybd_event(VK_MENU, 0, 0, 0);
    keybd_event(VK_MENU, 0, KEYEVENTF_KEYUP, 0);
}
static void click_file(void)
{
    RECT item;
    GetMenuItemRect(owner, bar, 0, &item);
    SetCursorPos((item.left + item.right) / 2, (item.top + item.bottom) / 2);
    mouse_event(MOUSEEVENTF_LEFTDOWN, 0, 0, 0, 0);
    mouse_event(MOUSEEVENTF_LEFTUP, 0, 0, 0, 0);
}
static void away(void)
{
    RECT w;
    GetWindowRect(owner, &w);
    SetCursorPos(w.left + 150, w.bottom - 20);
}
static void temp(int large)
{
    typedef int(WINAPI * TempProc)(HWND, HDC, RECT *, HMENU, HFONT);
    TempProc draw = (TempProc)GetProcAddress(GetModuleHandleA("USER32.DLL"), "DrawMenuBarTemp");
    RECT strip = {0, 0, 300, large ? 40 : 20}, box;
    HFONT font = large ? CreateFontA(-24, 0, 0, 0, FW_NORMAL, 0, 0, 0, ANSI_CHARSET, 0, 0, 0, 0, "Arial") : 0;
    HBRUSH magenta = CreateSolidBrush(RGB(255, 0, 255));
    COLORREF menu = GetSysColor(COLOR_MENU);
    int answer, filled = 0, x, y, s0 = -1, s1 = -1, best = 0, light_y = -1, l0 = -1, l1 = -1, first_right = 0;
    Cap c;
    if (!draw || !cap_init(&c, 300, 40)) { say("temp %d missing", large); return; }
    FillRect(c.dc, &strip, magenta);
    {
        RECT all = {0, 0, 300, 40};
        FillRect(c.dc, &all, magenta);
    }
    HiliteMenuItem(owner, bar, 1, MF_BYPOSITION | MF_HILITE);
    answer = draw(owner, c.dc, &strip, bar, font);
    GdiFlush();
    HiliteMenuItem(owner, bar, 1, MF_BYPOSITION | MF_UNHILITE);
    while (filled < 40 && pixel(&c, 299, filled) == menu) ++filled;
    for (x = 0; x < 300; ++x)
        if (kind(pixel(&c, x, 0)) == 'S') { if (s0 < 0) s0 = x; s1 = x; }
    for (y = 1; y < 40; ++y)
        for (x = 0; x < 300; ++x)
        {
            int e = x;
            if (kind(pixel(&c, x, y)) != 'H') continue;
            while (e + 1 < 300 && kind(pixel(&c, e + 1, y)) == 'H') ++e;
            if (e - x > best) { best = e - x; light_y = y; l0 = x; l1 = e; }
            x = e;
        }
    /* the first item ends where the sunken one begins, File being first */
    first_right = s0 > 0 ? s0 : 0;
    ink(&c, 0, 0, first_right, filled, &box);
    say("temp %d answer=%d filled=%d shadow=%d,%d light=%d:%d,%d ink=%d,%d,%d,%d", large, answer, filled, s0, s1,
        light_y, l0, l1, box.left, box.top, box.right, box.bottom);
    cap_free(&c);
    DeleteObject(magenta);
    if (font) DeleteObject(font);
}
/* DrawMenuBarTemp into a strip too narrow for the items in one row: "wrap
   WIDTH HEIGHT FONT answer=A filled=R", the rows the menu colour covers down
   the first column. */
static void wrap(int width, int height, int large)
{
    typedef int(WINAPI * TempProc)(HWND, HDC, RECT *, HMENU, HFONT);
    TempProc draw = (TempProc)GetProcAddress(GetModuleHandleA("USER32.DLL"), "DrawMenuBarTemp");
    RECT strip = {0, 0, width, height}, all = {0, 0, 300, 200};
    HFONT font = large ? CreateFontA(-24, 0, 0, 0, FW_NORMAL, 0, 0, 0, ANSI_CHARSET, 0, 0, 0, 0, "Arial") : 0;
    HBRUSH magenta = CreateSolidBrush(RGB(255, 0, 255));
    COLORREF menu = GetSysColor(COLOR_MENU);
    int answer, filled = 0;
    Cap c;
    if (!draw || !cap_init(&c, 300, 200)) { say("wrap missing"); return; }
    FillRect(c.dc, &all, magenta);
    answer = draw(owner, c.dc, &strip, bar, font);
    GdiFlush();
    while (filled < 200 && pixel(&c, 0, filled) == menu) ++filled;
    say("wrap %d %d %d answer=%d filled=%d", width, height, large, answer, filled);
    cap_free(&c);
    DeleteObject(magenta);
    if (font) DeleteObject(font);
}
static LRESULT CALLBACK procedure(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    return DefWindowProcA(w, m, wp, lp);
}

void mainCRTStartup(void)
{
    WNDCLASSA k = {0};
    HMENU file = CreatePopupMenu(), edit = CreatePopupMenu();
    RECT item;
    out = CreateFileA("C:\\BARLOOK.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    com = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    k.lpfnWndProc = procedure;
    k.hInstance = GetModuleHandleA(0);
    k.hCursor = LoadCursorA(0, IDC_ARROW);
    k.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    k.lpszClassName = "BarLook";
    RegisterClassA(&k);
    bar = CreateMenu();
    AppendMenuA(file, MF_STRING, 1, "Open");
    AppendMenuA(edit, MF_STRING, 2, "Copy");
    AppendMenuA(bar, MF_POPUP, (UINT_PTR)file, "&File");
    AppendMenuA(bar, MF_POPUP, (UINT_PTR)edit, "&Edit");
    AppendMenuA(bar, MF_STRING | MF_GRAYED, 3, "Disabled");
    owner = CreateWindowA("BarLook", "Bar look", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 20, 300, 300, 150, 0, bar,
                          k.hInstance, 0);
    SetForegroundWindow(owner);
    away();
    rest(1000);
    describe("plain");
    HiliteMenuItem(owner, bar, 1, MF_BYPOSITION | MF_HILITE);
    DrawMenuBar(owner);
    rest(500);
    describe("hilite");
    HiliteMenuItem(owner, bar, 1, MF_BYPOSITION | MF_UNHILITE);
    DrawMenuBar(owner);
    rest(300);
    in_loop("open", press_alt_f);
    in_loop("click", click_file);
    away();
    rest(300);
    SetForegroundWindow(owner);
    GetMenuItemRect(owner, bar, 1, &item);
    SetCursorPos((item.left + item.right) / 2, (item.top + item.bottom) / 2);
    rest(800);
    describe("hot");
    away();
    rest(500);
    describe("left");
    /* The greyed item under the pointer, in the active window. */
    GetMenuItemRect(owner, bar, 2, &item);
    SetCursorPos((item.left + item.right) / 2, (item.top + item.bottom) / 2);
    rest(800);
    describe("hotgrey");
    away();
    rest(500);
    GetMenuItemRect(owner, bar, 1, &item);
    {
        HWND other = CreateWindowA("BarLook", "Other", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 400, 300, 200, 150, 0, 0,
                                   k.hInstance, 0);
        SetForegroundWindow(other);
        rest(500);
        SetCursorPos((item.left + item.right) / 2, (item.top + item.bottom) / 2);
        rest(800);
        describe("inactive");
        {
            RECT grey;
            GetMenuItemRect(owner, bar, 2, &grey);
            SetCursorPos((grey.left + grey.right) / 2, (grey.top + grey.bottom) / 2);
            rest(800);
            describe("inactivegrey");
        }
        away();
        DestroyWindow(other);
        SetForegroundWindow(owner);
        rest(500);
    }
    in_loop("alt", press_alt);
    away();
    rest(500);
    describe("after");
    temp(0);
    temp(1);
    wrap(100, 20, 0);
    wrap(60, 20, 0);
    wrap(150, 40, 1);
    wrap(100, 40, 1);
    say("done");
    if (com != INVALID_HANDLE_VALUE)
        say("MEASURE_DONE");
    DestroyWindow(owner);
    CloseHandle(out);
    ExitProcess(0);
}
