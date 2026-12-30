/* SPDX-License-Identifier: GPL-2.0-or-later
   A Windows console program for the MS-DOS Prompt
   (tools/test_dos_console_host.py) and for Explorer
   (tools/test_console_from_explorer_host.py). Its first argument says what it
   does:
     line F   its command line, its file and its folder, into the file F
     info F   its standard handles and its console, as text into the file F
     say T    writes T and a line end to its output, "err" to its errors
     copy     its input to its output, until the end or a line "end"
     type     the same, for keys
     draw     a white on blue block with WriteConsoleOutput, the cursor to 5,20
     wait     says "waiting" and sleeps until Ctrl+C or Break end it
     hold F   the same with a handler that writes the event into the file F
     code N   ends with the exit code N
   Before it waits for keys it makes what it was asked the console's title. */
#include <windows.h>

static char line[2048];
static const char *hold_file;

static void Put(HANDLE h, const char *text)
{
    DWORD n;
    WriteFile(h, text, (DWORD)lstrlenA(text), &n, 0);
}
static HANDLE Make(const char *name) { return CreateFileA(name, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0); }
static const char *Next(const char *p)
{
    int quoted = 0;
    while (*p && (quoted || *p != ' ')) { if (*p == '"') quoted = !quoted; ++p; }
    while (*p == ' ') ++p;
    return p;
}
static int Is(const char *p, const char *word)
{
    const int n = lstrlenA(word);
    int i;
    for (i = 0; i < n; ++i) if (p[i] != word[i]) return 0;
    return !p[n] || p[n] == ' ';
}
static BOOL WINAPI Handler(DWORD event)
{
    HANDLE h = Make(hold_file);
    char text[40];
    wsprintfA(text, "event=%lu\r\n", event);
    Put(h, text);
    CloseHandle(h);
    ExitProcess(3);
    return TRUE;
}
void __cdecl mainCRTStartup(void)
{
    const char *p = Next(GetCommandLineA());
    HANDLE in = GetStdHandle(STD_INPUT_HANDLE), out = GetStdHandle(STD_OUTPUT_HANDLE), err = GetStdHandle(STD_ERROR_HANDLE);
    DWORD n = 0, i;
    char asked[128];
    lstrcpynA(asked, p, sizeof asked);
    for (i = (DWORD)lstrlenA(asked); i && asked[i - 1] == ' '; ) asked[--i] = 0;
    if (Is(p, "line"))
    {
        HANDLE h;
        for (i = 0; p[5 + i] && p[5 + i] != ' ' && i < sizeof asked - 1; ++i) asked[i] = p[5 + i];
        asked[i] = 0;
        h = Make(asked);
        Put(h, GetCommandLineA());
        Put(h, "\r\n");
        GetModuleFileNameA(0, line, sizeof line);
        Put(h, line);
        Put(h, "\r\n");
        GetCurrentDirectoryA(sizeof line, line);
        Put(h, line);
        Put(h, "\r\n");
        CloseHandle(h);
    }
    else if (Is(p, "info"))
    {
        static CONSOLE_SCREEN_BUFFER_INFO info; /* no memset: no C library */
        HANDLE screen = CreateFileA("CONOUT$", GENERIC_READ | GENERIC_WRITE, 3, 0, OPEN_EXISTING, 0, 0), h = Make(Next(p));
        DWORD modes[3], answers[3];
        HANDLE std[3];
        std[0] = in; std[1] = out; std[2] = err;
        for (i = 0; i < 3; ++i) answers[i] = GetConsoleMode(std[i], &modes[i]) ? 1 : 0;
        wsprintfA(line, "types=%lu,%lu,%lu consoles=%lu,%lu,%lu\r\n", GetFileType(in), GetFileType(out), GetFileType(err),
                  answers[0], answers[1], answers[2]);
        Put(h, line);
        GetConsoleScreenBufferInfo(screen, &info);
        wsprintfA(line, "size=%d,%d window=%d,%d,%d,%d attribute=%u column=%d\r\n", info.dwSize.X, info.dwSize.Y,
                  info.srWindow.Left, info.srWindow.Top, info.srWindow.Right, info.srWindow.Bottom, info.wAttributes,
                  info.dwCursorPosition.X);
        Put(h, line);
        CloseHandle(h);
    }
    else if (Is(p, "say"))
    {
        wsprintfA(line, "%s\r\n", Next(asked));
        Put(out, line);
        Put(err, "err\r\n");
    }
    else if (Is(p, "copy") || Is(p, "type"))
    {
        SetConsoleTitleA(asked);
        while (ReadFile(in, line, sizeof line - 1, &n, 0) && n)
        {
            DWORD done;
            line[n] = 0;
            if (line[0] == 'e' && line[1] == 'n' && line[2] == 'd') break;
            WriteFile(out, line, n, &done, 0);
        }
    }
    else if (Is(p, "draw"))
    {
        CHAR_INFO cells[8];
        COORD size = {4, 2}, zero = {0, 0}, at = {5, 20};
        SMALL_RECT where = {30, 5, 33, 6};
        CONSOLE_CURSOR_INFO cursor = {100, TRUE};
        for (i = 0; i < 8; ++i) { cells[i].Char.UnicodeChar = 0; cells[i].Char.AsciiChar = (char)('A' + i); cells[i].Attributes = 0x1f; }
        WriteConsoleOutputA(out, cells, size, zero, &where);
        SetConsoleCursorInfo(out, &cursor);
        SetConsoleCursorPosition(out, at);
        Put(out, "here");
        Sleep(1500);
    }
    else if (Is(p, "wait") || Is(p, "hold"))
    {
        if (Is(p, "hold")) { hold_file = Next(asked); SetConsoleCtrlHandler(Handler, TRUE); }
        Put(out, "waiting\r\n");
        SetConsoleTitleA(asked);
        for (;;) Sleep(1000);
    }
    else if (Is(p, "code"))
    {
        unsigned value = 0;
        for (p = Next(p); *p >= '0' && *p <= '9'; ++p) value = value * 10 + (unsigned)(*p - '0');
        ExitProcess(value);
    }
    ExitProcess(0);
}
