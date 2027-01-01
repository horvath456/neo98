// SPDX-License-Identifier: GPL-2.0-or-later
// Win32 implementations of the POSIX calls the Neo98 core and host use.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <iphlpapi.h>
#include <icmpapi.h>
#include <io.h>
#include <fcntl.h>
#include <share.h>
#include <direct.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <errno.h>
#include <malloc.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include "include/dlfcn.h"
#include "include/ifaddrs.h"
#include "include/spawn.h"
#include "include/sys/wait.h"
#include "include/termios.h"
#include <process.h>

// Guest files are bytes. The Windows CRT otherwise opens descriptors in text
// mode, and _read stops at the first Ctrl+Z.
static const int neo98_binary_files = (_fmode = _O_BINARY, 0);
#include <winsock2.h>
#include "include/sys/statvfs.h"
#include "include/sys/resource.h"
#include "include/sys/socket.h"

// ifaddrs.h included sys/socket.h, which renames the POSIX socket calls onto
// the shims below. Those shims have to call Winsock, not themselves.
#undef socket
#undef bind
#undef listen
#undef accept
#undef connect
#undef send
#undef recv
#undef sendto
#undef recvfrom
#undef shutdown
#undef setsockopt
#undef getsockopt
#undef getsockname
#undef getpeername

#ifndef MEM_REPLACE_PLACEHOLDER
#define MEM_REPLACE_PLACEHOLDER 0x00004000
#endif
#ifndef MEM_RESERVE_PLACEHOLDER
#define MEM_RESERVE_PLACEHOLDER 0x00040000
#endif
#ifndef MEM_PRESERVE_PLACEHOLDER
#define MEM_PRESERVE_PLACEHOLDER 0x00000002
#endif
#ifndef MEM_COALESCE_PLACEHOLDERS
#define MEM_COALESCE_PLACEHOLDERS 0x00000001
#endif

namespace
{
constexpr int ProtNone = 0, ProtRead = 1, ProtWrite = 2, ProtExec = 4;
constexpr int MapFixed = 0x10, MapAnon = 0x20;

struct Mapping
{
    uint8_t *base = nullptr;
    size_t size = 0;
    HANDLE section = nullptr;
    bool placeholder = false;
    bool view = false;
    unsigned long long offset = 0;
};

std::mutex vm_lock;
std::vector<Mapping> mappings;

std::once_flag winsock_once;
void StartWinsock()
{
    WSADATA data{};
    WSAStartup(MAKEWORD(2, 2), &data);
}

DWORD PageProtect(int prot)
{
    const bool r = prot & ProtRead, w = prot & ProtWrite, x = prot & ProtExec;
    if (x && w) return PAGE_EXECUTE_READWRITE;
    if (x && r) return PAGE_EXECUTE_READ;
    if (x) return PAGE_EXECUTE;
    if (w) return PAGE_READWRITE;
    if (r) return PAGE_READONLY;
    return PAGE_NOACCESS;
}

size_t RoundUp(size_t value, size_t align)
{
    return (value + align - 1) & ~(align - 1);
}

Mapping *FindLocked(void *addr)
{
    auto *at = static_cast<uint8_t *>(addr);
    for (auto &mapping : mappings)
        if (at >= mapping.base && at < mapping.base + mapping.size)
            return &mapping;
    return nullptr;
}

bool SplitPlaceholder(uint8_t *base, size_t size)
{
    MEMORY_BASIC_INFORMATION info{};
    if (!VirtualQuery(base, &info, sizeof info) || info.State != MEM_RESERVE)
        return false;
    // VirtualQuery reports BaseAddress as the queried page, and RegionSize from
    // there to the end. The placeholder itself starts at AllocationBase, and
    // VirtualFree splits only when lpAddress is that placeholder base: the
    // first call keeps the prefix, the second keeps exactly [base, base+size).
    auto *region = static_cast<uint8_t *>(info.AllocationBase);
    MEMORY_BASIC_INFORMATION whole{};
    if (!region || !VirtualQuery(region, &whole, sizeof whole) || whole.State != MEM_RESERVE)
        return false;
    const size_t region_size = whole.RegionSize;
    if (base < region || base + size > region + region_size)
        return false;
    if (base > region)
    {
        if (!VirtualFree(region, size_t(base - region), MEM_RELEASE | MEM_PRESERVE_PLACEHOLDER))
            return false;
    }
    if (base + size < region + region_size)
    {
        if (!VirtualFree(base, size, MEM_RELEASE | MEM_PRESERVE_PLACEHOLDER))
            return false;
    }
    return true;
}

void CarvePlaceholderLocked(uint8_t *base, size_t size)
{
    for (size_t i = 0; i < mappings.size(); ++i)
    {
        Mapping &mapping = mappings[i];
        if (!mapping.placeholder || !mapping.base)
            continue;
        uint8_t *const start = mapping.base;
        uint8_t *const end = start + mapping.size;
        if (base < start || base + size > end)
            continue;
        mapping.base = nullptr;
        mapping.size = 0;
        mapping.placeholder = false;
        if (base > start)
            mappings.push_back({start, size_t(base - start), nullptr, true, false});
        if (base + size < end)
            mappings.push_back({base + size, size_t(end - (base + size)), nullptr, true, false});
        return;
    }
}

HANDLE MakeSection(size_t size)
{
    return CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_EXECUTE_READWRITE, DWORD(size >> 32), DWORD(size), nullptr);
}

void *MapSection(HANDLE section, void *at, unsigned long long offset, size_t size, int prot, bool replace)
{
    return MapViewOfFile3(section, GetCurrentProcess(), at, offset, size, replace ? MEM_REPLACE_PLACEHOLDER : 0,
                          PageProtect(prot), nullptr, 0);
}

bool SectionHeldLocked(HANDLE section, const Mapping *skip)
{
    if (!section)
        return false;
    for (const auto &mapping : mappings)
        if (&mapping != skip && mapping.section == section)
            return true;
    return false;
}

// Turn [want, want+length) into a placeholder. A view that covers more than
// that range is unmapped and its prefix and suffix are mapped again, because
// Windows replaces a section view only as a whole.
bool MakePlaceholderLocked(uint8_t *want, size_t length)
{
    Mapping *owner = FindLocked(want);
    if (!owner || !owner->base)
        return false;
    if (owner->placeholder)
        return want >= owner->base && want + length <= owner->base + owner->size;
    if (!owner->view || want < owner->base || want + length > owner->base + owner->size)
        return false;
    SYSTEM_INFO info{};
    GetSystemInfo(&info);
    const size_t gran = info.dwAllocationGranularity;
    if (((want - owner->base) % gran) || (length % gran))
        return false;
    uint8_t *const base = owner->base;
    const size_t size = owner->size;
    HANDLE const section = owner->section;
    const unsigned long long offset = owner->offset;
    if (!UnmapViewOfFile(base))
        return false;
    owner->base = nullptr;
    owner->size = 0;
    owner->section = nullptr;
    owner->view = false;
    owner->placeholder = false;
    owner->offset = 0;
    void *hole = VirtualAlloc2(GetCurrentProcess(), base, size, MEM_RESERVE | MEM_RESERVE_PLACEHOLDER, PAGE_NOACCESS,
                               nullptr, 0);
    if (!hole)
        return false;
    mappings.push_back({static_cast<uint8_t *>(hole), size, nullptr, true, false, 0});
    auto remap = [&](uint8_t *at, unsigned long long view_offset, size_t bytes) {
        if (!bytes)
            return true;
        if (!SplitPlaceholder(at, bytes))
            return false;
        void *view = MapSection(section, at, view_offset, bytes, ProtRead | ProtWrite, true);
        if (!view)
            return false;
        CarvePlaceholderLocked(at, bytes);
        mappings.push_back({static_cast<uint8_t *>(view), bytes, section, false, true, view_offset});
        return true;
    };
    const size_t prefix = size_t(want - base);
    const size_t suffix_at = prefix + length;
    if (!remap(base, offset, prefix) || !remap(base + suffix_at, offset + suffix_at, size - suffix_at))
        return false;
    if (section && !SectionHeldLocked(section, nullptr))
        CloseHandle(section);
    return FindLocked(want) && FindLocked(want)->placeholder;
}

struct SocketSlot
{
    SOCKET socket = INVALID_SOCKET;
    bool used = false;
    int flags = 0;
};
std::mutex socket_lock;
std::vector<SocketSlot> sockets;
constexpr int SocketBase = 0x40000000;

int Remember(SOCKET socket)
{
    std::lock_guard<std::mutex> guard(socket_lock);
    for (size_t i = 0; i < sockets.size(); ++i)
        if (!sockets[i].used)
        {
            sockets[i] = {socket, true, 0};
            return SocketBase + int(i);
        }
    sockets.push_back({socket, true, 0});
    return SocketBase + int(sockets.size() - 1);
}

SocketSlot *Slot(int fd)
{
    if (fd < SocketBase)
        return nullptr;
    const size_t index = size_t(fd - SocketBase);
    if (index >= sockets.size() || !sockets[index].used)
        return nullptr;
    return &sockets[index];
}

