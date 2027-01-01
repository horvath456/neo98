// SPDX-License-Identifier: GPL-2.0-or-later
// Vectored exception handler that turns a guest fault into the signal frame
// tools/host_fex_cpu.cpp already repairs.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <signal.h>
#include "../src/win32/include/sys/ucontext.h"

extern "C" void neo98_fex_signal(int signal, siginfo_t *info, void *context);
extern "C" int neo98_fex_commit_overcommit(uint64_t address);

namespace
{
void LogUnhandledCrash(DWORD code, ULONG_PTR access_type, const void *addr, const CONTEXT *ctx)
{
    char dir[MAX_PATH] = {};
    const DWORD n = GetEnvironmentVariableA("LOCALAPPDATA", dir, MAX_PATH);
    char path[MAX_PATH] = {};
    if (n > 0 && n < MAX_PATH - 40)
    {
        snprintf(path, sizeof path, "%s\\Neo98", dir);
        CreateDirectoryA(path, nullptr);
        snprintf(path, sizeof path, "%s\\Neo98\\Logs", dir);
        CreateDirectoryA(path, nullptr);
        snprintf(path, sizeof path, "%s\\Neo98\\Logs\\crash.log", dir);
    }
    else
    {
        CreateDirectoryA("build\\Logs", nullptr);
        snprintf(path, sizeof path, "build\\Logs\\crash.log");
    }
    if (FILE *f = fopen(path, "a"))
    {
        const char *op = access_type == 1 ? "write" : access_type == 8 ? "exec" : "read";
        fprintf(f,
                "CRASH code=0x%08lx op=%s pc=0x%llx addr=0x%llx lr=0x%llx sp=0x%llx fp=0x%llx x25=0x%llx\n",
                static_cast<unsigned long>(code), op,
                static_cast<unsigned long long>(ctx->Pc),
                static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(addr)),
                static_cast<unsigned long long>(ctx->Lr),
                static_cast<unsigned long long>(ctx->Sp),
                static_cast<unsigned long long>(ctx->Fp),
                static_cast<unsigned long long>(ctx->X25));
        fflush(f);
        fclose(f);
    }
}

