/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 Andreas Horvath
 *
 * SetWindowsHookExA for one thread of another process
 * (tools/test_thread_hooks_host.py).
 *
 * The program S starts itself again as "receiver": a process with a window
 * in each of its two threads, R1 and R2. The hook procedures are in
 * THRHOOK.DLL (tools/thread_hook_dll_fixture.c) and one in the program.
 *
 * types      every type for R1 with the DLL's procedure: made or 0, and the
 *            last error (77 before the call).
 * module     the module argument: the DLL, none, the program (whose
 *            procedure is at the same address in the receiver), a wrong
 *            thread.
 * one        WH_GETMESSAGE for R1: who hears a message posted to each of the
 *            three threads, whether the DLL is in the receiver before and
 *            after, a wParam the procedure writes.
 * order      a hook of the session and one or two of the thread: the order,
 *            and whether the next one is called with the handle, with 0 and
 *            without CallNextHookEx.
 * sent       WH_CALLWNDPROC for R1: a message S sends to R1, one R1 sends
 *            to itself, one it sends to R2.
 * cbt        WH_CBT for R1: a window R1 and one R2 makes and destroys.
 * unhook     the hook taken away by S, and what is heard after it; taken
 *            away by the receiver; twice.
 * session    a hook of the session, taken away by the receiver.
 * setter     a third process sets the hook (session.setter: for the session)
 *            and ends; then S takes it away.
 * ended      the thread ends; UnhookWindowsHookEx afterwards.
 *
 * Every line goes into C:\THRHOOK\RESULT.TXT and to COM1, the last
 * "MEASURE_DONE": the same program measures the real Windows under QEMU. */
#include <windows.h>
#include "thread_hook_fixture.h"

#define DIRECTORY "C:\\THRHOOK\\"
enum { SAY = WM_APP + 1, SELF, OTHER, WINDOW, LOADED, END, UNHOOK };
static struct Shared *shared;
static HANDLE done, report, port;
static HINSTANCE program;