int FailWsa()
{
    const int error = WSAGetLastError();
    switch (error)
    {
    case WSAEWOULDBLOCK: errno = EWOULDBLOCK; break;
    case WSAEINPROGRESS: errno = EINPROGRESS; break;
    case WSAEALREADY: errno = EALREADY; break;
    case WSAENOTSOCK: errno = ENOTSOCK; break;
    case WSAECONNRESET: errno = ECONNRESET; break;
    case WSAECONNREFUSED: errno = ECONNREFUSED; break;
    case WSAECONNABORTED: errno = ECONNABORTED; break;
    case WSAETIMEDOUT: errno = ETIMEDOUT; break;
    case WSAEADDRINUSE: errno = EADDRINUSE; break;
    case WSAEADDRNOTAVAIL: errno = EADDRNOTAVAIL; break;
    case WSAENETUNREACH: errno = ENETUNREACH; break;
    case WSAEHOSTUNREACH: errno = EHOSTUNREACH; break;
    case WSAEISCONN: errno = EISCONN; break;
    case WSAENOTCONN: errno = ENOTCONN; break;
    case WSAESHUTDOWN: errno = EPIPE; break;
    case WSAEMSGSIZE: errno = EMSGSIZE; break;
    default: errno = EIO; break;
    }
    return -1;
}

HMODULE ModuleOf(void *handle)
{
    if (!handle || handle == (void *)(intptr_t)-1)
        return GetModuleHandleW(nullptr);
    return static_cast<HMODULE>(handle);
}

char dl_error[256];

struct Child
{
    DWORD pid = 0;
    HANDLE process = nullptr;
};
std::mutex child_lock;
std::vector<Child> children;

struct Serial
{
    HANDLE handle = INVALID_HANDLE_VALUE;
    termios state{};
    unsigned baud = 9600;
};
std::mutex serial_lock;
std::unordered_map<int, Serial> serials;

Serial *SerialOf(int fd)
{
    auto found = serials.find(fd);
    return found == serials.end() ? nullptr : &found->second;
}
} // namespace

