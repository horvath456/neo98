// SPDX-License-Identifier: GPL-2.0-or-later
#include "../src/gpu_backend.h"
#ifdef NEO98_TEST_GLES
#include "host_gles.h"
#ifndef NEO98_RUNTIME_CONTENT
#define NEO98_RUNTIME_CONTENT   // the tables of the display modes stay out
#endif
#include "../src/win98_display_modes.h"
#else
#include "host_vulkan.h"
#endif
#include "vulkan_texture.h"
#include <algorithm>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>
#include <vector>
// The same pictures of either renderer (tools/test_gles.py).
#ifdef NEO98_TEST_GLES
constexpr bool SmallGpu = true;   // keeps four targets, and may be coarse
static Gpu::Backend *InstallRenderer() { return HostGles::Install(true); }
#else
constexpr bool SmallGpu = false;
static Gpu::Backend *InstallRenderer() { return HostVulkan::Install(); }
#endif
static void Test16(unsigned green_bits)
{
    // Every packed value, including RGB555's unused high bit and padded rows.
    std::vector<unsigned short> values(256 * 257, 0xa5a5);
    for (unsigned y = 0; y < 256; ++y)
        for (unsigned x = 0; x < 256; ++x)
            values[y * 257 + x] = y * 256 + x;
    Gpu::Surface surface;
    surface.bits = reinterpret_cast<unsigned char *>(values.data());
    surface.width = surface.height = 256;
    surface.pitch = 257 * 2;
    surface.bit_count = 16;
    surface.r_mask = green_bits == 6 ? 0xf800 : 0x7c00;
    surface.g_mask = green_bits == 6 ? 0x7e0 : 0x3e0;
    surface.b_mask = 0x1f;
    std::vector<unsigned char> decoded;
    assert(HostVulkan::Texture::Decode(surface, decoded));
    for (unsigned v = 0; v < 65536; ++v)
    {
        assert(decoded[v * 4] == HostVulkan::Texture::Channel(v, surface.r_mask));
        assert(decoded[v * 4 + 1] == HostVulkan::Texture::Channel(v, surface.g_mask));
        assert(decoded[v * 4 + 2] == HostVulkan::Texture::Channel(v, surface.b_mask));
        assert(decoded[v * 4 + 3] == 255);
    }
    // All 256 channel intensities, with different red/green/blue values.
    for (unsigned v = 0; v < 65536; ++v)
    {
        decoded[v * 4] = v & 255;
        decoded[v * 4 + 1] = v >> 8;
        decoded[v * 4 + 2] = (v * 17) & 255;
    }
    if (green_bits == 6)
        HostVulkan::Texture::Encode16<6>(decoded.data(), surface);
    else
        HostVulkan::Texture::Encode16<5>(decoded.data(), surface);
    for (unsigned y = 0; y < 256; ++y)
    {
        for (unsigned x = 0; x < 256; ++x)
        {
            const unsigned v = y * 256 + x;
            const auto *p = decoded.data() + v * 4;
            const unsigned expected = (((unsigned(p[0]) * 31 + 127) / 255) << (5 + green_bits)) |
                                      (((unsigned(p[1]) * ((1u << green_bits) - 1) + 127) / 255) << 5) |
                                      ((unsigned(p[2]) * 31 + 127) / 255);
            assert(values[y * 257 + x] == expected);
        }
        assert(values[y * 257 + 256] == 0xa5a5);
    }
}
// D3DFMT_Q8W8V8U8: four signed bytes u, v, w and q, each biased to 128 for
// zero in the texture the GPU samples; -128 is -1 like -127.
static void TestSignedBytesDecode()
{
    const unsigned texel = 0x807f0081u; // q -128, w 127, v 0, u -127
    Gpu::Surface surface;
    surface.bits = reinterpret_cast<unsigned char *>(const_cast<unsigned *>(&texel));
    surface.width = surface.height = 1;
    surface.pitch = 4;
    surface.bit_count = 32;
    surface.r_mask = 0xff;
    surface.g_mask = 0xff00;
    surface.b_mask = 0xff0000;
    surface.a_mask = 0xff000000u;
    surface.bump = true;
    assert(surface.SignedBytes());
    std::vector<unsigned char> decoded;
    assert(HostVulkan::Texture::Decode(surface, decoded));
    assert(decoded[0] == 1 && decoded[1] == 128 && decoded[2] == 255 && decoded[3] == 1);
    puts("VULKAN SIGNED BYTES DECODE PASS: u, v, w and q of Q8W8V8U8 biased");
}
// Pixel shader 1.0 runs like 1.1, and a Q8W8V8U8 texture reaches a shader
// with all four channels signed, as on the Mac.
static void TestSignedBytesShader(Gpu::Backend &gpu)
{
    assert(gpu.SignedByteTextures());
    if (!gpu.PixelShaders())
    {
        puts("VULKAN SIGNED BYTES SHADER SKIP: no pixel shaders (libshaderc.so.1)");
        return;
    }
    struct Textured
    {
        float x, y, z, rhw;
        unsigned color;
        float u, v;
    };
    const Textured triangle[] = {{4, 4, 0, 1, 0xffffffff, .5f, .5f},
                                 {60, 4, 0, 1, 0xffffffff, .5f, .5f},
                                 {4, 60, 0, 1, 0xffffffff, .5f, .5f}};
    std::vector<unsigned> pixels(64 * 64);
    Gpu::Surface surface;
    surface.bits = reinterpret_cast<unsigned char *>(pixels.data());
    surface.width = surface.height = 64;
    surface.pitch = 256;
    surface.bit_count = 32;
    surface.r_mask = 0xff0000;
    surface.g_mask = 0xff00;
    surface.b_mask = 0xff;
    // u +1, v -1, w -1, q +1.
    std::vector<unsigned> texels(4, 0x7f81817fu);
    Gpu::Surface texture = surface;
    texture.bits = reinterpret_cast<unsigned char *>(texels.data());
    texture.width = texture.height = 2;
    texture.pitch = 8;
    texture.r_mask = 0xff;
    texture.g_mask = 0xff00;
    texture.b_mask = 0xff0000;
    texture.a_mask = 0xff000000u;
    texture.bump = true;
    texture.owner = 1;
    texture.handle = 9;
    texture.generation = 1;
    Gpu::State state;
    state.viewport_width = state.viewport_height = 64;
    state.render[22] = 1;
    Gpu::Draw draw;
    draw.primitive = Gpu::TriangleList;
    draw.fvf = 0x144;
    draw.stride = sizeof(Textured);
    draw.vertices = reinterpret_cast<const unsigned char *>(triangle);
    draw.vertex_count = 3;
    draw.primitive_count = 1;
    auto run = [&](bool textured) {
        assert(gpu.Begin(surface, nullptr));
        gpu.Clear(1, 0xff000000, 1, 0, nullptr, 0, state);
        if (textured) gpu.SetTexture(0, &texture);
        gpu.Draw(draw, state);
        gpu.End();
        gpu.Sync(surface, false);
        return pixels[16 * 64 + 16] & 0xffffff;
    };
    // ps.1.0: mov r0, c0.
    const unsigned version_1_0[] = {0xffff0100u, 1, 0x800f0000u, 0xa0e40000u, 0xffff};
    state.pixel_shader = {version_1_0, 5, 101};
    state.ps_constants[0][1] = state.ps_constants[0][3] = 1;
    assert(run(false) == 0x00ff00);
    // ps.1.1: tex t0; mov r0, t0. Red is u; green and blue are v and w,
    // -1 and clamped to 0, where unsigned bytes would give a half or a
    // little more.
    const unsigned sample[] = {0xffff0101u, 0x42, 0xb00f0000u, 1, 0x800f0000u, 0xb0e40000u, 0xffff};
    state.pixel_shader = {sample, 7, 102};
    const unsigned color = run(true);
    if (color != 0xff0000) fprintf(stderr, "Q8W8V8U8 through ps.1.1: %06x\n", color);
    assert(color == 0xff0000);
    gpu.Release(surface.bits, pixels.size() * 4);
    gpu.Release(texture.bits, texels.size() * 4);
    puts("VULKAN SIGNED BYTES SHADER PASS: ps.1.0, and u, v, w of Q8W8V8U8 signed in ps.1.1");
}
// Rectangles of one colour on pictures of many sizes, read back now and then:
// what comes back has to be exactly what was drawn, and nothing else.
static void TestAreas(Gpu::Backend &gpu)
{
    unsigned seed = 12345;
    auto below = [&](unsigned n) { seed = seed * 1103515245 + 12345; return (seed >> 16) % n; };
    static const int sizes[][2] = {{8, 8}, {16, 4}, {17, 5}, {33, 70}, {100, 37}, {250, 180}, {320, 200}, {640, 480}, {641, 401}, {800, 600}, {1024, 768}};
    static const struct { unsigned bits, r, g, b; } formats[] = {{32, 0xff0000, 0xff00, 0xff}, {16, 0xf800, 0x7e0, 0x1f}, {16, 0x7c00, 0x3e0, 0x1f}, {24, 0xff0000, 0xff00, 0xff}};
    unsigned bad = 0;
    for (const auto &size : sizes)
        for (const auto &f : formats)
        {
            const int w = size[0], h = size[1];
            const unsigned bytes = f.bits / 8;
            Gpu::Surface s;
            s.width = w; s.height = h; s.bit_count = f.bits;
            s.pitch = (w * int(bytes) + 7) & ~3;
            s.r_mask = f.r; s.g_mask = f.g; s.b_mask = f.b;
            std::vector<unsigned char> picture(size_t(s.pitch) * size_t(h));
            for (auto &b : picture) b = (unsigned char)below(256);
            if (f.bits == 32) for (size_t i = 3; i < picture.size(); i += 4) picture[i] = 0;
            if (f.r == 0x7c00) for (size_t i = 1; i < picture.size(); i += 2) picture[i] &= 0x7f;
            s.bits = picture.data();
            auto expected = picture;
            Gpu::State state;
            for (unsigned step = 0; step < 24; ++step)
            {
                int rect[] = {int(below(unsigned(w))), int(below(unsigned(h))), 0, 0};
                rect[2] = rect[0] + 1 + int(below(unsigned(w - rect[0]))); rect[3] = rect[1] + 1 + int(below(unsigned(h - rect[1])));
                if (step == 9) { rect[0] = rect[1] = 0; rect[2] = w; rect[3] = h; }
                // Each channel all or nothing: no rounding.
                const unsigned part = below(8), color = (part & 1 ? 0xff0000 : 0) | (part & 2 ? 0xff00 : 0) | (part & 4 ? 0xff : 0);
                const unsigned v = (part & 1 ? f.r : 0) | (part & 2 ? f.g : 0) | (part & 4 ? f.b : 0);
                assert(gpu.Begin(s, nullptr));
                gpu.Clear(1, 0xff000000 | color, 1, 0, rect, 1, state);
                gpu.End();
                for (int y = rect[1]; y < rect[3]; ++y)
                    for (int x = rect[0]; x < rect[2]; ++x) memcpy(&expected[size_t(y) * size_t(s.pitch) + size_t(x) * bytes], &v, bytes);
                if (step % 5 != 4 && step != 23) continue;
                gpu.Sync(s, false);
                if (picture == expected) continue;
                size_t at = 0;
                while (picture[at] == expected[at]) ++at;
                fprintf(stderr, "AREAS %dx%d %u bits step %u: differs from x %zu y %zu\n", w, h, f.bits, step, at % size_t(s.pitch) / bytes, at / size_t(s.pitch));
                ++bad;
                break;
            }
            gpu.Release(picture.data(), picture.size());
        }
    assert(!bad);
    puts("VULKAN AREAS PASS: rectangles on 11 sizes and 4 formats come back as drawn");
}
static void TestBatches(Gpu::Backend &gpu)
{
    std::vector<unsigned> pixels(64, 0), other(64, 0);
    std::vector<unsigned short> depths(64, 0xffff);
    Gpu::Surface color;
    color.bits = reinterpret_cast<unsigned char *>(pixels.data());
    color.width = color.height = 8;
    color.pitch = 32;
    color.bit_count = 32;
    color.r_mask = 0xff0000;
    color.g_mask = 0xff00;
    color.b_mask = 0xff;
    Gpu::Surface depth = color;
    depth.bits = reinterpret_cast<unsigned char *>(depths.data());
    depth.pitch = 16;
    depth.bit_count = depth.z_bits = 16;
    depth.depth = true;
    Gpu::State state;
    state.viewport_width = state.viewport_height = 8;
    assert(gpu.Begin(color, &depth));
    gpu.Clear(3, 0xff0000ff, .5f, 0, nullptr, 0, state);
    gpu.End();
    // Consecutive logical batches retain both attachments and pending work.
    for (int x = 0; x < 7; ++x)
    {
        assert(gpu.Begin(color, &depth));
        const int rect[] = {x, 0, x + 1, 1};
        gpu.Clear(1, 0xffff0000, 1, 0, rect, 1, state);
        gpu.End();
    }
    Gpu::Surface next = color;
    next.bits = reinterpret_cast<unsigned char *>(other.data());
    assert(gpu.Begin(next, &depth));
    gpu.Clear(1, 0xff00ff00, 1, 0, nullptr, 0, state);
    gpu.End();
    // Return to the resident front buffer without replacing its pixels.
    assert(gpu.Begin(color, &depth));
    const int bottom[] = {7, 7, 8, 8};
    gpu.Clear(1, 0xffffff00, 1, 0, bottom, 1, state);
    gpu.End();
    gpu.Sync(color, false);
    gpu.Sync(next, false);
    gpu.Sync(depth, false);
    for (unsigned x = 0; x < 7; ++x)
        assert(pixels[x] == 0xff0000);
    assert(pixels[7] == 0xff && pixels[63] == 0xffff00);
    assert(other[0] == 0xff00 && other[63] == 0xff00);
    assert(depths[0] == 0x8000 && depths[63] == 0x8000);
    // A CPU lock in between batches must upload the new bytes.
    gpu.Sync(next, true);
    other[0] = 0xffffff;
    ++next.generation;
    assert(gpu.Begin(next, &depth));
    const int rect[] = {7, 7, 8, 8};
    gpu.Clear(1, 0xffff0000, 1, 0, rect, 1, state);
    gpu.End();
    gpu.Sync(next, false);
    assert(other[0] == 0xffffff && other[63] == 0xff0000);
    gpu.Sync(depth, true);
    depths[0] = 0x1234;
    assert(gpu.Begin(next, &depth));
    gpu.Clear(2, 0, .25f, 0, rect, 1, state);
    gpu.End();
    gpu.Sync(depth, false);
    assert(depths[0] == 0x1234 && depths[63] == 0x4000);
    gpu.Sync(next, false);
    assert(other[0] == 0xffffff && other[63] == 0xff0000);
    gpu.Release(color.bits, pixels.size() * sizeof(unsigned));
    gpu.Release(next.bits, other.size() * sizeof(unsigned));
    gpu.Release(depth.bits, depths.size() * sizeof(unsigned short));
}
static long ResidentKib()
{
    long kib = 0;
    char line[256];
    FILE *status = fopen("/proc/self/status", "r");
    assert(status);
    while (fgets(line, sizeof line, status))
        if (!strncmp(line, "VmRSS:", 6)) kib = atol(line + 6);
    fclose(status);
    return kib;
}
// The large draw of a scene is not always the same one of the picture. Once
// every place in the picture kept a buffer as large as the largest draw it
// ever had, until the GPU of a Raspberry Pi had no memory left (3DMark03).
// 64 pictures with 2.8 MB of vertices each need no more than a few of them.
// With a driver whose buffers are not memory of the process only the pictures
// are checked.
static void TestDrawMemory(Gpu::Backend &gpu)
{
    struct Vertex { float x, y, z, rhw; unsigned color; float pad[2]; };
    std::vector<unsigned> pixels(64 * 64, 0);
    Gpu::Surface color;
    color.bits = reinterpret_cast<unsigned char *>(pixels.data());
    color.width = color.height = 64;
    color.pitch = 256;
    color.bit_count = 32;
    color.r_mask = 0xff0000;
    color.g_mask = 0xff00;
    color.b_mask = 0xff;
    Gpu::State state;
    state.viewport_width = state.viewport_height = 64;
    constexpr unsigned Draws = 64, Large = 99999;
    std::vector<Vertex> large(Large, Vertex{0, 0, 0, 1, 0, {0, 0}});
    long before = 0, after = 0;   // the least of eight pictures: a driver has memory of its own
    for (unsigned picture = 0; picture < Draws; ++picture)
    {
        assert(gpu.Begin(color, nullptr));
        gpu.Clear(1, 0xff0000ff, 1, 0, nullptr, 0, state);
        for (unsigned i = 0; i < Draws; ++i)
        {
            const float x = float(i % 8 * 8), y = float(i / 8 * 8);
            const unsigned tint = 0xff000000 | (i * 3 + 1) << 16 | (picture + 1) << 8;
            const Vertex cell[] = {{x, y, 0, 1, tint, {0, 0}}, {x + 16, y, 0, 1, tint, {0, 0}}, {x, y + 16, 0, 1, tint, {0, 0}}};
            const bool heavy = i == picture;
            if (heavy) memcpy(large.data(), cell, sizeof cell);
            Gpu::Draw draw;
            draw.primitive = Gpu::TriangleList;
            draw.fvf = 0x144;
            draw.stride = sizeof(Vertex);
            draw.vertices = reinterpret_cast<const unsigned char *>(heavy ? large.data() : cell);
            draw.vertex_count = heavy ? Large : 3;
            draw.primitive_count = draw.vertex_count / 3;
            gpu.Draw(draw, state);
        }
        gpu.End();
        gpu.Sync(color, false);
        for (unsigned i = 0; i < Draws; ++i)
            assert(pixels[(i / 8 * 8 + 1) * 64 + i % 8 * 8 + 1] == ((i * 3 + 1) << 16 | (picture + 1) << 8));
        if (picture >= 8 && picture < 16)
            before = picture == 8 ? ResidentKib() : std::min(before, ResidentKib());
        if (picture >= Draws - 8)
            after = picture == Draws - 8 ? ResidentKib() : std::min(after, ResidentKib());
    }
    const long grown = after - before;
    printf("draw memory: %ld KiB more after %u pictures\n", grown, Draws);
    assert(grown < 64 * 1024);
    gpu.Release(color.bits, pixels.size() * sizeof(unsigned));
}
// A depth buffer larger than the target: Direct3D asks only that it covers
// the target. Giants renders into a 256x256 texture with the depth buffer of
// the screen attached. The target uses the upper left part of the buffer and
// leaves the rest alone.
static void TestLargerDepth(Gpu::Backend &gpu)
{
    std::vector<unsigned> pixels(64, 0);
    std::vector<unsigned short> depths(16 * 16, 0xffff);
    Gpu::Surface color;
    color.bits = reinterpret_cast<unsigned char *>(pixels.data());
    color.width = color.height = 8;
    color.pitch = 32;
    color.bit_count = 32;
    color.r_mask = 0xff0000;
    color.g_mask = 0xff00;
    color.b_mask = 0xff;
    Gpu::Surface depth = color;
    depth.bits = reinterpret_cast<unsigned char *>(depths.data());
    depth.width = depth.height = 16;
    depth.pitch = 32;
    depth.bit_count = depth.z_bits = 16;
    depth.depth = true;
    Gpu::State state;
    state.viewport_width = state.viewport_height = 8;
    assert(gpu.Begin(color, &depth));
    gpu.Clear(3, 0xff0000ff, .5f, 0, nullptr, 0, state);
    gpu.End();
    gpu.Sync(color, false);
    gpu.Sync(depth, false);
    assert(pixels[0] == 0xff && pixels[63] == 0xff);
    for (unsigned y = 0; y < 16; ++y)
        for (unsigned x = 0; x < 16; ++x)
            assert(depths[y * 16 + x] == (x < 8 && y < 8 ? 0x8000 : 0xffff));
    // One that does not cover the target is still refused.
    depth.width = depth.height = 4;
    assert(!gpu.Begin(color, &depth));
    gpu.Release(color.bits, pixels.size() * sizeof(unsigned));
    gpu.Release(depth.bits, depths.size() * sizeof(unsigned short));
}
// What a program wrote into its depth buffer comes back from the GPU as it
// was, stencil included, and an OpenGL depth buffer, which has no memory,
// keeps its values while another one is attached. With 24 bits on the GPU as
// with 32 (NEO98_VULKAN_DEPTH in tools/host_vulkan.cpp).
static void TestDepthValues(Gpu::Backend &gpu)
{
    std::vector<unsigned> pixels(64), depths(64), other(64, 0xffffffff);
    Gpu::Surface color;
    color.bits = reinterpret_cast<unsigned char *>(pixels.data());
    color.width = color.height = 8;
    color.pitch = 32;
    color.bit_count = 32;
    color.r_mask = 0xff0000;
    color.g_mask = 0xff00;
    color.b_mask = 0xff;
    color.handle = 200;
    Gpu::Surface depth = color;
    depth.bits = reinterpret_cast<unsigned char *>(depths.data());
    depth.z_bits = 24;
    depth.stencil_bits = 8;
    depth.depth = true;
    depth.handle = 201;
    auto written = [](unsigned i) { return (i * 4 + 1) << 24 | (i * 0x41041 & 0xffffff); };
    for (unsigned i = 0; i < 64; ++i)
        depths[i] = written(i);
    depths[1] = 0x55ffffff;
    Gpu::State state;
    state.viewport_width = state.viewport_height = 8;
    const int corner[] = {7, 7, 8, 8};
    assert(gpu.Begin(color, &depth));
    gpu.Clear(6, 0, .5f, 0xa5, corner, 1, state);
    gpu.End();
    gpu.SyncDepth(depth);
    const char *choice = getenv("NEO98_VULKAN_DEPTH");
    // A 32-bit float is off by one at most, 24 bits are the very same.
    const unsigned slack = choice && !strcmp(choice, "24") ? 0 : 1;
    for (unsigned i = 0; i < 63; ++i)
    {
        const unsigned expected = i == 1 ? 0x55ffffff : written(i), z = expected & 0xffffff, got = depths[i] & 0xffffff;
        assert(depths[i] >> 24 == expected >> 24 && (got > z ? got - z : z - got) <= slack);
    }
    assert(depths[63] >> 24 == 0xa5 && (depths[63] & 0xffffff) >= 0x7fffff && (depths[63] & 0xffffff) <= 0x800000);
    // Depth on the GPU only: the left half nearer than the quad, another
    // buffer in between, then the quad passes on the right half alone.
    unsigned token = 0x12345678;
    Gpu::Surface kept = depth, between = depth;
    kept.bits = reinterpret_cast<unsigned char *>(&token);
    kept.handle = 202;
    kept.gpu_only_depth = true;
    between.bits = reinterpret_cast<unsigned char *>(other.data());
    between.handle = 203;
    const int half[] = {0, 0, 4, 8};
    assert(gpu.Begin(color, &kept));
    gpu.Clear(7, 0xff000000, 1, 0, nullptr, 0, state);
    gpu.Clear(2, 0, .25f, 0, half, 1, state);
    gpu.End();
    assert(gpu.Begin(color, &between));
    gpu.Clear(2, 0, 0, 0, nullptr, 0, state);
    gpu.End();
    struct Vertex { float x, y, z, rhw; unsigned color; };
    const Vertex triangle[] = {{0, 0, .5f, 1, 0xff00ff00}, {16, 0, .5f, 1, 0xff00ff00}, {0, 16, .5f, 1, 0xff00ff00}};
    Gpu::Draw draw;
    draw.primitive = Gpu::TriangleList;
    draw.fvf = 0x44;
    draw.stride = sizeof(Vertex);
    draw.vertices = reinterpret_cast<const unsigned char *>(triangle);
    draw.vertex_count = 3;
    draw.primitive_count = 1;
    state.render[7] = 1;   // depth test,
    state.render[23] = 4;  // less or equal
    state.render[22] = 1;  // no culling
    assert(gpu.Begin(color, &kept));
    gpu.Draw(draw, state);
    gpu.End();
    gpu.Sync(color, false);
    assert(token == 0x12345678 && pixels[8 + 1] == 0 && pixels[8 + 6] == 0xff00);
    gpu.Forget(kept.owner, kept.handle);
    gpu.Release(color.bits, 256);
    gpu.Release(depth.bits, 256);
    gpu.Release(between.bits, 256);
    puts("VULKAN DEPTH VALUES PASS: depth and stencil unchanged, OpenGL depth kept without memory");
}
static void TestResidentReads(Gpu::Backend &gpu)
{
    std::vector<unsigned> memory[3];
    Gpu::Surface surfaces[3];
    Gpu::State state; state.viewport_width = state.viewport_height = 64;
    for (unsigned i = 0; i < 3; ++i)
    {
        memory[i].resize(64 * 64, 0xa5a5a5a5);
        auto &s = surfaces[i]; s.bits = reinterpret_cast<unsigned char *>(memory[i].data());
        s.width = s.height = 64; s.pitch = 256; s.bit_count = 32;
        s.r_mask = 0xff0000; s.g_mask = 0xff00; s.b_mask = 0xff; s.handle = 100 + i;
        assert(gpu.Begin(s, nullptr));
        gpu.Clear(1, 0xff000000 | (0x11u << (i * 8)), 1, 0, nullptr, 0, state);
        gpu.End();
    }
    // The third target evicts the first; the two resident targets stay lazy.
    // The OpenGL ES renderer keeps four.
    if (SmallGpu)
    {
        assert(memory[0][0] == 0xa5a5a5a5);
        gpu.CpuAccess(surfaces[0].bits, false);
    }
    assert(memory[0][0] == 0x11 && memory[1][0] == 0xa5a5a5a5);
    gpu.CpuAccess(surfaces[1].bits, false);
    assert(memory[1][0] == 0x1100);
    gpu.CpuAccess(surfaces[2].bits, true);
    assert(memory[2][0] == 0x110000);
    struct Vertex { float x,y,z,w; unsigned color; float u,v; };
    const Vertex triangle[] = {{0,0,0,1,0xffffffff,0,0}, {64,0,0,1,0xffffffff,1,0}, {0,64,0,1,0xffffffff,0,1}};
    Gpu::Draw draw; draw.primitive = Gpu::TriangleList; draw.fvf = 0x144;
    draw.stride = sizeof(Vertex); draw.vertices = reinterpret_cast<const unsigned char *>(triangle);
    draw.vertex_count = 3; draw.primitive_count = 1;
    state.stage[0][1] = 2; state.stage[0][2] = 2;
    for (auto color : {0xff00ff00u, 0xff0000ffu})
    {
        assert(gpu.Begin(surfaces[1], nullptr));
        gpu.Clear(1, color, 1, 0, nullptr, 0, state); gpu.End();
        assert(gpu.Begin(surfaces[2], nullptr));
        gpu.SetTexture(0, &surfaces[1]); gpu.Draw(draw, state); gpu.End();
        gpu.Sync(surfaces[2], false);
        assert(memory[2][8 * 64 + 8] == (color & 0xffffff));
    }
    for (auto &s : surfaces) gpu.Release(s.bits, 64 * 64 * 4);
}
// The CPU fills a whole picture and then a whole depth buffer the GPU drew
// on: the old one goes, the other one of the two stays.
static void TestDiscard(Gpu::Backend &gpu)
{
    std::vector<unsigned> pixels(64 * 64);
    std::vector<unsigned short> depths(64 * 64, 0xffff);
    Gpu::Surface color, depth;
    color.bits = reinterpret_cast<unsigned char *>(pixels.data());
    color.width = color.height = 64; color.pitch = 256; color.bit_count = 32;
    color.r_mask = 0xff0000; color.g_mask = 0xff00; color.b_mask = 0xff; color.handle = 120;
    depth.bits = reinterpret_cast<unsigned char *>(depths.data());
    depth.width = depth.height = 64; depth.pitch = 128; depth.bit_count = depth.z_bits = 16;
    depth.depth = true; depth.handle = 121;
    struct Vertex { float x, y, z, w; unsigned color; };
    Gpu::Draw draw; draw.primitive = Gpu::TriangleList; draw.fvf = 0x44;
    draw.stride = sizeof(Vertex); draw.vertex_count = 3; draw.primitive_count = 1;
    Gpu::State state; state.viewport_width = state.viewport_height = 64;
    state.render[7] = state.render[14] = 1; state.render[23] = 4;
    auto triangle = [&](float size, float z, unsigned value) {
        const Vertex vertices[] = {{0, 0, z, 1, value}, {size, 0, z, 1, value}, {0, size, z, 1, value}};
        draw.vertices = reinterpret_cast<const unsigned char *>(vertices);
        assert(gpu.Begin(color, &depth));
        gpu.Draw(draw, state);
        gpu.End();
    };
    triangle(64, .25f, 0xffff0000);
    gpu.Discard(color);
    std::fill(pixels.begin(), pixels.end(), 0x0000ffu);
    triangle(128, .5f, 0xff00ff00);
    gpu.Sync(color, false);
    assert(pixels[8 * 64 + 8] == 0x0000ff && pixels[56 * 64 + 56] == 0x00ff00);
    gpu.Discard(depth);
    std::fill(depths.begin(), depths.end(), (unsigned short)0xffff);
    triangle(64, .75f, 0xffff0000);
    gpu.Sync(color, false);
    gpu.SyncDepth(depth);
    assert(pixels[8 * 64 + 8] == 0xff0000 && pixels[56 * 64 + 56] == 0x00ff00);
    assert(std::abs(depths[8 * 64 + 8] - 0xbfff) < 4 && depths[56 * 64 + 56] == 0xffff);
    gpu.Release(color.bits, 64 * 64 * 4);
    gpu.Release(depth.bits, 64 * 64 * 2);
}
static void TestPrimitiveRanges(Gpu::Backend &gpu)
{
    std::vector<unsigned> pixels(64 * 64);
    Gpu::Surface surface;
    surface.bits = reinterpret_cast<unsigned char *>(pixels.data());
    surface.width = surface.height = 64;
    surface.pitch = 256;
    surface.bit_count = 32;
    surface.r_mask = 0xff0000; surface.g_mask = 0xff00; surface.b_mask = 0xff;
    Gpu::State state;
    state.viewport_width = state.viewport_height = 64;
    state.render[22] = 1; // No culling.
    state.stage[0][1] = 2; state.stage[0][2] = 3; // Select texture factor.
    state.stage[1][1] = 1;
    struct Vertex { float x, y, z, rhw; unsigned color; };
    const Vertex left[] = {{4,4,0,1,0xffffffff}, {28,4,0,1,0xffffffff}, {4,28,0,1,0xffffffff}};
    const Vertex right[] = {{36,36,0,1,0xffffffff}, {60,36,0,1,0xffffffff}, {36,60,0,1,0xffffffff}};
    for (auto primitive : {Gpu::PointList, Gpu::LineList, Gpu::LineStrip,
                           Gpu::TriangleList, Gpu::TriangleStrip, Gpu::TriangleFan})
    {
        const unsigned n = primitive == Gpu::PointList ? 1 : primitive <= Gpu::LineStrip ? 2 : 3;
        std::vector<Vertex> vertices;
        vertices.insert(vertices.end(), right, right + n);
        vertices.insert(vertices.end(), left, left + n);
        vertices.insert(vertices.end(), right, right + n);
        Gpu::Draw draw;
        draw.primitive = primitive; draw.primitive_count = 1;
        draw.fvf = 0x44; draw.stride = sizeof(Vertex);
        draw.vertices = reinterpret_cast<const unsigned char *>(vertices.data());
        draw.vertex_count = vertices.size();
        assert(gpu.Begin(surface, nullptr));
        gpu.Clear(1, 0xff0000ff, 1, 0, nullptr, 0, state);
        draw.first_vertex = n * 2;
        state.render[60] = 0xff00ff00;
        gpu.Draw(draw, state);
        draw.first_vertex = n;
        state.render[60] = 0xffff0000;
        gpu.Draw(draw, state);
        gpu.End(); gpu.Sync(surface, false);
        unsigned red = 0, green = 0;
        for (unsigned y = 0; y < 64; ++y) for (unsigned x = 0; x < 64; ++x)
        {
            const auto color = pixels[y * 64 + x];
            if (color == 0xff0000) { assert(x < 32 && y < 32); ++red; }
            else if (color == 0xff00) { assert(x >= 32 && y >= 32); ++green; }
            else assert(color == 0xff);
        }
        assert(red && green);
        const auto expected = pixels;
        assert(gpu.Begin(surface, nullptr));
        draw.primitive_count = 0;
        gpu.Draw(draw, state);
        draw.primitive_count = 1;
        draw.first_vertex = draw.vertex_count;
        gpu.Draw(draw, state);
        draw.first_vertex = ~0u;
        gpu.Draw(draw, state);
        gpu.End(); gpu.Sync(surface, false);
        assert(pixels == expected);
        // Oversized primitive counts clamp to the buffer without wrapping.
        assert(gpu.Begin(surface, nullptr));
        draw.first_vertex = n * 2; draw.primitive_count = ~0u;
        state.render[60] = 0xff00ff00;
        gpu.Draw(draw, state);
        gpu.End(); gpu.Sync(surface, false);
        assert(pixels == expected);
    }
    gpu.Release(surface.bits, pixels.size() * sizeof(unsigned));
    puts("VULKAN PRIMITIVE RANGES PASS: six topologies, shared buffer, offsets, empty draws, bounds");
}
static void TestPackedClip(Gpu::Backend &gpu)
{
    struct Vertex { float position[4]; unsigned color, secondary; float uv[2][4]; };
    static_assert(sizeof(Vertex) == 56);
    const Vertex vertices[] = {
        {{-.8f,-.8f,.2f,1},0xff804020,0x80000000,{{0,0,0,1},{1,0,0,1}}},
        {{ .8f,-.8f,.2f,1},0xff208040,0x80000000,{{1,0,0,1},{0,0,0,1}}},
        {{  0, .4f,.1f,.5f},0xff402080,0x80000000,{{0,1,0,1},{1,1,0,1}}}
    };
    unsigned texels[] = {0xffff8040,0xff40ff80,0xff8040ff,0xffffffff};
    std::vector<unsigned> pixels(64*64);
    Gpu::Surface surface, texture;
    surface.bits = reinterpret_cast<unsigned char *>(pixels.data());
    surface.width = surface.height = 64; surface.pitch = 256; surface.bit_count = 32;
    surface.r_mask = 0xff0000; surface.g_mask = 0xff00; surface.b_mask = 0xff;
    texture = surface; texture.bits = reinterpret_cast<unsigned char *>(texels);
    texture.width = texture.height = 2; texture.pitch = 8; texture.a_mask = 0xff000000;
    Gpu::State state; state.viewport_width = state.viewport_height = 64;
    state.render[22] = 1; state.render[9] = 2;
    for (unsigned unit=0;unit<2;++unit) {
        auto *stage = state.stage[unit];
        stage[1]=stage[4]=4; stage[2]=stage[5]=2; stage[3]=stage[6]=unit?1:0;
        stage[11]=unit; stage[13]=stage[14]=1; stage[16]=stage[17]=1;
        stage[24]=0x104;
        for (unsigned i=0;i<16;++i) state.texture[unit][i]=i%5==0?1:0;
    }
    state.stage[2][1]=1;
    // Padded input forces the general conversion path for the same vertices.
    unsigned char padded[3][60] = {};
    for (unsigned i=0;i<3;++i) memcpy(padded[i],vertices+i,sizeof(Vertex));
    unsigned short indices[] = {0,1,2};
    for (bool indexed : {false,true}) for (unsigned units : {1u,2u}) {
        state.stage[1][1]=units==1?1:4;
        std::vector<unsigned> reference;
        for (bool direct : {false,true}) {
            assert(gpu.Begin(surface,nullptr)); gpu.Clear(1,0xff123456,1,0,nullptr,0,state);
            gpu.SetTexture(0,&texture); gpu.SetTexture(1,&texture);
            Gpu::Draw d; d.primitive=Gpu::TriangleList; d.primitive_count=1;
            d.fvf=0x4002|0x40|0x80|0x200|(2u<<16)|(2u<<18);
            d.stride=direct?56:60; d.vertices=direct?reinterpret_cast<const unsigned char *>(vertices):padded[0];
            d.vertex_count=3; d.indices=indexed?indices:nullptr; d.index_count=indexed?3:0;
            gpu.Draw(d,state); gpu.End(); gpu.Sync(surface,false);
            if (!direct) reference=pixels;
            else for (unsigned i=0;i<pixels.size();++i) for (unsigned shift : {0u,8u,16u}) {
                int difference=int((pixels[i]>>shift)&255)-int((reference[i]>>shift)&255);
                assert(difference>=-1&&difference<=1);
            }
        }
    }
    gpu.Release(surface.bits,pixels.size()*4); gpu.Release(texture.bits,sizeof(texels));
    puts("VULKAN PACKED CLIP PASS: general-path comparison, colours, perspective UVs, two textures, indices");
}
static void TestClippedSky(Gpu::Backend &gpu)
{
    // A perspective sky plane extends just past all four viewport edges.
    // Every pixel must be covered, including both halves of the diagonal.
    struct Vertex { float x,y,z,w; unsigned color; };
    const Vertex vertices[] = {{-2.02f,-2.02f,1,2,0xff000040},
        {2.02f,-2.02f,1,2,0xffff0040}, {1.01f,1.01f,.5f,1,0xffffff40},
        {-1.01f,1.01f,.5f,1,0xff00ff40}};
    const unsigned short indices[] = {0,1,2,0,2,3};
    std::vector<unsigned> pixels(64*64);
    Gpu::Surface surface;
    surface.bits = reinterpret_cast<unsigned char *>(pixels.data());
    surface.width = surface.height = 64; surface.pitch = 256; surface.bit_count = 32;
    surface.r_mask = 0xff0000; surface.g_mask = 0xff00; surface.b_mask = 0xff;
    Gpu::State state; state.viewport_width = state.viewport_height = 64;
    state.render[22] = 1; state.render[9] = 2;
    state.stage[0][1] = 2; state.stage[0][2] = 0; state.stage[1][1] = 1;
    for (bool indexed : {false, true}) {
        assert(gpu.Begin(surface, nullptr)); gpu.Clear(1,0,1,0,nullptr,0,state);
        Vertex expanded[6];
        for (unsigned i=0; i<6; ++i) expanded[i] = vertices[indices[i]];
        Gpu::Draw d; d.primitive = Gpu::TriangleList;
        d.primitive_count = 2; d.fvf = 0x4042; d.stride = sizeof(Vertex);
        d.vertices = reinterpret_cast<const unsigned char *>(indexed ? vertices : expanded);
        d.vertex_count = indexed ? 4 : 6;
        d.indices = indexed ? indices : nullptr; d.index_count = indexed ? 6 : 0;
        gpu.Draw(d,state); gpu.End(); gpu.Sync(surface,false);
        for (unsigned y=0; y<64; ++y) for (unsigned x=0; x<64; ++x) {
            const unsigned p = pixels[y*64+x];
            // Clip-space Y points up. Colours must remain affine in screen
            // space even though W changes by a factor of two across the quad.
            const int red = int(((x+.5f)/32-1+1.01f)/2.02f*255+.5f);
            const int green = int((1-(y+.5f)/32+1.01f)/2.02f*255+.5f);
            assert(std::abs(int((p>>16)&255)-red) <= 1);
            assert(std::abs(int((p>>8)&255)-green) <= 1);
            assert((p&255) == 64);
        }
    }
    gpu.Release(surface.bits,pixels.size()*4);
    puts("VULKAN CLIPPED SKY PASS: indexed and expanded lists cover all viewport edges");
}
// D3DRENDERSTATE_DITHERENABLE on a 16-bit target: a colour between two steps
// becomes a mix of both, also when the picture is read again after a draw
// without the state. After a clear it is rounded; 32 bits never dither.
// More textures and vertices than a small GPU has memory for
// (NEO98_GLES_TEXTURE_MB): the picture stays right, a texture may get coarser.
static void TestMuchMemory(Gpu::Backend &gpu)
{
    constexpr int Size = 1024, Half = Size / 4 / 2;
    std::vector<unsigned> pixels(64 * 64, 0);
    Gpu::Surface color;
    color.bits = reinterpret_cast<unsigned char *>(pixels.data());
    color.width = color.height = 64;
    color.pitch = 256;
    color.bit_count = 32;
    color.r_mask = 0xff0000; color.g_mask = 0xff00; color.b_mask = 0xff;
    // Left red, right green, and blue below: once opaque and once with holes.
    std::vector<unsigned char> dxt1(Size / 4 * Size / 4 * 8), holes(dxt1.size()), dxt5(dxt1.size() * 2), plain(Size * Size * 4);
    for (int y = 0; y < Size / 4; ++y)
        for (int x = 0; x < Size / 4; ++x)
        {
            const unsigned short first = y >= Half ? 0x1f : x < Half ? 0xf800 : 0x7e0;
            const size_t at = size_t(y) * Size / 4 + size_t(x);
            const unsigned short solid[] = {first, 0}, open[] = {0, first};
            const unsigned one = 0, second = 0x55555555, clear = ~0u;
            memcpy(&dxt1[at * 8], solid, 4); memcpy(&dxt1[at * 8 + 4], &one, 4);
            memcpy(&holes[at * 8], open, 4); memcpy(&holes[at * 8 + 4], x >= Half && y >= Half ? &clear : &second, 4);
            dxt5[at * 16] = dxt5[at * 16 + 1] = 255;
            memcpy(&dxt5[at * 16 + 8], solid, 4); memcpy(&dxt5[at * 16 + 12], &one, 4);
        }
    for (int y = 0; y < Size; ++y)
        for (int x = 0; x < Size; ++x)
        {
            const unsigned v = y >= Size / 2 ? 0xff0000ff : x < Size / 2 ? 0xffff0000 : 0xff00ff00;
            memcpy(&plain[(size_t(y) * Size + size_t(x)) * 4], &v, 4);
        }
    struct Vertex { float x, y, z, rhw, u, v; };
    const Vertex quad[] = {{0, 0, .5f, 1, 0, 0}, {64, 0, .5f, 1, 1, 0}, {0, 64, .5f, 1, 0, 1}, {64, 64, .5f, 1, 1, 1}};
    Gpu::State state;
    state.viewport_width = state.viewport_height = 64;
    state.render[7] = 0;
    state.render[22] = 1;
    state.stage[0][1] = 2; state.stage[0][2] = 2;
    state.stage[0][4] = 2; state.stage[0][5] = 2;
    state.stage[0][16] = state.stage[0][17] = 1;
    state.stage[1][1] = state.stage[1][4] = 1;
    state.render[15] = 1; state.render[24] = 128; state.render[25] = 7;   // no pixels of the holes
    Gpu::Draw draw;
    draw.primitive = Gpu::TriangleStrip;
    draw.fvf = 0x104;
    draw.stride = sizeof(Vertex);
    draw.vertices = reinterpret_cast<const unsigned char *>(quad);
    draw.vertex_count = 4;
    draw.primitive_count = 2;
    auto look = [&](bool with_hole) {
        gpu.Sync(color, false);
        assert((pixels[10 * 64 + 10] & 0xffffff) == 0xff0000 && (pixels[10 * 64 + 50] & 0xffffff) == 0xff00);
        assert((pixels[50 * 64 + 10] & 0xffffff) == 0xff && (pixels[50 * 64 + 50] & 0xffffff) == (with_hole ? 0u : 0xffu));
    };
    for (unsigned round = 0; round < 12; ++round)
    {
        Gpu::Surface texture;
        texture.owner = 7;
        texture.handle = 1 + round;
        texture.width = texture.height = Size;
        const unsigned kind = round % 4;
        texture.bits = kind == 0 ? dxt1.data() : kind == 1 ? holes.data() : kind == 2 ? dxt5.data() : plain.data();
        texture.pitch = kind == 3 ? Size * 4 : kind == 2 ? Size * 4 : Size * 2;
        if (kind == 3)
        {
            texture.bit_count = 32;
            texture.r_mask = 0xff0000; texture.g_mask = 0xff00; texture.b_mask = 0xff; texture.a_mask = 0xff000000;
        }
        else texture.fourcc = kind == 2 ? 0x35545844 : 0x31545844;
        assert(gpu.Begin(color, nullptr));
        gpu.Clear(1, 0xff000000, 1, 0, nullptr, 0, state);
        gpu.SetTexture(0, &texture);
        gpu.Draw(draw, state);
        gpu.End();
        look(kind == 1);
    }
    // 40 MB of vertices in one picture, all but the first four in one place.
    std::vector<Vertex> many(60000, Vertex{32, 32, .5f, 1, .2f, .2f});
    Gpu::Surface texture;
    texture.owner = 7; texture.handle = 20;
    texture.width = texture.height = Size;
    texture.bits = dxt1.data(); texture.pitch = Size * 2; texture.fourcc = 0x31545844;
    assert(gpu.Begin(color, nullptr));
    gpu.Clear(1, 0xff000000, 1, 0, nullptr, 0, state);
    gpu.SetTexture(0, &texture);
    gpu.Draw(draw, state);
    Gpu::Draw points = draw;
    points.vertices = reinterpret_cast<const unsigned char *>(many.data());
    points.vertex_count = unsigned(many.size());
    points.primitive = Gpu::TriangleList;
    points.primitive_count = unsigned(many.size() / 3);
    for (unsigned i = 0; i < 28; ++i) gpu.Draw(points, state);
    gpu.End();
    look(false);
    gpu.Release(color.bits, pixels.size() * sizeof(unsigned));
    for (unsigned handle = 1; handle <= 20; ++handle) gpu.Forget(7, handle);
}

