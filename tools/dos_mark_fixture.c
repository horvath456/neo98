/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 Andreas Horvath
 *
 * Mark, Copy and Scroll of the MS-DOS window and the buttons of its
 * toolbar (tools/test_dos_mark_host.py), measured with the same program in
 * Windows 95 OSR2 and Windows 98 SE. WINOLDAP takes the mouse and the keys
 * of the system, not posted messages, so the program uses mouse_event and
 * keybd_event, as a person's hand would.
 *
 * It starts C:\WINDOWS\COMMAND.COM with WinExec, brings the window to the
 * front, types "cls" and "echo mark test", and then:
 *
 * - the toolbar: the child windows of the window;
 * - Mark (the system menu's command), Shift and the arrows, Enter: the
 *   titles and the text on the clipboard;
 * - Mark and a block dragged by the mouse, Enter: the titles during and
 *   after the drag and the text;
 * - Mark and Escape; a drag without Mark (QuickEdit is off);
 * - Scroll, a key, Escape;
 * - the toolbar's Mark button clicked, a drag, its Copy button;
 * - "exit" typed: whether the window closes.
 *
 * C:\DOSMARK.TXT (and COM1, when it opens) gets name=value lines.
 */
#include <windows.h>

static HANDLE out = INVALID_HANDLE_VALUE, com = INVALID_HANDLE_VALUE;
static char line[512];
static int length;

static void add(const char *text)
{
    while (*text && length < (int)sizeof line - 3)
        line[length++] = *text++;
}
static void addf(const char *format, int value)
{
    char text[64];
    wsprintfA(text, format, value);
    add(text);
}
static void flush(void)
{
    DWORD n;
    add("\r\n");
    WriteFile(out, line, length, &n, 0);
    if (com != INVALID_HANDLE_VALUE)
        WriteFile(com, line, length, &n, 0);
    length = 0;
}
static void begin(const char *name)
{
    length = 0;
    add(name);
    add("=");
}
static void wait(int milliseconds)
{
    MSG m;
    int i;
    for (i = 0; i < milliseconds / 50; ++i)
    {
        while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE))
            DispatchMessageA(&m);
        Sleep(50);
    }
}

static void title(const char *name, HWND w)
{
    char text[128];
    const int n = IsWindow(w) ? GetWindowTextA(w, text, sizeof text) : 0;
    begin(name);
    add("\"");
    if (n > 0)
        add(text);
    add("\"");
    flush();
}

static void empty_clipboard(void)
{
    if (OpenClipboard(0))
    {
        EmptyClipboard();
        CloseClipboard();
    }
}

static void clipboard(const char *name)
{
    begin(name);
    add("\"");
    if (OpenClipboard(0))
    {
        HANDLE text = GetClipboardData(CF_TEXT);
        const char *p = text ? (const char *)GlobalLock(text) : 0;
        if (p)
        {
            int k;
            for (k = 0; p[k] && k < 100; ++k)
            {
                char one[2] = {p[k] == '\r' ? '|' : p[k] == '\n' ? '/' : p[k], 0};
                add(one);
            }
            GlobalUnlock(text);
        }
        CloseClipboard();
    }
    add("\"");
    flush();
}

/* The item of the system menu with this text, also in a popup. */
static UINT command(HMENU menu, const char *wanted, UINT otherwise)
{
    int count = GetMenuItemCount(menu), i;
    char text[64];
    for (i = 0; i < count; ++i)
    {
        const UINT id = GetMenuItemID(menu, i);
        if (id == 0xffffffffu && GetSubMenu(menu, i))
        {
            const UINT inner = command(GetSubMenu(menu, i), wanted, 0);
            if (inner)
                return inner;
        }
        else if (GetMenuStringA(menu, i, text, sizeof text, MF_BYPOSITION) > 0)
        {
            int k = 0;
            while (wanted[k] && text[k] == wanted[k])
                ++k;
            if (!wanted[k])
                return id;
        }
    }
    return otherwise;
}

static void press(BYTE vk, int up)
{
    keybd_event(vk, (BYTE)MapVirtualKeyA(vk, 0), up ? KEYEVENTF_KEYUP : 0, 0);
    wait(80);
}
static void key(BYTE vk)
{
    press(vk, 0);
    press(vk, 1);
    wait(200);
}
static void type_text(const char *text)
{
    for (; *text; ++text)
    {
        const SHORT scan = VkKeyScanA(*text);
        if (scan & 0x100)
            press(VK_SHIFT, 0);
        key((BYTE)(scan & 0xff));
        if (scan & 0x100)
            press(VK_SHIFT, 1);
    }
}

