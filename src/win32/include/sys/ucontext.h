// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <stdint.h>
// Darwin-shaped view of an ARM64 Windows CONTEXT, filled by the FEX VEH.
struct neo98_arm_ss
{
    uint64_t __x[29];
    uint64_t __fp;
    uint64_t __lr;
    uint64_t __sp;
    uint64_t __pc;
    uint32_t __cpsr;
    uint32_t __pad;
};
struct neo98_arm_ns
{
    struct
    {
        uint64_t lo, hi;
    } __v[32];
};
struct neo98_mcontext
{
    struct neo98_arm_ss __ss;
    struct neo98_arm_ns __ns;
    struct
    {
        uint64_t __esr;
    } __es;
};
typedef struct ucontext
{
    struct neo98_mcontext *uc_mcontext_storage;
    struct neo98_mcontext *uc_mcontext;
} ucontext_t;