static void TestDither(Gpu::Backend &gpu)
{
    struct Vertex { float x, y, z, rhw; unsigned color; };
    const Vertex quad[] = {{0, 0, 0, 1, 0xff646464}, {64, 0, 0, 1, 0xff646464},
                           {0, 64, 0, 1, 0xff646464}, {64, 64, 0, 1, 0xff646464}};
    Gpu::Draw draw;
    draw.primitive = Gpu::TriangleStrip;
    draw.fvf = 0x44;
    draw.stride = sizeof(Vertex);
    draw.vertices = reinterpret_cast<const unsigned char *>(quad);
    draw.vertex_count = 4;
    draw.primitive_count = 2;
    for (const bool wide : {false, true})
    {
        std::vector<unsigned> bytes(64 * 64);
        Gpu::Surface s;
        s.bits = reinterpret_cast<unsigned char *>(bytes.data());
        s.width = s.height = 64;
        s.pitch = wide ? 256 : 128;
        s.bit_count = wide ? 32 : 16;
        s.r_mask = wide ? 0xff0000 : 0x7c00;
        s.g_mask = wide ? 0xff00 : 0x3e0;
        s.b_mask = wide ? 0xff : 0x1f;
        for (const bool on : {true, false})
        {
            Gpu::State state;
            state.viewport_width = state.viewport_height = 64;
            state.render[22] = 1;
            state.render[26] = on;
            assert(gpu.Begin(s, nullptr));
            gpu.Clear(1, 0xff000000, 1, 0, nullptr, 0, state);
            gpu.Draw(draw, state);
            gpu.End();
            gpu.Sync(s, false);
            if (on)
            {
                const auto before = bytes;
                Gpu::State plain = state;
                plain.render[26] = 0;
                plain.render[168] = 0;
                assert(gpu.Begin(s, nullptr));
                gpu.Draw(draw, plain);
                gpu.End();
                gpu.Sync(s, false);
                assert(bytes == before);
            }
            const unsigned *full = nullptr;
            const unsigned short *written = nullptr;
            const bool kept = gpu.FullColor(s.bits, 64, 64, s.pitch, full, written);
            assert(kept == (on && !wide));
            if (kept)
            {
                // The full colour is there, and it survives a CPU write to a
                // part of the picture and the drawing that follows.
                for (unsigned i = 0; i < 64 * 64; ++i)
                    assert((full[i] & 0xffffff) == 0x646464 && !memcmp(&written[i], s.bits + i * 2, 2));
                gpu.Sync(s, true);
                const unsigned short red = 0x7c00;
                memcpy(s.bits + 2 * 70, &red, 2);
                Gpu::Draw corner = draw;
                corner.primitive = Gpu::TriangleList;
                corner.vertex_count = 3;
                corner.primitive_count = 1;
                const Vertex small[] = {{40, 40, 0, 1, 0xff00ff00}, {60, 40, 0, 1, 0xff00ff00}, {40, 60, 0, 1, 0xff00ff00}};
                corner.vertices = reinterpret_cast<const unsigned char *>(small);
                assert(gpu.Begin(s, nullptr));
                gpu.Draw(corner, state);
                gpu.End();
                gpu.Sync(s, false);
                assert(gpu.FullColor(s.bits, 64, 64, s.pitch, full, written));
                assert((full[70] & 0xffffff) == 0x0000ff && (full[71] & 0xffffff) == 0x646464);
                assert((full[45 * 64 + 45] & 0xffffff) == 0x00ff00);
                assert(!gpu.FullColor(s.bits, 64, 32, s.pitch, full, written));
                // Back to the plain picture for the levels below.
                assert(gpu.Begin(s, nullptr));
                gpu.Draw(draw, state);
                gpu.End();
                gpu.Sync(s, false);
            }
            unsigned low = ~0u, high = 0, sum = 0;
            for (unsigned i = 0; i < 64 * 64; ++i)
            {
                unsigned v = 0;
                memcpy(&v, s.bits + i * (wide ? 4 : 2), wide ? 4 : 2);
                v &= wide ? 0xff : 0x1f;
                low = std::min(low, v); high = std::max(high, v); sum += v;
            }
            if (wide) assert(low == 100 && high == 100);
            else if (!on) assert(low == 12 && high == 12);
            else
            {
                assert(low == 12 && high == 13);
                const double mean = sum / 4096.0 * 255 / 31;
                assert(mean > 98 && mean < 102);
            }
        }
        gpu.Release(s.bits, bytes.size() * 4);
    }
}
#ifdef NEO98_TEST_GLES
// The picture the screen shows without the guest's bytes is the one those
// bytes would have given.
static void TestScreenPicture(Gpu::Backend &gpu)
{
    struct Vertex { float x, y, z, rhw; unsigned color; };
    constexpr int W = 200, H = 150;   // more than the few pixels that go without a copy
    const Vertex quad[] = {{0, 0, 0, 1, 0xff0010ff}, {W, 0, 0, 1, 0xffff8000}, {0, H, 0, 1, 0xff20ff40}, {W, H, 0, 1, 0xff000000}};
    const Vertex small[] = {{10, 10, 0, 1, 0xffffffff}, {60, 10, 0, 1, 0xff00ffff}, {10, 60, 0, 1, 0xffff00ff}};
    Gpu::Draw draw;
    draw.fvf = 0x44;
    draw.stride = sizeof(Vertex);
    for (const unsigned bits : {16u, 32u, 565u})
        for (const bool dither : {true, false})
        {
            std::vector<unsigned> bytes(size_t(W) * H);
            Gpu::Surface s;
            s.bits = reinterpret_cast<unsigned char *>(bytes.data());
            s.width = W; s.height = H;
            s.bit_count = bits == 32 ? 32 : 16;
            s.pitch = W * int(s.bit_count) / 8;
            s.r_mask = bits == 32 ? 0xff0000 : bits == 565 ? 0xf800 : 0x7c00;
            s.g_mask = bits == 32 ? 0xff00 : bits == 565 ? 0x7e0 : 0x3e0;
            s.b_mask = bits == 32 ? 0xff : 0x1f;
            Gpu::State state;
            state.viewport_width = W; state.viewport_height = H;
            state.render[22] = 1;
            state.render[26] = dither;
            unsigned long long serial = 0, last = 0;
            assert(!HostGles::Picture(s.bits, W, H, serial));
            auto paint = [&](bool second) {
                assert(gpu.Begin(s, nullptr));
                draw.primitive = second ? Gpu::TriangleList : Gpu::TriangleStrip;
                draw.vertices = reinterpret_cast<const unsigned char *>(second ? small : quad);
                draw.vertex_count = second ? 3 : 4;
                draw.primitive_count = second ? 1 : 2;
                gpu.Draw(draw, state);
                gpu.End();
            };
            // Without a wait for the GPU: it says so until it is done.
            auto progress = HostGles::Progress::Newest;
            auto soon = [&] {
                const unsigned *now = nullptr;
                for (unsigned i = 0; !now && i < 20000; ++i)
                {
                    now = HostGles::Picture(s.bits, W, H, serial, &progress);
                    if (progress != HostGles::Progress::Underway) break;
                    assert(!now);
                    std::this_thread::sleep_for(std::chrono::microseconds(100));
                }
                return now;
            };
            for (const bool second : {false, true})
            {
                paint(second);
                assert(HostGles::CanPresent(s.bits) == (bits != 565));
                const unsigned *now = second ? soon() : HostGles::Picture(s.bits, W, H, serial);
                assert(progress == HostGles::Progress::Newest);
                assert((now != nullptr) == (bits != 565));
                if (!now) continue;
                const std::vector<unsigned> picture(now, now + size_t(W) * H);
                assert(serial != last);
                last = serial;
                now = HostGles::Picture(s.bits, W, H, serial);
                assert(serial == last && std::equal(picture.begin(), picture.end(), now));
                assert(!HostGles::Picture(s.bits, W, H - 1, serial));
                gpu.Sync(s, false);
                Win98DisplayModes::Surface shown{s.bits, W, H, s.pitch, int(s.bit_count), nullptr};
                if (!gpu.FullColor(s.bits, W, H, s.pitch, shown.full, shown.full_written)) shown.full = nullptr;
                assert((shown.full != nullptr) == (dither && bits == 16) || getenv("NEO98_D3D_DITHER"));
                std::vector<unsigned> want(size_t(W) * H);
                Win98DisplayModes::Publish(shown, reinterpret_cast<unsigned char *>(want.data()), W, H, W * 4);
                unsigned differ = 0;
                for (size_t i = 0; i < want.size(); ++i) differ += ((want[i] ^ picture[i]) & 0xffffff) != 0 || picture[i] >> 24;
                if (differ) fprintf(stderr, "screen picture: %u bits, dither %d, %u pixels differ\n", bits, dither, differ);
                assert(!differ);
            }
            // The guest paints while the GPU still copies the picture before.
            paint(false);
            if (bits != 565 && !HostGles::Picture(s.bits, W, H, serial, &progress))
            {
                assert(progress == HostGles::Progress::Underway);
                paint(true);
                assert(soon() && progress == HostGles::Progress::Older && serial > last);
                const unsigned long long older = serial;
                assert(soon() && progress == HostGles::Progress::Newest && serial > older);
                paint(false);
                assert(!HostGles::Picture(s.bits, W, H, serial, &progress) && HostGles::Picture(s.bits, W, H, serial));
                assert(soon());
            }
            gpu.Release(s.bits, bytes.size() * 4);
            assert(!HostGles::Picture(s.bits, W, H, serial));
        }
}
#endif
int main()
{
    Test16(5);
    Test16(6);
    TestSignedBytesDecode();
    auto *gpu = InstallRenderer();
    if (!gpu)
    {
        fprintf(stderr, "No device is available for this test.\n");
        return 77;
    }
    TestSignedBytesShader(*gpu);
    TestClippedSky(*gpu);
    TestAreas(*gpu);
    TestBatches(*gpu);
    TestDrawMemory(*gpu);
    TestLargerDepth(*gpu);
    TestDepthValues(*gpu);
    TestPackedClip(*gpu);
    TestResidentReads(*gpu);
    TestDiscard(*gpu);
    TestPrimitiveRanges(*gpu);
    TestMuchMemory(*gpu);
    if (!getenv("NEO98_D3D_DITHER")) TestDither(*gpu);
#ifdef NEO98_TEST_GLES
    TestScreenPicture(*gpu);
#endif
    std::vector<unsigned> pixels(64 * 64, 0x00ffffff);
    Gpu::Surface surface;
    surface.bits = reinterpret_cast<unsigned char *>(pixels.data());
    surface.width = surface.height = 64;
    surface.pitch = 64 * 4;
    surface.bit_count = 32;
    surface.r_mask = 0xff0000;
    surface.g_mask = 0xff00;
    surface.b_mask = 0xff;
    Gpu::State state;
    state.viewport_width = state.viewport_height = 64;
    assert(gpu->Begin(surface, nullptr));
    gpu->Clear(1, 0xff0000ff, 1, 0, nullptr, 0, state);
    struct Vertex
    {
        float x, y, z, rhw;
        unsigned color;
    };
    const Vertex triangle[] = {
        {4, 4, 0, 1, 0xffff0000}, {60, 4, 0, 1, 0xffff0000}, {4, 60, 0, 1, 0xffff0000}};
    Gpu::Draw draw;
    draw.primitive = Gpu::TriangleList;
    draw.fvf = 0x44;
    draw.stride = sizeof(Vertex);
    draw.vertices = reinterpret_cast<const unsigned char *>(triangle);
    draw.vertex_count = 3;
    draw.primitive_count = 1;
    gpu->Draw(draw, state);
    gpu->End();
    gpu->Sync(surface, false);
    assert(pixels[16 * 64 + 16] == 0x00ff0000);
    assert(pixels[62 * 64 + 62] == 0x000000ff);
    // A second batch starts with CPU writes and preserves pixels outside a clear.
    gpu->Sync(surface, true);
    pixels[0] = 0x0000ff00;
    assert(gpu->Begin(surface, nullptr));
    const int rect[] = {20, 20, 24, 24};
    gpu->Clear(1, 0xffffffff, 1, 0, rect, 1, state);
    gpu->End();
    gpu->Sync(surface, false);
    assert(pixels[0] == 0x0000ff00 && pixels[21 * 64 + 21] == 0x00ffffff);
    assert(pixels[16 * 64 + 16] == 0x00ff0000);
    std::vector<unsigned char> packed(8 * 20, 0xa5);
    surface.bits = packed.data();
    surface.width = surface.height = 8;
    surface.pitch = 20;
    surface.bit_count = 16;
    surface.r_mask = 0xf800;
    surface.g_mask = 0x7e0;
    surface.b_mask = 0x1f;
    assert(gpu->Begin(surface, nullptr));
    gpu->Clear(1, 0xff00ff00, 1, 0, nullptr, 0, state);
    gpu->End();
    gpu->Sync(surface, false);
    for (unsigned y = 0; y < 8; ++y)
    {
        for (unsigned x = 0; x < 8; ++x)
        {
            unsigned short value;
            memcpy(&value, packed.data() + y * 20 + x * 2, 2);
            assert(value == 0x7e0);
        }
        for (unsigned x = 16; x < 20; ++x)
            assert(packed[y * 20 + x] == 0xa5);
    }
    assert(gpu->DriverModel8() && gpu->DriverModel9() && gpu->Glide());
    Gpu::Surface depth;
    assert(!gpu->Begin(surface, &depth));
    surface.bits = reinterpret_cast<unsigned char *>(pixels.data());
    surface.width = surface.height = 64;
    surface.pitch = 256;
    surface.bit_count = 32;
    surface.r_mask = 0xff0000;
    surface.g_mask = 0xff00;
    surface.b_mask = 0xff;
    state = {};
    state.viewport_width = state.viewport_height = 64;
    state.render[22] = 1;
    auto render = [&](const Vertex *v) {
        draw.vertices = reinterpret_cast<const unsigned char *>(v);
        gpu->Draw(draw, state);
    };
    auto finish = [&] {
        gpu->End();
        gpu->Sync(surface, false);
    };
    auto near = [](unsigned a, unsigned b) { return a > b ? a - b <= 1 : b - a <= 1; };
    // A depth the shader works out from 1/w: a VideoCore IV has 16 good bits.
    auto near_shader = [&](unsigned a, unsigned b) { return near(a, b) || (SmallGpu && (a > b ? a - b : b - a) < 0x200); };
    Vertex translucent[] = {{4, 4, 0, 1, 0x80ff0000}, {60, 4, 0, 1, 0x80ff0000}, {4, 60, 0, 1, 0x80ff0000}};
    assert(gpu->Begin(surface, nullptr));
    gpu->Clear(1, 0xff0000ff, 1, 0, nullptr, 0, state);
    state.render[27] = 1;
    state.render[19] = 5;
    state.render[20] = 6;
    render(translucent);
    finish();
    unsigned color = pixels[16 * 64 + 16];
    assert(near((color >> 16) & 255, 128) && near(color & 255, 127));
    state.render[27] = 0;
    state.render[15] = 1;
    state.render[24] = 192;
    state.render[25] = 5;
    assert(gpu->Begin(surface, nullptr));
    gpu->Clear(1, 0xff0000ff, 1, 0, nullptr, 0, state);
    render(translucent);
    finish();
    assert(pixels[16 * 64 + 16] == 0xff);
    state.render[15] = 0;
    std::vector<unsigned> depths(64 * 64, 0xffffffff);
    depth.bits = reinterpret_cast<unsigned char *>(depths.data());
    depth.width = depth.height = 64;
    depth.pitch = 256;
    depth.bit_count = 32;
    depth.z_bits = 24;
    depth.stencil_bits = 8;
    depth.depth = true;
    Vertex closer[] = {
        {4, 4, .25f, 1, 0xffff0000}, {60, 4, .25f, 1, 0xffff0000}, {4, 60, .25f, 1, 0xffff0000}};
    Vertex farther[] = {
        {4, 4, .75f, 1, 0xff00ff00}, {60, 4, .75f, 1, 0xff00ff00}, {4, 60, .75f, 1, 0xff00ff00}};
    state.render[7] = state.render[14] = 1;
    state.render[23] = 2;
    assert(gpu->Begin(surface, &depth));
    gpu->Clear(7, 0xff0000ff, 1, 0, nullptr, 0, state);
    render(closer);
    render(farther);
    finish();
    gpu->SyncDepth(depth);
    assert(pixels[16 * 64 + 16] == 0xff0000);
    assert(near(depths[16 * 64 + 16] & 0xffffff, 0x400000));
    state.render[7] = 0;
    state.render[52] = 1;
    state.render[56] = 8;
    state.render[55] = 3;
    state.render[53] = state.render[54] = 1;
    state.render[57] = 7;
    state.render[58] = state.render[59] = 255;
    assert(gpu->Begin(surface, &depth));
    gpu->Clear(7, 0xff0000ff, 1, 0, nullptr, 0, state);
    render(closer);
    state.render[56] = 3;
    state.render[57] = 8;
    render(farther);
    finish();
    gpu->SyncDepth(depth);
    assert(pixels[16 * 64 + 16] == 0xff0000 && depths[16 * 64 + 16] >> 24 == 7);
    state.render[52] = 0;
    struct Textured
    {
        float x, y, z, rhw;
        unsigned color;
        float u, v;
    };
    const Textured textured[] = {{4, 4, 0, 1, 0xffffffff, .5f, .5f},
                                 {60, 4, 0, 1, 0xffffffff, .5f, .5f},
                                 {4, 60, 0, 1, 0xffffffff, .5f, .5f}};
    std::vector<unsigned> texels(4, 0xffff0000);
    Gpu::Surface texture = surface;
    texture.bits = reinterpret_cast<unsigned char *>(texels.data());
    texture.width = texture.height = 2;
    texture.pitch = 8;
    texture.a_mask = 0xff000000;
    texture.owner = 1;
    texture.handle = 3;
    texture.generation = 1;
    state.stage[0][1] = 4;
    state.stage[0][2] = 2;
    state.stage[0][3] = 0;
    state.stage[0][4] = 2;
    state.stage[0][5] = 2;
    state.stage[1][1] = 1;
    draw.fvf = 0x144;
    draw.stride = sizeof(Textured);
    draw.vertices = reinterpret_cast<const unsigned char *>(textured);
    assert(gpu->Begin(surface, nullptr));
    gpu->SetTexture(0, &texture);
    gpu->Draw(draw, state);
    finish();
    assert(pixels[16 * 64 + 16] == 0xff0000);
    for (auto &p : texels)
        p = 0xff00ff00;
    ++texture.generation;
    assert(gpu->Begin(surface, nullptr));
    gpu->SetTexture(0, &texture);
    gpu->Draw(draw, state);
    finish();
    assert(pixels[16 * 64 + 16] == 0xff00);
    state.stage[1][1] = 7;
    state.stage[1][2] = 1;
    state.stage[1][3] = 3;
    state.stage[1][4] = 1;
    state.render[60] = 0xff000040;
    assert(gpu->Begin(surface, nullptr));
    gpu->SetTexture(0, &texture);
    gpu->Draw(draw, state);
    finish();
    assert(pixels[16 * 64 + 16] == 0xff40);
    unsigned char dxt[] = {0, 0xf8, 0x1f, 0, 0, 0, 0, 0};
    texture.bits = dxt;
    texture.width = texture.height = 4;
    texture.pitch = 8;
    texture.fourcc = 0x31545844;
    texture.bit_count = 0;
    texture.handle = 4;
    ++texture.generation;
    state.stage[1][1] = 1;
    assert(gpu->Begin(surface, nullptr));
    gpu->SetTexture(0, &texture);
    gpu->Draw(draw, state);
    finish();
    assert(pixels[16 * 64 + 16] == 0xff0000);
    state.stage[0][1] = 1;
    state.render[28] = 1;
    state.render[35] = 3;
    state.render[34] = 0xff0000ff;
    float start = 0, end = 1;
    memcpy(&state.render[36], &start, 4);
    memcpy(&state.render[37], &end, 4);
    draw.fvf = 0x44;
    draw.stride = sizeof(Vertex);
    assert(gpu->Begin(surface, nullptr));
    render(closer);
    finish();
    color = pixels[16 * 64 + 16];
    assert(near((color >> 16) & 255, 191) && near(color & 255, 64));
    state.render[28] = 0;
    struct Model
    {
        float x, y, z, nx, ny, nz;
        unsigned color;
    };
    const Model model[] = {{-.8f, .8f, .5f, 0, 0, -1, 0xffffffff},
                           {.8f, .8f, .5f, 0, 0, -1, 0xffffffff},
                           {-.8f, -.8f, .5f, 0, 0, -1, 0xffffffff}};
    for (unsigned i = 0; i < 4; ++i)
        state.world[0][i * 5] = state.view[i * 5] = state.projection[i * 5] = 1;
    state.render[137] = state.render[143] = 1;
    state.material.diffuse[0] = state.material.diffuse[3] = 1;
    state.lights[0].enabled = true;
    state.lights[0].type = 3;
    state.lights[0].direction[2] = 1;
    for (unsigned i = 0; i < 4; ++i)
        state.lights[0].diffuse[i] = 1;
    draw.fvf = 0x52;
    draw.stride = sizeof(Model);
    draw.vertices = reinterpret_cast<const unsigned char *>(model);
    assert(gpu->Begin(surface, nullptr));
    gpu->Clear(1, 0xff0000ff, 1, 0, nullptr, 0, state);
    gpu->Draw(draw, state);
    finish();
    assert(pixels[16 * 64 + 16] == 0xff0000);
    // The indexed path must use the base vertex and reject an out-of-bounds index.
    state = {};
    state.viewport_width = state.viewport_height = 64;
    state.render[22] = 1;
    const Vertex indexed_vertices[] = {{0, 0, 0, 1, 0xff00ff00}, triangle[0], triangle[1], triangle[2]};
    unsigned short indices[] = {0, 1, 2};
    draw = {};
    draw.primitive = Gpu::TriangleList;
    draw.fvf = 0x44;
    draw.stride = sizeof(Vertex);
    draw.vertices = reinterpret_cast<const unsigned char *>(indexed_vertices);
    draw.vertex_count = 4;
    draw.primitive_count = 1;
    draw.indices = indices;
    draw.index_count = 3;
    draw.base_vertex = 1;
    assert(gpu->Begin(surface, nullptr));
    gpu->Clear(1, 0xff0000ff, 1, 0, nullptr, 0, state);
    gpu->Draw(draw, state);
    finish();
    assert(pixels[16 * 64 + 16] == 0xff0000);
    draw.base_vertex = 0xffffffff;
    assert(gpu->Begin(surface, nullptr));
    gpu->Clear(1, 0xff0000ff, 1, 0, nullptr, 0, state);
    gpu->Draw(draw, state);
    finish();
    assert(pixels[16 * 64 + 16] == 0xff);
    draw.base_vertex = 1;
    state.render[9] = 1;
    Vertex varied[] = {indexed_vertices[0], triangle[0], triangle[1], triangle[2]};
    varied[2].color = 0xff00ff00;
    varied[3].color = 0xff0000ff;
    draw.vertices = reinterpret_cast<const unsigned char *>(varied);
    assert(gpu->Begin(surface, nullptr));
    gpu->Draw(draw, state);
    finish();
    assert(pixels[16 * 64 + 16] == 0xff0000);
    state.render[9] = 2;
    state.render[7] = 2;
    state.render[14] = 1;
    state.render[23] = 2;
    state.w_near = 1;
    state.w_far = 5;
    Vertex wn[] = {
        {4, 4, .8f, .5f, 0xffff0000}, {60, 4, .8f, .5f, 0xffff0000}, {4, 60, .8f, .5f, 0xffff0000}};
    Vertex wf[] = {
        {4, 4, .1f, .25f, 0xff00ff00}, {60, 4, .1f, .25f, 0xff00ff00}, {4, 60, .1f, .25f, 0xff00ff00}};
    draw.indices = nullptr;
    draw.vertex_count = 3;
    draw.first_vertex = 0;
    assert(gpu->Begin(surface, &depth));
    gpu->Clear(7, 0xff0000ff, 1, 0, nullptr, 0, state);
    render(wn);
    render(wf);
    finish();
    gpu->SyncDepth(depth);
    assert(pixels[16 * 64 + 16] == 0xff0000);
    assert(near_shader(depths[16 * 64 + 16] & 0xffffff, 0x400000));
    state = {};
    state.viewport_width = state.viewport_height = 64;
    state.render[22] = 1;
    if (gpu->PixelShaders() && gpu->VertexShaders())
    {
        const unsigned ps[] = {0xffff0101, 1, 0x800f0000, 0xa0e40000, 0xffff}; // mov r0,c0
        state.pixel_shader = {ps, 5, 1};
        state.ps_constants[0][2] = state.ps_constants[0][3] = 1;
        assert(gpu->Begin(surface, nullptr));
        render(triangle);
        finish();
        assert(pixels[16 * 64 + 16] == 0xff);
        state.ps_constants[0][2] = 0;
        state.ps_constants[0][1] = 1;
        assert(gpu->Begin(surface, nullptr));
        render(triangle);
        finish();
        assert(pixels[16 * 64 + 16] == 0xff00);
        const unsigned vs[] = {0xfffe0101, 1, 0xc00f0000, 0x90e40000, 1, 0xd00f0000, 0x90e40001, 0xffff};
        struct Inputs
        {
            float position[4], color[4];
        };
        const Inputs inputs[] = {{{-.8f, .8f, .5f, 1}, {1, 0, 0, 1}},
                                 {{.8f, .8f, .5f, 1}, {1, 0, 0, 1}},
                                 {{-.8f, -.8f, .5f, 1}, {1, 0, 0, 1}}};
        state.pixel_shader = {};
        state.vertex_shader = {vs, 8, 2};
        draw.shader_inputs = true;
        draw.stride = sizeof(Inputs);
        draw.vertices = reinterpret_cast<const unsigned char *>(inputs);
        assert(gpu->Begin(surface, nullptr));
        gpu->Clear(1, 0xff0000ff, 1, 0, nullptr, 0, state);
        gpu->Draw(draw, state);
        finish();
        assert(pixels[16 * 64 + 16] == 0xff0000);
        const unsigned ps2[] = {0xffff0200, 0x02000001, 0x800f0800, 0xa0e40000, 0xffff}; // mov oC0,c0
        state.pixel_shader = {ps2, 5, 3};
        assert(gpu->Begin(surface, nullptr));
        gpu->Draw(draw, state);
        finish();
        assert(pixels[16 * 64 + 16] == 0xff00);
        state.pixel_shader = {};
        state.vertex_shader = {};
        draw.shader_inputs = false;
        draw.stride = sizeof(Vertex);
        draw.fvf = 0x44;
    }
    // More distinct descriptor sets than one pool holds must preserve the target.
    state.stage[0][1] = 2;
    state.stage[0][2] = 3;
    state.stage[0][4] = 1;
    assert(gpu->Begin(surface, nullptr));
    for (unsigned i = 0; i < 1030; ++i)
    {
        state.render[60] = 0xff010000 | i;
        render(triangle);
    }
    finish();
    assert(pixels[16 * 64 + 16] == 0x010405);
    state.stage[0][1] = 1;
    Gpu::GlideState glide;
    glide.clip[2] = glide.clip[3] = 64;
    Gpu::GlideVertex gv[3];
    for (unsigned i = 0; i < 3; ++i)
    {
        gv[i].x = triangle[i].x;
        gv[i].y = triangle[i].y;
        gv[i].r = gv[i].a = 255;
        gv[i].ooz = 16384;
        gv[i].oow = .5f;
        gv[i].s0 = gv[i].t0 = 128;
        gv[i].q0 = 1;
    }
    assert(gpu->Begin(surface, &depth));
    gpu->Clear(7, 0xff0000ff, 1, 0, nullptr, 0, state);
    glide.depth_mode = 1;
    glide.depth_mask = true;
    gpu->DrawGlide(Gpu::TriangleList, gv, 3, glide);
    finish();
    gpu->SyncDepth(depth);
    assert(pixels[16 * 64 + 16] == 0xff0000);
    assert(near(depths[16 * 64 + 16] & 0xffffff, 0x400040));
    glide.depth_mode = 2;
    assert(gpu->Begin(surface, &depth));
    gpu->Clear(7, 0xff0000ff, 1, 0, nullptr, 0, state);
    gpu->DrawGlide(Gpu::TriangleList, gv, 3, glide);
    finish();
    gpu->SyncDepth(depth);
    assert(near_shader(depths[16 * 64 + 16] & 0xffffff, 0x100010));
    // Glide texels, chroma rejection, alpha test, fog table, blend and color masks.
    texture.fourcc = 0;
    texture.bit_count = 32;
    texture.bits = reinterpret_cast<unsigned char *>(texels.data());
    texture.width = texture.height = 2;
    texture.pitch = 8;
    ++texture.generation;
    glide.depth_mode = 0;
    glide.tmu[0].textured = true;
    glide.tmu[0].width = glide.tmu[0].height = 2;
    glide.color_function = 3;
    glide.color_factor = 8;
    glide.color_other = 1;
    assert(gpu->Begin(surface, nullptr));
    gpu->SetTexture(0, &texture);
    gpu->DrawGlide(Gpu::TriangleList, gv, 3, glide);
    finish();
    assert(pixels[16 * 64 + 16] == 0xff00);
    glide.chroma_key = true;
    glide.chroma_value = 0xff00;
    assert(gpu->Begin(surface, nullptr));
    gpu->Clear(1, 0xff0000ff, 1, 0, nullptr, 0, state);
    gpu->SetTexture(0, &texture);
    gpu->DrawGlide(Gpu::TriangleList, gv, 3, glide);
    finish();
    assert(pixels[16 * 64 + 16] == 0xff);
    glide.chroma_key = false;
    glide.color_function = 1;
    glide.alpha_test = 4;
    glide.alpha_reference = 255;
    assert(gpu->Begin(surface, nullptr));
    gpu->DrawGlide(Gpu::TriangleList, gv, 3, glide);
    finish();
    assert(pixels[16 * 64 + 16] == 0xff);
    glide.alpha_test = 7;
    glide.fog_mode = 2;
    glide.fog_color = 0xff;
    for (auto &f : glide.fog_table)
        f = 128;
    assert(gpu->Begin(surface, nullptr));
    gpu->DrawGlide(Gpu::TriangleList, gv, 3, glide);
    finish();
    color = pixels[16 * 64 + 16];
    assert(near((color >> 16) & 255, 127) && near(color & 255, 128));
    glide.fog_mode = 0;
    glide.rgb_source = 1;
    glide.rgb_destination = 5;
    for (auto &v : gv)
        v.a = 128;
    assert(gpu->Begin(surface, nullptr));
    gpu->Clear(1, 0xff0000ff, 1, 0, nullptr, 0, state);
    gpu->DrawGlide(Gpu::TriangleList, gv, 3, glide);
    finish();
    color = pixels[16 * 64 + 16];
    assert(near((color >> 16) & 255, 128) && near(color & 255, 127));
    glide.rgb_mask = false;
    assert(gpu->Begin(surface, nullptr));
    gpu->Clear(1, 0xff0000ff, 1, 0, nullptr, 0, state);
    gpu->DrawGlide(Gpu::TriangleList, gv, 3, glide);
    finish();
    assert(pixels[16 * 64 + 16] == 0xff);
    printf("VULKAN PASS: %s, triangle, clears, CPU writes, RGB565, blend, alpha, depth, stencil, textures, "
           "generations, multitexture, DXT1, fog, lighting, indices, Glide "
           "combine/texture/chroma/alpha/Z/W/fog/blend/masks\n",
           gpu->Name());
}
