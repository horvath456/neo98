// SPDX-License-Identifier: GPL-2.0-or-later
// MinGW already has signal.h. This file is only used when the shim include
// path is searched first; keep the system header and add the POSIX pieces
// host_fex_cpu.cpp names.
#pragma once
#include_next <signal.h>
#include <stdint.h>
#ifndef SA_SIGINFO
#define SA_SIGINFO 4
#endif
#ifndef SIGBUS
#define SIGBUS 10
#endif
typedef struct
{
    int si_signo;
    int si_code;
    void *si_addr;
} siginfo_t;
struct sigaction
{
    void (*sa_handler)(int);
    void (*sa_sigaction)(int, siginfo_t *, void *);
    unsigned sa_mask;
    int sa_flags;
};
static inline int sigemptyset(unsigned *set) { if (set) *set = 0; return 0; }
int sigaction(int signal, const struct sigaction *action, struct sigaction *previous);
