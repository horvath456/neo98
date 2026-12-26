/* SPDX-License-Identifier: GPL-2.0-or-later
   NDPHLPR.VXD as the runtime of .NET uses it (src/x86_ndphlpr.cpp): the
   device opens once its file is there, answers its version, and reads and
   changes the registers of a stopped thread, those of the x87 too. Then the
   same registers through an exception handler, which is how the runtime sends
   a thread on that it stopped in managed code.
   tools/test_ndphlpr_host.py runs it; no .NET is needed. */
#include <windows.h>

#define QUERY 0x86427531u
#define GET 0x86421357u
#define SET 0x8642135au
#define AGAIN 0x4647

struct request
{
    DWORD unused, own, thread;
    CONTEXT context;
};

static HANDLE out, device;
static struct request ask;
static volatile LONG turned, stored;
static double value;

static void say(const char *name, unsigned number)
{
    char text[80];
    DWORD done;
    wsprintfA(text, "%s=%x\r\n", name, number);
    WriteFile(out, text, lstrlenA(text), &done, 0);
}

static HANDLE open_device(void)
{
    HANDLE h = CreateFileA("\\\\.\\NDPHLPR.VXD", GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING,
                           FILE_FLAG_OVERLAPPED | FILE_FLAG_DELETE_ON_CLOSE, 0);
    say("device", h == INVALID_HANDLE_VALUE ? GetLastError() : 0);
    return h;
}

/* 0, or the error; a thread in an interrupt is asked again, as the runtime does. */
static unsigned control(DWORD code, void *in, DWORD in_bytes, void *to, DWORD to_bytes)
{
    unsigned i, error = AGAIN;
    for (i = 0; i < 100 && error == AGAIN; ++i)
    {
        DWORD bytes = 0;
        error = DeviceIoControl(device, code, in, in_bytes, to, to_bytes, &bytes, 0) ? 0 : GetLastError();
        if (error == AGAIN) Sleep(1);
    }
    return error;
}

static unsigned registers(DWORD code, DWORD thread, DWORD flags)
{
    ask.thread = thread;
    ask.context.ContextFlags = flags;
    return control(code, &ask, sizeof ask, &ask, sizeof ask);
}

/* Keeps 12345678h in EBX and 1.5 in the x87 and never calls anything. */
extern void spin(void);
extern void spin_end(void);
__asm__(".text\n"
        "_spin: movl $0x12345678, %ebx\n"
        "  fninit\n  fld1\n  pushl $0x3f000000\n  fadds (%esp)\n  addl $4, %esp\n"
        "1: incl %eax\n  jmp 1b\n"
        "_spin_end: nop\n");

static DWORD WINAPI spinner(void *unused)
{
    spin();
    return 0;
}

/* Where the spinning thread is sent: it stores what the x87 holds. */
static void turn(void)
{
    __asm__ volatile("fstpl %0" : "=m"(value));
    InterlockedExchange((LONG *)&turned, 1);
    ExitThread(7);
}

static DWORD WINAPI waiter(void *event)
{
    WaitForSingleObject((HANDLE)event, INFINITE);
    return 0;
}

static EXCEPTION_DISPOSITION __cdecl handler(EXCEPTION_RECORD *record, void *frame, CONTEXT *context, void *dispatch)
{
    CONTEXT now;
    double two = 2.5;
    now.ContextFlags = CONTEXT_FLOATING_POINT;
    say("own registers", GetThreadContext(GetCurrentThread(), &now) ? 0 : GetLastError());
    context->FloatSave = now.FloatSave;
    /* 2.5 as the only register: an empty stack, but for the top one. */
    __asm__ volatile("fldl %1\n fstpt %0" : "=m"(context->FloatSave.RegisterArea) : "m"(two));
    context->FloatSave.StatusWord = 7 << 11;
    context->FloatSave.TagWord = 0x3fff;
    context->ContextFlags = 0x4001003f;
    return ExceptionContinueExecution;
}