/* The pointer to a point of the screen, and a button. */
static void mouse(int x, int y, DWORD buttons)
{
    const int w = GetSystemMetrics(SM_CXSCREEN), h = GetSystemMetrics(SM_CYSCREEN);
    /* Rounded up: the point stays on its pixel whether USER takes 0 to
       65535 back to pixels by truncation or by rounding (a cell of 5
       pixels has only 2 between its middle and the text area's edge). */
    mouse_event(MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE, (x * 65536 + w - 1) / w, (y * 65536 + h - 1) / h, 0, 0);
    wait(150);
    if (buttons)
    {
        mouse_event(buttons, 0, 0, 0, 0);
        wait(250);
    }
}

static HWND tty;
static int text_top, cell_width, cell_height;
static POINT origin;

/* The middle of a text cell on the screen. */
static int cell_x(int column) { return origin.x + column * cell_width + cell_width / 2; }
static int cell_y(int row) { return origin.y + text_top + row * cell_height + cell_height / 2; }

static void drag(const char *name, int c0, int r0, int c1, int r1)
{
    char key_name[64];
    mouse(cell_x(c0), cell_y(r0), MOUSEEVENTF_LEFTDOWN);
    mouse((cell_x(c0) + cell_x(c1)) / 2, cell_y(r0), 0);
    wsprintfA(key_name, "%s.during", name);
    title(key_name, tty);
    mouse(cell_x(c1), cell_y(r1), 0);
    mouse(cell_x(c1), cell_y(r1), MOUSEEVENTF_LEFTUP);
    wsprintfA(key_name, "%s.after", name);
    title(key_name, tty);
}

static HWND toolbar;
static BOOL CALLBACK child(HWND w, LPARAM n)
{
    char klass[64], key_name[32];
    RECT r;
    POINT p = {0, 0};
    GetClassNameA(w, klass, sizeof klass);
    GetWindowRect(w, &r);
    ClientToScreen(tty, &p);
    wsprintfA(key_name, "child.%d", (*(int *)n)++);
    begin(key_name);
    add(klass);
    addf(",%d", r.left - p.x);
    addf(",%d", r.top - p.y);
    addf(",%d", r.right - p.x);
    addf(",%d", r.bottom - p.y);
    addf(",visible=%d", IsWindowVisible(w) != 0);
    flush();
    if (!toolbar && klass[0] == 'T' && klass[1] == 'o' && klass[2] == 'o' && GetParent(w) == tty)
        toolbar = w;
    return TRUE;
}

static BOOL CALLBACK close_welcome(HWND w, LPARAM unused)
{
    char text[64];
    (void)unused;
    if (IsWindowVisible(w) && GetWindowTextA(w, text, sizeof text) >= 7 && text[0] == 'W' && text[1] == 'e' &&
        text[2] == 'l' && text[3] == 'c' && text[4] == 'o' && text[5] == 'm' && text[6] == 'e')
        PostMessageA(w, WM_CLOSE, 0, 0);
    return TRUE;
}

