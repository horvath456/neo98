// SPDX-License-Identifier: GPL-2.0-or-later
// The picture for another program (tools/macos_screen_saver).
// NEO98_PICTURE_FILE names a file that program has made and mapped. The host
// writes each new frame into it and shows nothing itself: no menu, no Dock.
// It ends when the other side stops counting `alive`, so a viewer that was
// killed leaves no machine behind.
#pragma once
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

namespace HostPicture
{
constexpr uint32_t Magic = 0x4e393850; // "N98P"
constexpr size_t Pixels = 4096;        // where the two pictures start
struct Header
{
    uint32_t magic, bytes;         // of one picture; both set by the viewer
    std::atomic<uint32_t> alive;   // counted by the viewer
    std::atomic<uint32_t> frame;   // counted by the host; the picture is frame & 1
    struct { uint32_t width, height; } size[2]; // BGRX, no gap between rows
};
inline bool Wanted()
{
    static const char *path = getenv("NEO98_PICTURE_FILE");
    return path && *path;
}
inline Header *Map()
{
    static Header *header = [] {
        Header *none = nullptr;
        if (!Wanted()) return none;
        const int file = open(getenv("NEO98_PICTURE_FILE"), O_RDWR);
        struct stat info{};
        void *at = MAP_FAILED;
        if (file >= 0 && !fstat(file, &info) && size_t(info.st_size) > Pixels)
            at = mmap(nullptr, size_t(info.st_size), PROT_READ | PROT_WRITE, MAP_SHARED, file, 0);
        if (file >= 0) close(file);
        if (at == MAP_FAILED) return none;
        auto *found = static_cast<Header *>(at);
        return found->magic == Magic && (uint64_t(info.st_size) - Pixels) / 2 >= found->bytes ? found : none;
    }();
    return header;
}
inline void Show(const unsigned char *pixels, int width, int height)
{
    auto *header = Map();
    const size_t bytes = size_t(width) * size_t(height) * 4;
    if (!header || width <= 0 || height <= 0 || bytes > header->bytes) return;
    const uint32_t frame = header->frame.load(std::memory_order_relaxed), next = frame + 1;
    auto *base = reinterpret_cast<unsigned char *>(header) + Pixels;
    const auto &shown = header->size[frame & 1];
    if (frame && shown.width == uint32_t(width) && shown.height == uint32_t(height) &&
        !memcmp(base + (frame & 1) * size_t(header->bytes), pixels, bytes)) return;
    // Read below must see `frame` before any byte of the picture it replaces.
    std::atomic_thread_fence(std::memory_order_seq_cst);
    memcpy(base + (next & 1) * size_t(header->bytes), pixels, bytes);
    header->size[next & 1] = {uint32_t(width), uint32_t(height)};
    header->frame.store(next, std::memory_order_release);
}
// For the viewer: copies the newest picture to `to` (header.bytes of room) when
// it is not `shown`, and says which it was. The host writes into the picture
// of a frame again only after it has shown the next one, so a copy is whole
// when `frame` is still the same after it.
inline bool Read(const Header &header, uint32_t &shown, void *to, uint32_t &width, uint32_t &height)
{
    for (int attempt = 0; attempt < 4; ++attempt)
    {
        const uint32_t frame = header.frame.load(std::memory_order_acquire);
        if (!frame || frame == shown) return false;
        width = header.size[frame & 1].width;
        height = header.size[frame & 1].height;
        const uint64_t bytes = uint64_t(width) * height * 4;
        if (bytes && bytes <= header.bytes)
            memcpy(to, reinterpret_cast<const unsigned char *>(&header) + Pixels + (frame & 1) * size_t(header.bytes), size_t(bytes));
        std::atomic_thread_fence(std::memory_order_seq_cst);
        if (header.frame.load(std::memory_order_relaxed) != frame) continue;
        if (!bytes || bytes > header.bytes) return false;
        shown = frame;
        return true;
    }
    return false;
}
// Whether the viewer has gone: no file, or no count for five seconds.
inline bool Abandoned()
{
    if (!Wanted()) return false;
    auto *header = Map();
    if (!header) return true;
    static uint32_t last = 0;
    static auto since = std::chrono::steady_clock::now();
    const auto now = std::chrono::steady_clock::now();
    if (const uint32_t alive = header->alive.load(std::memory_order_relaxed); alive != last) { last = alive; since = now; }
    return now - since > std::chrono::seconds(5);
}
}
