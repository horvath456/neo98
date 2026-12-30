// SPDX-License-Identifier: GPL-2.0-or-later
// GL_EXT_packed_pixels: a pixel in one byte, short or int, in textures,
// glDrawPixels, glReadPixels, glGetTexImage and display lists.
// tools/test_opengl_packed_pixels.py builds and runs it on every platform.
#include "../src/opengl_context.h"
#include "../src/win98_opengl_dispatch.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <vector>
using U = unsigned;
using S = Win98OpenGL::Slot;
static unsigned failed = 0, passed = 0;
static void check(bool good, const char *what, U type = 0, U got = 0, U wanted = 0)
{
    if (good) { ++passed; return; }
    ++failed;
    std::printf("FAIL %s, type %04x: %08x instead of %08x\n", what, type, got, wanted);
}
struct Memory : OpenGL::Guest
{
    std::vector<unsigned char> data = std::vector<unsigned char>(1024 * 1024);
    bool Read(U a, void *p, U n) override
    {
        if (uint64_t(a) + n > data.size()) { std::memset(p, 0, n); return false; }
        std::memcpy(p, data.data() + a, n); return true;
    }
    bool Write(U a, const void *p, U n) override
    {
        if (uint64_t(a) + n > data.size()) return false;
        std::memcpy(data.data() + a, p, n); return true;
    }
    U String(U) override { return 0; }
};
struct Backend : Gpu::Backend
{
    const char *Name() const override { return "packed pixel test"; }
    bool CompressedTextures() const override { return false; }
    bool TransformAndLight() const override { return false; }
    bool DriverModel8() const override { return false; }
    bool DriverModel9() const override { return false; }
    bool PixelShaders() const override { return false; }
    bool VertexShaders() const override { return false; }
    bool Glide() const override { return false; }
    bool Begin(const Gpu::Surface &, const Gpu::Surface *) override { return true; }
    void Clear(U, U, float, U, const int *, U, const Gpu::State &) override {}
    bool CopyColor(const Gpu::Surface &, const Gpu::Surface &) override { return false; }
    void SetTexture(U, const Gpu::Surface *) override {}
    void Draw(const Gpu::Draw &, const Gpu::State &) override {}
    void End() override {}
    void Forget(U, U) override {}
    void Sync(const Gpu::Surface &, bool) override {}
    void Release(const unsigned char *, unsigned long) override {}
    void FillDepth(const Gpu::Surface &, const int *, float) override {}
    void SyncDepth(const Gpu::Surface &) override {}
    void DrawGlide(U, const Gpu::GlideVertex *, U, const Gpu::GlideState &) override {}
};
constexpr U Texture = 0xde1, Rgb = 0x1907, Rgba = 0x1908, Luminance = 0x1909, Bgra = 0x80e1, UnsignedByte = 0x1401;
constexpr U SwapUnpack = 0xcf0, RowUnpack = 0xcf2, SkipRowsUnpack = 0xcf3, SkipUnpack = 0xcf4, AlignUnpack = 0xcf5;
constexpr U SwapPack = 0xd00, RowPack = 0xd02, SkipRowsPack = 0xd03, SkipPack = 0xd04, AlignPack = 0xd05;
constexpr U Source = 0x1000, Result = 0x8000;
// A pixel with other bits in every component, and what it is in 8 bits each,
// for a format of the order red, green, blue, alpha. The first component is
// in the highest bits.
struct Type { U type, format, bytes, pixel; unsigned char rgba[4]; };
static const Type types[] = {
    {0x8032, Rgb, 1, 0x4e /* 2 3 2 */, {73, 109, 170, 255}},
    {0x8033, Rgba, 2, 0x1c4a, {17, 204, 68, 170}},
    {0x8034, Rgba, 2, 0x1c4b /* 3 17 5 1 */, {25, 140, 41, 255}},
    {0x8034, Rgba, 2, 0x1c4a, {25, 140, 41, 0}},
    {0x8035, Rgba, 4, 0x12345678, {0x12, 0x34, 0x56, 0x78}},
    {0x8036, Rgba, 4, 0x4010c036 /* 256 268 13 2 */, {64, 67, 3, 170}},
};
struct Fixture
{
    Memory m;
    Backend backend;
    OpenGL::Context c{backend, 1, {}};
    Fixture() { c.Drawable(8, 8); }
    U Call(U slot, std::initializer_list<U> a = {})
    { std::array<U, 16> w{}; std::copy(a.begin(), a.end(), w.begin()); return c.Call(slot, w.data(), m); }
    void Put(U at, U pixel, U bytes, bool swap = false)
    {
        unsigned char b[4];
        for (U i = 0; i < bytes; ++i) b[i] = (unsigned char)(pixel >> 8 * (swap ? bytes - 1 - i : i));
        m.Write(at, b, bytes);
    }
    U Get(U at, U bytes, bool swap = false)
    {
        U pixel = 0;
        for (U i = 0; i < bytes; ++i) pixel |= U(m.data[at + i]) << 8 * (swap ? bytes - 1 - i : i);
        return pixel;
    }
    // The texture as bytes red, green, blue, alpha.
    U Texel(U index)
    {
        m.Write(Result, std::vector<unsigned char>(256, 0xee).data(), 256);
        Call(S::GetTexImage, {Texture, 0, Rgba, UnsignedByte, Result});
        return Get(Result + index * 4, 4);
    }
};
static U Bytes(const unsigned char *b) { return b[0] | b[1] << 8 | b[2] << 16 | U(b[3]) << 24; }

