/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What a copy protection of 1998 to 2000 (SafeDisc) finds in Windows 98, done
   here by a small program of our own: the interrupt table named by SIDT lies
   in memory a program can change, a changed division handler leads to ring 0
   and back, a debug register keeps its value there, TIB+20h is zero without a
   debugger, a program starts with ESP near the end of a page, and the creator
   of a suspended process can read and set the registers of its first thread.
   The exit code is 0 or the number of the check that failed. */
typedef unsigned U;
typedef unsigned char B;
#define API __declspec(dllimport) __stdcall
API void ExitProcess(U);
API char *GetCommandLineA(void);
API U GetModuleFileNameA(U, char *, U);
API U CreateProcessA(const char *, char *, U, U, U, U, U, const char *, U *, U *);
API U GetThreadContext(U, U *);
API U SetThreadContext(U, const U *);
API U ReadProcessMemory(U, U, void *, U, U *);
API U ResumeThread(U);
API U WaitForSingleObject(U, U);
API U GetExitCodeProcess(U, U *);
API U CloseHandle(U);
__attribute__((optnone)) void *memset(void *p, int v, U n) { B *q = p; while (n--) *q++ = (B)v; return p; }
#define CONTEXT_EBX (0xa4 / 4)
#define CONTEXT_EIP (0xb8 / 4)
#define CONTEXT_ESP (0xc4 / 4)

static U divide_error(void)
{
#pragma pack(push, 1)
    struct { unsigned short limit; U base; } table;
#pragma pack(pop)
    __asm__ volatile("sidt %0" : "=m"(table));
    if (table.limit < 7) ExitProcess(2);
    const unsigned short *gate = (const unsigned short *)table.base;
    return gate[0] | (U)gate[3] << 16;
}
/* Ring 0 through the division error, a value into DR2 and back out, ring 3
   through the same error. The first handler drops EIP and CS and pushes the
   code selector it runs under with the address in EBX; the second puts the old
   selector back, which waits in ECX. */
static U ring0(B *handler, U value)
{
    U before, after;
    __asm__ volatile("mov %%cs,%0" : "=r"(before));
    __asm__ volatile(
        "movl $0x530e5858,(%%edi)\n"   /* pop eax; pop eax; push cs; push ebx */
        "movb $0xcf,4(%%edi)\n"        /* iret */
        "movl $1f,%%ebx\n"
        "movl %%cs,%%ecx\n"
        "xorl %%eax,%%eax\n"
        "divl %%eax\n"
        "ud2\n"
        "1: movl %%esi,%%dr2\n"
        "xorl %%esi,%%esi\n"
        "movl %%dr2,%%esi\n"
        "movl $0x53515858,(%%edi)\n"   /* pop eax; pop eax; push ecx; push ebx */
        "movl $2f,%%ebx\n"
        "xorl %%eax,%%eax\n"
        "divl %%eax\n"
        "ud2\n"
        "2:\n"
        : "+S"(value) : "D"(handler) : "eax", "ebx", "ecx", "edx", "memory", "cc");
    __asm__ volatile("mov %%cs,%0" : "=r"(after));
    if ((before & 0xffff) != (after & 0xffff)) ExitProcess(3);
    return value;
}
/* SEH without a library: the handler names the exception and goes on behind
   the two bytes of the instruction. */
static volatile U seen;
static U __cdecl handler_seh(U *record, void *frame, U *context, void *dispatcher)
{
    (void)frame; (void)dispatcher;
    seen = record[0];
    context[CONTEXT_EIP] += 2;
    return 0;
}
__attribute__((noinline)) static U divided(void)
{
    seen = 0;
    __asm__ volatile("pushl %0\npushl %%fs:0\nmovl %%esp,%%fs:0\n"
                     "xorl %%eax,%%eax\nxorl %%edx,%%edx\ndivl %%eax\n"
                     "popl %%fs:0\naddl $4,%%esp\n"
                     :: "r"(handler_seh) : "eax", "edx", "memory", "cc");
    return seen;
}
/* The first code of the suspended child, put there with SetThreadContext. */
__attribute__((noreturn)) static void redirected(void)
{
    U ebx;
    __asm__ volatile("movl %%ebx,%0" : "=r"(ebx));
    ExitProcess(ebx == 0x12345678 ? 77 : 78);
}
__attribute__((noreturn)) static void run(U first_esp)
{
    const char *line = GetCommandLineA();
    if (line[0] == 'c') ExitProcess(5); /* a child that was not redirected */
    U debugger;
    __asm__ volatile("movl %%fs:0x20,%0" : "=r"(debugger));
    if (debugger) ExitProcess(10);
    if ((first_esp & 0xfff) < 0x800) ExitProcess(11);

    if (divided() != 0xc0000094) ExitProcess(12);
    B *handler = (B *)divide_error(), kept[8];
    for (U i = 0; i < 8; ++i) kept[i] = handler[i];
    for (U i = 0; i < 50; ++i)
        if (ring0(handler, 0xffb31146 + i) != 0xffb31146 + i) ExitProcess(13);
    for (U i = 0; i < 8; ++i) handler[i] = kept[i];
    if (divided() != 0xc0000094) ExitProcess(14); /* SEH has the error again */

    char path[260], child[2] = "c";
    U startup[17] = {68}, info[4] = {0}, context[51] = {0x10003}, code = 0, got = 0;
    if (!GetModuleFileNameA(0, path, sizeof path)) ExitProcess(20);
    if (!CreateProcessA(path, child, 0, 0, 0, 0x24, 0, 0, startup, info)) ExitProcess(21);
    if (!GetThreadContext(info[1], context)) ExitProcess(22);
    B byte = 0;
    if (!ReadProcessMemory(info[0], context[CONTEXT_EIP], &byte, 1, &got) || got != 1) ExitProcess(23);
    if ((context[CONTEXT_ESP] & 0xfff) < 0x800) ExitProcess(24);
    context[CONTEXT_EIP] = (U)redirected;
    context[CONTEXT_EBX] = 0x12345678;
    context[0] = 0x10003;
    if (!SetThreadContext(info[1], context)) ExitProcess(25);
    U again[51] = {0x10003};
    if (!GetThreadContext(info[1], again) || again[CONTEXT_EIP] != (U)redirected) ExitProcess(26);
    if (ResumeThread(info[1]) != 1) ExitProcess(27);
    if (WaitForSingleObject(info[0], 10000) || !GetExitCodeProcess(info[0], &code)) ExitProcess(28);
    if (code != 77) ExitProcess(29);
    if (GetThreadContext(info[1], context)) ExitProcess(30); /* an ended thread */
    CloseHandle(info[1]);
    CloseHandle(info[0]);
    ExitProcess(0);
}
__attribute__((naked)) void mainCRTStartup(void)
{
    __asm__ volatile("movl %%esp,%%eax\npushl %%eax\npushl $0\njmp %P0" :: "i"(run));
}