void mainCRTStartup(void)
{
    DWORD n;
    int i, count = 0;
    RECT client;
    UINT mark, scroll;
    char directory[MAX_PATH];
    out = CreateFileA("C:\\DOSMARK.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    com = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    /* The Welcome box of the first start would lie over the window. */
    for (i = 0; i < 6; ++i)
    {
        EnumWindows(close_welcome, 0);
        wait(500);
    }
    begin("started");
    addf("%d", WinExec("C:\\WINDOWS\\COMMAND.COM", SW_SHOWNORMAL) > 31);
    flush();
    for (i = 0; i < 300 && !tty; ++i)
    {
        wait(100);
        tty = FindWindowA("tty", 0);
    }
    begin("window");
    addf("%d", tty != 0);
    flush();
    if (tty)
    {
        SetForegroundWindow(tty);
        wait(4000);
        EnumWindows(close_welcome, 0);
        SetForegroundWindow(tty);
        wait(1000);
        title("title", tty);
        GetCurrentDirectoryA(sizeof directory, directory);
        begin("caller.directory");
        add(directory);
        flush();
        type_text("cls\r");
        type_text("echo mark test\r");
        wait(2000);
        /* The toolbar and the text area. */
        EnumChildWindows(tty, child, (LPARAM)&count);
        GetClientRect(tty, &client);
        begin("client");
        addf("%d", client.right);
        addf(",%d", client.bottom);
        flush();
        /* The toolbar of WINOLDAP is a 16-bit window of its own; messages
           with 32-bit pointers end WINOLDAP, so only its rectangle is read. */
        text_top = 28;
        if (toolbar)
        {
            RECT r;
            GetWindowRect(toolbar, &r);
            text_top = r.bottom - r.top;
        }
        cell_width = client.right / 80;
        cell_height = (client.bottom - text_top) / 25;
        origin.x = origin.y = 0;
        ClientToScreen(tty, &origin);
        begin("cells");
        addf("%d", text_top);
        addf(",%d", cell_width);
        addf(",%d", cell_height);
        flush();
        mark = command(GetSystemMenu(tty, FALSE), "Mar&k", 0xe002);
        scroll = command(GetSystemMenu(tty, FALSE), "Scro&ll", 0xe004);
        /* Mark by the keys. */
        empty_clipboard();
        PostMessageA(tty, WM_SYSCOMMAND, mark, 0);
        wait(1000);
        title("keys.mark", tty);
        key(VK_RIGHT);
        title("keys.moved", tty);
        press(VK_SHIFT, 0);
        for (i = 0; i < 4; ++i)
            key(VK_RIGHT);
        key(VK_DOWN);
        press(VK_SHIFT, 1);
        wait(500);
        title("keys.selected", tty);
        key(VK_RETURN);
        wait(1000);
        title("keys.copied", tty);
        clipboard("keys.clipboard");
        /* Mark by the mouse. */
        empty_clipboard();
        PostMessageA(tty, WM_SYSCOMMAND, mark, 0);
        wait(1000);
        drag("mouse", 0, 0, 9, 1);
        wait(500);
        key(VK_RETURN);
        wait(1000);
        title("mouse.copied", tty);
        clipboard("mouse.clipboard");
        /* Mark and Escape. */
        PostMessageA(tty, WM_SYSCOMMAND, mark, 0);
        wait(1000);
        key(VK_ESCAPE);
        wait(500);
        title("escape", tty);
        /* Mark and a drag of posted messages to the text area (WINOLDAP's
           ttyGrab, the child under the text): it marks as the mouse does,
           where a drag posted to the window itself marks nothing
           (tools/dos_system_menu_fixture.c). */
        PostMessageA(tty, WM_SYSCOMMAND, mark, 0);
        wait(1000);
        {
            POINT a = {cell_width / 2, text_top + cell_height / 2};
            POINT b = {9 * cell_width + cell_width / 2, text_top + cell_height + cell_height / 2};
            HWND area = ChildWindowFromPoint(tty, a);
            if (!area)
                area = tty;
            MapWindowPoints(tty, area, &a, 1);
            MapWindowPoints(tty, area, &b, 1);
            PostMessageA(area, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(a.x, a.y));
            PostMessageA(area, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(b.x, b.y));
            wait(500);
            title("posted.during", tty);
            PostMessageA(area, WM_LBUTTONUP, 0, MAKELPARAM(b.x, b.y));
            wait(500);
            title("posted.after", tty);
        }
        key(VK_ESCAPE);
        wait(500);
        title("posted.escape", tty);
        /* A drag without Mark: QuickEdit is off. */
        empty_clipboard();
        drag("plain", 0, 0, 9, 1);
        wait(500);
        key(VK_RETURN);
        wait(1000);
        clipboard("plain.clipboard");
        /* Scroll. */
        PostMessageA(tty, WM_SYSCOMMAND, scroll, 0);
        wait(1000);
        title("scroll", tty);
        key(VK_DOWN);
        title("scroll.key", tty);
        key(VK_ESCAPE);
        wait(500);
        title("scroll.escape", tty);
        /* The toolbar's Mark, a drag, its Copy: the buttons where WINOLDAP
           has them, 23 pixels wide from x 100, y 4 to 25 of the client. */
        empty_clipboard();
        mouse(origin.x + 111, origin.y + 14, MOUSEEVENTF_LEFTDOWN);
        mouse(origin.x + 111, origin.y + 14, MOUSEEVENTF_LEFTUP);
        wait(500);
        title("button.mark", tty);
        drag("button", 0, 0, 9, 0);
        mouse(origin.x + 134, origin.y + 14, MOUSEEVENTF_LEFTDOWN);
        mouse(origin.x + 134, origin.y + 14, MOUSEEVENTF_LEFTUP);
        wait(1000);
        title("button.copied", tty);
        clipboard("button.clipboard");
        /* exit */
        SetForegroundWindow(tty);
        wait(500);
        type_text("exit\r");
        for (i = 0; i < 100 && IsWindow(tty) && IsWindowVisible(tty); ++i)
            wait(100);
        begin("exit.closed");
        addf("%d", !IsWindow(tty) || !IsWindowVisible(tty));
        flush();
        if (IsWindow(tty))
            title("exit.title", tty);
    }
    lstrcpyA(line, "done=1");
    length = lstrlenA(line);
    flush();
    if (com != INVALID_HANDLE_VALUE)
        WriteFile(com, "MEASURE_DONE\r\n", 14, &n, 0);
    CloseHandle(out);
    ExitProcess(0);
}
