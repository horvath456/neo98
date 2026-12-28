/* SPDX-License-Identifier: GPL-2.0-or-later
   Who gets an object, and when. A signal ends the waits for its object in the
   call that signals: a ResetEvent right behind a SetEvent comes too late for
   those that wait, and the thread that signals cannot take the object from
   them. Of several threads that wait the one of the highest priority comes
   first, then the one that waits longest.
   A waiter of a higher priority runs before the next instruction of the thread
   that signals (Command & Conquer 95 crashed without that).
   The last part is about the end of a turn: a thread that calls only while it
   holds a lock must lose the processor outside of it too.
   tools/test_thread_wake_host.py runs it. */
#include <windows.h>

enum { ONE, ANY, ALL };

struct wait
{
    HANDLE objects[2];
    int kind;
    HANDLE thread;
    DWORD result, order;
};

static HANDLE out, never;
static volatile LONG order, lock, stop;
static char file[MAX_PATH];

static void say(const char *name, unsigned number)
{
    char text[80];
    DWORD done;
    wsprintfA(text, "%s=%x\r\n", name, number);
    WriteFile(out, text, lstrlenA(text), &done, 0);
}

static DWORD WINAPI waiter(void *p)
{
    struct wait *w = p;
    w->result = w->kind == ONE ? WaitForSingleObject(w->objects[0], 1000)
                               : WaitForMultipleObjects(2, w->objects, w->kind == ALL, 1000);
    w->order = InterlockedIncrement((LONG *)&order);
    if (w->result != WAIT_TIMEOUT) ReleaseMutex(w->objects[0]); /* what is no mutex stays as it is */
    return 0;
}

static void begin(struct wait *w, int kind, HANDLE first, HANDLE second, int priority)
{
    DWORD id;
    w->kind = kind;
    w->objects[0] = first;
    w->objects[1] = second;
    w->result = w->order = 99;
    w->thread = CreateThread(0, 0, waiter, w, CREATE_SUSPENDED, &id);
    SetThreadPriority(w->thread, priority);
    ResumeThread(w->thread);
    Sleep(30); /* it stands in its wait now */
}

static unsigned end(struct wait *w)
{
    WaitForSingleObject(w->thread, 5000);
    CloseHandle(w->thread);
    return w->result;
}

static CRITICAL_SECTION section;
static volatile LONG ran;

static DWORD WINAPI urgent(void *object)
{
    if (object) WaitForSingleObject(object, 5000);
    else EnterCriticalSection(&section);
    ran = 1;
    if (!object) LeaveCriticalSection(&section);
    return 0;
}

/* What the thread that signals sees of the waiter right behind its call. */
static void at_once(const char *name, HANDLE object, int kind)
{
    DWORD id;
    LONG seen;
    HANDLE thread;
    ran = 0;
    if (kind == 4) EnterCriticalSection(&section);
    thread = CreateThread(0, 0, urgent, object, CREATE_SUSPENDED, &id);
    SetThreadPriority(thread, THREAD_PRIORITY_TIME_CRITICAL);
    ResumeThread(thread);
    Sleep(30); /* it stands in its wait now */
    if (kind == 0) SetEvent(object);
    else if (kind == 1) PulseEvent(object);
    else if (kind == 2) ReleaseSemaphore(object, 1, 0);
    else if (kind == 3) ReleaseMutex(object);
    else LeaveCriticalSection(&section);
    seen = ran;
    WaitForSingleObject(thread, 6000);
    CloseHandle(thread);
    say(name, seen);
}

static DWORD WINAPI holder(void *unused)
{
    unsigned i;
    volatile unsigned work = 0;
    while (!stop)
    {
        lock = 1;
        for (i = 0; i < 40; ++i) GetTickCount();
        lock = 0;
        for (i = 0; i < 100000; ++i) work += i;
    }
    return 0;
}

static int child(void)
{
    struct wait w;
    HANDLE event = OpenEventA(EVENT_ALL_ACCESS, FALSE, "Neo98 wake");
    HANDLE ready = OpenEventA(EVENT_ALL_ACCESS, FALSE, "Neo98 ready");
    SetEvent(ready);
    w.result = WaitForSingleObject(event, 1000);
    return 0x20 + w.result;
}