extern "C" {

void *neo98_mmap(void *addr, size_t length, int prot, int flags, int fd, long long offset)
{
    (void)fd;
    (void)offset;
    if (!length)
    {
        errno = EINVAL;
        return (void *)(intptr_t)-1;
    }
    SYSTEM_INFO info{};
    GetSystemInfo(&info);
    const size_t gran = info.dwAllocationGranularity;
    const size_t page = info.dwPageSize;
    length = RoundUp(length, page);
    std::lock_guard<std::mutex> guard(vm_lock);

    if ((flags & MapFixed) && addr)
    {
        auto *want = static_cast<uint8_t *>(addr);
        Mapping *owner = FindLocked(want);
        if (owner && owner->placeholder)
        {
            if (!SplitPlaceholder(want, length))
            {
                errno = ENOMEM;
                return (void *)(intptr_t)-1;
            }
            HANDLE section = MakeSection(length);
            void *view = section ? MapSection(section, want, 0, length, prot ? prot : ProtRead | ProtWrite, true) : nullptr;
            if (!view)
            {
                if (section) CloseHandle(section);
                errno = ENOMEM;
                return (void *)(intptr_t)-1;
            }
            CarvePlaceholderLocked(want, length);
            mappings.push_back({static_cast<uint8_t *>(view), length, section, false, true});
            if (prot == ProtNone)
                VirtualProtect(view, length, PAGE_NOACCESS, nullptr);
            return view;
        }
        if (owner && owner->view)
        {
            // MAP_FIXED replaces the range. A shared host page and a private
            // one are different sections, so changing protection in place
            // would keep the old bytes.
            if (!MakePlaceholderLocked(want, length))
            {
                errno = ENOMEM;
                return (void *)(intptr_t)-1;
            }
            if (prot == ProtNone)
                return want;
            if (!SplitPlaceholder(want, length))
            {
                errno = ENOMEM;
                return (void *)(intptr_t)-1;
            }
            HANDLE section = MakeSection(length);
            void *view = section ? MapSection(section, want, 0, length, prot, true) : nullptr;
            if (!view)
            {
                if (section)
                    CloseHandle(section);
                errno = ENOMEM;
                return (void *)(intptr_t)-1;
            }
            CarvePlaceholderLocked(want, length);
            mappings.push_back({static_cast<uint8_t *>(view), length, section, false, true, 0});
            return view;
        }
    }

    if (!addr && (prot == ProtNone))
    {
        void *reserved = VirtualAlloc2(GetCurrentProcess(), nullptr, RoundUp(length, gran),
                                       MEM_RESERVE | MEM_RESERVE_PLACEHOLDER, PAGE_NOACCESS, nullptr, 0);
        if (!reserved)
        {
            errno = ENOMEM;
            return (void *)(intptr_t)-1;
        }
        mappings.push_back({static_cast<uint8_t *>(reserved), RoundUp(length, gran), nullptr, true, false});
        return reserved;
    }

    HANDLE section = MakeSection(length);
    void *view = section ? MapSection(section, addr, 0, length, prot ? prot : ProtRead | ProtWrite, false) : nullptr;
    if (!view)
    {
        if (section) CloseHandle(section);
        errno = ENOMEM;
        return (void *)(intptr_t)-1;
    }
    mappings.push_back({static_cast<uint8_t *>(view), length, section, false, true});
    if (prot == ProtNone)
        VirtualProtect(view, length, PAGE_NOACCESS, nullptr);
    else if (!(prot & ProtWrite) || (prot & ProtExec))
        VirtualProtect(view, length, PageProtect(prot), nullptr);
    return view;
}

int neo98_munmap(void *addr, size_t length)
{
    std::lock_guard<std::mutex> guard(vm_lock);
    Mapping *owner = FindLocked(addr);
    if (!owner)
    {
        errno = EINVAL;
        return -1;
    }
    if (owner->view)
        UnmapViewOfFile(owner->base);
    else
        VirtualFree(owner->base, 0, MEM_RELEASE);
    if (owner->section && !SectionHeldLocked(owner->section, owner))
        CloseHandle(owner->section);
    owner->base = nullptr;
    owner->size = 0;
    owner->section = nullptr;
    (void)length;
    return 0;
}

int neo98_map_alias(void *target, void *source, size_t length)
{
    std::lock_guard<std::mutex> guard(vm_lock);
    Mapping *from = FindLocked(source);
    if (!from || !from->section || static_cast<uint8_t *>(source) < from->base ||
        static_cast<uint8_t *>(source) + length > from->base + from->size)
    {
        errno = EINVAL;
        return -1;
    }
    const unsigned long long offset = from->offset + size_t(static_cast<uint8_t *>(source) - from->base);
    HANDLE section = from->section;
    auto *want = static_cast<uint8_t *>(target);
    Mapping *into = FindLocked(want);
    if (!into || (!into->placeholder && !into->view))
    {
        errno = EINVAL;
        return -1;
    }
    if (into->view && !MakePlaceholderLocked(want, length))
    {
        errno = ENOMEM;
        return -1;
    }
    if (!SplitPlaceholder(want, length))
    {
        errno = ENOMEM;
        return -1;
    }
    void *view = MapSection(section, want, offset, length, ProtRead | ProtWrite, true);
    if (!view)
    {
        errno = ENOMEM;
        return -1;
    }
    // The placeholder record can be larger than this view. Keep the unused
    // prefix and suffix, the same way a fixed anonymous map does.
    CarvePlaceholderLocked(want, length);
    mappings.push_back({static_cast<uint8_t *>(view), length, section, false, true, offset});
    return 0;
}

int neo98_mprotect(void *addr, size_t length, int prot)
{
    if (!length)
        return 0;
    DWORD old = 0;
    if (VirtualProtect(addr, length, PageProtect(prot), &old))
    {
        if (prot & ProtExec)
            FlushInstructionCache(GetCurrentProcess(), addr, length);
        return 0;
    }
    auto *cur = static_cast<uint8_t *>(addr);
    auto *const end = cur + length;
    while (cur < end)
    {
        MEMORY_BASIC_INFORMATION info{};
        if (!VirtualQuery(cur, &info, sizeof info) || !info.RegionSize)
        {
            errno = ENOMEM;
            return -1;
        }
        const size_t offset = size_t(cur - static_cast<uint8_t *>(info.BaseAddress));
        size_t chunk = info.RegionSize - offset;
        if (chunk > size_t(end - cur))
            chunk = size_t(end - cur);
        if (info.State == MEM_RESERVE)
        {
            // A reserved placeholder is committed by mapping a fresh section over it.
            void *mapped = neo98_mmap(cur, chunk, prot, MapFixed | MapAnon, -1, 0);
            if (mapped == (void *)(intptr_t)-1)
            {
                errno = EACCES;
                return -1;
            }
        }
        else if (info.State == MEM_COMMIT)
        {
            if (!VirtualProtect(cur, chunk, PageProtect(prot), &old))
            {
                errno = EACCES;
                return -1;
            }
            if (prot & ProtExec)
                FlushInstructionCache(GetCurrentProcess(), cur, chunk);
        }
        else
        {
            errno = ENOMEM;
            return -1;
        }
        cur += chunk;
    }
    return 0;
}

int neo98_msync(void *, size_t, int) { return 0; }
int neo98_madvise(void *, size_t, int) { return 0; }

struct AlignedBlock
{
    size_t bytes = 0;
};

std::mutex aligned_lock;
std::unordered_map<void *, AlignedBlock> aligned_blocks;

int neo98_posix_memalign(void **memptr, size_t alignment, size_t size)
{
    if (!memptr || alignment < sizeof(void *) || (alignment & (alignment - 1)))
        return EINVAL;
    SYSTEM_INFO info{};
    GetSystemInfo(&info);
    // FEX shares these bytes by mapping the same section into its window.
    // The view has to cover every 64 KiB host page MapHost may alias.
    const size_t gran = info.dwAllocationGranularity;
    if (alignment > gran && alignment % gran)
        return EINVAL;
    const size_t bytes = size ? size : 1;
    const size_t mapped = RoundUp(bytes, gran);
    void *view = neo98_mmap(nullptr, mapped, ProtRead | ProtWrite, MapAnon, -1, 0);
    if (view == (void *)(intptr_t)-1)
        return ENOMEM;
    if (reinterpret_cast<uintptr_t>(view) & (alignment - 1))
    {
        neo98_munmap(view, mapped);
        return EINVAL;
    }
    {
        std::lock_guard<std::mutex> guard(aligned_lock);
        aligned_blocks[view] = {bytes};
    }
    *memptr = view;
    return 0;
}

void neo98_aligned_free(void *block)
{
    if (!block)
        return;
    bool mapped = false;
    {
        std::lock_guard<std::mutex> guard(aligned_lock);
        auto found = aligned_blocks.find(block);
        if (found != aligned_blocks.end())
        {
            aligned_blocks.erase(found);
            mapped = true;
        }
    }
    if (mapped)
        neo98_munmap(block, 0);
    else
        free(block);
}

// posix_memalign returns a section view, and POSIX code releases that view
// with free(). The Windows CRT free() must not see those pointers.
void neo98_free(void *block)
{
    neo98_aligned_free(block);
}

void *neo98_memalign(size_t alignment, size_t size)
{
    void *block = nullptr;
    return neo98_posix_memalign(&block, alignment < sizeof(void *) ? sizeof(void *) : alignment, size) ? nullptr : block;
}

int neo98_getpagesize(void)
{
    SYSTEM_INFO info{};
    GetSystemInfo(&info);
    return int(info.dwPageSize);
}

long neo98_sysconf(int name)
{
    SYSTEM_INFO info{};
    GetSystemInfo(&info);
    MEMORYSTATUSEX memory{};
    memory.dwLength = sizeof memory;
    GlobalMemoryStatusEx(&memory);
    if (name == 30)
        return long(info.dwPageSize);
    if (name == 85)
        return long(memory.ullTotalPhys / info.dwPageSize);
    if (name == 84)
        return long(info.dwNumberOfProcessors);
    return -1;
}

int neo98_host_cpu_brand(char *out, unsigned size)
{
    if (!out || size < 2)
        return 0;
    out[0] = 0;
    DWORD bytes = size;
    if (RegGetValueA(HKEY_LOCAL_MACHINE, "HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", "ProcessorNameString",
                     RRF_RT_REG_SZ, nullptr, out, &bytes) != ERROR_SUCCESS || !out[0])
    {
        out[0] = 0;
        return 0;
    }
    out[size - 1] = 0;
    return 1;
}

int neo98_host_cpu_vendor(char *out, unsigned size)
{
    if (!out || size < 2)
        return 0;
    out[0] = 0;
    DWORD bytes = size;
    if (RegGetValueA(HKEY_LOCAL_MACHINE, "HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", "VendorIdentifier",
                     RRF_RT_REG_SZ, nullptr, out, &bytes) != ERROR_SUCCESS || !out[0])
    {
        out[0] = 0;
        return 0;
    }
    out[size - 1] = 0;
    return 1;
}

int neo98_host_memory(unsigned long long *total, unsigned long long *available)
{
    MEMORYSTATUSEX memory{};
    memory.dwLength = sizeof memory;
    if (!total || !available || !GlobalMemoryStatusEx(&memory) || !memory.ullTotalPhys)
        return 0;
    *total = memory.ullTotalPhys;
    *available = memory.ullAvailPhys > memory.ullTotalPhys ? memory.ullTotalPhys : memory.ullAvailPhys;
    return 1;
}

int neo98_copy_file(const char *from, const char *to)
{
    return from && to && CopyFileA(from, to, FALSE);
}

static bool adapter_name_matches(const char *adapter, const char *name)
{
    if (!adapter || !name || !name[0])
        return false;
    const size_t length = strlen(name);
    return !strncmp(adapter, name, length) && (adapter[length] == 0 || length == 31);
}

int neo98_interface_details(const char *name, unsigned char mac[6], unsigned *gateway, unsigned counters[10])
{
    if (!name || !mac || !gateway || !counters)
        return 0;
    memset(mac, 0, 6);
    *gateway = 0;
    memset(counters, 0, 10 * sizeof(unsigned));
    ULONG size = 16 * 1024;
    std::vector<unsigned char> buffer(size);
    ULONG result = GetAdaptersAddresses(AF_INET, GAA_FLAG_INCLUDE_PREFIX | GAA_FLAG_INCLUDE_GATEWAYS, nullptr,
                                        reinterpret_cast<IP_ADAPTER_ADDRESSES *>(buffer.data()), &size);
    if (result == ERROR_BUFFER_OVERFLOW)
    {
        buffer.resize(size);
        result = GetAdaptersAddresses(AF_INET, GAA_FLAG_INCLUDE_PREFIX | GAA_FLAG_INCLUDE_GATEWAYS, nullptr,
                                      reinterpret_cast<IP_ADAPTER_ADDRESSES *>(buffer.data()), &size);
    }
    if (result != NO_ERROR)
        return 0;
    for (auto *adapter = reinterpret_cast<IP_ADAPTER_ADDRESSES *>(buffer.data()); adapter; adapter = adapter->Next)
    {
        if (!adapter_name_matches(adapter->AdapterName, name))
            continue;
        if (adapter->PhysicalAddressLength >= 6)
            memcpy(mac, adapter->PhysicalAddress, 6);
        for (auto *hop = adapter->FirstGatewayAddress; hop; hop = hop->Next)
        {
            if (!hop->Address.lpSockaddr || hop->Address.lpSockaddr->sa_family != AF_INET)
                continue;
            const auto *in = reinterpret_cast<const sockaddr_in *>(hop->Address.lpSockaddr);
            *gateway = ntohl(in->sin_addr.s_addr);
            break;
        }
        MIB_IFROW row{};
        row.dwIndex = adapter->IfIndex;
        if (GetIfEntry(&row) == NO_ERROR)
        {
            counters[0] = row.dwInOctets;
            counters[1] = row.dwOutOctets;
            counters[2] = row.dwInUcastPkts;
            counters[3] = row.dwOutUcastPkts;
            counters[4] = row.dwInNUcastPkts;
            counters[5] = row.dwOutNUcastPkts;
            counters[6] = row.dwInErrors;
            counters[7] = row.dwOutErrors;
            counters[8] = row.dwInDiscards;
            counters[9] = row.dwOutDiscards;
        }
        return 1;
    }
    return 0;
}

int sysctlbyname(const char *name, void *oldp, size_t *oldlenp, void *, size_t)
{
    if (!name || !oldlenp)
        return -1;
    if (!strcmp(name, "hw.memsize"))
    {
        unsigned long long total = 0, available = 0;
        if (!neo98_host_memory(&total, &available))
            return -1;
        if (oldp)
        {
            if (*oldlenp < sizeof total)
                return -1;
            memcpy(oldp, &total, sizeof total);
        }
        *oldlenp = sizeof total;
        return 0;
    }
    if (!strcmp(name, "hw.ncpu") || !strcmp(name, "hw.logicalcpu"))
    {
        SYSTEM_INFO info{};
        GetSystemInfo(&info);
        const int cpus = int(info.dwNumberOfProcessors);
        if (oldp)
        {
            if (*oldlenp < sizeof cpus)
                return -1;
            memcpy(oldp, &cpus, sizeof cpus);
        }
        *oldlenp = sizeof cpus;
        return 0;
    }
    if (!strcmp(name, "hw.pagesize"))
    {
        SYSTEM_INFO info{};
        GetSystemInfo(&info);
        const int page = int(info.dwPageSize);
        if (oldp)
        {
            if (*oldlenp < sizeof page)
                return -1;
            memcpy(oldp, &page, sizeof page);
        }
        *oldlenp = sizeof page;
        return 0;
    }
    return -1;
}

int neo98_mkdir(const char *path, int)
{
    return _mkdir(path);
}

int neo98_rename(const char *from, const char *to)
{
    // POSIX rename replaces an existing file. Windows rename refuses that,
    // and a saved state puts its registry journal in place of the live one.
    if (MoveFileExA(from, to, MOVEFILE_REPLACE_EXISTING))
        return 0;
    const DWORD error = GetLastError();
    if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND)
        errno = ENOENT;
    else if (error == ERROR_ACCESS_DENIED || error == ERROR_SHARING_VIOLATION)
        errno = EACCES;
    else if (error == ERROR_ALREADY_EXISTS || error == ERROR_FILE_EXISTS)
        errno = EEXIST;
    else if (error == ERROR_NOT_SAME_DEVICE)
        errno = EXDEV;
    else
        errno = EIO;
    return -1;
}

long long neo98_pread(int fd, void *buffer, size_t size, long long offset)
{
    const long long here = _telli64(fd);
    if (here < 0 || _lseeki64(fd, offset, SEEK_SET) < 0)
        return -1;
    const int got = _read(fd, buffer, unsigned(size));
    _lseeki64(fd, here, SEEK_SET);
    return got;
}

