// SPDX-License-Identifier: GPL-2.0-or-later
// Host pages that one guest process can see at more than one address at
// once: guest pages that X86::Cpu::MapHost maps from the same host bytes are
// one memory. DirectShow's ring buffers need that (\\.\QUARTZ.VXD,
// docs/DIRECTSHOW.md).
//
// Each engine maps host bytes into the guest by itself. Unicorn points a
// region at them. FEXCore maps the host pages into its window a second time
// (tools/host_fex_platform.h; Linux makes them pages of a memory file first),
// so the guest offset and the host offset must agree modulo the host's page
// (16 KiB on a Mac and on a Raspberry Pi 5). The machine of ARM64 processes puts them in its page
// tables. Ordinary pages of the allocator do for all three. They are aligned
// to the host's page here, and a saved state follows them like any other
// block of the heap.
//
// The native processor of Linux x86-64 runs the guest in a space of its own
// and can only show it pages of a file there. Its MapHost copies any other
// bytes instead of sharing them. So on Linux x86-64 the block is a memory file
// (linux_shared_memory.h), whichever engine the process has.
// NEO98_SHARED_MEMORY_POSIX takes the allocator's way there too, for the test
// of that way (tools/test_cpu_ring_alias.py).
#pragma once
#include <cstdint>
#include <cstdlib>
#include <cstring>
#ifdef _WIN32
extern "C" int neo98_getpagesize(void);
extern "C" void neo98_aligned_free(void *block);
#else
#include <unistd.h>
#endif
#if defined(__linux__) && defined(__x86_64__) && !defined(NEO98_SHARED_MEMORY_POSIX)
#include "linux_shared_memory.h"
#define NEO98_SHARED_MEMORY_FILE 1
#endif

namespace HostSharedMemory
{
// The host's page, the least alignment of a block.
inline unsigned PageBytes()
{
#ifdef _WIN32
    const long page = neo98_getpagesize();
#else
    const long page = sysconf(_SC_PAGESIZE);
#endif
    return page > 4096 ? unsigned(page) : 4096u;
}
// A block of `bytes` zeroed bytes, a whole number of 4 KiB pages; null when
// the host has no memory for it.
inline void *Allocate(uint64_t bytes)
{
    if (!bytes || (bytes & 4095) || bytes > (1ull << 32))
        return nullptr;
#ifdef NEO98_SHARED_MEMORY_FILE
    return LinuxSharedMemory::Allocate(bytes); // a new file reads as zeros
#else
    void *block = nullptr;
    if (posix_memalign(&block, PageBytes(), size_t(bytes)))
        return nullptr;
    memset(block, 0, size_t(bytes));
    return block;
#endif
}
inline void Free(void *block)
{
    if (!block)
        return;
#ifdef NEO98_SHARED_MEMORY_FILE
    // A block a loaded state made comes from the allocator (it is the
    // heap's there unless it is a whole number of pages).
    if (LinuxSharedMemory::Free(block))
        return;
#endif
#ifdef _WIN32
    neo98_aligned_free(block);
#else
    free(block);
#endif
}
} // namespace HostSharedMemory
