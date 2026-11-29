/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 Andreas Horvath
 *
 * Task Manager starts, answers and ends (tools/test_taskman_host.py).
 *
 * TASKMAN.EXE subclasses its LISTBOX, a multi-column owner-drawn list with
 * WS_EX_CLIENTEDGE, and hands its WM_NCPAINT to the class procedure; it
 * paints that list before any other paint of the screen. The program starts
 * Task Manager and writes:
 *
 *   window=1     its window (MSTaskSwWClass) shows
 *   list=1       the window has its list
 *   answered=1   it answers a sent WM_NULL within five seconds: it reached
 *                its message loop
 *   closed=1     WM_CLOSE ends it within ten seconds
 *
 * C:\TASKMAN\RESULT.TXT and COM1 get the lines, the last on COM1
 * "MEASURE_DONE".
 */
#include <windows.h>

void *memset(void *p, int c, unsigned n)
{
    unsigned char *q = p;
    while (n--)
        *q++ = (unsigned char)c;
    return p;
}

void mainCRTStartup(void)
{
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    char command[] = "taskman.exe", line[200];
    HANDLE out, com;
    HWND w = 0;
    DWORD n, answer = 0;
    int i, answered = 0, closed = 0;
    CreateDirectoryA("C:\\TASKMAN", 0);
    out = CreateFileA("C:\\TASKMAN\\RESULT.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    com = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    ZeroMemory(&si, sizeof si);
    si.cb = sizeof si;
    ZeroMemory(&pi, sizeof pi);
    CreateProcessA(0, command, 0, 0, FALSE, 0, 0, 0, &si, &pi);
    for (i = 0; i < 200 && !(w && IsWindowVisible(w)); ++i)
    {
        Sleep(100);
        w = FindWindowA("MSTaskSwWClass", 0);
    }
    Sleep(1000);
    if (w)
        answered = SendMessageTimeoutA(w, WM_NULL, 0, 0, SMTO_ABORTIFHUNG, 5000, &answer) != 0;
    wsprintfA(line, "window=%d\r\nlist=%d\r\nanswered=%d\r\n", w && IsWindowVisible(w),
              w && FindWindowExA(w, 0, "ListBox", 0) != 0, answered);
    WriteFile(out, line, lstrlenA(line), &n, 0);
    if (com != INVALID_HANDLE_VALUE)
        WriteFile(com, line, lstrlenA(line), &n, 0);
    if (w)
        PostMessageA(w, WM_CLOSE, 0, 0);
    closed = pi.hProcess && WaitForSingleObject(pi.hProcess, 10000) == WAIT_OBJECT_0;
    wsprintfA(line, "closed=%d\r\ndone=1\r\n", closed);
    WriteFile(out, line, lstrlenA(line), &n, 0);
    if (com != INVALID_HANDLE_VALUE)
    {
        WriteFile(com, line, lstrlenA(line), &n, 0);
        WriteFile(com, "MEASURE_DONE\r\n", 14, &n, 0);
    }
    CloseHandle(out);
    ExitProcess(0);
}
