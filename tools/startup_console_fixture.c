/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * A console program that writes what its console looks like
 * (tools/startup_flags_fixture.c starts it with the flags of STARTUPINFO;
 * tools/test_startup_flags_host.py). One line into C:\MEAS\CONSIZE.TXT each:
 *
 *   startup=FLAGS xcount=N ycount=N fill=A show=N
 *   buffer=WxH cursor=X,Y attr=A window=L,T,R,B max=WxH largest=WxH
 *   cells=A,A           the attribute of the first and the last cell
 *   written=A           the attribute of a character written now
 *   window=CLASS L,T,R,B iconic=N zoomed=N visible=N   the console's window
 *   end
 */
#include <windows.h>

void *memset(void *p, int c, unsigned n)
{
    unsigned char *q = p;
    while (n--)
        *q++ = (unsigned char)c;
    return p;
}

static HANDLE out = INVALID_HANDLE_VALUE;
static void line(const char *text)
{
    DWORD n;
    WriteFile(out, text, lstrlenA(text), &n, 0);
    WriteFile(out, "\r\n", 2, &n, 0);
}

void mainCRTStartup(void)
{
    char text[400], title[64];
    STARTUPINFOA info;
    CONSOLE_SCREEN_BUFFER_INFO buffer;
    HANDLE screen = GetStdHandle(STD_OUTPUT_HANDLE);
    COORD at, largest;
    WORD first = 0, last = 0, written = 0;
    DWORD n;
    HWND window = 0;
    int i;
    out = CreateFileA("C:\\MEAS\\CONSIZE.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    memset(&info, 0, sizeof info);
    info.cb = sizeof info;
    GetStartupInfoA(&info);
    wsprintfA(text, "startup=%lx xcount=%lu ycount=%lu fill=%lx show=%u", info.dwFlags, info.dwXCountChars,
              info.dwYCountChars, info.dwFillAttribute, info.wShowWindow);
    line(text);
    memset(&buffer, 0, sizeof buffer);
    GetConsoleScreenBufferInfo(screen, &buffer);
    largest = GetLargestConsoleWindowSize(screen);
    wsprintfA(text, "buffer=%dx%d cursor=%d,%d attr=%x window=%d,%d,%d,%d max=%dx%d largest=%dx%d", buffer.dwSize.X,
              buffer.dwSize.Y, buffer.dwCursorPosition.X, buffer.dwCursorPosition.Y, buffer.wAttributes,
              buffer.srWindow.Left, buffer.srWindow.Top, buffer.srWindow.Right, buffer.srWindow.Bottom,
              buffer.dwMaximumWindowSize.X, buffer.dwMaximumWindowSize.Y, largest.X, largest.Y);
    line(text);
    at.X = 0, at.Y = 0;
    ReadConsoleOutputAttribute(screen, &first, 1, at, &n);
    at.X = buffer.dwSize.X - 1, at.Y = buffer.dwSize.Y - 1;
    ReadConsoleOutputAttribute(screen, &last, 1, at, &n);
    wsprintfA(text, "cells=%x,%x", first, last);
    line(text);
    at = buffer.dwCursorPosition;
    WriteConsoleA(screen, "x", 1, &n, 0);
    ReadConsoleOutputAttribute(screen, &written, 1, at, &n);
    wsprintfA(text, "written=%x", written);
    line(text);
    wsprintfA(title, "NEOCON %lu", GetCurrentProcessId());
    SetConsoleTitleA(title);
    for (i = 0; i < 40 && !window; ++i)
    {
        window = FindWindowA(0, title);
        if (!window)
            Sleep(100);
    }
    if (window)
    {
        char name[64];
        RECT r;
        GetClassNameA(window, name, sizeof name);
        GetWindowRect(window, &r);
        wsprintfA(text, "window=%s %d,%d,%d,%d iconic=%d zoomed=%d visible=%d", name, r.left, r.top, r.right,
                  r.bottom, IsIconic(window) != 0, IsZoomed(window) != 0, IsWindowVisible(window) != 0);
    }
    else
        lstrcpyA(text, "window=none");
    line(text);
    line("end");
    CloseHandle(out);
    ExitProcess(0);
}
