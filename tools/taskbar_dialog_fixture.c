/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Whether two dialogs of Windows' own programs get a taskbar button of their
 * own (tools/test_taskbar_dialog_host.py, docs/ACTIVATION-QUEUES.md).
 *
 * Under Explorer: Calculator in its scientific view (WIN.INI [SciCalc]
 * layout=0), its Sta button pressed (BM_CLICK on the button with ID 84),
 * which opens the Statistics
 * Box; Disk Defragmenter started with /SAGESET:1, which opens its Scheduled
 * Settings. For each the program counts the items of the taskbar's tab
 * control before and after the dialog showed and writes the dialog's look:
 *
 *   NAME=buttons_before,buttons_after,style,exstyle,owner,parent
 *        owner: 0 none, 1 the program's main window, 2 another window
 *   NAME.main=style,exstyle      the program's main window (Calculator)
 *
 * C:\TASKDLG\RESULT.TXT and COM1 get the lines, the last on COM1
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
    char row[200];
    lstrcpyA(row, text);
    lstrcatA(row, "\r\n");
    if (out != INVALID_HANDLE_VALUE)
        WriteFile(out, row, lstrlenA(row), &n, 0);
    if (serial != INVALID_HANDLE_VALUE)
        WriteFile(serial, row, lstrlenA(row), &n, 0);
}
static void pump(DWORD milliseconds)
{
    MSG m;
    DWORD end = GetTickCount() + milliseconds;
    while ((int)(GetTickCount() - end) < 0)
    {
        while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&m);
            DispatchMessageA(&m);
        }
        MsgWaitForMultipleObjects(0, 0, FALSE, 50, QS_ALLINPUT);
    }
}

/* The taskbar's buttons: the tab control of MSTaskSwWClass. */
static HWND tabs(void)
{
    HWND tray = FindWindowA("Shell_TrayWnd", 0), bar, task;
    if (!tray)
        return 0;
    bar = FindWindowExA(tray, 0, "ReBarWindow32", 0);
    task = FindWindowExA(bar ? bar : tray, 0, "MSTaskSwWClass", 0);
    return task ? FindWindowExA(task, 0, "SysTabControl32", 0) : 0;
}
static int buttons(void)
{
    HWND t = tabs();
    return t ? (int)SendMessageA(t, 0x1304 /* TCM_GETITEMCOUNT */, 0, 0) : -1;
}

static HWND wait_window(const char *klass, const char *title, int tenths)
{
    HWND h = 0;
    int i;
    for (i = 0; i < tenths; ++i)
    {
        h = FindWindowA(klass, title);
        if (h && IsWindowVisible(h))
            return h;
        pump(100);
    }
    return 0;
}
static void describe(const char *name, HWND dialog, HWND main, int before)
{
    char text[200];
    HWND owner = GetWindow(dialog, GW_OWNER);
    pump(1500);
    wsprintfA(text, "%s=%d,%d,%08lx,%08lx,%d,%d", name, before, buttons(), GetWindowLongA(dialog, GWL_STYLE),
              GetWindowLongA(dialog, GWL_EXSTYLE), !owner ? 0 : owner == main ? 1 : 2,
              !GetParent(dialog) ? 0 : GetParent(dialog) == main ? 1 : 2);
    line(text);
}

void mainCRTStartup(void)
{
    HWND calc, sta, stats, defrag;
    char text[200];
    int before, i;
    CreateDirectoryA("C:\\TASKDLG", 0);
    out = CreateFileA("C:\\TASKDLG\\RESULT.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    serial = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    for (i = 0; i < 600 && !tabs(); ++i)
        Sleep(100);
    pump(3000);

    WriteProfileStringA("SciCalc", "layout", "0");
    before = buttons();
    WinExec("CALC.EXE", SW_SHOWNORMAL);
    calc = wait_window("SciCalc", 0, 150);
    pump(1500);
    /* Calculator draws its buttons itself; Sta is the one with ID 84. */
    sta = calc ? GetDlgItem(calc, 84) : 0;
    if (!calc || !sta)
    {
        HWND child;
        int n = 0;
        wsprintfA(text, "stats=no %s", calc ? "Sta" : "calculator");
        line(text);
        for (child = calc ? GetWindow(calc, GW_CHILD) : 0; child && n < 12; child = GetWindow(child, GW_HWNDNEXT), ++n)
        {
            char t[32];
            GetWindowTextA(child, t, sizeof t);
            wsprintfA(text, "stats.child=%d,%s", GetDlgCtrlID(child), t);
            line(text);
        }
    }
    else
    {
        wsprintfA(text, "stats.main=%08lx,%08lx", GetWindowLongA(calc, GWL_STYLE), GetWindowLongA(calc, GWL_EXSTYLE));
        line(text);
        before = buttons();
        PostMessageA(sta, BM_CLICK, 0, 0);
        stats = wait_window(0, "Statistics Box", 100);
        if (!stats)
            line("stats=no box");
        else
        {
            describe("stats", stats, calc, before);
            PostMessageA(stats, WM_CLOSE, 0, 0);
        }
        pump(500);
        PostMessageA(calc, WM_CLOSE, 0, 0);
        pump(1500);
    }

    before = buttons();
    WinExec("DEFRAG.EXE /SAGESET:1", SW_SHOWNORMAL);
    defrag = 0;
    for (i = 0; i < 150 && !defrag; ++i)
    {
        HWND h;
        char title[128];
        pump(100);
        for (h = GetTopWindow(0); h; h = GetWindow(h, GW_HWNDNEXT))
        {
            GetWindowTextA(h, title, sizeof title);
            if (IsWindowVisible(h) && title[0] == 'S' && title[1] == 'c' && title[2] == 'h')
            {
                defrag = h;
                break;
            }
        }
    }
    if (!defrag)
        line("schedule=no dialog");
    else
    {
        GetWindowTextA(defrag, text, 100);
        describe("schedule", defrag, 0, before);
        PostMessageA(defrag, WM_COMMAND, IDCANCEL, 0);
        pump(1500);
    }
    WriteProfileStringA("SciCalc", "layout", "1");
    line("done=1");
    CloseHandle(CreateFileA("C:\\TASKDLG\\DONE.TXT", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0));
    if (serial != INVALID_HANDLE_VALUE)
    {
        DWORD n;
        WriteFile(serial, "MEASURE_DONE\r\n", 14, &n, 0);
    }
    CloseHandle(out);
    ExitProcess(0);
}
