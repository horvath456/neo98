/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * How many USER timers a program gets (tools/test_timer_count_host.py,
 * docs/USER-TIMERS.md).
 *
 * SetTimer on one window with the IDs 1, 2, 3 and on until it fails or
 * 20000 are set, then all killed; the same without a window. Then 3000 on
 * the window again, and whether the last of them goes off.
 *
 *   window=COUNT,ERROR      timers on the window, GetLastError of the
 *                           failing call (0 when none failed)
 *   thread=COUNT,ERROR      timers without a window
 *   again=SET,FIRED         3000 timers after the kills, and WM_TIMER of
 *                           ID 3000 within two seconds (1/0)
 *
 * C:\TIMERCNT\RESULT.TXT and COM1 get the lines, the last on COM1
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

static UINT_PTR thread_ids[20001];
static int fired;
static LRESULT CALLBACK procedure(HWND w, UINT message, WPARAM wp, LPARAM lp)
{
    if (message == WM_TIMER && wp == 3000)
        fired = 1;
    return DefWindowProcA(w, message, wp, lp);
}

void mainCRTStartup(void)
{
    WNDCLASSA c;
    HWND w;
    char text[120];
    int count, i;
    DWORD error, end;
    MSG m;
    CreateDirectoryA("C:\\TIMERCNT", 0);
    out = CreateFileA("C:\\TIMERCNT\\RESULT.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    serial = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    ZeroMemory(&c, sizeof c);
    c.lpfnWndProc = procedure;
    c.hInstance = GetModuleHandleA(0);
    c.lpszClassName = "TimerCount";
    RegisterClassA(&c);
    w = CreateWindowExA(0, c.lpszClassName, "", WS_POPUP, 0, 0, 10, 10, 0, 0, c.hInstance, 0);

    error = 0;
    for (count = 0; count < 20000; ++count)
    {
        SetLastError(0);
        if (!SetTimer(w, count + 1, 60000, 0))
        {
            error = GetLastError();
            break;
        }
    }
    for (i = 1; i <= count; ++i)
        KillTimer(w, i);
    wsprintfA(text, "window=%d,%lu", count, error);
    line(text);

    error = 0;
    for (count = 0; count < 20000; ++count)
    {
        SetLastError(0);
        if (!(thread_ids[count] = SetTimer(0, 0, 60000, 0)))
        {
            error = GetLastError();
            break;
        }
    }
    for (i = 0; i < count; ++i)
        KillTimer(0, thread_ids[i]);
    wsprintfA(text, "thread=%d,%lu", count, error);
    line(text);

    for (count = 0; count < 3000; ++count)
        if (!SetTimer(w, count + 1, count + 1 == 3000 ? 100 : 60000, 0))
            break;
    end = GetTickCount() + 2000;
    while (!fired && (int)(GetTickCount() - end) < 0)
    {
        while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE))
            DispatchMessageA(&m);
        MsgWaitForMultipleObjects(0, 0, FALSE, 20, QS_ALLINPUT);
    }
    for (i = 1; i <= count; ++i)
        KillTimer(w, i);
    wsprintfA(text, "again=%d,%d", count, fired);
    line(text);
    DestroyWindow(w);
    line("done=1");
    if (serial != INVALID_HANDLE_VALUE)
    {
        DWORD n;
        WriteFile(serial, "MEASURE_DONE\r\n", 14, &n, 0);
    }
    CloseHandle(out);
    ExitProcess(0);
}