long long neo98_pwrite(int fd, const void *buffer, size_t size, long long offset)
{
    const long long here = _telli64(fd);
    if (here < 0 || _lseeki64(fd, offset, SEEK_SET) < 0)
        return -1;
    const int put = _write(fd, buffer, unsigned(size));
    _lseeki64(fd, here, SEEK_SET);
    return put;
}

int neo98_fchmod(int, int) { return 0; }

int neo98_flock(int fd, int operation)
{
    HANDLE handle = reinterpret_cast<HANDLE>(_get_osfhandle(fd));
    if (handle == INVALID_HANDLE_VALUE)
    {
        errno = EBADF;
        return -1;
    }
    // Lock a byte past the owner pid. LockFileEx is mandatory, and a read
    // that overlaps the locked range fails, so the lock cannot sit inside
    // the pid text the next start reads back.
    OVERLAPPED overlap{};
    overlap.Offset = 4096;
    if (operation & 8)
        return UnlockFileEx(handle, 0, 1, 0, &overlap) ? 0 : -1;
    DWORD flags = LOCKFILE_EXCLUSIVE_LOCK;
    if (operation & 4)
        flags |= LOCKFILE_FAIL_IMMEDIATELY;
    if (!LockFileEx(handle, flags, 0, 1, 0, &overlap))
    {
        // The single-instance lock treats a held folder as EWOULDBLOCK.
        // Windows reports that as EAGAIN unless this call says otherwise.
        errno = (operation & 4) ? EWOULDBLOCK : EAGAIN;
        return -1;
    }
    return 0;
}

long long neo98_readlink(const char *path, char *buffer, unsigned long size)
{
    // The drive lock names its owner, and a second start reads that process
    // image through the same /proc path the Linux host uses.
    if (!path || !buffer || !size || strncmp(path, "/proc/", 6))
    {
        errno = EINVAL;
        return -1;
    }
    char *end = nullptr;
    const long pid = strtol(path + 6, &end, 10);
    if (!end || strcmp(end, "/exe") || pid <= 0)
    {
        errno = EINVAL;
        return -1;
    }
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, DWORD(pid));
    if (!process)
    {
        errno = ESRCH;
        return -1;
    }
    char image[MAX_PATH];
    DWORD length = MAX_PATH;
    const BOOL okay = QueryFullProcessImageNameA(process, 0, image, &length);
    CloseHandle(process);
    if (!okay || !length)
    {
        errno = EACCES;
        return -1;
    }
    if (length > size)
        length = DWORD(size);
    memcpy(buffer, image, length);
    return length;
}

int neo98_fsync(int fd)
{
    return _commit(fd);
}

int neo98_setenv(const char *name, const char *value, int overwrite)
{
    if (!overwrite && getenv(name))
        return 0;
    return _putenv_s(name, value ? value : "");
}

int neo98_unsetenv(const char *name)
{
    return _putenv_s(name, "");
}

char *neo98_realpath(const char *path, char *resolved)
{
    char buffer[MAX_PATH];
    if (!_fullpath(resolved ? resolved : buffer, path, MAX_PATH))
        return nullptr;
    if (resolved)
        return resolved;
    return _strdup(buffer);
}

void *neo98_dlopen(const char *path, int)
{
    if (!path)
        return GetModuleHandleW(nullptr);
    HMODULE module = LoadLibraryA(path);
    if (!module)
    {
        snprintf(dl_error, sizeof dl_error, "LoadLibrary %s failed (%lu)", path, GetLastError());
        return nullptr;
    }
    dl_error[0] = 0;
    return module;
}

void *neo98_dlsym(void *handle, const char *name)
{
    if (!name)
        return nullptr;
    if (!handle || handle == (void *)0)
    {
        HMODULE module = nullptr;
        if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                               reinterpret_cast<LPCSTR>(&neo98_dlsym), &module))
        {
            if (FARPROC found = GetProcAddress(module, name))
                return reinterpret_cast<void *>(found);
        }
        HANDLE snapshot_unused = nullptr;
        (void)snapshot_unused;
        // Walk the process modules for a patched Unicorn export.
        HMODULE modules[256];
        DWORD needed = 0;
        using EnumFn = BOOL(WINAPI *)(HANDLE, HMODULE *, DWORD, LPDWORD);
        static EnumFn enumerate = reinterpret_cast<EnumFn>(GetProcAddress(GetModuleHandleA("kernel32.dll"), "K32EnumProcessModules"));
        if (enumerate && enumerate(GetCurrentProcess(), modules, sizeof modules, &needed))
        {
            const unsigned count = needed / sizeof(HMODULE);
            for (unsigned i = 0; i < count && i < 256; ++i)
                if (FARPROC found = GetProcAddress(modules[i], name))
                    return reinterpret_cast<void *>(found);
        }
        snprintf(dl_error, sizeof dl_error, "missing symbol %s", name);
        return nullptr;
    }
    FARPROC found = GetProcAddress(ModuleOf(handle), name);
    if (!found)
        snprintf(dl_error, sizeof dl_error, "missing symbol %s", name);
    return reinterpret_cast<void *>(found);
}

int neo98_dlclose(void *handle)
{
    if (!handle || handle == GetModuleHandleW(nullptr))
        return 0;
    return FreeLibrary(static_cast<HMODULE>(handle)) ? 0 : -1;
}

char *neo98_dlerror(void)
{
    return dl_error[0] ? dl_error : nullptr;
}

int dladdr(const void *address, Dl_info *info)
{
    if (!info)
        return 0;
    *info = {};
    if (!address)
        return 0;
    HMODULE module = nullptr;
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCSTR>(address), &module) || !module)
        return 0;
    static thread_local char module_path[MAX_PATH];
    static thread_local char symbol_name[256];
    module_path[0] = 0;
    symbol_name[0] = 0;
    if (!GetModuleFileNameA(module, module_path, MAX_PATH))
        return 0;
    info->dli_fname = module_path;
    info->dli_fbase = module;
    const auto *dos = reinterpret_cast<const IMAGE_DOS_HEADER *>(module);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE)
        return 1;
    const auto *nt = reinterpret_cast<const IMAGE_NT_HEADERS *>(reinterpret_cast<const char *>(module) + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE)
        return 1;
    const auto &directory = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
    if (!directory.VirtualAddress || !directory.Size)
        return 1;
    const auto *exports = reinterpret_cast<const IMAGE_EXPORT_DIRECTORY *>(reinterpret_cast<const char *>(module) + directory.VirtualAddress);
    const auto *names = reinterpret_cast<const DWORD *>(reinterpret_cast<const char *>(module) + exports->AddressOfNames);
    const auto *ordinals = reinterpret_cast<const WORD *>(reinterpret_cast<const char *>(module) + exports->AddressOfNameOrdinals);
    const auto *functions = reinterpret_cast<const DWORD *>(reinterpret_cast<const char *>(module) + exports->AddressOfFunctions);
    for (DWORD i = 0; i < exports->NumberOfNames; ++i)
    {
        const char *name = reinterpret_cast<const char *>(module) + names[i];
        FARPROC found = GetProcAddress(module, name);
        if (found != reinterpret_cast<FARPROC>(const_cast<void *>(address)))
            continue;
        strncpy(symbol_name, name, sizeof symbol_name - 1);
        symbol_name[sizeof symbol_name - 1] = 0;
        info->dli_sname = symbol_name;
        info->dli_saddr = reinterpret_cast<void *>(found);
        return 1;
    }
    (void)ordinals;
    (void)functions;
    return 1;
}

int neo98_dladdr(const void *address, void *info)
{
    return dladdr(address, static_cast<Dl_info *>(info));
}

int neo98_socket(int domain, int type, int protocol)
{
    std::call_once(winsock_once, StartWinsock);
    SOCKET socket = ::socket(domain, type, protocol);
    if (socket == INVALID_SOCKET)
        return FailWsa();
    return Remember(socket);
}

static SOCKET Native(int fd)
{
    SocketSlot *slot = Slot(fd);
    return slot ? slot->socket : INVALID_SOCKET;
}