static unsigned raise_and_go_on(void)
{
    unsigned status;
    value = 0;
    __asm__ volatile("pushl %2\n pushl %%fs:0\n movl %%esp, %%fs:0\n"
                     "fninit\n"
                     "pushl $0\n pushl $0\n pushl $0\n pushl $0xe0001234\n call *%3\n"
                     "fnstsw %%ax\n movzwl %%ax, %0\n fstpl %1\n"
                     "popl %%fs:0\n addl $4, %%esp\n"
                     : "=&r"(status), "=m"(value)
                     : "r"(handler), "m"(stored)
                     : "eax", "ecx", "edx", "memory", "cc");
    return status >> 11 & 7;
}

void __stdcall mainCRTStartup(void)
{
    DWORD in = GetCurrentProcessId(), version = 0, id, id2, done;
    HANDLE thread, thread2, event, file;
    unsigned at;
    out = CreateFileA("C:\\NDPHLPR.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    DeleteFileA("C:\\WINDOWS\\SYSTEM\\NDPHLPR.VXD");
    open_device();
    file = CreateFileA("C:\\WINDOWS\\SYSTEM\\NDPHLPR.VXD", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
    WriteFile(file, "MZ", 2, &done, 0);
    CloseHandle(file);
    device = open_device();
    say("query", control(QUERY, &in, 4, &version, 4));
    say("version", version);
    version = 5;
    say("query, 3 bytes out", control(QUERY, &in, 4, &version, 3));
    say("query, 8 bytes in", control(QUERY, &in, 8, &version, 4));
    say("left alone", version);
    say("other code", control(1, &in, 4, &version, 4));

    thread = CreateThread(0, 0, spinner, 0, 0, &id);
    Sleep(50);
    SuspendThread(thread);
    say("get", registers(GET, id, 0x40010007));
    at = ask.context.Eip;
    say("in the loop", at >= (unsigned)spin && at < (unsigned)spin_end);
    say("ebx", ask.context.Ebx);
    say("get with x87", registers(GET, id, 0x4001003f));
    say("st0 low", *(DWORD *)(ask.context.FloatSave.RegisterArea));
    say("st0 high", *(DWORD *)(ask.context.FloatSave.RegisterArea + 4));
    say("st0 exponent", *(WORD *)(ask.context.FloatSave.RegisterArea + 8));
    /* 1.5 becomes 3 */
    ++*(WORD *)(ask.context.FloatSave.RegisterArea + 8);
    ask.context.Eip = (DWORD)turn;
    ask.context.Esp = (ask.context.Esp & ~15u) - 4;
    ask.own = 9;
    say("set", registers(SET, id, 0x4001003f));
    say("own field", ask.own);
    ResumeThread(thread);
    WaitForSingleObject(thread, 5000);
    say("turned", turned);
    say("stored", (unsigned)(value * 100));
    GetExitCodeThread(thread, &done);
    say("exit code", done);
    say("ended thread", registers(GET, id, 0x40010007));
    say("no such thread", registers(GET, 0xfffe, 0x40010007));

    event = CreateEventA(0, TRUE, FALSE, 0);
    thread2 = CreateThread(0, 0, waiter, event, 0, &id2);
    Sleep(20);
    SuspendThread(thread2);
    say("waiting thread", registers(GET, id2, 0x40010007));
    say("has a stack", ask.context.Esp != 0);
    ask.thread = id2;
    say("short buffer", control(GET, &ask, 0xd4, &ask, 0xd4));
    say("two buffers", control(GET, &ask, sizeof ask, &version, sizeof ask));
    ResumeThread(thread2);
    SetEvent(event);
    say("waiter ends", WaitForSingleObject(thread2, 5000));

    stored = (LONG)RaiseException;
    say("top after the exception", raise_and_go_on());
    say("x87 of the handler", (unsigned)(value * 100));
    say("closed", CloseHandle(device));
    CloseHandle(out);
    ExitProcess(0);
}