static void textures(const Type &t, U internal)
{
    Fixture f;
    const U want = Bytes(t.rgba);
    // Three pixels in a row, so that the alignment of rows counts, and a row
    // of zeros after each.
    for (U alignment : {1u, 2u, 4u, 8u})
    {
        const U row = (3 * t.bytes + alignment - 1) / alignment * alignment;
        std::fill(f.m.data.begin(), f.m.data.end(), 0);
        for (U y = 0; y < 3; ++y) f.Put(Source + y * row + y * t.bytes, t.pixel, t.bytes);
        f.Call(S::PixelStorei, {AlignUnpack, alignment});
        f.Call(S::TexImage2D, {Texture, 0, internal, 3, 3, 0, t.format, t.type, Source});
        for (U y = 0; y < 3; ++y) check(f.Texel(y * 4) == want, "a texture with aligned rows", t.type, f.Texel(y * 4), want);
        check((f.Texel(1) & 0xffffff) == 0, "the pixel beside it", t.type, f.Texel(1), 0);
    }
    // A part of a larger image, with the bytes of each pixel swapped.
    std::fill(f.m.data.begin(), f.m.data.end(), 0);
    f.Put(Source + (2 * 5 + 3) * t.bytes, t.pixel, t.bytes, true);
    f.Call(S::PixelStorei, {AlignUnpack, 1});
    f.Call(S::PixelStorei, {RowUnpack, 5});
    f.Call(S::PixelStorei, {SkipRowsUnpack, 2});
    f.Call(S::PixelStorei, {SkipUnpack, 3});
    f.Call(S::PixelStorei, {SwapUnpack, 1});
    f.Call(S::TexImage2D, {Texture, 0, internal, 1, 1, 0, t.format, t.type, Source});
    check(f.Texel(0) == want, "a part with swapped bytes", t.type, f.Texel(0), want);
    // The same through a display list, played with the usual state.
    f.Call(S::NewList, {7, 0x1300});
    f.Call(S::TexImage2D, {Texture, 0, internal, 1, 1, 0, t.format, t.type, Source});
    f.Call(S::EndList);
    std::fill(f.m.data.begin() + Source, f.m.data.begin() + Source + 256, 0);
    for (U name : {RowUnpack, SkipRowsUnpack, SkipUnpack, SwapUnpack}) f.Call(S::PixelStorei, {name, 0});
    f.Call(S::TexImage2D, {Texture, 0, internal, 1, 1, 0, t.format, t.type, Source});
    check(f.Texel(0) != want, "the texture before the list", t.type);
    f.Call(S::CallList, {7});
    check(f.Texel(0) == want, "a texture from a display list", t.type, f.Texel(0), want);
    // A list made with the usual state, played with swapped bytes.
    f.Put(Source, t.pixel, t.bytes);
    f.Call(S::NewList, {8, 0x1300});
    f.Call(S::TexImage2D, {Texture, 0, internal, 1, 1, 0, t.format, t.type, Source});
    f.Call(S::EndList);
    f.Call(S::PixelStorei, {SwapUnpack, 1});
    f.Call(S::CallList, {8});
    f.Call(S::PixelStorei, {SwapUnpack, 0});
    check(f.Texel(0) == want, "a list played with swapped bytes", t.type, f.Texel(0), want);
    check(!f.Call(S::GetError), "no error", t.type);
}

