// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Andreas Horvath
//
// HostVulkan::AttachScreen and Draw, the pictures neo98-kms puts on the screen
// without a copy, in every layout GBM and the renderer share. The OpenGL
// driver reads each buffer back (HostKms::GpuImage), after its fence and by
// its layout, and the pixels are those of the CPU copy (HostKms::Draw).
#include "../src/gpu_backend.h"
#include "../src/win98_display_modes.h"
#include "host_kms/output.h"
#include "host_vulkan.h"
#include <set>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); return 1; } } while (0)
using Layout = unsigned long long;

// The layouts of the display of this computer, whoever shows something on it
// (reading them needs no right to the screen), and whether the kernel takes a
// buffer for a picture of that display.
struct Display
{
    int fd = -1;
    std::vector<Layout> layouts;
    Display()
    {
        for (unsigned i = 0; i < 16 && layouts.empty(); ++i)
        {
            if (fd >= 0) close(fd);
            fd = open(("/dev/dri/card" + std::to_string(i)).c_str(), O_RDWR | O_CLOEXEC);
            drmModeRes *resources = fd < 0 ? nullptr : drmModeGetResources(fd);
            if (!resources) continue;
            drmSetClientCap(fd, DRM_CLIENT_CAP_UNIVERSAL_PLANES, 1);
            for (int c = 0; c < resources->count_crtcs && layouts.empty(); ++c) layouts = HostKms::PlaneLayouts(fd, resources->crtcs[c]);
            drmModeFreeResources(resources);
        }
    }
    ~Display() { if (fd >= 0) close(fd); }
    int Takes(const HostVulkan::ScreenBuffer &b) const
    {
        uint32_t handle = 0, fb = 0;
        if (drmPrimeFDToHandle(fd, b.fd, &handle)) return errno;
        const uint32_t handles[4] = {handle}, pitches[4] = {b.stride}, offsets[4] = {b.offset};
        const uint64_t modifiers[4] = {b.modifier};
        const int error = drmModeAddFB2WithModifiers(fd, b.width, b.height, DRM_FORMAT_XRGB8888, handles, pitches, offsets, modifiers, &fb, DRM_MODE_FB_MODIFIERS) ? errno : 0;
        if (fb) drmModeRmFB(fd, fb);
        drm_gem_close gone{handle, 0};
        drmIoctl(fd, DRM_IOCTL_GEM_CLOSE, &gone);
        return error;
    }
};

