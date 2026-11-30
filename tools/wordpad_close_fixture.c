/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * WordPad closed in the usual ways (tools/test_wordpad_close_host.py).
 *
 * For each case the fixture starts WordPad, with no file ("new"), with a
 * text file ("file"), with no file and a letter typed into it ("changed"),
 * or with CreateProcess(path, NULL) ("noargs": the command line is the path,
 * unquoted, so WordPad looks for the file "Files\Accessories\WORDPAD.EXE"
 * and says it cannot find it); with "switch" it takes the foreground to a
 * window of its own and gives it back to WordPad; then it closes WordPad:
 *
 *   post   PostMessage WM_CLOSE            exit   WM_COMMAND ID_APP_EXIT
 *   box    a mouse click on the close box  altf4  Alt+F4 on the keyboard
 *
 * A changed document asks whether to save it; the fixture answers No (a
 * box with no No button: the first of OK, Cancel). It writes
 * "<close>.<document>[.switch]=<seen>,<front>,<asked>,<end>": seen the
 * visible windows of WordPad before the close (F its frame, D a dialog or
 * message box), front 1 when WordPad's frame was in front before the close,
 * asked 1 when a dialog showed after the close, end "exit<code>" when the
 * process ended in 8 seconds, otherwise "open:<title>" with the title of a
 * window WordPad still shows (the fixture then ends it).
 *
 * "cmdline=" is the command line a copy of the fixture in C:\WPCLOSE\A B
 * reads with GetCommandLine when it is started with CreateProcess(path,
 * NULL), "cmdline.given=" when started with (path, "x y"), "cmdline.empty="
 * with (path, ""); "cmdline.plain=" the fixture itself, a path without a
 * space, with NULL, and "cmdline.short=" the copy by its short name.
 *
 * C:\WPCLOSE\RESULT.TXT and COM1 get the lines, the last on COM1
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
    lstrcpynA(row, text, 296);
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
        MsgWaitForMultipleObjects(0, 0, FALSE, 20, QS_ALLINPUT);
    }
}
static void number(char *to, unsigned value, int hex)
{
    char digits[16];
    int n = 0;
    do
    {
        unsigned d = hex ? value % 16 : value % 10;
        digits[n++] = (char)(d < 10 ? '0' + d : 'A' + d - 10);
        value = hex ? value / 16 : value / 10;
    } while (value);
    to += lstrlenA(to);
    while (n)
        *to++ = digits[--n];
    *to = 0;
}

static HWND window;
static DWORD wordpad_id;
static HWND found;
static const char *wanted_class;
static BOOL CALLBACK top_of_process(HWND w, LPARAM dialog)
{
    DWORD id = 0;
    char name[64];
    GetWindowThreadProcessId(w, &id);
    if (id != wordpad_id || !IsWindowVisible(w))
        return TRUE;
    GetClassNameA(w, name, sizeof name);
    if (dialog ? !lstrcmpA(name, "#32770") : lstrcmpA(name, "#32770") != 0)
    {
        found = w;
        return FALSE;
    }
    return TRUE;
}
static HWND find_top(int dialog)
{
    found = 0;
    EnumWindows(top_of_process, dialog);
    return found;
}
static BOOL CALLBACK child_of_class(HWND w, LPARAM unused)
{
    char name[64];
    (void)unused;
    GetClassNameA(w, name, sizeof name);
    name[8] = 0;
    if (!lstrcmpiA(name, wanted_class))
    {
        found = w;
        return FALSE;
    }
    return TRUE;
}
static void bring(HWND to)
{
    int tries;
    for (tries = 0; tries < 10 && GetForegroundWindow() != to; ++tries)
    {
        HWND now = GetForegroundWindow();
        DWORD other = now ? GetWindowThreadProcessId(now, 0) : 0;
        if (other && other != GetCurrentThreadId())
            AttachThreadInput(GetCurrentThreadId(), other, TRUE);
        SetForegroundWindow(to);
        if (other && other != GetCurrentThreadId())
            AttachThreadInput(GetCurrentThreadId(), other, FALSE);
        pump(300);
    }
}
static void click_close_box(HWND w)
{
    RECT r;
    int x, y, step, cx = GetSystemMetrics(SM_CXSCREEN), cy = GetSystemMetrics(SM_CYSCREEN);
    GetWindowRect(w, &r);
    y = r.top + GetSystemMetrics(SM_CYFRAME) + GetSystemMetrics(SM_CYCAPTION) / 2;
    x = r.right - GetSystemMetrics(SM_CXFRAME) - 4;
    for (step = 0; step < 20; ++step, x -= 2)
        if (SendMessageA(w, WM_NCHITTEST, 0, MAKELPARAM(x, y)) == HTCLOSE)
            break;
    x -= 3;
    mouse_event(MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE, x * 65535 / (cx - 1), y * 65535 / (cy - 1), 0, 0);
    pump(150);
    mouse_event(MOUSEEVENTF_LEFTDOWN, 0, 0, 0, 0);
    pump(100);
    mouse_event(MOUSEEVENTF_LEFTUP, 0, 0, 0, 0);
}