static void parts(const Type &t)
{
    Fixture f;
    const U want = Bytes(t.rgba), internal = t.format == Rgb ? Rgb : Rgba;
    f.Call(S::TexImage2D, {Texture, 0, internal, 4, 4, 0, Rgba, UnsignedByte, Source});
    // Two rows of three pixels at 1,0; the usual alignment of 4.
    const U row = (3 * t.bytes + 3) / 4 * 4;
    f.Put(Source + 2 * t.bytes, t.pixel, t.bytes);
    f.Put(Source + row, t.pixel, t.bytes);
    for (bool list : {false, true})
    {
        if (list)
        {
            f.Call(S::NewList, {9, 0x1300});
            f.Call(S::TexSubImage2D, {Texture, 0, 1, 2, 3, 2, t.format, t.type, Source});
            f.Call(S::EndList);
            f.Call(S::CallList, {9});
        }
        else f.Call(S::TexSubImage2D, {Texture, 0, 1, 0, 3, 2, t.format, t.type, Source});
        const U first = list ? 8 : 0;
        check(f.Texel(first + 3) == want, list ? "a part from a display list, row 0" : "a part of a texture, row 0", t.type, f.Texel(first + 3), want);
        check(f.Texel(first + 5) == want, list ? "a part from a display list, row 1" : "a part of a texture, row 1", t.type, f.Texel(first + 5), want);
    }
    check(!f.Call(S::GetError), "no error", t.type);
}

static void screen(const Type &t)
{
    Fixture f;
    f.Call(S::PixelStorei, {AlignPack, 4});
    for (bool swap : {false, true})
    {
        std::fill(f.m.data.begin(), f.m.data.end(), 0);
        f.Put(Source, t.pixel, t.bytes, swap);
        f.Call(S::PixelStorei, {SwapUnpack, swap});
        f.Call(S::PixelStorei, {SwapPack, swap});
        f.Call(S::DrawPixels, {1, 1, t.format, t.type, Source});
        f.Call(S::ReadPixels, {0, 0, 1, 1, Rgb, UnsignedByte, Result});
        check(f.Get(Result, 3) == (Bytes(t.rgba) & 0xffffff), "glDrawPixels", t.type, f.Get(Result, 3), Bytes(t.rgba) & 0xffffff);
        // Back in the same type, into a part of a larger image. The screen has
        // no alpha: it reads as 1. Its 8 bits do not hold the 10 of one type.
        f.Call(S::PixelStorei, {RowPack, 5});
        f.Call(S::PixelStorei, {SkipRowsPack, 2});
        f.Call(S::PixelStorei, {SkipPack, 3});
        std::fill(f.m.data.begin() + Result, f.m.data.begin() + Result + 256, 0xee);
        f.Call(S::ReadPixels, {0, 0, 1, 1, t.format, t.type, Result});
        const U at = Result + (5 * t.bytes + 3) / 4 * 4 * 2 + 3 * t.bytes, got = f.Get(at, t.bytes, swap);
        const U alpha = t.type == 0x8033 ? 0xf : t.type == 0x8034 ? 1 : t.type == 0x8035 ? 0xff : t.type == 0x8036 ? 3 : 0;
        const U want = t.type == 0x8036 ? 0x4050d033 /* 257 269 12 3 */ : t.pixel | alpha;
        check(got == want, "glReadPixels", t.type, got, want);
        check(f.m.data[at - 1] == 0xee && f.m.data[at + t.bytes] == 0xee, "the bytes beside it", t.type);
        for (U name : {RowPack, SkipRowsPack, SkipPack}) f.Call(S::PixelStorei, {name, 0});
        // And a texture, with its alpha.
        f.Call(S::TexImage2D, {Texture, 0, t.format, 1, 1, 0, t.format, t.type, Source});
        f.Call(S::GetTexImage, {Texture, 0, t.format, t.type, Result});
        const U texture = f.Get(Result, t.bytes, swap), kept = t.type == 0x8036 ? 0x4050d032 : t.pixel;
        check(texture == kept, "glGetTexImage", t.type, texture, kept);
    }
    check(!f.Call(S::GetError), "no error", t.type);
}

