/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A child window of another thread's window: what it tells its parent runs in
   the parent's thread, and the call waits for it. Hover! creates the window
   of DISPDIB in a second thread as a child of its MFC view; MFC keeps its
   windows by thread and used a null pointer when WM_PARENTNOTIFY came to the
   view in the wrong one. Exit code 0 is a pass, otherwise the failed check. */
typedef unsigned U;
#define API __declspec(dllimport) __stdcall
API void ExitProcess(U);
API U CreateThread(U, U, U(__stdcall *)(U), U, U, U *);
API U GetCurrentThreadId(void);
API U GetTickCount(void);
API U RegisterClassA(const void *);
API U CreateWindowExA(U, const char *, const char *, U, int, int, int, int, U, U, U, U);
API U DestroyWindow(U);
API U DefWindowProcA(U, U, U, U);
API U SendMessageA(U, U, U, U);
API U PeekMessageA(U *, U, U, U, U);
API U DispatchMessageA(const U *);

static U parent, home, done, created, destroyed, commands, cursors;
static void check(int ok, U code) { if (!ok) ExitProcess(code); }
static U __stdcall parent_proc(U h, U m, U w, U l)
{
    if (m == 0x210 || m == 0x111 || m == 0x20) check(GetCurrentThreadId() == home, 40);
    if (m == 0x210 && (w & 65535) == 1) { check(w >> 16 == 77 && l, 41); ++created; }
    if (m == 0x210 && (w & 65535) == 2) { check(w >> 16 == 77 && l, 42); ++destroyed; }
    if (m == 0x111) ++commands;
    if (m == 0x20 && l == 0x770001) { ++cursors; return 1; }
    return DefWindowProcA(h, m, w, l);
}
static U __stdcall child_proc(U h, U m, U w, U l) { return DefWindowProcA(h, m, w, l); }
static U __stdcall second(U unused)
{
    /* WS_CHILD | WS_VISIBLE: the notification of the creation. */
    const U child = CreateWindowExA(0, "ParentThreadChild98", "", 0x50000000, 0, 0, 20, 20, parent, 77, 0, 0);
    check(child != 0, 20);
    check(created == 1, 21);
    /* DefWindowProc asks the parent for the cursor first. */
    check(SendMessageA(child, 0x20, child, 0x770001) == 1 && cursors == 1, 22);
    check(DestroyWindow(child) == 1, 23);
    check(destroyed == 1, 24);
    /* A control tells of its change. */
    const U edit = CreateWindowExA(0, "EDIT", "", 0x50000000, 0, 0, 50, 20, parent, 77, 0, 0);
    check(edit && created == 2, 25);
    commands = 0;
    SendMessageA(edit, 0xc2, 0, (U)"x");   /* EM_REPLACESEL: EN_UPDATE and EN_CHANGE */
    check(commands >= 1, 26);
    check(DestroyWindow(edit) == 1 && destroyed == 2, 27);
    done = 1;
    return 0;
}
void mainCRTStartup(void)
{
    U outer[10] = {0, (U)parent_proc, 0, 0, 0, 0, 0, 0, 0, (U)"ParentThread98"};
    U inner[10] = {0, (U)child_proc, 0, 0, 0, 0, 0, 0, 0, (U)"ParentThreadChild98"};
    U id = 0, message[7];
    home = GetCurrentThreadId();
    check(RegisterClassA(outer) && RegisterClassA(inner), 10);
    parent = CreateWindowExA(0, "ParentThread98", "parent", 0x10cf0000, 0, 0, 200, 200, 0, 0, 0, 0);
    check(parent != 0, 11);
    check(CreateThread(0, 0, second, 0, 0, &id) != 0, 12);
    const U begin = GetTickCount();
    while (!done)
    {
        while (PeekMessageA(message, 0, 0, 0, 1)) DispatchMessageA(message);
        check(GetTickCount() - begin < 30000, 13);
    }
    /* The same thread, as always. */
    check(CreateWindowExA(0, "ParentThreadChild98", "", 0x50000000, 0, 0, 20, 20, parent, 77, 0, 0) != 0, 14);
    check(created == 3, 15);
    ExitProcess(0);
}