static int child_close(HWND dialog)
{
    static const int order[] = {IDNO, IDOK, IDCANCEL};
    int i;
    for (i = 0; i < 3; ++i)
        if (GetDlgItem(dialog, order[i]))
        {
            PostMessageA(GetDlgItem(dialog, order[i]), BM_CLICK, 0, 0);
            return 1;
        }
    return 0;
}

static void run_case(const char *close, const char *document, int with_switch)
{
    char command[MAX_PATH + 80], row[300];
    STARTUPINFOA start;
    PROCESS_INFORMATION process;
    HWND frame = 0, dialog = 0;
    int tries, asked = 0, front;
    DWORD code = 0;
    lstrcpyA(command, "\"C:\\Program Files\\Accessories\\WORDPAD.EXE\"");
    if (!lstrcmpA(document, "file"))
        lstrcatA(command, " C:\\WPCLOSE\\DOC.TXT");
    ZeroMemory(&start, sizeof start);
    start.cb = sizeof start;
    lstrcpyA(row, close);
    lstrcatA(row, ".");
    lstrcatA(row, document);
    if (with_switch)
        lstrcatA(row, ".switch");
    lstrcatA(row, "=");
    if (!lstrcmpA(document, "noargs") ? !CreateProcessA("C:\\Program Files\\Accessories\\WORDPAD.EXE", 0, 0, 0, FALSE, 0,
                                                       0, 0, &start, &process)
                                     : !CreateProcessA(0, command, 0, 0, FALSE, 0, 0, 0, &start, &process))
    {
        lstrcatA(row, "nostart");
        line(row);
        return;
    }
    wordpad_id = process.dwProcessId;
    WaitForInputIdle(process.hProcess, 15000);
    for (tries = 0; tries < (lstrcmpA(document, "noargs") ? 75 : 25) && !frame; ++tries)
    {
        frame = find_top(0);
        if (!frame)
            pump(200);
    }
    pump(800);
    if (!frame)
        frame = find_top(0);
    lstrcatA(row, frame ? "F" : "");
    lstrcatA(row, find_top(1) ? "D" : "");
    lstrcatA(row, frame || find_top(1) ? "," : "-,");
    if (frame && !lstrcmpA(document, "changed"))
    {
        found = 0;
        wanted_class = "RichEdit";
        EnumChildWindows(frame, child_of_class, 0);
        if (found)
            PostMessageA(found, WM_CHAR, 'x', 1);
        pump(500);
    }
    if (frame && with_switch)
    {
        bring(window);
        pump(500);
        bring(frame);
        pump(500);
    }
    else if (frame)
        bring(frame);
    front = frame && GetForegroundWindow() == frame;
    if (frame)
    {
        if (!lstrcmpA(close, "post"))
            PostMessageA(frame, WM_CLOSE, 0, 0);
        else if (!lstrcmpA(close, "exit"))
            PostMessageA(frame, WM_COMMAND, 0xE141, 0);
        else if (!lstrcmpA(close, "box"))
            click_close_box(frame);
        else
        {
            keybd_event(VK_MENU, 0x38, 0, 0);
            keybd_event(VK_F4, 0x3E, 0, 0);
            keybd_event(VK_F4, 0x3E, KEYEVENTF_KEYUP, 0);
            keybd_event(VK_MENU, 0x38, KEYEVENTF_KEYUP, 0);
        }
    }
    for (tries = 0; tries < 400; ++tries)
    {
        if (WaitForSingleObject(process.hProcess, 0) == WAIT_OBJECT_0)
            break;
        if ((dialog = find_top(1)) != 0)
        {
            asked = 1;
            pump(300);
            if (IsWindow(dialog) && child_close(dialog))
                pump(300);
        }
        pump(20);
    }
    lstrcatA(row, front ? "1," : "0,");
    lstrcatA(row, asked ? "1," : "0,");
    if (WaitForSingleObject(process.hProcess, 0) == WAIT_OBJECT_0)
    {
        GetExitCodeProcess(process.hProcess, &code);
        lstrcatA(row, "exit");
        number(row, code, 1);
    }
    else
    {
        char title[80];
        HWND still = find_top(1);
        if (!still)
            still = find_top(0);
        title[0] = 0;
        if (still)
            GetWindowTextA(still, title, sizeof title);
        lstrcatA(row, "open:");
        lstrcatA(row, title);
        TerminateProcess(process.hProcess, 1);
        WaitForSingleObject(process.hProcess, 5000);
    }
    line(row);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    pump(500);
}