int neo98_bind(int fd, const struct sockaddr *address, int length)
{
    return ::bind(Native(fd), address, length) ? FailWsa() : 0;
}
int neo98_listen(int fd, int backlog) { return ::listen(Native(fd), backlog) ? FailWsa() : 0; }
int neo98_accept(int fd, struct sockaddr *address, int *length)
{
    SOCKET accepted = ::accept(Native(fd), address, length);
    if (accepted == INVALID_SOCKET)
        return FailWsa();
    return Remember(accepted);
}
int neo98_connect(int fd, const struct sockaddr *address, int length)
{
    return ::connect(Native(fd), address, length) ? FailWsa() : 0;
}
long long neo98_send(int fd, const void *buffer, size_t size, int flags)
{
    const int put = ::send(Native(fd), static_cast<const char *>(buffer), int(size), flags);
    return put < 0 ? FailWsa() : put;
}
long long neo98_recv(int fd, void *buffer, size_t size, int flags)
{
    const int got = ::recv(Native(fd), static_cast<char *>(buffer), int(size), flags);
    return got < 0 ? FailWsa() : got;
}
long long neo98_sendto(int fd, const void *buffer, size_t size, int flags, const struct sockaddr *address, int length)
{
    const int put = ::sendto(Native(fd), static_cast<const char *>(buffer), int(size), flags, address, length);
    return put < 0 ? FailWsa() : put;
}
long long neo98_recvfrom(int fd, void *buffer, size_t size, int flags, struct sockaddr *address, int *length)
{
    const int got = ::recvfrom(Native(fd), static_cast<char *>(buffer), int(size), flags, address, length);
    return got < 0 ? FailWsa() : got;
}
int neo98_shutdown(int fd, int how) { return ::shutdown(Native(fd), how) ? FailWsa() : 0; }
int neo98_setsockopt(int fd, int level, int name, const void *value, int length)
{
    return ::setsockopt(Native(fd), level, name, static_cast<const char *>(value), length) ? FailWsa() : 0;
}
int neo98_getsockopt(int fd, int level, int name, void *value, int *length)
{
    return ::getsockopt(Native(fd), level, name, static_cast<char *>(value), length) ? FailWsa() : 0;
}
int neo98_getsockname(int fd, struct sockaddr *address, int *length)
{
    return ::getsockname(Native(fd), address, length) ? FailWsa() : 0;
}
int neo98_getpeername(int fd, struct sockaddr *address, int *length)
{
    return ::getpeername(Native(fd), address, length) ? FailWsa() : 0;
}

int neo98_close(int fd)
{
    if (SocketSlot *slot = Slot(fd))
    {
        closesocket(slot->socket);
        slot->used = false;
        slot->socket = INVALID_SOCKET;
        return 0;
    }
    {
        std::lock_guard<std::mutex> guard(serial_lock);
        serials.erase(fd);
    }
    return _close(fd);
}

long long neo98_read(int fd, void *buffer, size_t size)
{
    if (Slot(fd))
        return neo98_recv(fd, buffer, size, 0);
    HANDLE serial = INVALID_HANDLE_VALUE;
    {
        std::lock_guard<std::mutex> guard(serial_lock);
        if (Serial *port = SerialOf(fd))
            serial = port->handle;
    }
    if (serial != INVALID_HANDLE_VALUE)
    {
        DWORD got = 0;
        if (!ReadFile(serial, buffer, DWORD(size), &got, nullptr))
        {
            errno = EIO;
            return -1;
        }
        if (!got)
        {
            errno = EAGAIN;
            return -1;
        }
        return got;
    }
    return _read(fd, buffer, unsigned(size));
}

long long neo98_write(int fd, const void *buffer, size_t size)
{
    if (Slot(fd))
        return neo98_send(fd, buffer, size, 0);
    HANDLE serial = INVALID_HANDLE_VALUE;
    {
        std::lock_guard<std::mutex> guard(serial_lock);
        if (Serial *port = SerialOf(fd))
            serial = port->handle;
    }
    if (serial != INVALID_HANDLE_VALUE)
    {
        DWORD put = 0;
        if (!WriteFile(serial, buffer, DWORD(size), &put, nullptr))
        {
            errno = EIO;
            return -1;
        }
        return put;
    }
    return _write(fd, buffer, unsigned(size));
}

int neo98_fcntl(int fd, int command, ...)
{
    va_list args;
    va_start(args, command);
    const int value = (command == 2 || command == 4) ? va_arg(args, int) : 0;
    va_end(args);
    if (SocketSlot *slot = Slot(fd))
    {
        if (command == 3)
            return slot->flags;
        if (command == 4)
        {
            slot->flags = value;
            u_long nonblock = (value & 0x4000) ? 1 : 0;
            ioctlsocket(slot->socket, FIONBIO, &nonblock);
            return 0;
        }
        return 0;
    }
    if (command == 1 || command == 3)
        return 0;
    return 0;
}

int neo98_ioctl(int fd, unsigned long request, ...)
{
    va_list args;
    va_start(args, request);
    void *argument = va_arg(args, void *);
    va_end(args);
    if (SocketSlot *slot = Slot(fd))
        return ioctlsocket(slot->socket, long(request), static_cast<u_long *>(argument)) ? FailWsa() : 0;
    HANDLE serial = INVALID_HANDLE_VALUE;
    {
        std::lock_guard<std::mutex> guard(serial_lock);
        if (Serial *port = SerialOf(fd))
            serial = port->handle;
    }
    if (serial != INVALID_HANDLE_VALUE)
    {
        auto *bits = static_cast<int *>(argument);
        if (request == TIOCMGET && bits)
        {
            DWORD status = 0;
            if (!GetCommModemStatus(serial, &status))
                return -1;
            *bits = (status & MS_CTS_ON ? TIOCM_CTS : 0) | (status & MS_DSR_ON ? TIOCM_DSR : 0) |
                    (status & MS_RING_ON ? TIOCM_RI : 0) | (status & MS_RLSD_ON ? TIOCM_CD : 0);
            return 0;
        }
        if ((request == TIOCMBIS || request == TIOCMBIC) && bits)
        {
            if (*bits & TIOCM_DTR)
                EscapeCommFunction(serial, request == TIOCMBIS ? SETDTR : CLRDTR);
            if (*bits & TIOCM_RTS)
                EscapeCommFunction(serial, request == TIOCMBIS ? SETRTS : CLRRTS);
            return 0;
        }
        if (request == TIOCSBRK)
            return SetCommBreak(serial) ? 0 : -1;
        if (request == TIOCCBRK)
            return ClearCommBreak(serial) ? 0 : -1;
    }
    errno = ENOTTY;
    return -1;
}

int sockatmark(int fd)
{
    u_long mark = 0;
    if (SocketSlot *slot = Slot(fd))
        return ioctlsocket(slot->socket, SIOCATMARK, &mark) ? FailWsa() : int(mark);
    errno = ENOTSOCK;
    return -1;
}

int poll(struct pollfd *fds, unsigned long count, int timeout)
{
    std::vector<WSAPOLLFD> native;
    std::vector<unsigned long> sockets;
    int ready = 0;
    for (unsigned long i = 0; i < count; ++i)
    {
        fds[i].revents = 0;
        if (Slot(int(fds[i].fd)))
        {
            WSAPOLLFD item{};
            item.fd = Native(int(fds[i].fd));
            if (fds[i].events & POLLIN) item.events |= POLLRDNORM;
            if (fds[i].events & POLLOUT) item.events |= POLLWRNORM;
            native.push_back(item);
            sockets.push_back(i);
            continue;
        }
        HANDLE serial = INVALID_HANDLE_VALUE;
        {
            std::lock_guard<std::mutex> guard(serial_lock);
            if (Serial *port = SerialOf(int(fds[i].fd)))
                serial = port->handle;
        }
        if (serial == INVALID_HANDLE_VALUE)
        {
            fds[i].revents = POLLNVAL;
            ++ready;
            continue;
        }
        DWORD errors = 0;
        COMSTAT status{};
        ClearCommError(serial, &errors, &status);
        if ((fds[i].events & POLLIN) && status.cbInQue)
            fds[i].revents |= POLLIN;
        if (fds[i].events & POLLOUT)
            fds[i].revents |= POLLOUT;
        if (fds[i].revents)
            ++ready;
    }
    if (!native.empty())
    {
        const int socket_ready = WSAPoll(native.data(), ULONG(native.size()), ready ? 0 : timeout);
        if (socket_ready < 0)
            return FailWsa();
        for (size_t n = 0; n < native.size(); ++n)
        {
            auto &slot = fds[sockets[n]];
            if (native[n].revents & (POLLRDNORM | POLLIN)) slot.revents |= POLLIN;
            if (native[n].revents & (POLLWRNORM | POLLOUT)) slot.revents |= POLLOUT;
            if (native[n].revents & POLLERR) slot.revents |= POLLERR;
            if (native[n].revents & POLLHUP) slot.revents |= POLLHUP;
            if (slot.revents)
                ++ready;
        }
    }
    else if (!ready && timeout > 0)
        Sleep(DWORD(timeout));
    return ready;
}

int statvfs(const char *path, struct statvfs *out)
{
    ULARGE_INTEGER available{}, total{}, free{};
    if (!GetDiskFreeSpaceExA(path, &available, &total, &free))
    {
        errno = ENOENT;
        return -1;
    }
    *out = {};
    out->f_bsize = out->f_frsize = 4096;
    out->f_blocks = total.QuadPart / 4096;
    out->f_bfree = free.QuadPart / 4096;
    out->f_bavail = available.QuadPart / 4096;
    out->f_namemax = 255;
    return 0;
}

int getrlimit(int, struct rlimit *limit)
{
    if (limit)
        limit->rlim_cur = limit->rlim_max = 8192;
    return 0;
}
int setrlimit(int, const struct rlimit *) { return 0; }

