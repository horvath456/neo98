/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * A click on a window that its modal box has disabled
 * (tools/test_disabled_click_host.py).
 *
 * Main has a menu bar and shows a modal box, which disables it. A second
 * process shows the window Other. The program clicks with mouse_event:
 * Other's caption, then a part of Main (its client area, its caption, its
 * menu bar), and Other again before each. After each click on Main it
 * writes
 *
 *   NAME=front,active,flash,cursor,asked,pressed
 *
 *   front    the foreground window: 1 Main, 2 the box, 3 Other, 0 another
 *   active   GetActiveWindow of the program's thread, the same numbers
 *   flash    WM_NCACTIVATE the box heard after the click, TRUE and FALSE
 *   cursor   the WM_SETCURSOR Main heard: hit code (signed) and message
 *   asked    WM_NCHITTEST and WM_MOUSEACTIVATE Main heard
 *   pressed  the presses Main heard (client, frame) and WM_INITMENU
 *
 * Every line goes into C:\DISCLICK\RESULT.TXT and to COM1, the last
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
static void line(const char *text)
{
    DWORD n;
    char row[300];
    lstrcpyA(row, text);
    lstrcatA(row, "\r\n");
    if (out != INVALID_HANDLE_VALUE)
        WriteFile(out, row, lstrlenA(row), &n, 0);
    if (serial != INVALID_HANDLE_VALUE)
        WriteFile(serial, row, lstrlenA(row), &n, 0);
}
static void mouse(int x, int y, BOOL click)
{
    const int w = GetSystemMetrics(SM_CXSCREEN), h = GetSystemMetrics(SM_CYSCREEN);
    mouse_event(MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE, (x * 65536 + w / 2) / w, (y * 65536 + h / 2) / h, 0, 0);
    if (click)
    {
        mouse_event(MOUSEEVENTF_LEFTDOWN, 0, 0, 0, 0);
        mouse_event(MOUSEEVENTF_LEFTUP, 0, 0, 0, 0);
    }
}

static HWND main_window, box, other;
static int armed, flash_on, flash_off, hits, activates, client_presses, frame_presses, menus;
static char cursor[120];
static void arm(void)
{
    armed = 1;
    flash_on = flash_off = hits = activates = client_presses = frame_presses = menus = 0;
    cursor[0] = 0;
}
static int number(HWND h)
{
    return !h ? 0 : h == main_window ? 1 : h == box ? 2 : h == other ? 3 : 4;
}
static void report(const char *name)
{
    char text[300];
    wsprintfA(text, "%s=%d,%d,%d:%d,%s,%d:%d,%d:%d:%d", name, number(GetForegroundWindow()),
              number(GetActiveWindow()), flash_on, flash_off, cursor[0] ? cursor : "none", hits, activates,
              client_presses, frame_presses, menus);
    line(text);
    armed = 0;
}
static LRESULT CALLBACK main_procedure(HWND w, UINT message, WPARAM wp, LPARAM lp)
{
    if (armed)
    {
        if (message == WM_SETCURSOR && lstrlenA(cursor) < 100)
        {
            char one[24];
            wsprintfA(one, "%s%d/%x", cursor[0] ? ";" : "", (int)(short)LOWORD(lp), HIWORD(lp));
            lstrcatA(cursor, one);
        }
        if (message == WM_NCHITTEST)
            ++hits;
        if (message == WM_MOUSEACTIVATE)
            ++activates;
        if (message == WM_LBUTTONDOWN)
            ++client_presses;
        if (message == WM_NCLBUTTONDOWN)
            ++frame_presses;
        if (message == WM_INITMENU)
            ++menus;
    }
    return DefWindowProcA(w, message, wp, lp);
}
static LRESULT CALLBACK other_procedure(HWND w, UINT message, WPARAM wp, LPARAM lp)
{
    if (message == WM_DESTROY)
        PostQuitMessage(0);
    return DefWindowProcA(w, message, wp, lp);
}