void *memset(void *p, int c, unsigned n)
{
    unsigned char *q = p;
    while (n--) *q++ = (unsigned char)c;
    return p;
}
static void Line(const char *text)
{
    DWORD written;
    char line[4200];
    wsprintfA(line, "%.1000s\r\n", text);
    WriteFile(report, line, lstrlenA(line), &written, 0);
    if (port != INVALID_HANDLE_VALUE) WriteFile(port, line, lstrlenA(line), &written, 0);
}
static void Open(void)
{
    HANDLE map = CreateFileMappingA(INVALID_HANDLE_VALUE, 0, PAGE_READWRITE, 0, sizeof *shared, MAP_NAME);
    shared = (struct Shared *)MapViewOfFile(map, FILE_MAP_WRITE, 0, 0, 0);
    done = CreateEventA(0, FALSE, FALSE, "THRHOOKDONE");
}
LRESULT CALLBACK ProgramMessages(int code, WPARAM wp, LPARAM lp)
{
    MSG *m = (MSG *)lp;
    if (shared && code >= 0 && wp == PM_REMOVE && m->message >= WM_APP && m->message < WM_APP + 0x100)
        Heard(shared, "x", m->message);
    return 0;
}
static LRESULT CALLBACK Procedure(HWND window, UINT message, WPARAM wp, LPARAM lp)
{
    char text[64];
    switch (message)
    {
    case SAY:
        wsprintfA(text, " got(%s,%u)", Who(shared), wp);
        Add(shared, text);
        if (lp) SetEvent(done);
        return 5;
    case SELF: SendMessageA(window, SAY, 2, 0); SetEvent(done); return 0;
    case OTHER: SendMessageA(shared->window[2], SAY, 3, 0); SetEvent(done); return 0;
    case WINDOW:
        DestroyWindow(CreateWindowExA(0, "THRCHILD", "", WS_POPUP, 0, 0, 10, 10, 0, 0, program, 0));
        SetEvent(done);
        return 0;
    case LOADED:
        wsprintfA(text, " dll(%s,%d)", Who(shared), GetModuleHandleA("THRHOOK.DLL") != 0);
        Add(shared, text);
        SetEvent(done);
        return 0;
    case UNHOOK:
        SetLastError(77);
        wp = UnhookWindowsHookEx(shared->hook[0]);
        wsprintfA(text, " unhook(%s,%u/%u)", Who(shared), wp, wp ? 0 : GetLastError());
        Add(shared, text);
        SetEvent(done);
        return 0;
    case END: PostQuitMessage(0); return 0;
    }
    return DefWindowProcA(window, message, wp, lp);
}
static void Serve(int index)
{
    MSG m;
    shared->thread[index] = GetCurrentThreadId();
    shared->window[index] = CreateWindowExA(0, "THRWINDOW", "", WS_POPUP, 0, 0, 10, 10, 0, 0, program, 0);
    SetEvent(done);
    while (GetMessageA(&m, 0, 0, 0) > 0) DispatchMessageA(&m);
}
static DWORD WINAPI Second(LPVOID unused)
{
    (void)unused;
    Serve(2);
    return 0;
}
static void Classes(void)
{
    WNDCLASSA c;
    memset(&c, 0, sizeof c);
    c.lpfnWndProc = Procedure;
    c.hInstance = program;
    c.lpszClassName = "THRWINDOW";
    RegisterClassA(&c);
    c.lpfnWndProc = DefWindowProcA;
    c.lpszClassName = "THRCHILD";
    RegisterClassA(&c);
}
/* S waits for the receiver and goes on with its own messages. */
static int Wait(void)
{
    const DWORD until = GetTickCount() + 10000;
    MSG m;
    for (;;)
    {
        const DWORD left = until - GetTickCount();
        if ((int)left <= 0) return 0;
        const DWORD r = MsgWaitForMultipleObjects(1, &done, FALSE, left, QS_ALLINPUT);
        if (r == WAIT_OBJECT_0) return 1;
        if (r == WAIT_TIMEOUT) return 0;
        while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE)) DispatchMessageA(&m);
    }
}
static void Clear(void) { shared->length = 0, shared->text[0] = 0; }
static void Post(int index, UINT message, WPARAM wp)
{
    PostMessageA(shared->window[index], message, wp, message == SAY);
    if (!Wait()) Add(shared, " timeout");
}
static void Show(const char *name)
{
    char line[1100];
    wsprintfA(line, "%s=%.900s", name, shared->text);
    Line(line);
    Clear();
}
static HHOOK Set(int type, FARPROC procedure, HINSTANCE module, DWORD thread, char *text)
{
    SetLastError(77);
    HHOOK hook = SetWindowsHookExA(type, (HOOKPROC)procedure, module, thread);
    const DWORD error = GetLastError();
    if (text) wsprintfA(text, "%s/%u", hook ? "made" : "0", hook ? 0 : error);
    return hook;
}
static int Argument(const char *word)
{
    const int n = lstrlenA(word);
    for (const char *p = GetCommandLineA(); *p; ++p)
    {
        int i = 0;
        while (i < n && p[i] == word[i]) ++i;
        if (i == n) return 1;
    }
    return 0;
}
/* A third process sets the hook and ends. */
static void Setter(const char *what, const char *name)
{
    char text[80];
    HANDLE go = CreateEventA(0, TRUE, FALSE, "THRHOOKGO");
    ResetEvent(go);
    shared->hook[0] = 0, shared->hook[3] = 0;
    wsprintfA(text, DIRECTORY "THRHOOK.EXE setter %s", what);
    WinExec(text, SW_HIDE);
    for (int i = 0; i < 500 && !shared->hook[3]; ++i) Sleep(20);
    Post(1, SAY, 1);
    wsprintfA(text, "%s.lives", name);
    Show(text);
    SetEvent(go);
    Sleep(1500);
    Post(1, SAY, 1);
    wsprintfA(text, "%s.ended", name);
    Show(text);
}
void mainCRTStartup(void)
{
    char line[1200], text[64];
    program = GetModuleHandleA(0);
    if (Argument("receiver"))
    {
        DWORD id;
        Open();
        Classes();
        CreateThread(0, 0, Second, 0, 0, &id);
        while (!shared->window[2]) Sleep(20);
        Serve(1);
        ExitProcess(0);
    }
    if (Argument("setter"))
    {
        Open();
        HMODULE dll = LoadLibraryA(DIRECTORY "THRHOOK.DLL");
        shared->hook[0] = Set(WH_GETMESSAGE, GetProcAddress(dll, "MessagesA"), dll, Argument("session") ? 0 : shared->thread[1], 0);
        shared->hook[3] = (HHOOK)1;
        HANDLE go = CreateEventA(0, TRUE, FALSE, "THRHOOKGO");
        WaitForSingleObject(go, 20000);
        ExitProcess(0);
    }
    report = CreateFileA(DIRECTORY "RESULT.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    port = GetFileAttributesA(DIRECTORY "NOWAIT") == 0xffffffff
               ? CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0) : INVALID_HANDLE_VALUE;
    if (port != INVALID_HANDLE_VALUE) Sleep(8000);
    Open();
    Classes();
    shared->thread[0] = GetCurrentThreadId();
    shared->window[0] = CreateWindowExA(0, "THRWINDOW", "", WS_POPUP, 0, 0, 10, 10, 0, 0, program, 0);
    WinExec(DIRECTORY "THRHOOK.EXE receiver", SW_HIDE);
    for (int i = 0; i < 500 && !shared->window[1]; ++i) Sleep(20);
    Sleep(300);
    ResetEvent(done);
    wsprintfA(line, "ready=%d,%d", shared->window[1] != 0, shared->window[2] != 0);
    Line(line);
    const DWORD r1 = shared->thread[1];
    Post(1, LOADED, 0);
    Show("one.before");

    HMODULE dll = LoadLibraryA(DIRECTORY "THRHOOK.DLL");
    FARPROC a = GetProcAddress(dll, "MessagesA"), b = GetProcAddress(dll, "MessagesB"), sent = GetProcAddress(dll, "Sent"),
            cbt = GetProcAddress(dll, "Cbt");

    /* module: what the third argument has to be */
    HHOOK h = Set(WH_GETMESSAGE, a, 0, r1, text);
    wsprintfA(line, "module.none=%s", text);
    Line(line);
    if (h) UnhookWindowsHookEx(h);
    h = Set(WH_GETMESSAGE, a, dll, 0x12345678, text);
    wsprintfA(line, "module.wrongthread=%s", text);
    Line(line);
    if (h) UnhookWindowsHookEx(h);
    h = Set(WH_GETMESSAGE, (FARPROC)ProgramMessages, 0, r1, text);
    wsprintfA(line, "module.programnone=%s", text);
    Line(line);
    if (h)
    {
        Post(1, SAY, 1);
        Show("module.programnone.heard");
        UnhookWindowsHookEx(h);
    }
    h = Set(WH_GETMESSAGE, (FARPROC)ProgramMessages, program, r1, text);
    wsprintfA(line, "module.program=%s", text);
    Line(line);
    if (h)
    {
        Post(1, SAY, 1);
        Show("module.program.heard");
        UnhookWindowsHookEx(h);
    }

    /* types */
    lstrcpyA(line, "types");
    for (int type = -2; type <= 15; ++type)
    {
        h = Set(type, a, dll, r1, text);
        wsprintfA(line + lstrlenA(line), " %d=%s", type, text);
        if (h) UnhookWindowsHookEx(h);
    }
    Line(line);
    Post(1, LOADED, 0);
    Clear();

    /* one */
    shared->hook[0] = Set(WH_GETMESSAGE, a, dll, r1, text);
    wsprintfA(line, "one.hook=%s", text);
    Line(line);
    Post(1, SAY, 1);
    Show("one.r1");
    Post(2, SAY, 1);
    Show("one.r2");
    Post(0, SAY, 1);
    Show("one.s");
    Post(1, LOADED, 0);
    Show("one.after");
    shared->rewrite = 99;
    Post(1, SAY, 1);
    Show("one.rewrite");
    shared->rewrite = 0;

    /* order */
    shared->hook[1] = Set(WH_GETMESSAGE, b, dll, r1, text);
    Post(1, SAY, 1);
    Show("order.threadtwice");
    shared->next = NEXT_ZERO;
    Post(1, SAY, 1);
    Show("order.threadtwice.zero");
    shared->next = NEXT_NONE;
    Post(1, SAY, 1);
    Show("order.threadtwice.none");
    shared->next = NEXT_HANDLE;
    UnhookWindowsHookEx(shared->hook[1]);
    shared->hook[1] = Set(WH_GETMESSAGE, b, dll, 0, text);
    wsprintfA(line, "order.session=%s", text);
    Line(line);
    Post(1, SAY, 1);
    Show("order.both.r1");
    Post(2, SAY, 1);
    Show("order.both.r2");
    Post(0, SAY, 1);
    Show("order.both.s");
    shared->next = NEXT_ZERO;
    Post(1, SAY, 1);
    Show("order.both.zero");
    shared->next = NEXT_HANDLE;
    UnhookWindowsHookEx(shared->hook[1]);

    /* unhook */
    SetLastError(77);
    int r = UnhookWindowsHookEx(shared->hook[0]);
    wsprintfA(line, "unhook.setter=%d", r);
    Line(line);
    Post(1, SAY, 1);
    Show("unhook.after");
    SetLastError(77);
    r = UnhookWindowsHookEx(shared->hook[0]);
    wsprintfA(line, "unhook.twice=%d/%u", r, r ? 0 : GetLastError());
    Line(line);
    shared->hook[0] = Set(WH_GETMESSAGE, a, dll, r1, 0);
    Post(1, SAY, 1);
    Clear();
    Post(1, UNHOOK, 0);
    Show("unhook.receiver");
    Post(1, SAY, 1);
    Show("unhook.receiver.after");
    SetLastError(77);
    r = UnhookWindowsHookEx(shared->hook[0]);
    wsprintfA(line, "unhook.receiver.setter=%d", r);
    Line(line);

    /* sent and cbt */
    shared->hook[0] = Set(WH_CALLWNDPROC, sent, dll, r1, text);
    wsprintfA(line, "sent.hook=%s", text);
    Line(line);
    SendMessageA(shared->window[1], SAY, 1, 0);
    Show("sent.from.s");
    Post(1, SELF, 0);
    Show("sent.self");
    Post(1, OTHER, 0);
    Show("sent.other");
    Post(2, SELF, 0);
    Show("sent.r2.self");
    UnhookWindowsHookEx(shared->hook[0]);
    shared->hook[0] = Set(WH_CBT, cbt, dll, r1, text);
    wsprintfA(line, "cbt.hook=%s", text);
    Line(line);
    Post(1, WINDOW, 0);
    Show("cbt.r1");
    Post(2, WINDOW, 0);
    Show("cbt.r2");
    UnhookWindowsHookEx(shared->hook[0]);

    /* session: the same with a hook of the session */
    shared->hook[0] = Set(WH_GETMESSAGE, a, dll, 0, 0);
    Post(1, SAY, 1);
    Show("session.heard");
    Post(1, UNHOOK, 0);
    Show("session.receiver");
    Post(1, SAY, 1);
    Show("session.receiver.r1");
    Post(0, SAY, 1);
    Show("session.receiver.s");
    r = UnhookWindowsHookEx(shared->hook[0]);
    wsprintfA(line, "session.receiver.setter=%d", r);
    Line(line);
    Post(0, SAY, 1);
    Show("session.receiver.setter.s");
    Setter("session", "session.setter");

    /* setter */
    Setter("thread", "setter");
    SetLastError(77);
    r = UnhookWindowsHookEx(shared->hook[0]);
    wsprintfA(line, "setter.unhook=%d/%u", r, r ? 0 : GetLastError());
    Line(line);
    Post(1, SAY, 1);
    Show("setter.unhook.after");

    /* ended */
    shared->hook[0] = Set(WH_GETMESSAGE, a, dll, shared->thread[2], 0);
    Post(2, SAY, 1);
    Show("ended.before");
    PostMessageA(shared->window[2], END, 0, 0);
    Sleep(1500);
    Clear();
    SetLastError(77);
    r = UnhookWindowsHookEx(shared->hook[0]);
    wsprintfA(line, "ended.unhook=%d/%u", r, r ? 0 : GetLastError());
    Line(line);
    Post(1, SAY, 1);
    Show("ended.other");
    PostMessageA(shared->window[1], END, 0, 0);
    Sleep(500);
    Line("MEASURE_DONE");
    ExitProcess(0);
}