static void orders()
{
    // GL_BGRA: blue comes first.
    Fixture f;
    f.Put(Source, 0x1c4a, 2);
    f.Call(S::TexImage2D, {Texture, 0, Rgba, 1, 1, 0, Bgra, 0x8033, Source});
    check(f.Texel(0) == 0xaa11cc44, "a texture of BGRA", 0x8033, f.Texel(0), 0xaa11cc44);
    f.Call(S::GetTexImage, {Texture, 0, Bgra, 0x8033, Result});
    check(f.Get(Result, 2) == 0x1c4a, "glGetTexImage of BGRA", 0x8033, f.Get(Result, 2), 0x1c4a);
}

static void errors()
{
    // A type with another number of components than the format has.
    Fixture f;
    f.Put(Source, 0x1c4b1c4b, 4);
    f.Call(S::TexImage2D, {Texture, 0, Rgba, 1, 1, 0, Rgba, 0x8033, Source});
    const U before = f.Texel(0);
    const U wrong[][2] = {{Rgba, 0x8032}, {Rgb, 0x8033}, {Luminance, 0x8034}, {Rgb, 0x8035}, {Rgb, 0x8036}};
    for (const auto &w : wrong)
    {
        auto fails = [&](const char *what, U slot, std::initializer_list<U> a) {
            f.Call(slot, a);
            const U error = f.Call(S::GetError);
            check(error == 0x502, what, w[1], error, 0x502);
        };
        std::fill(f.m.data.begin() + Result, f.m.data.begin() + Result + 256, 0xee);
        fails("the error of glTexImage2D", S::TexImage2D, {Texture, 0, Rgba, 1, 1, 0, w[0], w[1], Source});
        fails("the error of glTexSubImage2D", S::TexSubImage2D, {Texture, 0, 0, 0, 1, 1, w[0], w[1], Source});
        fails("the error of glDrawPixels", S::DrawPixels, {1, 1, w[0], w[1], Source});
        fails("the error of glReadPixels", S::ReadPixels, {0, 0, 1, 1, w[0], w[1], Result});
        fails("the error of glGetTexImage", S::GetTexImage, {Texture, 0, w[0], w[1], Result});
        check(f.m.data[Result] == 0xee, "nothing written", w[1]);
        f.Call(S::NewList, {3, 0x1300});
        f.Call(S::TexImage2D, {Texture, 0, Rgba, 1, 1, 0, w[0], w[1], Source});
        f.Call(S::EndList);
        check(!f.Call(S::GetError), "no error while the list is made", w[1]);
        fails("the error of a display list", S::CallList, {3});
        check(f.Texel(0) == before, "the texture stays", w[1], f.Texel(0), before);
    }
}

int main()
{
    for (const auto &t : types)
    {
        // The sized formats that go with the types too: GL_RGBA4, GL_RGB5_A1.
        textures(t, t.format == Rgb ? Rgb : t.type == 0x8033 ? 0x8056 : t.type == 0x8034 ? 0x8057 : Rgba);
        parts(t);
        screen(t);
    }
    orders();
    errors();
    std::printf("OPENGL PACKED PIXELS %s: %u checks passed, %u failed\n", failed ? "FAIL" : "PASS", passed, failed);
    return failed ? 1 : 0;
}
