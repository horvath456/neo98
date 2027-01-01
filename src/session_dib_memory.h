// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

namespace SessionDibMemory
{
// FEXCore shares whole host pages. Apple hosts use 16 KiB pages; Windows
// maps views at the 64 KiB allocation granularity, and MapHost refuses a
// guest address whose offset inside that page differs from the host pointer.
#if defined(_WIN32)
constexpr unsigned Alignment = 0x10000;
#else
constexpr unsigned Alignment = 0x4000;
#endif

// The session maps only the aligned bitmap span. Keep the allocation base
// separately so it can be freed after the last process drops the mapping.
inline unsigned char *Allocate(unsigned bytes, void *&storage)
{
    storage = nullptr;
    if (!bytes || (bytes & (Alignment - 1))) return nullptr;
    unsigned char *bits;
    if (posix_memalign(&storage, Alignment, bytes)) return nullptr;
    bits = static_cast<unsigned char *>(storage);
    memset(bits, 0, bytes);
    return bits;
}
}
