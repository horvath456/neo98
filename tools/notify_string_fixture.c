/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SendNotifyMessage with a string to a window of another process: the window
   reads the text the sender had when it called. Display Properties announces
   the changed section of WIN.INI this way when a screen saver is applied, and
   Explorer read the sender's address in its own memory. The program starts
   itself a second time as the sender. Exit code 0 is a pass, otherwise the
   failed check. */
typedef unsigned U;
#define API __declspec(dllimport) __stdcall
API void ExitProcess(U);
API U GetTickCount(void);
API const char *GetCommandLineA(void);
API U GetModuleFileNameA(U, char *, U);
API U CreateProcessA(const char *, char *, U, U, U, U, U, U, U *, U *);
API U WaitForSingleObject(U, U);
API U GetExitCodeProcess(U, U *);
API U FindWindowA(const char *, const char *);
API U VirtualAlloc(U, U, U, U);
API U VirtualFree(U, U, U);
API U RegisterClassA(const void *);
API U CreateWindowExA(U, const char *, const char *, U, int, int, int, int, U, U, U, U);
API U DefWindowProcA(U, U, U, U);
API U SendNotifyMessageA(U, U, U, U);
API U PeekMessageA(U *, U, U, U, U);
API U DispatchMessageA(const U *);

static U named, numbers, plain;
static void check(int ok, U code) { if (!ok) ExitProcess(code); }
static int same(const char *a, const char *b) { while (*a && *a == *b) ++a, ++b; return *a == *b; }
static U __stdcall proc(U h, U m, U w, U l)
{
    if (m == 0x1a && w == 0x9898)
    {
        if (!l) ++plain;
        else { check(same((const char *)l, "Windows"), 30); ++named; }
        return 0;
    }
    if (m == 0x8123) { check(w == 7 && l == 9, 31); ++numbers; return 0; }
    return DefWindowProcA(h, m, w, l);
}
static void sender(void)
{
    const U window = FindWindowA("NotifyString98", 0);
    char *text = (char *)VirtualAlloc(0x5a000000, 4096, 0x3000, 4);
    const char *source = "Windows";
    check(window && text, 50);
    for (U i = 0; i < 8; ++i) text[i] = source[i];
    check(SendNotifyMessageA(window, 0x1a, 0x9898, (U)text) == 1, 51);
    /* The call has returned: the memory is the sender's again. */
    text[0] = 'X';
    check(VirtualFree((U)text, 0, 0x8000) == 1, 52);
    check(SendNotifyMessageA(window, 0x1a, 0x9898, 0) == 1, 53);
    check(SendNotifyMessageA(window, 0x8123, 7, 9) == 1, 54);
    ExitProcess(77);
}
void mainCRTStartup(void)
{
    U cls[10] = {0, (U)proc, 0, 0, 0, 0, 0, 0, 0, (U)"NotifyString98"};
    U message[7], startup[17], process[4], code = 0, end = 0;
    char path[300], line[320];
    const char *arguments = GetCommandLineA(), *option = "\" send";
    while (arguments[end]) ++end;
    if (end > 5 && same(arguments + end - 5, " send")) sender();
    check(RegisterClassA(cls) != 0, 10);
    check(CreateWindowExA(0, "NotifyString98", "", 0, 0, 0, 50, 50, 0, 0, 0, 0) != 0, 11);
    const U n = GetModuleFileNameA(0, path, sizeof path);
    check(n && n < sizeof path, 12);
    line[0] = '"';
    for (U i = 0; i < n; ++i) line[i + 1] = path[i];
    for (U i = 0; i < 7; ++i) line[n + 1 + i] = option[i];
    for (U i = 0; i < 17; ++i) startup[i] = i ? 0 : 68;
    check(CreateProcessA(0, line, 0, 0, 0, 0, 0, 0, startup, process) == 1, 13);
    /* The sender ends before this thread reads its first message. */
    check(WaitForSingleObject(process[0], 30000) == 0, 14);
    check(GetExitCodeProcess(process[0], &code) == 1, 15);
    check(code == 77, code ? code : 16);
    const U begin = GetTickCount();
    while (!(named && plain && numbers))
    {
        while (PeekMessageA(message, 0, 0, 0, 1)) DispatchMessageA(message);
        check(GetTickCount() - begin < 20000, 17);
    }
    check(named == 1 && plain == 1 && numbers == 1, 18);
    ExitProcess(0);
}