LONG CALLBACK Veh(EXCEPTION_POINTERS *pointers)
{
    const DWORD code = pointers->ExceptionRecord->ExceptionCode;
    if (code != EXCEPTION_ACCESS_VIOLATION && code != EXCEPTION_IN_PAGE_ERROR && code != EXCEPTION_DATATYPE_MISALIGNMENT)
        return EXCEPTION_CONTINUE_SEARCH;
    CONTEXT *ctx = pointers->ContextRecord;
    neo98_mcontext machine{};
    for (int i = 0; i < 29; ++i)
    {
        // ARM64 CONTEXT stores X0-X28 in X[0..28] on this toolchain.
    }
    machine.__ss.__x[0] = ctx->X0;
    machine.__ss.__x[1] = ctx->X1;
    machine.__ss.__x[2] = ctx->X2;
    machine.__ss.__x[3] = ctx->X3;
    machine.__ss.__x[4] = ctx->X4;
    machine.__ss.__x[5] = ctx->X5;
    machine.__ss.__x[6] = ctx->X6;
    machine.__ss.__x[7] = ctx->X7;
    machine.__ss.__x[8] = ctx->X8;
    machine.__ss.__x[9] = ctx->X9;
    machine.__ss.__x[10] = ctx->X10;
    machine.__ss.__x[11] = ctx->X11;
    machine.__ss.__x[12] = ctx->X12;
    machine.__ss.__x[13] = ctx->X13;
    machine.__ss.__x[14] = ctx->X14;
    machine.__ss.__x[15] = ctx->X15;
    machine.__ss.__x[16] = ctx->X16;
    machine.__ss.__x[17] = ctx->X17;
    machine.__ss.__x[18] = ctx->X18;
    machine.__ss.__x[19] = ctx->X19;
    machine.__ss.__x[20] = ctx->X20;
    machine.__ss.__x[21] = ctx->X21;
    machine.__ss.__x[22] = ctx->X22;
    machine.__ss.__x[23] = ctx->X23;
    machine.__ss.__x[24] = ctx->X24;
    machine.__ss.__x[25] = ctx->X25;
    machine.__ss.__x[26] = ctx->X26;
    machine.__ss.__x[27] = ctx->X27;
    machine.__ss.__x[28] = ctx->X28;
    machine.__ss.__fp = ctx->Fp;
    machine.__ss.__lr = ctx->Lr;
    machine.__ss.__sp = ctx->Sp;
    machine.__ss.__pc = ctx->Pc;
    machine.__ss.__cpsr = ctx->Cpsr;
    const bool write = pointers->ExceptionRecord->NumberParameters > 0 && pointers->ExceptionRecord->ExceptionInformation[0] == 1;
    machine.__es.__esr = (write ? 1ull << 6 : 0) | (code == EXCEPTION_DATATYPE_MISALIGNMENT ? 0x21 : 0);
    for (int i = 0; i < 32; ++i)
    {
        machine.__ns.__v[i].lo = ctx->V[i].Low;
        machine.__ns.__v[i].hi = ctx->V[i].High;
    }
    ucontext_t uc{};
    uc.uc_mcontext = &machine;
    uc.uc_mcontext_storage = &machine;
    siginfo_t info{};
    info.si_signo = SIGSEGV;
    info.si_addr = pointers->ExceptionRecord->ExceptionAddress;
    if (pointers->ExceptionRecord->NumberParameters > 1)
        info.si_addr = reinterpret_cast<void *>(pointers->ExceptionRecord->ExceptionInformation[1]);
    if (code == EXCEPTION_ACCESS_VIOLATION && neo98_fex_commit_overcommit(reinterpret_cast<uint64_t>(info.si_addr)))
    {
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    const uint64_t before = machine.__ss.__pc;
    neo98_fex_signal(SIGSEGV, &info, &uc);
    if (machine.__ss.__pc == before && machine.__ss.__x[25] == ctx->X25)
    {
        const ULONG_PTR access_type = pointers->ExceptionRecord->NumberParameters > 0
            ? pointers->ExceptionRecord->ExceptionInformation[0]
            : 0;
        LogUnhandledCrash(code, access_type, info.si_addr, ctx);
        return EXCEPTION_CONTINUE_SEARCH;
    }
    ctx->X0 = machine.__ss.__x[0];
    ctx->X1 = machine.__ss.__x[1];
    ctx->X2 = machine.__ss.__x[2];
    ctx->X3 = machine.__ss.__x[3];
    ctx->X4 = machine.__ss.__x[4];
    ctx->X5 = machine.__ss.__x[5];
    ctx->X6 = machine.__ss.__x[6];
    ctx->X7 = machine.__ss.__x[7];
    ctx->X8 = machine.__ss.__x[8];
    ctx->X9 = machine.__ss.__x[9];
    ctx->X10 = machine.__ss.__x[10];
    ctx->X11 = machine.__ss.__x[11];
    ctx->X12 = machine.__ss.__x[12];
    ctx->X13 = machine.__ss.__x[13];
    ctx->X14 = machine.__ss.__x[14];
    ctx->X15 = machine.__ss.__x[15];
    ctx->X16 = machine.__ss.__x[16];
    ctx->X17 = machine.__ss.__x[17];
    ctx->X19 = machine.__ss.__x[19];
    ctx->X20 = machine.__ss.__x[20];
    ctx->X21 = machine.__ss.__x[21];
    ctx->X22 = machine.__ss.__x[22];
    ctx->X23 = machine.__ss.__x[23];
    ctx->X24 = machine.__ss.__x[24];
    ctx->X25 = machine.__ss.__x[25];
    ctx->X26 = machine.__ss.__x[26];
    ctx->X27 = machine.__ss.__x[27];
    ctx->X28 = machine.__ss.__x[28];
    ctx->Fp = machine.__ss.__fp;
    ctx->Lr = machine.__ss.__lr;
    ctx->Sp = machine.__ss.__sp;
    ctx->Pc = machine.__ss.__pc;
    ctx->Cpsr = machine.__ss.__cpsr;
    for (int i = 0; i < 32; ++i)
    {
        ctx->V[i].Low = machine.__ns.__v[i].lo;
        ctx->V[i].High = machine.__ns.__v[i].hi;
    }
    return EXCEPTION_CONTINUE_EXECUTION;
}
}

extern "C" void neo98_fex_install_veh()
{
    static bool installed = false;
    if (installed)
        return;
    installed = true;
    AddVectoredExceptionHandler(1, Veh);
}
