// SPDX-License-Identifier: GPL-2.0-or-later
// What tools/host_fex_cpu.cpp asks of the system below it: the registers of an
// interrupted thread, one memory at two addresses, and what the processor can
// do. macOS on Apple silicon and Linux on ARM64 (docs/RASPBERRY-PI.md).
#pragma once
#include <FEXCore/Core/HostFeatures.h>
#include <FEXCore/Utils/AllocatorHooks.h>
#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <sys/mman.h>
#include <sys/ucontext.h>
#include <unistd.h>
#if defined(__APPLE__)
#include <mach/mach.h>
#include <mach/mach_vm.h>
#include <pthread.h>
#include <sys/sysctl.h>
#elif defined(__linux__) && defined(__aarch64__)
#include "../src/linux_shared_memory.h"
#include <asm/hwcap.h>
#include <asm/sigcontext.h>
#include <linux/falloc.h>
#include <linux/memfd.h>
#include <fcntl.h>
#include <sys/auxv.h>
#include <sys/syscall.h>
#else
#error FEXCore needs macOS or Linux on ARM64
#endif

namespace FexPlatform
{
#if defined(__APPLE__)
// ------------------------------------------------------------------ macOS
inline uint64_t &X(ucontext_t *uc, unsigned n)
{
    auto &ss = uc->uc_mcontext->__ss;
    return n < 29 ? ss.__x[n] : n == 29 ? ss.__fp : ss.__lr;
}
inline uint64_t &Sp(ucontext_t *uc) { return uc->uc_mcontext->__ss.__sp; }
inline uint64_t &Pc(ucontext_t *uc) { return uc->uc_mcontext->__ss.__pc; }
inline uint8_t *V(ucontext_t *uc, unsigned n) { return reinterpret_cast<uint8_t *>(&uc->uc_mcontext->__ns.__v[n]); }
inline uint64_t Esr(ucontext_t *uc) { return uc->uc_mcontext->__es.__esr; }

// Pages of MAP_JIT are either writable or executable for a thread.
inline void JitWritable(bool on) { pthread_jit_write_protect_np(!on); }
using JitWriteScope = FEXCore::Allocator::NEO98JitWriteScope;

// The pages at source, seen at target too, with the rights they have there.
inline bool Alias(uint8_t *target, uint8_t *source, uint64_t bytes, uint64_t = 0)
{
    mach_vm_address_t address = reinterpret_cast<mach_vm_address_t>(target);
    vm_prot_t current = 0, maximum = 0;
    return mach_vm_remap(mach_task_self(), &address, bytes, 0, VM_FLAGS_FIXED | VM_FLAGS_OVERWRITE, mach_task_self(),
                         reinterpret_cast<mach_vm_address_t>(source), FALSE, &current, &maximum,
                         VM_INHERIT_NONE) == KERN_SUCCESS;
}

// macOS shows any pages of the host twice (Alias).
inline bool AliasFile(uint8_t *, uint8_t *, uint8_t *, uint64_t) { return false; }

// The private pages of one processor, in its window and in its direct view.
class PrivateMemory
{
  public:
    bool Open(uint64_t) { return true; }
    // Zero bytes at both addresses, readable and writable.
    bool Map(uint8_t *window, uint8_t *direct, uint64_t, uint64_t bytes)
    {
        if (mmap(window, bytes, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON | MAP_FIXED, -1, 0) == MAP_FAILED ||
            !Alias(direct, window, bytes))
            return false;
        mprotect(direct, bytes, PROT_READ | PROT_WRITE);
        return true;
    }
    // Both views are gone, and the bytes with them.
    void Release(uint64_t, uint64_t) {}
};

inline bool Feature(const char *name)
{
    int value = 0;
    size_t size = sizeof value;
    return sysctlbyname(name, &value, &size, nullptr, 0) == 0 && value;
}
inline void DetectFeatures(FEXCore::HostFeatures &f)
{
    f.DCacheLineLog2 = 6;
    f.SupportsCRC = Feature("hw.optional.armv8_crc32");
    f.SupportsAtomics = Feature("hw.optional.arm.FEAT_LSE");
    f.SupportsRCPC = Feature("hw.optional.arm.FEAT_LRCPC");
    f.SupportsTSOImm9 = Feature("hw.optional.arm.FEAT_LRCPC2");
    f.SupportsAES = Feature("hw.optional.arm.FEAT_AES");
    f.SupportsSHA = Feature("hw.optional.arm.FEAT_SHA256");
    f.SupportsPMULL_128Bit = Feature("hw.optional.arm.FEAT_PMULL");
    f.SupportsFlagM = Feature("hw.optional.arm.FEAT_FlagM");
    f.SupportsFlagM2 = Feature("hw.optional.arm.FEAT_FlagM2");
    f.SupportsFRINTTS = Feature("hw.optional.arm.FEAT_FRINTTS");
    f.SupportsDotProd = Feature("hw.optional.arm.FEAT_DotProd");
    f.SupportsFCMA = Feature("hw.optional.arm.FEAT_FCMA");
    f.SupportsCSSC = Feature("hw.optional.arm.FEAT_CSSC");
    f.SupportsRPRES = Feature("hw.optional.arm.FEAT_RPRES");
    f.SupportsAFP = Feature("hw.optional.arm.FEAT_AFP");
    f.SupportsI8MM = Feature("hw.optional.arm.FEAT_I8MM");
    f.SupportsPreserveAllABI = 1;
    f.CPUMIDRs.push_back(0x610F0000);
}
#else
// ------------------------------------------------------------------ Linux
static_assert(sizeof(unsigned long long) == sizeof(uint64_t));
inline uint64_t &X(ucontext_t *uc, unsigned n) { return reinterpret_cast<uint64_t &>(uc->uc_mcontext.regs[n]); }
inline uint64_t &Sp(ucontext_t *uc) { return reinterpret_cast<uint64_t &>(uc->uc_mcontext.sp); }
inline uint64_t &Pc(ucontext_t *uc) { return reinterpret_cast<uint64_t &>(uc->uc_mcontext.pc); }
// The records the kernel puts behind the general registers.
template <typename Record> Record *Find(ucontext_t *uc, uint32_t magic)
{
    auto *at = reinterpret_cast<uint8_t *>(uc->uc_mcontext.__reserved);
    auto *end = at + sizeof uc->uc_mcontext.__reserved;
    while (at + sizeof(_aarch64_ctx) <= end)
    {
        auto *head = reinterpret_cast<_aarch64_ctx *>(at);
        if (head->magic == magic)
            return reinterpret_cast<Record *>(at);
        if (!head->magic || !head->size)
            break;
        at += head->size;
    }
    return nullptr;
}
// The kernel always writes the record of the vector registers.
inline uint8_t *V(ucontext_t *uc, unsigned n)
{
    return reinterpret_cast<uint8_t *>(&Find<fpsimd_context>(uc, FPSIMD_MAGIC)->vregs[n]);
}
inline uint64_t Esr(ucontext_t *uc)
{
    const auto *record = Find<esr_context>(uc, ESR_MAGIC);
    return record ? record->esr : 0;
}

inline void JitWritable(bool) {}
// Its pages are writable and executable at once.
struct JitWriteScope
{
    JitWriteScope() {}
};

inline int MemoryFile(const char *name) { return int(syscall(SYS_memfd_create, name, MFD_CLOEXEC)); }
// mremap of nothing makes a second mapping of the same pages, and only of
// shared ones: it refuses the ordinary pages of the allocator.
inline bool Duplicate(uint8_t *target, uint8_t *source, uint64_t bytes)
{
    return mremap(source, 0, bytes, MREMAP_MAYMOVE | MREMAP_FIXED, target) != MAP_FAILED;
}
inline bool Shared(uint8_t *page, uint64_t bytes)
{
    void *second = mremap(page, 0, bytes, MREMAP_MAYMOVE);
    if (second == MAP_FAILED)
        return false;
    munmap(second, bytes);
    return true;
}
// Pages of the allocator become pages of a memory file, in place and with
// their bytes. Whoever has their address notices nothing, and a block of its
// own mapping takes them along when it is freed.
inline bool Share(uint8_t *source, uint64_t bytes)
{
    const int fd = MemoryFile("neo98-shared");
    if (fd < 0)
        return false;
    bool okay = !ftruncate(fd, off_t(bytes));
    for (uint64_t done = 0; okay && done < bytes;)
    {
        const ssize_t n = pwrite(fd, source + done, bytes - done, off_t(done));
        if (n > 0)
            done += uint64_t(n);
        else
            okay = n < 0 && errno == EINTR;
    }
    okay = okay && mmap(source, bytes, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_FIXED, fd, 0) != MAP_FAILED;
    close(fd);
    return okay;
}
// The pages at source, seen at target too. The caller will ask for `rest`
// more bytes behind these; those that are not shared yet become so with them,
// in one file instead of one for every page.
inline bool Alias(uint8_t *target, uint8_t *source, uint64_t bytes, uint64_t rest = 0)
{
    if (Duplicate(target, source, bytes))
        return true;
    if (errno != EINVAL)
        return false;
    uint64_t run = bytes;
    while (run < bytes + rest && !Shared(source + run, bytes))
        run += bytes;
    return Share(source, run) && Duplicate(target, source, bytes);
}

// Pages the host allocated as a memory file itself (LinuxSharedMemory), readable
// and writable at both addresses. False for any others.
inline bool AliasFile(uint8_t *window, uint8_t *direct, uint8_t *source, uint64_t bytes)
{
    int file = -1;
    uint64_t offset = 0;
    if (!LinuxSharedMemory::Find(source, bytes, file, offset) || offset % uint64_t(sysconf(_SC_PAGESIZE)))
        return false;
    for (uint8_t *view : {window, direct})
        if (mmap(view, bytes, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_FIXED, file, off_t(offset)) == MAP_FAILED)
            return false;
    return true;
}

// The private pages of one processor are a file in memory, each at the offset
// of its guest address, so neighbours are one mapping for the kernel.
class PrivateMemory
{
    int fd = -1;