int main()
{
    constexpr int Screen[2] = {1280, 800};
    HostKms::GpuImage output(Screen[0], Screen[1]);
    std::string error;
    if (!output.Open(error)) { printf("SKIP: %s\n", error.c_str()); return 77; }
    auto *gpu = HostVulkan::Install();
    if (!gpu) { puts("SKIP: no Vulkan"); return 77; }
    const Display display;
    std::set<Layout> layouts(display.layouts.begin(), display.layouts.end());
    layouts.insert(DRM_FORMAT_MOD_LINEAR);

    unsigned tested = 0, taken = 0;
    for (const Layout layout : layouts)
    {
        if (!HostVulkan::AttachScreen(Screen[0], Screen[1], &layout, 1)) continue;
        struct Case { int width, height, bits, canvas_width, canvas_height; };
        for (const Case c : {Case{1280, 800, 32, 1280, 800}, Case{640, 480, 16, 640, 480}, Case{800, 600, 32, 800, 600}, Case{320, 240, 16, 640, 480}})
        {
            std::vector<unsigned char> memory(size_t(c.width) * c.height * (c.bits / 8), 0xa5);
            Gpu::Surface s;
            s.bits = memory.data(); s.width = c.width; s.height = c.height; s.bit_count = c.bits; s.pitch = c.width * (c.bits / 8);
            s.r_mask = c.bits == 16 ? 0x7c00 : 0xff0000; s.g_mask = c.bits == 16 ? 0x3e0 : 0xff00; s.b_mask = c.bits == 16 ? 31 : 255;
            Gpu::State state; state.viewport_width = c.width; state.viewport_height = c.height;
            const auto place = HostKms::Place(unsigned(c.canvas_width), unsigned(c.canvas_height), unsigned(Screen[0]), unsigned(Screen[1]));
            std::vector<uint32_t> canvas(size_t(c.canvas_width) * c.canvas_height), expected(size_t(Screen[0]) * Screen[1]);
            // More pictures than buffers: each shows what was drawn last.
            for (unsigned picture = 0; picture < 5; ++picture)
            {
                CHECK(gpu->Begin(s, nullptr));
                for (int x = 0; x < c.width; ++x)
                {
                    const int column[] = {x, 0, x + 1, c.height}, part[] = {x, int(picture) * 40, x + 1, int(picture) * 40 + 37};
                    gpu->Clear(1, 0xff000000 | unsigned(x & 255) << 16 | unsigned(255 - (x & 255)) << 8 | unsigned((x * 7) & 255), 1, 0, column, 1, state);
                    gpu->Clear(1, 0xff000000 | unsigned((x * 3) & 255) << 8 | picture * 50, 1, 0, part, 1, state);
                }
                gpu->End();
                CHECK(HostVulkan::CanPresent(memory.data()));
                HostVulkan::ScreenBuffer b;
                CHECK(HostVulkan::Draw(memory.data(), {place.x, place.y, place.width, place.height}, c.canvas_width, c.canvas_height, b));
                for (auto byte : memory) CHECK(byte == 0xa5);   // nothing was read back
                CHECK(b.modifier == layout && b.width == unsigned(Screen[0]) && b.height == unsigned(Screen[1]));
                if (!picture && std::find(display.layouts.begin(), display.layouts.end(), layout) != display.layouts.end())
                {
                    const int why = display.Takes(b);
                    if (why) fprintf(stderr, "layout %llx: the display does not take it: %s\n", layout, strerror(why));
                    CHECK(!why);
                    ++taken;
                }
                CHECK(output.PresentBuffer({HostKms::Output::Gpu, b.fd, b.offset, b.stride, b.width, b.height, DRM_FORMAT_XRGB8888, b.modifier}));
                gpu->Sync(s, false);
                Win98DisplayModes::Surface reference{memory.data(), c.width, c.height, s.pitch, c.bits, nullptr};
                Win98DisplayModes::Publish(reference, reinterpret_cast<unsigned char *>(canvas.data()), c.canvas_width, c.canvas_height, c.canvas_width * 4);
                HostKms::Draw({expected.data(), unsigned(Screen[0]), unsigned(Screen[1]), unsigned(Screen[0])}, canvas.data(), place);
                const auto front = output.Front();
                for (int y = 0; y < Screen[1]; ++y)
                    for (int x = 0; x < Screen[0]; ++x)
                        if (front.pixels[size_t(y) * front.stride + x] != expected[size_t(y) * Screen[0] + x])
                        {
                            fprintf(stderr, "layout %llx, %dx%dx%d, picture %u, pixel %d,%d: %06x, expected %06x\n", layout, c.width, c.height, c.bits,
                                    picture, x, y, front.pixels[size_t(y) * front.stride + x], expected[size_t(y) * Screen[0] + x]);
                            return 1;
                        }
                memset(memory.data(), 0xa5, memory.size());
            }
            gpu->Sync(s, true);
            CHECK(!HostVulkan::CanPresent(memory.data()));
            gpu->Release(s.bits, memory.size());
        }
        HostVulkan::Detach();
        ++tested;
    }
    if (!tested) { puts("SKIP: the Vulkan driver hands out no screen buffers"); return 77; }
    printf("VULKAN SCREEN PASS: %u layouts, the pixels of the CPU copy, no readback; %u buffers taken by the display\n", tested, taken / 4);
}