/* The steps, one per tick of the box's timer, 1.5 s apart. */
static int step;
static void other_caption(void)
{
    RECT r;
    GetWindowRect(other, &r);
    mouse((r.left + r.right) / 2, r.top + GetSystemMetrics(SM_CYCAPTION) / 2 + 4, TRUE);
}
static void tick(HWND dialog)
{
    RECT r;
    char text[100];
    GetWindowRect(main_window, &r);
    switch (step++)
    {
    case 0:
        wsprintfA(text, "start=%d,%d,%d", number(GetForegroundWindow()), number(GetActiveWindow()),
                  IsWindowEnabled(main_window) != 0);
        line(text);
        other_caption();
        break;
    case 1:
        wsprintfA(text, "other=%d", number(GetForegroundWindow()));
        line(text);
        arm();
        mouse(r.right - 40, r.top + 80, TRUE);
        break;
    case 2:
        report("client");
        other_caption();
        break;
    case 3:
        arm();
        mouse(r.left + 120, r.top + GetSystemMetrics(SM_CYCAPTION) / 2 + 4, TRUE);
        break;
    case 4:
        report("caption");
        other_caption();
        break;
    case 5:
        arm();
        mouse(r.left + 22, r.top + GetSystemMetrics(SM_CYCAPTION) + GetSystemMetrics(SM_CYMENU) / 2 + 4, TRUE);
        break;
    case 6:
        report("menu");
        keybd_event(VK_ESCAPE, 1, 0, 0);
        keybd_event(VK_ESCAPE, 1, KEYEVENTF_KEYUP, 0);
        keybd_event(VK_ESCAPE, 1, 0, 0);
        keybd_event(VK_ESCAPE, 1, KEYEVENTF_KEYUP, 0);
        break;
    default:
        KillTimer(dialog, 1);
        EndDialog(dialog, 1);
    }
}
static INT_PTR CALLBACK dialog_procedure(HWND dialog, UINT message, WPARAM wp, LPARAM lp)
{
    (void)lp;
    if (message == WM_INITDIALOG)
    {
        box = dialog;
        SetWindowPos(dialog, 0, 60, 180, 220, 110, SWP_NOZORDER);
        SetTimer(dialog, 1, 1500, 0);
        return TRUE;
    }
    if (message == WM_NCACTIVATE && armed)
    {
        if (wp)
            ++flash_on;
        else
            ++flash_off;
    }
    if (message == WM_TIMER && wp == 1)
        tick(dialog);
    return FALSE;
}

static void run_other(void)
{
    WNDCLASSA c;
    MSG m;
    ZeroMemory(&c, sizeof c);
    c.lpfnWndProc = other_procedure;
    c.hInstance = GetModuleHandleA(0);
    c.hCursor = LoadCursorA(0, IDC_ARROW);
    c.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    c.lpszClassName = "DisClickOther";
    RegisterClassA(&c);
    CreateWindowExA(0, c.lpszClassName, "Other", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 400, 40, 220, 160, 0, 0,
                    c.hInstance, 0);
    while (GetMessageA(&m, 0, 0, 0) > 0)
    {
        TranslateMessage(&m);
        DispatchMessageA(&m);
    }
    ExitProcess(0);
}

void mainCRTStartup(void)
{
    static DWORD storage[32];
    WORD *template = (WORD *)storage;
    WNDCLASSA c;
    STARTUPINFOA start;
    PROCESS_INFORMATION process;
    HMENU bar, file;
    char command[300];
    const char *arguments = GetCommandLineA();
    DLGTEMPLATE *t = (DLGTEMPLATE *)template;
    int i;
    for (i = 0; arguments[i]; ++i)
        if (!lstrcmpiA(arguments + i, "other"))
            run_other();
    CreateDirectoryA("C:\\DISCLICK", 0);
    out = CreateFileA("C:\\DISCLICK\\RESULT.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    serial = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    ZeroMemory(&c, sizeof c);
    c.lpfnWndProc = main_procedure;
    c.hInstance = GetModuleHandleA(0);
    c.hCursor = LoadCursorA(0, IDC_ARROW);
    c.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    c.lpszClassName = "DisClickMain";
    RegisterClassA(&c);
    bar = CreateMenu();
    file = CreatePopupMenu();
    AppendMenuA(file, MF_STRING, 100, "&Close");
    AppendMenuA(bar, MF_POPUP, (UINT_PTR)file, "&File");
    main_window = CreateWindowExA(0, c.lpszClassName, "Main", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 20, 20, 340, 240, 0,
                                  bar, c.hInstance, 0);
    UpdateWindow(main_window);
    ZeroMemory(&start, sizeof start);
    start.cb = sizeof start;
    GetModuleFileNameA(0, command, 250);
    lstrcatA(command, " other");
    if (CreateProcessA(0, command, 0, 0, FALSE, 0, 0, 0, &start, &process))
    {
        WaitForInputIdle(process.hProcess, 10000);
        CloseHandle(process.hProcess);
        CloseHandle(process.hThread);
    }
    for (i = 0; i < 100 && !(other = FindWindowA("DisClickOther", 0)); ++i)
        Sleep(100);
    SetForegroundWindow(main_window);
    t->style = DS_MODALFRAME | WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE;
    t->cx = 120;
    t->cy = 50;
    /* After the nine words of DLGTEMPLATE: no menu, the dialog class, the
       title "Box". */
    template[11] = 'B';
    template[12] = 'o';
    template[13] = 'x';
    DialogBoxIndirectParamA(c.hInstance, t, main_window, dialog_procedure, 0);
    line("done=1");
    PostMessageA(other, WM_CLOSE, 0, 0);
    if (serial != INVALID_HANDLE_VALUE)
    {
        DWORD n;
        WriteFile(serial, "MEASURE_DONE\r\n", 14, &n, 0);
    }
    CloseHandle(out);
    DestroyWindow(main_window);
    ExitProcess(0);
}