void __stdcall mainCRTStartup(void)
{
    struct wait a, b, c;
    HANDLE manual, automatic, semaphore, mutex, ready, thread;
    STARTUPINFOA start;
    PROCESS_INFORMATION process;
    DWORD id, code = 0, open = 0, i;
    const char *line = GetCommandLineA();
    if (line[lstrlenA(line) - 1] == '!') ExitProcess(child());
    out = CreateFileA("C:\\WAKE.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    never = CreateEventA(0, TRUE, FALSE, 0);
    manual = CreateEventA(0, TRUE, FALSE, 0);
    automatic = CreateEventA(0, FALSE, FALSE, 0);
    semaphore = CreateSemaphoreA(0, 0, 5, 0);
    mutex = CreateMutexA(0, TRUE, 0);

    begin(&a, ONE, manual, 0, 0);
    begin(&b, ANY, never, manual, 0);
    begin(&c, ALL, manual, manual, 0); /* the same object twice is an error */
    SetEvent(manual);
    ResetEvent(manual);
    say("set and reset, one", end(&a));
    say("set and reset, any", end(&b));
    say("the same twice", end(&c));

    begin(&a, ONE, automatic, 0, 0);
    begin(&b, ONE, automatic, 0, 0);
    PulseEvent(automatic);
    say("pulse, first", end(&a));
    say("pulse, second", end(&b));

    begin(&a, ONE, automatic, 0, 0);
    SetEvent(automatic);
    say("event taken back", WaitForSingleObject(automatic, 0));
    say("event, waiter", end(&a));

    begin(&a, ONE, semaphore, 0, 0);
    begin(&b, ONE, semaphore, 0, 0);
    ReleaseSemaphore(semaphore, 2, (LONG *)&code);
    say("count before", code);
    say("semaphore taken back", WaitForSingleObject(semaphore, 0));
    say("semaphore, first", end(&a));
    say("semaphore, second", end(&b));

    begin(&a, ONE, mutex, 0, 0);
    ReleaseMutex(mutex);
    say("mutex taken back", WaitForSingleObject(mutex, 0));
    say("mutex, waiter", end(&a));
    say("mutex after that", WaitForSingleObject(mutex, 1000));

    /* All of two: the first signal alone ends nothing and is not used up. */
    begin(&a, ALL, automatic, manual, 0);
    SetEvent(automatic);
    say("all, one missing", WaitForSingleObject(a.thread, 50));
    say("all, still there", WaitForSingleObject(automatic, 0));
    SetEvent(automatic);
    SetEvent(manual);
    ResetEvent(manual);
    say("all, both", end(&a));
    say("all, used up", WaitForSingleObject(automatic, 0));

    order = 0;
    begin(&a, ONE, automatic, 0, THREAD_PRIORITY_NORMAL);
    begin(&b, ONE, automatic, 0, THREAD_PRIORITY_NORMAL);
    begin(&c, ONE, automatic, 0, THREAD_PRIORITY_ABOVE_NORMAL);
    SetEvent(automatic);
    Sleep(30);
    SetEvent(automatic);
    Sleep(30);
    SetEvent(automatic);
    end(&a);
    end(&b);
    end(&c);
    say("order", c.order << 8 | a.order << 4 | b.order);

    InitializeCriticalSection(&section);
    at_once("at once, event", CreateEventA(0, FALSE, FALSE, 0), 0);
    at_once("at once, pulse", CreateEventA(0, FALSE, FALSE, 0), 1);
    at_once("at once, semaphore", CreateSemaphoreA(0, 0, 5, 0), 2);
    at_once("at once, mutex", CreateMutexA(0, TRUE, 0), 3);
    at_once("at once, section", 0, 4);

    manual = CreateEventA(0, TRUE, FALSE, "Neo98 wake");
    ready = CreateEventA(0, FALSE, FALSE, "Neo98 ready");
    GetModuleFileNameA(0, file, sizeof file);
    lstrcatA(file, " !");
    for (i = 0; i < sizeof start; ++i) ((volatile char *)&start)[i] = 0;
    start.cb = sizeof start;
    say("child", CreateProcessA(0, file, 0, 0, FALSE, 0, 0, 0, &start, &process));
    WaitForSingleObject(ready, 5000);
    Sleep(50);
    SetEvent(manual);
    ResetEvent(manual);
    WaitForSingleObject(process.hProcess, 5000);
    GetExitCodeProcess(process.hProcess, &code);
    say("other process", code);

    thread = CreateThread(0, 0, holder, 0, 0, &id);
    for (i = 0; i < 200; ++i)
    {
        Sleep(1);
        open += !lock;
    }
    stop = 1;
    WaitForSingleObject(thread, 5000);
    say("lock seen open", open > 20 ? 1 : 0x100 + open);
    CloseHandle(out);
    ExitProcess(0);
}
