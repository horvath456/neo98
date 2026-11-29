/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 Andreas Horvath
 *
 * Notepad with Word Wrap stored (tools/test_notepad_wrap_host.py).
 *
 * The program stores Notepad's Word Wrap (HKEY_CURRENT_USER\Software\
 * Microsoft\Notepad, fWrap = 1; Notepad then sends its edit
 * EM_FMTLINES(TRUE) when it starts), starts Notepad and writes after it
 * came: window=1 when it runs and its window shows, wrap=1 when its edit
 * wraps (no horizontal scroll bar), and the same again (alive, wrap2) after
 * Notepad was closed and started once more. Then it gives the edit a long
 * line and switches Word Wrap through Notepad's menu (menu=1 when it found
 * the item), twice: switched and back say whether Notepad still runs and
 * whether its edit wraps. The first line is the version of Windows
 * (windows=4.0 for Windows 95, 4.10 for Windows 98): the Notepad of
 * Windows 95 does not read Word Wrap from the registry.
 * C:\NPWRAP\RESULT.TXT and COM1 get the lines, the last on COM1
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

static HANDLE out = INVALID_HANDLE_VALUE, com = INVALID_HANDLE_VALUE;
static void put(const char *s)
{
    DWORD n;
    if (out != INVALID_HANDLE_VALUE)
        WriteFile(out, s, lstrlenA(s), &n, 0);
    if (com != INVALID_HANDLE_VALUE)
        WriteFile(com, s, lstrlenA(s), &n, 0);
}
static PROCESS_INFORMATION started;
/* Notepad started with its own process, so that the program sees whether it
   still runs. A Notepad that faults while it creates its window (in its
   WM_CREATE, where it sends EM_FMTLINES) keeps the window, hidden, under the
   box that reports the fault: it runs when its window shows. */
static void start_notepad(void)
{
    STARTUPINFOA si;
    char command[] = "notepad.exe";
    ZeroMemory(&si, sizeof si);
    si.cb = sizeof si;
    ZeroMemory(&started, sizeof started);
    CreateProcessA(0, command, 0, 0, FALSE, 0, 0, 0, &si, &started);
}
static int running(HWND notepad)
{
    DWORD answer = 0;
    return started.hProcess && WaitForSingleObject(started.hProcess, 0) == WAIT_TIMEOUT && notepad &&
           IsWindowVisible(notepad) && SendMessageTimeoutA(notepad, WM_NULL, 0, 0, SMTO_ABORTIFHUNG, 3000, &answer) != 0;
}
static HWND wait_for_notepad(void)
{
    int i;
    HWND w = 0;
    for (i = 0; i < 300 && !w; ++i)
    {
        Sleep(100);
        w = FindWindowA("Notepad", 0);
    }
    Sleep(1500);
    return IsWindow(w) ? w : 0;
}
/* Word Wrap on: Notepad's edit has no horizontal scroll bar. */
static int wrapping(HWND notepad)
{
    HWND edit = FindWindowExA(notepad, 0, "Edit", 0);
    return edit ? !(GetWindowLongA(edit, GWL_STYLE) & WS_HSCROLL) : -1;
}
/* The command of Notepad's menu item Word Wrap. */
static UINT wrap_command(HWND notepad)
{
    HMENU bar = GetMenu(notepad);
    int i, k, n;
    char name[64];
    for (i = 0; bar && i < GetMenuItemCount(bar); ++i)
    {
        HMENU sub = GetSubMenu(bar, i);
        for (k = 0; sub && k < GetMenuItemCount(sub); ++k)
            if (GetMenuStringA(sub, k, name, sizeof name, MF_BYPOSITION))
                for (n = 0; name[n]; ++n)
                    if (name[n] == 'W' && name[n + 1] == 'r' && name[n + 2] == 'a' && name[n + 3] == 'p')
                        return GetMenuItemID(sub, k);
    }
    return 0;
}

void mainCRTStartup(void)
{
    HKEY key;
    DWORD one = 1, n;
    HWND notepad;
    char line[256];
    CreateDirectoryA("C:\\NPWRAP", 0);
    out = CreateFileA("C:\\NPWRAP\\RESULT.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    com = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    wsprintfA(line, "windows=%d.%d\r\n", LOBYTE(LOWORD(GetVersion())), HIBYTE(LOWORD(GetVersion())));
    put(line);
    if (!RegCreateKeyA(HKEY_CURRENT_USER, "Software\\Microsoft\\Notepad", &key))
    {
        RegSetValueExA(key, "fWrap", 0, REG_DWORD, (const BYTE *)&one, sizeof one);
        RegCloseKey(key);
    }
    start_notepad();
    notepad = wait_for_notepad();
    wsprintfA(line, "window=%d\r\nwrap=%d\r\n", running(notepad), notepad ? wrapping(notepad) : -1);
    put(line);
    if (notepad)
    {
        PostMessageA(notepad, WM_CLOSE, 0, 0);
        Sleep(2000);
    }
    /* Started again with Word Wrap still stored. */
    start_notepad();
    notepad = wait_for_notepad();
    wsprintfA(line, "alive=%d\r\nwrap2=%d\r\n", running(notepad), notepad ? wrapping(notepad) : -1);
    put(line);
    /* Word Wrap switched through the menu, twice, with text in the edit. */
    if (notepad)
    {
        HWND edit = FindWindowExA(notepad, 0, "Edit", 0);
        UINT command = wrap_command(notepad);
        if (edit)
            SendMessageA(edit, WM_SETTEXT, 0, (LPARAM)"one two three four five six seven eight nine ten eleven "
                                                      "twelve thirteen fourteen fifteen sixteen seventeen eighteen "
                                                      "nineteen twenty twenty-one twenty-two twenty-three twenty-four "
                                                      "twenty-five twenty-six twenty-seven twenty-eight twenty-nine");
        PostMessageA(notepad, WM_COMMAND, command, 0);
        Sleep(2000);
        wsprintfA(line, "menu=%d\r\nswitched=%d,%d\r\n", command != 0, running(notepad), wrapping(notepad));
        put(line);
        PostMessageA(notepad, WM_COMMAND, command, 0);
        Sleep(2000);
        wsprintfA(line, "back=%d,%d\r\n", running(notepad), wrapping(notepad));
        put(line);
        edit = FindWindowExA(notepad, 0, "Edit", 0);
        if (edit)
            SendMessageA(edit, EM_SETMODIFY, FALSE, 0);
        PostMessageA(notepad, WM_CLOSE, 0, 0);
    }
    Sleep(1000);
    put("done=1\r\n");
    if (com != INVALID_HANDLE_VALUE)
        WriteFile(com, "MEASURE_DONE\r\n", 14, &n, 0);
    ExitProcess(0);
}