int getifaddrs(struct ifaddrs **list)
{
    std::call_once(winsock_once, StartWinsock);
    ULONG size = 16 * 1024;
    std::vector<unsigned char> buffer(size);
    ULONG result = GetAdaptersAddresses(AF_INET, GAA_FLAG_INCLUDE_PREFIX, nullptr,
                                        reinterpret_cast<IP_ADAPTER_ADDRESSES *>(buffer.data()), &size);
    if (result == ERROR_BUFFER_OVERFLOW)
    {
        buffer.resize(size);
        result = GetAdaptersAddresses(AF_INET, GAA_FLAG_INCLUDE_PREFIX, nullptr,
                                      reinterpret_cast<IP_ADAPTER_ADDRESSES *>(buffer.data()), &size);
    }
    if (result != NO_ERROR)
    {
        errno = EIO;
        return -1;
    }
    ifaddrs *head = nullptr;
    for (auto *adapter = reinterpret_cast<IP_ADAPTER_ADDRESSES *>(buffer.data()); adapter; adapter = adapter->Next)
    {
        for (auto *unicast = adapter->FirstUnicastAddress; unicast; unicast = unicast->Next)
        {
            auto *node = static_cast<ifaddrs *>(calloc(1, sizeof(ifaddrs)));
            auto *addr = static_cast<sockaddr_in *>(calloc(1, sizeof(sockaddr_in)));
            auto *mask = static_cast<sockaddr_in *>(calloc(1, sizeof(sockaddr_in)));
            node->ifa_name = _strdup(adapter->AdapterName);
            node->ifa_flags = 1 | 0x40;
            if (adapter->IfType == IF_TYPE_SOFTWARE_LOOPBACK)
                node->ifa_flags |= 8;
            memcpy(addr, unicast->Address.lpSockaddr, sizeof(sockaddr_in));
            mask->sin_family = AF_INET;
            const ULONG prefix = unicast->OnLinkPrefixLength;
            mask->sin_addr.s_addr = prefix >= 32 ? 0xffffffffu : htonl(prefix ? 0xffffffffu << (32 - prefix) : 0);
            node->ifa_addr = reinterpret_cast<sockaddr *>(addr);
            node->ifa_netmask = reinterpret_cast<sockaddr *>(mask);
            node->ifa_next = head;
            head = node;
        }
    }
    *list = head;
    return 0;
}

void freeifaddrs(struct ifaddrs *list)
{
    while (list)
    {
        ifaddrs *next = list->ifa_next;
        free(list->ifa_name);
        free(list->ifa_addr);
        free(list->ifa_netmask);
        free(list);
        list = next;
    }
}

unsigned long long neo98_host_microseconds(void)
{
    static LARGE_INTEGER frequency = {};
    if (!frequency.QuadPart)
        QueryPerformanceFrequency(&frequency);
    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    return frequency.QuadPart ? (unsigned long long)now.QuadPart * 1000000ull / (unsigned long long)frequency.QuadPart : 0;
}

size_t neo98_malloc_size(const void *block)
{
    if (!block)
        return 0;
    {
        std::lock_guard<std::mutex> guard(aligned_lock);
        auto found = aligned_blocks.find(const_cast<void *>(block));
        if (found != aligned_blocks.end())
            return found->second.bytes;
    }
    // _msize requires a live malloc block and corrupts the heap otherwise.
    // A saved state asks this of every pointer it meets.
    MEMORY_BASIC_INFORMATION info{};
    if (!VirtualQuery(block, &info, sizeof info) || info.State != MEM_COMMIT)
        return 0;
    HANDLE heaps[64];
    const DWORD count = GetProcessHeaps(64, heaps);
    for (DWORD i = 0; i < count && i < 64; ++i)
    {
        if (!HeapValidate(heaps[i], 0, block))
            continue;
        const SIZE_T bytes = HeapSize(heaps[i], 0, block);
        if (bytes != SIZE_MAX)
            return bytes;
    }
    return 0;
}

int utimes(const char *path, const struct timeval *times)
{
    HANDLE file = CreateFileA(path, FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                              nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    if (file == INVALID_HANDLE_VALUE)
    {
        errno = ENOENT;
        return -1;
    }
    FILETIME stamp{};
    GetSystemTimeAsFileTime(&stamp);
    if (times)
    {
        ULARGE_INTEGER value{};
        value.QuadPart = (unsigned long long)times[1].tv_sec * 10000000ull + 116444736000000000ull;
        stamp.dwLowDateTime = value.LowPart;
        stamp.dwHighDateTime = value.HighPart;
    }
    const BOOL ok = SetFileTime(file, nullptr, nullptr, &stamp);
    CloseHandle(file);
    return ok ? 0 : -1;
}

int sigaction(int, const struct sigaction *, struct sigaction *)
{
    return 0;
}

void neo98_image_bounds(uint64_t *slide, uint64_t *begin, uint64_t *end, uint64_t *writable)
{
    auto *base = reinterpret_cast<unsigned char *>(GetModuleHandleW(nullptr));
    auto *dos = reinterpret_cast<IMAGE_DOS_HEADER *>(base);
    auto *nt = reinterpret_cast<IMAGE_NT_HEADERS *>(base + dos->e_lfanew);
    *begin = reinterpret_cast<uint64_t>(base);
    *end = *begin + nt->OptionalHeader.SizeOfImage;
    // The loader rewrites OptionalHeader.ImageBase to the mapped base. The
    // layout table stores preferred addresses from the file on disk.
    unsigned long long preferred = nt->OptionalHeader.ImageBase;
    wchar_t path[MAX_PATH];
    if (GetModuleFileNameW(nullptr, path, MAX_PATH))
    {
        HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                  nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file != INVALID_HANDLE_VALUE)
        {
            IMAGE_DOS_HEADER file_dos{};
            DWORD got = 0;
            if (ReadFile(file, &file_dos, sizeof file_dos, &got, nullptr) && got == sizeof file_dos &&
                file_dos.e_magic == IMAGE_DOS_SIGNATURE &&
                SetFilePointer(file, file_dos.e_lfanew, nullptr, FILE_BEGIN) != INVALID_SET_FILE_POINTER)
            {
                IMAGE_NT_HEADERS file_nt{};
                if (ReadFile(file, &file_nt, sizeof file_nt, &got, nullptr) && got == sizeof file_nt &&
                    file_nt.Signature == IMAGE_NT_SIGNATURE)
                    preferred = file_nt.OptionalHeader.ImageBase;
            }
            CloseHandle(file);
        }
    }
    *slide = *begin - preferred;
    // String literals live in read-only sections below the first writable one.
    *writable = *end;
    auto *section = IMAGE_FIRST_SECTION(nt);
    for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i)
        if (section[i].Characteristics & IMAGE_SCN_MEM_WRITE)
        {
            const uint64_t at = *begin + section[i].VirtualAddress;
            if (at < *writable)
                *writable = at;
        }
}

unsigned neo98_writable_runs(uint64_t begin, uint64_t bytes, uint64_t *out, unsigned capacity)
{
    unsigned count = 0;
    uint64_t at = begin, limit = begin + bytes;
    while (at < limit && count < capacity)
    {
        MEMORY_BASIC_INFORMATION info{};
        if (!VirtualQuery(reinterpret_cast<void *>(at), &info, sizeof info))
            break;
        const uint64_t region = reinterpret_cast<uint64_t>(info.BaseAddress);
        const uint64_t next = region + info.RegionSize;
        const DWORD prot = info.Protect & 0xff;
        const bool writable = info.State == MEM_COMMIT && (prot == PAGE_READWRITE || prot == PAGE_WRITECOPY ||
                              prot == PAGE_EXECUTE_READWRITE || prot == PAGE_EXECUTE_WRITECOPY);
        if (writable)
        {
            const uint64_t from = at > begin ? at : begin;
            const uint64_t to = next < limit ? next : limit;
            if (from < to)
            {
                out[count * 2] = from;
                out[count * 2 + 1] = to;
                ++count;
            }
        }
        if (next <= at)
            break;
        at = next;
    }
    return count;
}

int neo98_module_path(char *out, unsigned capacity)
{
    if (!out || !capacity)
        return 0;
    const DWORD count = GetModuleFileNameA(nullptr, out, capacity);
    return count > 0 && count < capacity;
}