  public:
    ~PrivateMemory()
    {
        if (fd >= 0)
            close(fd);
    }
    bool Open(uint64_t bytes)
    {
        fd = MemoryFile("neo98-guest");
        return fd >= 0 && !ftruncate(fd, off_t(bytes));
    }
    bool Map(uint8_t *window, uint8_t *direct, uint64_t offset, uint64_t bytes)
    {
        for (uint8_t *view : {window, direct})
            if (mmap(view, bytes, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_FIXED, fd, off_t(offset)) == MAP_FAILED)
                return false;
        return true;
    }
    // The bytes go back to the host, and the pages read as zero next time.
    void Release(uint64_t offset, uint64_t bytes)
    {
        const int error = errno;
        while (fallocate(fd, FALLOC_FL_PUNCH_HOLE | FALLOC_FL_KEEP_SIZE, off_t(offset), off_t(bytes)) && errno == EINTR)
        {
        }
        errno = error;
    }
};

inline void DetectFeatures(FEXCore::HostFeatures &f)
{
    unsigned long caps = getauxval(AT_HWCAP), caps2 = getauxval(AT_HWCAP2);
    // NEO98_FEX_HOST=cortex-a72 (Raspberry Pi 4) or cortex-a76 (Raspberry
    // Pi 5) uses nothing that processor lacks, to test its translations on a
    // larger one.
    if (const char *host = getenv("NEO98_FEX_HOST"))
    {
        const unsigned long a72 = HWCAP_FP | HWCAP_ASIMD | HWCAP_CRC32 | HWCAP_CPUID;
        const unsigned long a76 = a72 | HWCAP_AES | HWCAP_PMULL | HWCAP_SHA1 | HWCAP_SHA2 | HWCAP_ATOMICS |
                                  HWCAP_FPHP | HWCAP_ASIMDHP | HWCAP_ASIMDRDM | HWCAP_LRCPC | HWCAP_DCPOP | HWCAP_ASIMDDP;
        if (!strcmp(host, "cortex-a72")) { caps &= a72; caps2 = 0; }
        if (!strcmp(host, "cortex-a76")) { caps &= a76; caps2 = 0; }
    }
    uint64_t cache_type = 0;
    __asm__ volatile("mrs %0, ctr_el0" : "=r"(cache_type));
    f.DCacheLineLog2 = (cache_type >> 16) & 15; // of words, as DCacheSize takes it
    f.SupportsCRC = (caps & HWCAP_CRC32) != 0;
    f.SupportsAtomics = (caps & HWCAP_ATOMICS) != 0;
    f.SupportsRCPC = (caps & HWCAP_LRCPC) != 0;
    f.SupportsTSOImm9 = (caps & HWCAP_ILRCPC) != 0;
    f.SupportsAES = (caps & HWCAP_AES) != 0;
    f.SupportsSHA = (caps & HWCAP_SHA2) != 0;
    f.SupportsPMULL_128Bit = (caps & HWCAP_PMULL) != 0;
    f.SupportsFlagM = (caps & HWCAP_FLAGM) != 0;
    f.SupportsFlagM2 = (caps2 & HWCAP2_FLAGM2) != 0;
    f.SupportsFRINTTS = (caps2 & HWCAP2_FRINT) != 0;
    f.SupportsDotProd = (caps & HWCAP_ASIMDDP) != 0;
    f.SupportsFCMA = (caps & HWCAP_FCMA) != 0;
    f.SupportsRPRES = (caps2 & HWCAP2_RPRES) != 0;
    f.SupportsAFP = (caps2 & HWCAP2_AFP) != 0;
    f.SupportsI8MM = (caps2 & HWCAP2_I8MM) != 0;
#ifdef HWCAP2_CSSC
    f.SupportsCSSC = (caps2 & HWCAP2_CSSC) != 0;
#endif
#if __has_attribute(preserve_all)
    f.SupportsPreserveAllABI = 1;
#endif
    uint64_t processor = 0x410FD080; // Cortex-A72
    if (caps & HWCAP_CPUID)
        __asm__ volatile("mrs %0, midr_el1" : "=r"(processor));
    f.CPUMIDRs.push_back(uint32_t(processor));
}
#endif
} // namespace FexPlatform
