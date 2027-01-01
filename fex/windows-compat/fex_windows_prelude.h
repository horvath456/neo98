// SPDX-License-Identifier: GPL-2.0-or-later
// Force-included while building FEXCore for the Windows ARM64 Neo98 host.
#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <malloc.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif
static inline void *memalign(size_t align, size_t size)
{
    if (align < sizeof(void *))
        align = sizeof(void *);
    void *raw = malloc(size + align + sizeof(void *));
    if (!raw)
        return 0;
    uintptr_t aligned = ((uintptr_t)raw + sizeof(void *) + align - 1) & ~(uintptr_t)(align - 1);
    ((void **)aligned)[-1] = raw;
    return (void *)aligned;
}
#ifdef __cplusplus
}
#endif