namespace
{
// SHA-256 of the program file, first 16 bytes: the identity tools/state_layout_pe.py writes.
struct Sha256
{
    uint32_t state[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    unsigned char block[64]{};
    unsigned used = 0;
    unsigned long long bits = 0;
    static uint32_t Rotr(uint32_t value, unsigned bits) { return (value >> bits) | (value << (32 - bits)); }
    void Step(const unsigned char *data)
    {
        static const uint32_t k[64] = {
            0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
            0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
            0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
            0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
            0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
            0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
            0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
            0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
        uint32_t w[64];
        for (unsigned i = 0; i < 16; ++i)
            w[i] = (uint32_t(data[i * 4]) << 24) | (uint32_t(data[i * 4 + 1]) << 16) | (uint32_t(data[i * 4 + 2]) << 8) | data[i * 4 + 3];
        for (unsigned i = 16; i < 64; ++i)
        {
            const uint32_t s0 = Rotr(w[i - 15], 7) ^ Rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
            const uint32_t s1 = Rotr(w[i - 2], 17) ^ Rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        uint32_t a = state[0], b = state[1], c = state[2], d = state[3], e = state[4], f = state[5], g = state[6], h = state[7];
        for (unsigned i = 0; i < 64; ++i)
        {
            const uint32_t t1 = h + (Rotr(e, 6) ^ Rotr(e, 11) ^ Rotr(e, 25)) + ((e & f) ^ (~e & g)) + k[i] + w[i];
            const uint32_t t2 = (Rotr(a, 2) ^ Rotr(a, 13) ^ Rotr(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
            h = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
        }
        state[0] += a; state[1] += b; state[2] += c; state[3] += d;
        state[4] += e; state[5] += f; state[6] += g; state[7] += h;
    }
    void Add(const unsigned char *data, size_t size)
    {
        bits += size * 8ull;
        while (size)
        {
            const unsigned room = 64 - used;
            const unsigned take = size < room ? unsigned(size) : room;
            memcpy(block + used, data, take);
            used += take;
            data += take;
            size -= take;
            if (used == 64)
            {
                Step(block);
                used = 0;
            }
        }
    }
    void Finish(unsigned char digest[32])
    {
        block[used++] = 0x80;
        if (used > 56)
        {
            while (used < 64) block[used++] = 0;
            Step(block);
            used = 0;
        }
        while (used < 56) block[used++] = 0;
        for (int i = 7; i >= 0; --i)
            block[used++] = static_cast<unsigned char>(bits >> (i * 8));
        Step(block);
        for (unsigned i = 0; i < 8; ++i)
        {
            digest[i * 4] = static_cast<unsigned char>(state[i] >> 24);
            digest[i * 4 + 1] = static_cast<unsigned char>(state[i] >> 16);
            digest[i * 4 + 2] = static_cast<unsigned char>(state[i] >> 8);
            digest[i * 4 + 3] = static_cast<unsigned char>(state[i]);
        }
    }
};
}

int neo98_image_identity(unsigned char out[16])
{
    wchar_t path[MAX_PATH];
    if (!out || !GetModuleFileNameW(nullptr, path, MAX_PATH))
        return 0;
    FILE *file = _wfopen(path, L"rb");
    if (!file)
        return 0;
    Sha256 hash;
    unsigned char buffer[65536];
    size_t got = 0;
    while ((got = fread(buffer, 1, sizeof buffer, file)) > 0)
        hash.Add(buffer, got);
    const bool ok = !ferror(file);
    fclose(file);
    if (!ok)
        return 0;
    unsigned char digest[32];
    hash.Finish(digest);
    memcpy(out, digest, 16);
    return 1;
}

namespace
{
std::vector<HANDLE> icmp_handles;
}

int neo98_icmp_open(void)
{
    HANDLE handle = IcmpCreateFile();
    if (handle == INVALID_HANDLE_VALUE)
    {
        errno = EACCES;
        return -1;
    }
    for (size_t i = 0; i < icmp_handles.size(); ++i)
        if (!icmp_handles[i])
        {
            icmp_handles[i] = handle;
            return int(i);
        }
    icmp_handles.push_back(handle);
    return int(icmp_handles.size() - 1);
}

void neo98_icmp_close(int handle)
{
    if (handle < 0 || size_t(handle) >= icmp_handles.size() || !icmp_handles[size_t(handle)])
        return;
    IcmpCloseHandle(icmp_handles[size_t(handle)]);
    icmp_handles[size_t(handle)] = nullptr;
}

int neo98_icmp_echo(int handle, unsigned address, const void *request, unsigned request_bytes, unsigned ttl,
                    void *reply, unsigned reply_capacity, unsigned *from, unsigned timeout_ms)
{
    if (handle < 0 || size_t(handle) >= icmp_handles.size() || !icmp_handles[size_t(handle)] || !reply || reply_capacity < 28)
    {
        errno = EINVAL;
        return -1;
    }
    // IcmpSendEcho takes the payload after the ICMP header and answers with
    // its own reply record. The guest expects the IPv4 datagram.
    const unsigned char *packet = static_cast<const unsigned char *>(request);
    const unsigned payload = request_bytes > 8 ? request_bytes - 8 : 0;
    std::vector<unsigned char> answer(sizeof(ICMP_ECHO_REPLY) + payload + 8);
    IP_OPTION_INFORMATION options{};
    options.Ttl = static_cast<unsigned char>(ttl ? (ttl > 255 ? 255 : ttl) : 128);
    const DWORD replies = IcmpSendEcho(icmp_handles[size_t(handle)], htonl(address),
                                       const_cast<unsigned char *>(packet + (request_bytes > 8 ? 8 : 0)), WORD(payload),
                                       &options, answer.data(), DWORD(answer.size()), timeout_ms ? timeout_ms : 1000);
    if (!replies)
    {
        const DWORD error = GetLastError();
        errno = error == IP_REQ_TIMED_OUT ? ETIMEDOUT : EIO;
        return -1;
    }
    const auto *echo = reinterpret_cast<const ICMP_ECHO_REPLY *>(answer.data());
    if (echo->Status != IP_SUCCESS)
    {
        errno = EHOSTUNREACH;
        return -1;
    }
    const unsigned data = echo->DataSize;
    const unsigned total = 20 + 8 + data;
    if (total > reply_capacity)
    {
        errno = EMSGSIZE;
        return -1;
    }
    unsigned char *out = static_cast<unsigned char *>(reply);
    memset(out, 0, total);
    out[0] = 0x45;
    out[2] = static_cast<unsigned char>(total >> 8);
    out[3] = static_cast<unsigned char>(total);
    out[8] = echo->Options.Ttl ? echo->Options.Ttl : 128;
    out[9] = IPPROTO_ICMP;
    const unsigned source = ntohl(echo->Address);
    out[12] = static_cast<unsigned char>(source >> 24);
    out[13] = static_cast<unsigned char>(source >> 16);
    out[14] = static_cast<unsigned char>(source >> 8);
    out[15] = static_cast<unsigned char>(source);
    out[16] = 127;
    out[19] = 1;
    out[20] = 0;
    out[21] = 0;
    if (request_bytes >= 8)
    {
        out[24] = packet[4];
        out[25] = packet[5];
        out[26] = packet[6];
        out[27] = packet[7];
    }
    if (data && echo->Data)
        memcpy(out + 28, echo->Data, data);
    unsigned sum = 0;
    for (unsigned i = 0; i < 20; i += 2)
        sum += unsigned(out[i]) << 8 | out[i + 1];
    while (sum >> 16)
        sum = (sum & 0xffff) + (sum >> 16);
    sum = ~sum & 0xffff;
    out[10] = static_cast<unsigned char>(sum >> 8);
    out[11] = static_cast<unsigned char>(sum);
    sum = 0;
    const unsigned icmp_bytes = 8 + data;
    for (unsigned i = 0; i + 1 < icmp_bytes; i += 2)
        sum += unsigned(out[20 + i]) << 8 | out[21 + i];
    if (icmp_bytes & 1)
        sum += unsigned(out[20 + icmp_bytes - 1]) << 8;
    while (sum >> 16)
        sum = (sum & 0xffff) + (sum >> 16);
    sum = ~sum & 0xffff;
    out[22] = static_cast<unsigned char>(sum >> 8);
    out[23] = static_cast<unsigned char>(sum);
    if (from)
        *from = source;
    return int(total);
}

int neo98_file_hidden(const char *path)
{
    if (!path)
        return 0;
    const DWORD attributes = GetFileAttributesA(path);
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_HIDDEN);
}

int neo98_pipe(int fds[2])
{
    if (!fds)
    {
        errno = EINVAL;
        return -1;
    }
    HANDLE reader = nullptr, writer = nullptr;
    SECURITY_ATTRIBUTES inherit{sizeof inherit, nullptr, TRUE};
    if (!CreatePipe(&reader, &writer, &inherit, 0))
    {
        errno = EMFILE;
        return -1;
    }
    fds[0] = _open_osfhandle(reinterpret_cast<intptr_t>(reader), _O_RDONLY | _O_BINARY);
    fds[1] = _open_osfhandle(reinterpret_cast<intptr_t>(writer), _O_WRONLY | _O_BINARY);
    if (fds[0] < 0 || fds[1] < 0)
    {
        if (fds[0] >= 0) _close(fds[0]); else CloseHandle(reader);
        if (fds[1] >= 0) _close(fds[1]); else CloseHandle(writer);
        errno = EMFILE;
        return -1;
    }
    return 0;
}

int neo98_usleep(unsigned microseconds)
{
    Sleep((microseconds + 999) / 1000);
    return 0;
}

int neo98_gettimeofday(void *tv, void *)
{
    if (!tv)
    {
        errno = EFAULT;
        return -1;
    }
    FILETIME file{};
    GetSystemTimeAsFileTime(&file);
    ULARGE_INTEGER ticks{};
    ticks.LowPart = file.dwLowDateTime;
    ticks.HighPart = file.dwHighDateTime;
    const unsigned long long unix = ticks.QuadPart / 10 - 11644473600000000ull;
    auto *out = static_cast<timeval *>(tv);
    out->tv_sec = long(unix / 1000000ull);
    out->tv_usec = long(unix % 1000000ull);
    return 0;
}

namespace
{
void QuoteArg(std::string &out, const char *text)
{
    out += '"';
    for (const char *at = text ? text : ""; *at; ++at)
    {
        if (*at == '"')
            out += '\\';
        out += *at;
    }
    out += '"';
}

HANDLE OpenAction(const posix_spawn_file_actions_t *actions, int fd, HANDLE fallback)
{
    if (!actions)
        return fallback;
    for (int i = 0; i < actions->count; ++i)
    {
        if (actions->fd[i] != fd)
            continue;
        const char *path = actions->path[i];
        if (!strcmp(path, "/dev/null"))
            path = "NUL";
        SECURITY_ATTRIBUTES inherit{sizeof inherit, nullptr, TRUE};
        const DWORD access = fd == 0 ? GENERIC_READ : GENERIC_WRITE;
        const DWORD create = (actions->flags[i] & _O_CREAT) ? CREATE_ALWAYS : OPEN_EXISTING;
        HANDLE handle = CreateFileA(path, access, FILE_SHARE_READ | FILE_SHARE_WRITE, &inherit, create, FILE_ATTRIBUTE_NORMAL, nullptr);
        return handle;
    }
    return fallback;
}

int Spawn(pid_t *pid, const char *path, const posix_spawn_file_actions_t *actions, char *const argv[],
          char *const envp[], bool search)
{
    if (!path || !argv)
        return EINVAL;
    std::string environment;
    if (envp)
    {
        for (int i = 0; envp[i]; ++i)
        {
            environment.append(envp[i]);
            environment.push_back('\0');
        }
        if (environment.empty())
            environment.push_back('\0');
        environment.push_back('\0');
    }
    char resolved[MAX_PATH];
    const char *program = path;
    if (search && !strchr(path, '\\') && !strchr(path, '/'))
    {
        if (!SearchPathA(nullptr, path, ".exe", MAX_PATH, resolved, nullptr) &&
            !SearchPathA(nullptr, path, nullptr, MAX_PATH, resolved, nullptr))
            return ENOENT;
        program = resolved;
    }
    std::string command;
    for (int i = 0; argv[i]; ++i)
    {
        if (i)
            command += ' ';
        QuoteArg(command, argv[i]);
    }
    HANDLE in = OpenAction(actions, 0, GetStdHandle(STD_INPUT_HANDLE));
    HANDLE out = OpenAction(actions, 1, GetStdHandle(STD_OUTPUT_HANDLE));
    HANDLE err = OpenAction(actions, 2, GetStdHandle(STD_ERROR_HANDLE));
    if (in == INVALID_HANDLE_VALUE || out == INVALID_HANDLE_VALUE || err == INVALID_HANDLE_VALUE)
        return ENOENT;
    STARTUPINFOA startup{};
    startup.cb = sizeof startup;
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdInput = in;
    startup.hStdOutput = out;
    startup.hStdError = err;
    PROCESS_INFORMATION process{};
    std::string mutable_command = command;
    const BOOL started = CreateProcessA(program, mutable_command.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW,
                                        envp ? environment.data() : nullptr, nullptr, &startup, &process);
    if (actions)
    {
        if (in != GetStdHandle(STD_INPUT_HANDLE)) CloseHandle(in);
        if (out != GetStdHandle(STD_OUTPUT_HANDLE)) CloseHandle(out);
        if (err != GetStdHandle(STD_ERROR_HANDLE)) CloseHandle(err);
    }
    if (!started)
        return GetLastError() == ERROR_FILE_NOT_FOUND ? ENOENT : EIO;
    CloseHandle(process.hThread);
    {
        std::lock_guard<std::mutex> guard(child_lock);
        children.push_back({process.dwProcessId, process.hProcess});
    }
    if (pid)
        *pid = pid_t(process.dwProcessId);
    return 0;
}

}

int posix_spawn_file_actions_init(posix_spawn_file_actions_t *actions)
{
    if (!actions)
        return EINVAL;
    *actions = {};
    return 0;
}

int posix_spawn_file_actions_destroy(posix_spawn_file_actions_t *actions)
{
    if (actions)
        *actions = {};
    return 0;
}

int posix_spawn_file_actions_addopen(posix_spawn_file_actions_t *actions, int fd, const char *path, int flags, int mode)
{
    if (!actions || !path || actions->count >= 4)
        return EINVAL;
    const int at = actions->count++;
    actions->fd[at] = fd;
    actions->flags[at] = flags;
    actions->mode[at] = mode;
    strncpy(actions->path[at], path, sizeof actions->path[at] - 1);
    actions->path[at][sizeof actions->path[at] - 1] = 0;
    return 0;
}

int posix_spawn(pid_t *pid, const char *path, const posix_spawn_file_actions_t *actions,
                const posix_spawnattr_t *, char *const argv[], char *const envp[])
{
    return Spawn(pid, path, actions, argv, envp, false);
}

int posix_spawnp(pid_t *pid, const char *file, const posix_spawn_file_actions_t *actions,
                 const posix_spawnattr_t *, char *const argv[], char *const envp[])
{
    return Spawn(pid, file, actions, argv, envp, true);
}

int waitpid(int pid, int *status, int options)
{
    HANDLE process = nullptr;
    {
        std::lock_guard<std::mutex> guard(child_lock);
        for (auto &child : children)
            if (int(child.pid) == pid)
                process = child.process;
    }
    if (!process)
    {
        process = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, DWORD(pid));
        if (!process)
        {
            errno = ECHILD;
            return -1;
        }
    }
    const DWORD waited = WaitForSingleObject(process, (options & WNOHANG) ? 0 : INFINITE);
    if (waited == WAIT_TIMEOUT)
        return 0;
    DWORD code = 1;
    GetExitCodeProcess(process, &code);
    if (status)
        *status = int(code) << 8;
    std::lock_guard<std::mutex> guard(child_lock);
    for (auto it = children.begin(); it != children.end(); ++it)
        if (int(it->pid) == pid)
        {
            CloseHandle(it->process);
            children.erase(it);
            return pid;
        }
    CloseHandle(process);
    return pid;
}

int neo98_com_open(const char *path)
{
    if (!path || !*path)
    {
        errno = EINVAL;
        return -1;
    }
    char device[64];
    if (!_strnicmp(path, "COM", 3) || !_strnicmp(path, "\\\\.\\COM", 7))
        snprintf(device, sizeof device, "\\\\.\\%s", !_strnicmp(path, "\\\\.\\", 4) ? path + 4 : path);
    else
    {
        errno = ENOENT;
        return -1;
    }
    HANDLE handle = CreateFileA(device, GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    if (handle == INVALID_HANDLE_VALUE)
    {
        errno = ENOENT;
        return -1;
    }
    COMMTIMEOUTS timeouts{};
    timeouts.ReadIntervalTimeout = MAXDWORD;
    SetCommTimeouts(handle, &timeouts);
    const int fd = _open_osfhandle(reinterpret_cast<intptr_t>(handle), _O_RDWR | _O_BINARY);
    if (fd < 0)
    {
        CloseHandle(handle);
        return -1;
    }
    std::lock_guard<std::mutex> guard(serial_lock);
    serials[fd] = {handle, {}, 9600};
    return fd;
}

int neo98_com_fd(int fd)
{
    std::lock_guard<std::mutex> guard(serial_lock);
    return SerialOf(fd) ? 1 : 0;
}

int tcgetattr(int fd, struct termios *out)
{
    std::lock_guard<std::mutex> guard(serial_lock);
    Serial *port = SerialOf(fd);
    if (!port || !out)
    {
        errno = ENOTTY;
        return -1;
    }
    *out = port->state;
    return 0;
}

int tcsetattr(int fd, int, const struct termios *in)
{
    std::lock_guard<std::mutex> guard(serial_lock);
    Serial *port = SerialOf(fd);
    if (!port || !in)
    {
        errno = ENOTTY;
        return -1;
    }
    port->state = *in;
    DCB dcb{};
    dcb.DCBlength = sizeof dcb;
    if (!GetCommState(port->handle, &dcb))
        return -1;
    dcb.BaudRate = port->baud ? port->baud : 9600;
    dcb.ByteSize = BYTE((in->c_cflag & CSIZE) ? (in->c_cflag & CSIZE) : 8);
    dcb.StopBits = (in->c_cflag & CSTOPB) ? TWOSTOPBITS : ONESTOPBIT;
    dcb.Parity = (in->c_cflag & PARENB) ? ((in->c_cflag & PARODD) ? ODDPARITY : EVENPARITY) : NOPARITY;
    dcb.fOutxCtsFlow = (in->c_cflag & CRTSCTS) ? TRUE : FALSE;
    dcb.fRtsControl = (in->c_cflag & CRTSCTS) ? RTS_CONTROL_HANDSHAKE : RTS_CONTROL_ENABLE;
    dcb.fDtrControl = DTR_CONTROL_ENABLE;
    dcb.fBinary = TRUE;
    return SetCommState(port->handle, &dcb) ? 0 : -1;
}

int cfsetspeed(struct termios *, unsigned baud)
{
    // The rate is applied with the next tcsetattr of the same port. Keep the
    // last requested rate on every open port that is being configured.
    std::lock_guard<std::mutex> guard(serial_lock);
    for (auto &entry : serials)
        entry.second.baud = baud ? baud : 9600;
    return 0;
}

int cfsetispeed(struct termios *out, unsigned baud) { return cfsetspeed(out, baud); }
int cfsetospeed(struct termios *out, unsigned baud) { return cfsetspeed(out, baud); }

void cfmakeraw(struct termios *out)
{
    if (out)
        *out = {};
}

long random(void)
{
    return long(rand()) ^ (long(rand()) << 15);
}

void srandom(unsigned int seed)
{
    srand(seed);
}

int getlogin_r(char *buf, size_t bufsize)
{
    if (!buf || bufsize == 0)
        return EINVAL;
    DWORD length = DWORD(bufsize);
    if (GetUserNameA(buf, &length))
        return 0;
    return GetLastError() == ERROR_INSUFFICIENT_BUFFER ? ERANGE : EIO;
}

} // extern "C"
