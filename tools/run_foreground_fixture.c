/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 Andreas Horvath
 *
 * A program started from the shell's Run box comes to the front
 * (tools/test_run_foreground_host.py).
 *
 * The program opens Explorer's Run box (the taskbar's command 401, Start >
 * Run...), puts a command line into its field and presses Enter with
 * keybd_event (down, 30 ms, up, as a keyboard does). The command starts a copy of this program
 * ("child"), which shows a window and writes after three seconds whether its
 * window is the foreground and the active one, and the class of the
 * foreground window. Twice: a child that shows its window at once, and one
 * that waits 2.5 seconds first, the way a program starts on a busy machine.
 *
 *   fast=foreground,active,class     slow=foreground,active,class
 *
 * C:\RUNFG\RESULT.TXT gets the lines and COM1 too, the last on COM1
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

static void put(const char *line)
{
    DWORD n;
    HANDLE out = CreateFileA("C:\\RUNFG\\RESULT.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, OPEN_ALWAYS, 0, 0);
    if (out != INVALID_HANDLE_VALUE)
    {
        SetFilePointer(out, 0, 0, FILE_END);
        WriteFile(out, line, lstrlenA(line), &n, 0);
        CloseHandle(out);
    }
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
static void key(BYTE vk, DWORD flags)
{
    keybd_event(vk, (BYTE)MapVirtualKeyA(vk, 0), flags, 0);
}

static void child(const char *name, DWORD wait)
{
    WNDCLASSA c;
    HWND w, front;
    char line[200], klass[64] = "";
    Sleep(wait);
    ZeroMemory(&c, sizeof c);
    c.lpfnWndProc = DefWindowProcA;
    c.hInstance = GetModuleHandleA(0);
    c.hCursor = LoadCursorA(0, IDC_ARROW);
    c.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    c.lpszClassName = "RunForeground";
    RegisterClassA(&c);
    w = CreateWindowExA(0, "RunForeground", name, WS_OVERLAPPEDWINDOW, 100, 100, 300, 200, 0, 0, c.hInstance, 0);
    ShowWindow(w, SW_SHOWNORMAL);
    UpdateWindow(w);
    pump(3000);
    front = GetForegroundWindow();
    GetClassNameA(front, klass, sizeof klass);
    wsprintfA(line, "%s=%d,%d,%s\r\n", name, front == w, GetActiveWindow() == w, klass);
    put(line);
    DestroyWindow(w);
}

static int run(const char *argument)
{
    HWND box = 0, field;
    char command[MAX_PATH + 16], self[MAX_PATH];
    int i;
    GetModuleFileNameA(0, self, sizeof self);
    wsprintfA(command, "%s %s", self, argument);
    /* Start > Run...: the taskbar's command 401. */
    PostMessageA(FindWindowA("Shell_TrayWnd", 0), WM_COMMAND, 401, 0);
    for (i = 0; i < 600 && !box; ++i) /* a minute: a slow machine still starts the shell */
    {
        pump(100);
        box = FindWindowA("#32770", "Run");
        if (box && !IsWindowVisible(box))
            box = 0;
    }
    if (!box)
        return 0;
    pump(1000);
    /* The field of the box's combo box, and the box told of the change,
       which enables its OK button. */
    {
        HWND combo = FindWindowExA(box, 0, "ComboBox", 0);
        field = combo ? FindWindowExA(combo, 0, "Edit", 0) : 0;
        if (!combo)
            return 0;
        SendMessageA(field ? field : combo, WM_SETTEXT, 0, (LPARAM)command);
        SendMessageA(box, WM_COMMAND, MAKEWPARAM(GetDlgCtrlID(combo), CBN_EDITCHANGE), (LPARAM)combo);
    }
    pump(500);
    /* Enter is for the box: on a busy machine the shell may still be at the
       end of its start, with another window in front. */
    for (i = 0; i < 600 && GetForegroundWindow() != box; ++i)
        pump(100);
    if (i)
    {
        char line[160], klass[64] = "";
        GetClassNameA(GetForegroundWindow(), klass, sizeof klass);
        wsprintfA(line, "%s.box=%d,%s\r\n", argument, i, klass);
        put(line);
    }
    if (GetForegroundWindow() != box)
        return 0;
    key(VK_RETURN, 0);
    Sleep(30);
    key(VK_RETURN, KEYEVENTF_KEYUP);
    return 1;
}

static int has_line(const char *name)
{
    char text[1024];
    DWORD n = 0;
    HANDLE in = CreateFileA("C:\\RUNFG\\RESULT.TXT", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, 0, OPEN_EXISTING,
                            0, 0);
    int length = lstrlenA(name), i, k;
    if (in == INVALID_HANDLE_VALUE)
        return 0;
    ReadFile(in, text, sizeof text - 1, &n, 0);
    CloseHandle(in);
    text[n] = 0;
    for (i = 0; i + length < (int)n; ++i)
    {
        for (k = 0; k < length && text[i + k] == name[k]; ++k)
            ;
        if (k == length && text[i + length] == '=')
            return 1;
    }
    return 0;
}

void mainCRTStartup(void)
{
    const char *p;
    int i;
    for (p = GetCommandLineA(); *p; ++p)
    {
        if (!lstrcmpA(p, " fast"))
        {
            child("fast", 0);
            ExitProcess(0);
        }
        if (!lstrcmpA(p, " slow"))
        {
            child("slow", 2500);
            ExitProcess(0);
        }
    }
    CreateDirectoryA("C:\\RUNFG", 0);
    DeleteFileA("C:\\RUNFG\\RESULT.TXT");
    /* The shell first, and quiet. */
    for (i = 0; i < 600 && !FindWindowA("Shell_TrayWnd", 0); ++i)
        Sleep(100);
    pump(5000);
    if (run("fast"))
        for (i = 0; i < 300 && !has_line("fast"); ++i)
            pump(100);
    else
        put("fast=no run box\r\n");
    pump(2000);
    if (run("slow"))
        for (i = 0; i < 300 && !has_line("slow"); ++i)
            pump(100);
    else
        put("slow=no run box\r\n");
    put("done=1\r\n");
    {
        HANDLE com = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
        if (com != INVALID_HANDLE_VALUE)
        {
            char text[1024];
            DWORD n = 0;
            HANDLE in = CreateFileA("C:\\RUNFG\\RESULT.TXT", GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
            if (in != INVALID_HANDLE_VALUE)
            {
                ReadFile(in, text, sizeof text, &n, 0);
                CloseHandle(in);
                WriteFile(com, text, n, &n, 0);
            }
            WriteFile(com, "MEASURE_DONE\r\n", 14, &n, 0);
            CloseHandle(com);
        }
    }
    ExitProcess(0);
}