static void command_line(const char *name, const char *path, char *given)
{
    char self[MAX_PATH], row[300], text[200];
    STARTUPINFOA start;
    PROCESS_INFORMATION process;
    HANDLE file;
    DWORD n = 0;
    GetModuleFileNameA(0, self, sizeof self);
    CreateDirectoryA("C:\\WPCLOSE\\A B", 0);
    CopyFileA(self, "C:\\WPCLOSE\\A B\\WPCLOSE.EXE", FALSE);
    /* the fixture in C:\WPCLOSE as well, where it is not started from there */
    CopyFileA(self, "C:\\WPCLOSE\\WPCLOSE.EXE", TRUE);
    DeleteFileA("C:\\WPCLOSE\\CMDLINE.TXT");
    CloseHandle(CreateFileA("C:\\WPCLOSE\\CHILD.FLG", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0));
    ZeroMemory(&start, sizeof start);
    start.cb = sizeof start;
    lstrcpyA(row, name);
    lstrcatA(row, "=");
    if (CreateProcessA(path, given, 0, 0, FALSE, 0, 0, 0, &start, &process))
    {
        WaitForSingleObject(process.hProcess, 10000);
        DeleteFileA("C:\\WPCLOSE\\CHILD.FLG");
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
        file = CreateFileA("C:\\WPCLOSE\\CMDLINE.TXT", GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
        if (file != INVALID_HANDLE_VALUE)
        {
            ReadFile(file, text, sizeof text - 1, &n, 0);
            CloseHandle(file);
        }
        text[n] = 0;
        lstrcatA(row, "[");
        lstrcatA(row, text);
        lstrcatA(row, "]");
    }
    else
        lstrcatA(row, "nostart");
    DeleteFileA("C:\\WPCLOSE\\CHILD.FLG");
    line(row);
}

void mainCRTStartup(void)
{
    static const char *closes[] = {"post", "exit", "box", "altf4"};
    static const char *documents[] = {"new", "file", "changed", "noargs"};
    WNDCLASSA c;
    HANDLE doc, marker;
    DWORD n;
    unsigned i, j, k;
    char given[8];
    if (GetFileAttributesA("C:\\WPCLOSE\\CHILD.FLG") != INVALID_FILE_ATTRIBUTES)
    {
        /* the copy in C:\WPCLOSE\A B: its command line */
        HANDLE file = CreateFileA("C:\\WPCLOSE\\CMDLINE.TXT", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
        WriteFile(file, GetCommandLineA(), lstrlenA(GetCommandLineA()), &n, 0);
        CloseHandle(file);
        ExitProcess(0);
    }
    CreateDirectoryA("C:\\WPCLOSE", 0);
    out = CreateFileA("C:\\WPCLOSE\\RESULT.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    serial = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    doc = CreateFileA("C:\\WPCLOSE\\DOC.TXT", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
    WriteFile(doc, "A line of text.\r\n", 17, &n, 0);
    CloseHandle(doc);
    SystemParametersInfoA(SPI_SETFOREGROUNDLOCKTIMEOUT, 0, 0, 0);
    ZeroMemory(&c, sizeof c);
    c.lpfnWndProc = DefWindowProcA;
    c.hInstance = GetModuleHandleA(0);
    c.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    c.hCursor = LoadCursorA(0, (LPCSTR)IDC_ARROW);
    c.lpszClassName = "WordPadCloseFixture";
    RegisterClassA(&c);
    window = CreateWindowExA(0, c.lpszClassName, "Fixture", WS_OVERLAPPEDWINDOW, 500, 380, 260, 180, 0, 0,
                             c.hInstance, 0);
    ShowWindow(window, SW_SHOW);
    pump(500);
    line("start=1");
    command_line("cmdline", "C:\\WPCLOSE\\A B\\WPCLOSE.EXE", 0);
    lstrcpyA(given, "x y");
    command_line("cmdline.given", "C:\\WPCLOSE\\A B\\WPCLOSE.EXE", given);
    given[0] = 0;
    command_line("cmdline.empty", "C:\\WPCLOSE\\A B\\WPCLOSE.EXE", given);
    command_line("cmdline.plain", "C:\\WPCLOSE\\WPCLOSE.EXE", 0);
    command_line("cmdline.short", "C:\\WPCLOSE\\AB~1\\WPCLOSE.EXE", 0);
    for (i = 0; i < sizeof closes / sizeof *closes; ++i)
        for (j = 0; j < sizeof documents / sizeof *documents; ++j)
            for (k = 0; k < 2; ++k)
                run_case(closes[i], documents[j], (int)k);
    line("done=1");
    if (serial != INVALID_HANDLE_VALUE)
        WriteFile(serial, "MEASURE_DONE\r\n", 14, &n, 0);
    CloseHandle(out);
    marker = CreateFileA("C:\\WPCLOSE\\DONE.TXT", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
    CloseHandle(marker);
    ExitProcess(0);
}
