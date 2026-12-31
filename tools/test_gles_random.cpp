// SPDX-License-Identifier: GPL-2.0-or-later
// The OpenGL ES 2.0 renderer against the Vulkan one: both get the same random
// draws, and their pictures and depth buffers have to agree but for rounding
// and for the pixels an edge runs through. `test [first case [count [percent]]]`; with
// one case alone it says what the difference needs, and leaves the pictures in the
// folder NEO98_GLES_RANDOM_OUT.
// For a board without Vulkan, NEO98_GLES_RANDOM_SAVE=FILE on a PC writes the pictures
// of Vulkan, and NEO98_GLES_RANDOM_LOAD=FILE on the board compares with them.
#include "../src/gpu_backend.h"
#include "gles_program.h"
#include "host_gles.h"
#include "test_gles_programs.h"
#ifndef NEO98_WITHOUT_VULKAN
#include "host_vulkan.h"
#endif
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <string>
#include <vector>
namespace
{
constexpr int Size = 64;
struct Random
{
    std::mt19937 engine;
    explicit Random(unsigned seed) : engine(seed) {}
    unsigned Below(unsigned n) { return unsigned(engine() % n); }
    bool OneIn(unsigned n) { return !Below(n); }
    float Between(float a, float b) { return a + (b - a) * float(engine() % 65536) / 65535; }
    unsigned Color() { return engine(); }
    template <class T, size_t N> T Of(const T (&list)[N]) { return list[Below(N)]; }
};
unsigned Bits(float f) { unsigned v; memcpy(&v, &f, 4); return v; }

struct Format { unsigned bits, r, g, b, a, fourcc; bool indexed, bump; const char *name; };
const Format texture_formats[] = {
    {16, 0xf800, 0x7e0, 0x1f, 0, 0, false, false, "565"}, {16, 0x7c00, 0x3e0, 0x1f, 0, 0, false, false, "555"},
    {16, 0x7c00, 0x3e0, 0x1f, 0x8000, 0, false, false, "1555"}, {16, 0xf00, 0xf0, 0xf, 0xf000, 0, false, false, "4444"},
    {32, 0xff0000, 0xff00, 0xff, 0, 0, false, false, "x888"}, {32, 0xff0000, 0xff00, 0xff, 0xff000000, 0, false, false, "8888"},
    {8, 0, 0, 0, 0, 0, true, false, "p8"}, {8, 0xff, 0xff, 0xff, 0, 0, false, false, "l8"},
    {16, 0xff, 0xff, 0xff, 0xff00, 0, false, false, "a8l8"}, {0, 0, 0, 0, 0, 0x31545844, false, false, "dxt1"},
    {0, 0, 0, 0, 0, 0x33545844, false, false, "dxt3"}, {0, 0, 0, 0, 0, 0x35545844, false, false, "dxt5"},
    {16, 0xff, 0xff00, 0, 0, 0, false, true, "v8u8"}};
struct Image
{
    std::vector<std::vector<unsigned char>> levels;
    std::vector<unsigned> palette;
    Gpu::Surface surface;
};
struct Picture   // a texture with everything it points at
{
    std::vector<Image> faces;
    std::vector<Gpu::Surface> surfaces;
    Gpu::Surface surface;
    std::string name;
};
void Fill(Image &image, const Format &f, int size, unsigned levels, Random &random)
{
    Gpu::Surface &s = image.surface;
    s.width = s.height = size;
    s.bit_count = f.bits; s.fourcc = f.fourcc;
    s.r_mask = f.r; s.g_mask = f.g; s.b_mask = f.b; s.a_mask = f.a;
    s.indexed = f.indexed; s.bump = f.bump;
    if (f.indexed)
    {
        for (unsigned i = 0; i < 256; ++i) image.palette.push_back(random.Color());
        s.palette = image.palette.data();
        s.palette_alpha = random.OneIn(2);
    }
    image.levels.resize(levels);
    s.level_count = levels - 1;
    for (unsigned level = 0; level < levels; ++level)
    {
        const int w = std::max(size >> level, 1);
        const int block = f.fourcc ? f.fourcc == 0x31545844 ? 8 : 16 : int(f.bits / 8);
        const int columns = f.fourcc ? (w + 3) / 4 : w, rows = columns, pitch = columns * block + (f.fourcc ? 0 : 4);
        auto &bytes = image.levels[level];
        bytes.assign(size_t(pitch) * rows, 0);
        // Four large fields, so few samples lie on a border.
        unsigned char values[4][16];
        for (auto &v : values)
        {
            for (auto &b : v) b = (unsigned char)random.Below(256);
            // Compressed: all pixels of a block alike.
            if (f.fourcc) memset(v + block - 4, int(random.Below(4) * 0x55), 4);
            if (f.fourcc == 0x33545844) memset(v, v[0] & 15 | v[0] << 4, 8);
            if (f.fourcc == 0x35545844) v[1] = v[0], memset(v + 2, 0, 6);
        }
        for (int y = 0; y < rows; ++y)
            for (int x = 0; x < columns; ++x)
                memcpy(bytes.data() + y * pitch + x * block, values[(y * 2 >= rows) * 2 + (x * 2 >= columns)], size_t(block));
        if (!level) { s.bits = bytes.data(); s.pitch = pitch; }
        else s.levels[level - 1] = {bytes.data(), w, w, pitch, 0};
    }
}
Picture MakeTexture(Random &random, unsigned handle, bool bump)
{
    Picture p;
    const Format &f = bump ? texture_formats[12] : texture_formats[random.Below(12)];
    const int size = 4 << random.Below(4);
    unsigned levels = 1;
    if (random.OneIn(3))
        while ((size >> levels) > 0) ++levels;
    if (levels > 2 && random.OneIn(3)) --levels;
    const bool cube = !bump && random.OneIn(6);
    p.faces.resize(cube ? 6 : 1);
    for (auto &face : p.faces)
    {
        Fill(face, f, size, levels, random);
        face.surface.owner = 1; face.surface.handle = handle; face.surface.generation = 1;
    }
    if (!bump && !f.fourcc && !cube && random.OneIn(4))
    {
        unsigned key = 0;
        memcpy(&key, p.faces[0].surface.bits, f.bits / 8);
        p.faces[0].surface.color_key = true;
        p.faces[0].surface.key_low = p.faces[0].surface.key_high = key;
    }
    for (auto &face : p.faces) p.surfaces.push_back(face.surface);
    p.surface = p.surfaces[0];
    if (cube) p.surface.faces = p.surfaces.data();
    p.name = std::string(f.name) + (cube ? " cube" : "") + " " + std::to_string(size) + "/" + std::to_string(levels) + (p.surface.color_key ? " keyed" : "");
    return p;
}

struct Case
{
    struct One
    {
        Gpu::Draw draw;
        Gpu::State state;
        std::vector<unsigned char> vertices;
        std::vector<unsigned short> indices;
        int texture[8] = {-1, -1, -1, -1, -1, -1, -1, -1};
        std::vector<unsigned> vertex_program, pixel_program;
        std::vector<float> inputs;   // of the vertex program
        bool glide = false;
        std::vector<Gpu::GlideVertex> glide_vertices;
        Gpu::GlideState glide_state;
    };
    Gpu::Surface color, depth;
    bool with_depth = false, cleared = false;
    unsigned clear_color = 0;
    float clear_depth = 1;
    std::vector<unsigned char> color_bytes, depth_bytes;
    std::vector<Picture> textures;
    std::vector<One> draws;
    std::string text;
};
void Say(Case &c, const char *format, ...)
{
    char line[400];
    va_list list;
    va_start(list, format);
    vsnprintf(line, sizeof line, format, list);
    va_end(list);
    c.text += line;
}
void RandomState(Case &c, Case::One &o, Random &random)
{
    Gpu::State &s = o.state;
    unsigned *r = s.render;
    s.viewport_width = s.viewport_height = Size;
    if (random.OneIn(5)) { s.viewport_x = 5; s.viewport_y = 9; s.viewport_width = 50; s.viewport_height = 44; }
    if (random.OneIn(6)) { r[174] = 1; s.scissor[0] = 10; s.scissor[1] = 3; s.scissor[2] = 48; s.scissor[3] = 60; }
    r[9] = random.OneIn(5) ? 1 : 2;
    r[22] = random.OneIn(4) ? 2 + random.Below(2) : 1;
    if (random.OneIn(3)) { r[15] = 1; r[24] = random.Below(256); r[25] = 1 + random.Below(8); Say(c, " alpha%u", r[25]); }
    if (random.OneIn(3))
    {
        r[27] = 1; r[19] = 1 + random.Below(13); r[20] = 1 + random.Below(10);
        r[171] = random.OneIn(4) ? 1 + random.Below(5) : 1;
        if (random.OneIn(4)) { r[206] = 1; r[207] = 1 + random.Below(10); r[208] = 1 + random.Below(10); r[209] = 1; }
        Say(c, " blend%u,%u,%u", r[19], r[20], r[171]);
    }
    if (random.OneIn(6)) r[168] = random.Below(16);
    if (random.OneIn(3))
    {
        r[28] = 1; r[34] = random.Color(); r[35] = random.Below(4);
        r[36] = Bits(.1f); r[37] = Bits(.9f); r[38] = Bits(random.Between(.2f, 1.5f));
        Say(c, " fog%u", r[35]);
    }
    if (random.OneIn(4)) { r[29] = 1; Say(c, " specular"); }
    r[60] = random.Color();
    r[41] = random.OneIn(2);
    if (c.with_depth)
    {
        r[7] = random.OneIn(5) ? 2 : random.Below(2);
        r[14] = random.Below(2);
        r[23] = 1 + random.Below(8);
        if (r[7] == 2) { s.w_near = .5f; s.w_far = 3; }
        if (c.depth.stencil_bits && random.OneIn(2))
        {
            r[52] = 1; r[53] = 1 + random.Below(8); r[54] = 1 + random.Below(8); r[55] = 1 + random.Below(8);
            r[56] = 1 + random.Below(8); r[57] = random.Below(256); r[58] = random.Below(256); r[59] = random.Below(256);
        }
        Say(c, " z%u,%u,%u s%u", r[7], r[14], r[23], r[52]);
    }
}
void RandomStages(Case &c, Case::One &o, Random &random, unsigned sets)
{
    const unsigned stages = random.Below(4);
    for (unsigned i = 0; i < 8; ++i)
    {
        o.state.stage[i][1] = o.state.stage[i][4] = 1;
        o.state.stage[i][11] = i;
        o.state.stage[i][13] = o.state.stage[i][14] = 1;
        o.state.stage[i][16] = o.state.stage[i][17] = o.state.stage[i][18] = 1;
    }
    bool bump = false;
    for (unsigned i = 0; i < stages; ++i)
    {
        unsigned *s = o.state.stage[i];
        static const unsigned ops[] = {2, 3, 4, 4, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 18, 19, 20, 21, 24};
        auto argument = [&] { return random.Below(5) | (random.OneIn(6) ? 16 : 0) | (random.OneIn(6) ? 32 : 0); };
        bump = !bump && i + 1 < stages && random.OneIn(5);
        s[1] = bump ? 22 + random.Below(2) : random.Of(ops);
        s[2] = argument(); s[3] = argument();
        s[4] = random.OneIn(4) ? 1 : random.Of(ops);
        s[5] = argument(); s[6] = argument();
        for (unsigned k = 7; k < 11; ++k) s[k] = Bits(random.Between(-.3f, .3f));
        s[22] = Bits(random.Between(0, 1)); s[23] = Bits(random.Between(0, .5f));
        s[11] = random.Below(std::max(sets, 1u));
        s[13] = 1 + random.Below(4); s[14] = 1 + random.Below(4);
        s[16] = 1 + random.Below(2); s[17] = 1 + random.Below(2); s[18] = 1 + random.Below(3);
        if (random.OneIn(4)) s[19] = Bits(random.Between(-2, 2));
        if (random.OneIn(5)) s[24] = 0x100 | (3 + random.Below(2));
        if (random.OneIn(6))
        {
            s[24] |= 2 + random.Below(3);
            for (unsigned k = 0; k < 16; ++k) o.state.texture[i][k] = (k % 5 == 0 ? 1.0f : 0.0f) + random.Between(-.3f, .3f);
        }
        else for (unsigned k = 0; k < 16; ++k) o.state.texture[i][k] = k % 5 == 0 ? 1.0f : 0.0f;
        Say(c, " [%u: %u(%u,%u) %u(%u,%u)", i, s[1], s[2], s[3], s[4], s[5], s[6]);
        if (bump || !random.OneIn(6))
        {
            o.texture[i] = int(c.textures.size());
            c.textures.push_back(MakeTexture(random, 100 + unsigned(c.textures.size()), bump));
            // Whether a filter reaches over the edge of a cube's face is up
            // to the API.
            if (c.textures.back().surface.faces) s[16] = s[17] = 1;
            Say(c, " %s f%u%u%u a%u%u set%u tt%x", c.textures.back().name.c_str(), s[16], s[17], s[18], s[13], s[14], s[11], s[24]);
        }
        Say(c, "]");
    }
}
void RandomGlide(Case &c, Case::One &o, Random &random)
{
    o.glide = true;
    auto &g = o.glide_state;
    static const unsigned functions[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 0x10};
    auto factor = [&] { static const unsigned list[] = {0, 1, 2, 3, 8, 8, 9, 10, 11}; return random.Of(list); };
    g.color_function = random.Of(functions); g.color_factor = random.OneIn(3) ? 4 + random.Below(2) * 8 : factor();
    g.color_local = random.Below(3); g.color_other = random.Below(3);
    g.alpha_function = random.Of(functions); g.alpha_factor = random.OneIn(3) ? 4 : factor();
    g.alpha_local = random.Below(3); g.alpha_other = random.Below(3);
    g.color_invert = random.OneIn(5); g.alpha_invert = random.OneIn(5);
    for (unsigned i = 0; i < 2; ++i)
    {
        auto &t = g.tmu[i];
        t.rgb_function = random.Of(functions); t.rgb_factor = factor();
        t.alpha_function = random.Of(functions); t.alpha_factor = factor();
        t.rgb_invert = random.OneIn(6); t.alpha_invert = random.OneIn(6);
        if (random.OneIn(3)) continue;
        Picture p = MakeTexture(random, 100 + unsigned(c.textures.size()), false);
        while (p.surface.faces || p.surface.color_key) p = MakeTexture(random, 100 + unsigned(c.textures.size()), false);
        o.texture[i] = int(c.textures.size());
        t.textured = true;
        t.width = t.height = p.surface.width;
        t.clamp_s = random.OneIn(2); t.clamp_t = random.OneIn(2);
        t.min_bilinear = random.OneIn(2); t.mag_bilinear = random.OneIn(2);
        t.mipmap = random.Below(3);
        t.lod_bias = random.Between(-1, 1);
        // Not the fraction of the LOD (5): each GPU has its own idea of it.
        if (random.OneIn(3)) t.rgb_factor = 4;
        t.detail_bias = int(random.Below(64)); t.detail_scale = random.Below(8); t.detail_max = random.Between(0, 1);
        Say(c, " {%u: %x,%u %x,%u %s mip%u b%u%u}", i, t.rgb_function, t.rgb_factor, t.alpha_function, t.alpha_factor, p.name.c_str(), t.mipmap, t.min_bilinear, t.mag_bilinear);
        c.textures.push_back(std::move(p));
    }
    g.constant_color = random.Color(); g.constant_split = random.OneIn(2); g.constant_other = random.Color();
    if (random.OneIn(3)) { g.alpha_test = random.Below(8); g.alpha_reference = random.Below(256); }
    // The lowest bit of an alpha that is interpolated or filtered is rounding.
    g.alpha_bit_test = random.OneIn(10) && g.alpha_other;
    if (g.alpha_bit_test)
        for (auto &t : g.tmu) t.min_bilinear = t.mag_bilinear = false;
    if (random.OneIn(2)) { g.fog_mode = random.Below(5) | (random.OneIn(4) ? 0x100 : 0) | (random.OneIn(4) ? 0x200 : 0); g.fog_color = random.Color(); }
    for (unsigned i = 0; i < 64; ++i) g.fog_table[i] = (unsigned char)std::min(255u, i * 5);
    g.depth_mode = c.with_depth ? random.Below(3) : 0;
    g.depth_function = random.Below(8); g.depth_mask = random.OneIn(2); g.depth_bias = random.OneIn(3) ? int(random.Below(400)) - 200 : 0;
    if (random.OneIn(3)) { static const unsigned list[] = {0, 1, 2, 4, 5, 6}; g.rgb_source = random.Of(list); g.rgb_destination = random.Of(list); }
    g.clip[2] = g.clip[3] = Size;
    Say(c, " glide c%x,%u,%u,%u a%x,%u,%u,%u test%u fog%x z%u,%u blend%u,%u", g.color_function, g.color_factor, g.color_local, g.color_other,
        g.alpha_function, g.alpha_factor, g.alpha_local, g.alpha_other, g.alpha_test, g.fog_mode, g.depth_mode, g.depth_function, g.rgb_source, g.rgb_destination);
    const float corner[4][2] = {{3, 4}, {60, 6}, {5, 61}, {58, 57}};
    for (const unsigned i : {0u, 1u, 2u, 2u, 1u, 3u})
    {
        // Both triangles agree on their common corners.
        Random at(unsigned(c.draws.size()) * 16 + i + 7);
        Gpu::GlideVertex v;
        v.x = corner[i][0]; v.y = corner[i][1];
        v.oow = at.Between(.05f, .9f); v.ooz = at.Between(100, 65000);
        v.r = at.Between(0, 255); v.g = at.Between(0, 255); v.b = at.Between(0, 255); v.a = at.Between(0, 255);
        v.q0 = v.q1 = v.oow;
        v.s0 = at.Between(-100, 400) * v.oow; v.t0 = at.Between(-100, 400) * v.oow;
        v.s1 = at.Between(-100, 400) * v.oow; v.t1 = at.Between(-100, 400) * v.oow;
        o.glide_vertices.push_back(v);
    }
}
// Mesa's software Vulkan (seen with LLVM 20 and 21) makes the colours of a
// triangle black where the viewport cuts it. The GPU's Vulkan and OpenGL ES on
// either agree, so only its screen coordinates get the whole picture.
bool software_vulkan = false;
bool coarse_grid = false;   // the VideoCore IV
void RandomDraw(Case &c, Random &random, bool model)
{
    c.draws.emplace_back();
    auto &o = c.draws.back();
    if (!model && random.OneIn(4)) { RandomGlide(c, o, random); return; }
    const unsigned kind = model ? 2 : random.Below(3);   // screen, clip and model space
    const unsigned sets = random.Below(4);
    unsigned fvf = kind == 0 ? 0x4 : kind == 1 ? 0x4002 : 0x2;
    if (kind == 2 && !random.OneIn(3)) fvf |= 0x10;
    if (!random.OneIn(5)) fvf |= 0x40;
    if (random.OneIn(2)) fvf |= 0x80;
    fvf |= sets << 8;
    for (unsigned i = 0; i < sets; ++i) fvf |= (random.OneIn(2) ? 0 : 1 + random.Below(2)) << (16 + 2 * i);
    Say(c, "\n  fvf %x", fvf);
    RandomState(c, o, random);
    if (software_vulkan && kind == 0) { o.state.viewport_x = o.state.viewport_y = 0; o.state.viewport_width = o.state.viewport_height = Size; }
    RandomStages(c, o, random, sets);
    const auto f = Gpu::VertexLayout::Of(fvf);
    const unsigned stride = f.stride + 4 * random.Below(2);
    o.vertices.resize(size_t(stride) * 7);
    const float place[4][2] = {{-.9f, .85f}, {.92f, .8f}, {-.8f, -.9f}, {.87f, -.93f}};
    for (unsigned i = 0; i < 7; ++i)
    {
        unsigned char *v = o.vertices.data() + size_t(i) * stride;
        const float x = place[i & 3][0], y = place[i & 3][1], z = random.Between(.05f, .95f), w = random.OneIn(2) ? 1 : random.Between(.6f, 2.5f);
        const float screen[] = {(x + 1) * Size / 2, (1 - y) * Size / 2, z, 1 / w}, clip[] = {x * w, y * w, z * w, w}, model[] = {x, y, z};
        if (kind == 0) memcpy(v, screen, 16);
        else if (kind == 1) memcpy(v, clip, 16);
        else memcpy(v, model, 12);
        if (f.normal >= 0) { const float n[] = {random.Between(-.5f, .5f), random.Between(-.5f, .5f), -1}; memcpy(v + f.normal, n, 12); }
        for (const int at : {f.diffuse, f.specular})
            if (at >= 0) { const unsigned color = random.Color(); memcpy(v + at, &color, 4); }
        for (unsigned set = 0; set < sets; ++set)
        {
            const float t[] = {random.Between(-.4f, 1.6f), random.Between(-.4f, 1.6f), random.Between(.5f, 1.5f), random.OneIn(2) ? 1 : random.Between(.7f, 1.4f)};
            memcpy(v + f.texture[set], t, f.texture_size[set] * 4);
        }
    }
    auto &d = o.draw;
    d.fvf = fvf; d.stride = stride; d.vertex_count = 7; d.vertices = o.vertices.data();
    if (random.OneIn(2)) { d.primitive = Gpu::TriangleStrip; d.primitive_count = 2; d.first_vertex = random.OneIn(2) ? 0 : 1; }
    else if (random.OneIn(2)) { d.primitive = Gpu::TriangleFan; d.primitive_count = 1 + random.Below(2); }
    else
    {
        d.primitive = Gpu::TriangleList; d.primitive_count = 2;
        o.indices = {0, 1, 2, 2, 1, 3};
        d.indices = o.indices.data(); d.index_count = 6; d.base_vertex = random.OneIn(2) ? 0 : 3;
    }
    if (kind != 2) return;
    auto &s = o.state;
    const float turn = random.Between(-.4f, .4f);
    for (unsigned i = 0; i < 4; ++i) s.world[0][i * 5] = s.view[i * 5] = s.projection[i * 5] = 1;
    s.world[0][0] = std::cos(turn); s.world[0][1] = std::sin(turn); s.world[0][4] = -std::sin(turn); s.world[0][5] = std::cos(turn);
    if (random.OneIn(2)) { s.projection[11] = .5f; s.projection[15] = 1; }
    if (random.OneIn(3)) { s.render[136] = 1; s.render[152] = 1 + random.Below(3); s.clip_plane[0][0] = 1; s.clip_plane[0][3] = .5f; s.clip_plane[1][1] = 1; s.clip_plane[1][3] = .4f; }
    if (f.normal >= 0 && random.OneIn(2))
    {
        s.render[137] = s.render[143] = 1; s.render[139] = random.Color();
        for (unsigned i = 0; i < 4; ++i) { s.material.diffuse[i] = random.Between(0, 1); s.material.ambient[i] = random.Between(0, 1); s.material.specular[i] = random.Between(0, 1); }
        s.material.power = 6;
        s.lights[0].enabled = true; s.lights[0].type = 1 + random.Below(3); s.lights[0].direction[2] = 1; s.lights[0].position[2] = -2;
        s.lights[0].range = 100; s.lights[0].attenuation[0] = 1; s.lights[0].theta = 1; s.lights[0].phi = 2; s.lights[0].falloff = 1;
        for (unsigned i = 0; i < 4; ++i) s.lights[0].diffuse[i] = s.lights[0].specular[i] = random.Between(.3f, 1);
    }
}
// Programs in place of the vertex pipeline, of the texture stages or of both.
unsigned program_count = 0;
void RandomPrograms(Case &c, Case::One &o, Random &random)
{
    auto &s = o.state;
    unsigned which = 1 + random.Below(3);
    // Mesa's Vulkan on the CPU mixes up the texture coordinates of some vertex
    // programs; a GPU and OpenGL ES agree on them. tools/test_gles.py has some.
    if (software_vulkan) which = 1;
    ProgramMaker<Random> maker(random);
    unsigned cubes = 0;
    for (unsigned i = 0; i < 4; ++i)
        if (o.texture[i] >= 0 && c.textures[size_t(o.texture[i])].surface.faces) cubes |= 1u << i;
    if (which & 1)
    {
        // Every stage has a texture; a signed one among them moves the next.
        const unsigned bump = random.OneIn(2) ? random.Below(3) : 9;
        for (unsigned i = 0; i < 4; ++i)
        {
            unsigned *stage = s.stage[i];
            if (s.texture[i][15] == 0)
                for (unsigned k = 0; k < 16; ++k) s.texture[i][k] = k % 5 == 0 ? 1.0f : 0.0f;
            stage[1] = stage[4] = 2;
            for (unsigned k = 7; k < 11; ++k) stage[k] = Bits(random.Between(-.3f, .3f));
            stage[22] = Bits(random.Between(0, 1)); stage[23] = Bits(random.Between(0, .5f));
            if (o.texture[i] < 0 || i == bump || c.textures[size_t(o.texture[i])].surface.bump)
            {
                o.texture[i] = int(c.textures.size());
                c.textures.push_back(MakeTexture(random, 100 + unsigned(c.textures.size()), i == bump));
                stage[16] = stage[17] = 1 + random.Below(2);
                stage[18] = 1 + random.Below(3);
                stage[13] = 1 + random.Below(4); stage[14] = 1 + random.Below(4);
                if (random.OneIn(4)) stage[19] = Bits(random.Between(-2, 2));
                if (random.OneIn(5)) stage[24] = 0x100 | (3 + random.Below(2));
            }
            if (c.textures[size_t(o.texture[i])].surface.faces) { stage[16] = stage[17] = 1; cubes |= 1u << i; }
            Say(c, " t%u %s f%u%u%u a%u%u set%u tt%x", i, c.textures[size_t(o.texture[i])].name.c_str(), stage[16], stage[17], stage[18], stage[13], stage[14],
                stage[11], stage[24]);
        }
        static const unsigned versions[] = {0x101, 0x101, 0x103, 0x104, 0x104, 0x200};
        o.pixel_program = maker.Pixel(random.Of(versions), bump < 4 ? 1u << bump : 0, cubes, c.text);
        s.pixel_shader = {o.pixel_program.data(), unsigned(o.pixel_program.size()), ++program_count};
        for (auto &v : s.ps_constants)
            for (float &f : v) f = random.Between(-1, 1);
    }
    if (which & 2)
    {
        const unsigned inputs = 5 + random.Below(3);
        o.vertex_program = maker.Vertex(random.OneIn(3), inputs, cubes ? 15 : 0, c.text);
        s.vertex_shader = {o.vertex_program.data(), unsigned(o.vertex_program.size()), ++program_count};
        for (unsigned i = 0; i < 4; ++i)
            for (unsigned k = 0; k < 4; ++k) s.vs_constants[i][k] = (i == k ? 1.0f : 0.0f) + (i < 2 && k < 2 ? random.Between(-.1f, .1f) : 0);
        for (unsigned i = 10; i < 20; ++i)
            for (float &f : s.vs_constants[i]) f = random.Between(.1f, 1);
        for (unsigned k = 0; k < 4; ++k) s.vs_constants[20][k] = float(k);
        const int loop[] = {3, 11, 1, 0};
        memcpy(s.vs_integers[0], loop, sizeof loop);
        s.vs_booleans[0] = random.OneIn(2); s.vs_booleans[1] = random.OneIn(2);
        s.render[9] = 2;   // OpenGL ES cannot shade its results flat
        const float place[4][2] = {{-.9f, .85f}, {.92f, .8f}, {-.8f, -.9f}, {.87f, -.93f}};
        for (unsigned i = 0; i < 7; ++i)
        {
            const float w = random.OneIn(2) ? 1 : random.Between(.6f, 2.5f);
            for (const float f : {place[i & 3][0] * w, place[i & 3][1] * w, random.Between(.05f, .95f) * w, w}) o.inputs.push_back(f);
            for (unsigned k = 0; k < 8; ++k) o.inputs.push_back(random.Between(0, 1));
            for (unsigned set = 3; set < inputs; ++set)
                for (const float f : {random.Between(-.4f, 1.6f), random.Between(-.4f, 1.6f), random.Between(.5f, 1.5f), random.OneIn(2) ? 1 : random.Between(.7f, 1.4f)})
                    o.inputs.push_back(f);
        }
        o.draw.vertices = reinterpret_cast<const unsigned char *>(o.inputs.data());
        o.draw.stride = inputs * 16;
        o.draw.fvf = 0;
        o.draw.shader_inputs = true;
    }
}
constexpr unsigned WithPrograms = 1000;   // the cases from this number on
constexpr unsigned InModelSpace = 2000;   // and from this one on without programs, but with everything the transform and lighting knows
// The fixed function pipeline of DirectX 7: lights, materials and their sources
// in the vertices, fog of the vertices, generated coordinates and planes.
void RandomPipeline(Case &c, Case::One &o, Random &random)
{
    auto &s = o.state;
    unsigned *r = s.render;
    const auto f = Gpu::VertexLayout::Of(o.draw.fvf);
    auto color = [&](float (&v)[4], float most) { for (float &x : v) x = random.Between(0, most); };
    // Turned, moved and scaled, one way more than the other.
    const float turn = random.Between(-.5f, .5f), wide = random.Between(.7f, 1.2f);
    float (&w)[16] = s.world[0], (&v)[16] = s.view, (&p)[16] = s.projection;
    memset(w, 0, sizeof w); memset(v, 0, sizeof v); memset(p, 0, sizeof p);
    w[0] = std::cos(turn) * wide; w[1] = std::sin(turn) * wide; w[4] = -std::sin(turn); w[5] = std::cos(turn); w[10] = random.Between(.5f, 1); w[15] = 1;
    w[12] = random.Between(-.2f, .2f); w[13] = random.Between(-.2f, .2f);
    const float tilt = random.Between(-.3f, .3f);
    v[0] = v[15] = 1; v[5] = v[10] = std::cos(tilt); v[6] = std::sin(tilt); v[9] = -std::sin(tilt); v[14] = 2;
    p[0] = p[5] = 1.8f;
    if (random.OneIn(4)) { p[0] = p[5] = .9f; p[10] = .25f; p[14] = -.1f; p[15] = 1; }   // without perspective
    else { p[10] = 1.25f; p[14] = -1.25f; p[11] = 1; }
    r[136] = random.OneIn(4);
    if (r[136])
    {
        r[152] = 1 + random.Below(63);
        for (auto &plane : s.clip_plane) { for (float &x : plane) x = random.Between(-.6f, .6f); plane[3] = random.Between(.2f, .9f); }
        Say(c, " planes%x", r[152]);
    }
    if (r[28] || random.OneIn(4))
    {
        // Steep, so the way the distance is measured shows.
        r[28] = 1; r[140] = r[35] ? 0 : random.Below(4); r[48] = random.OneIn(2);
        const float start = random.Between(1.7f, 2.2f);
        r[36] = Bits(start); r[37] = Bits(start + random.Between(.3f, 1)); r[38] = Bits(random.Between(.2f, .7f));
        Say(c, " vertexfog%u%s", r[140], r[48] ? " range" : "");
    }
    for (unsigned i = 0; i < 4; ++i)
        if (random.OneIn(3))
        {
            // The normal, the position or the reflection as coordinates.
            // Without a normal the first is no direction for a cube.
            s.stage[i][11] |= (1 + (f.normal < 0) + random.Below(3 - (f.normal < 0))) << 16;
            Say(c, " generated%u:%u", i, s.stage[i][11] >> 16);
        }
    r[143] = random.OneIn(3) ? 0 : 1;
    r[137] = !random.OneIn(4);
    if (!r[137]) return;
    if (random.OneIn(2))
    {
        // Nothing but the light, and all of it.
        s.stage[0][1] = 1;
        r[7] = r[15] = r[27] = r[28] = r[52] = 0;
        r[22] = 1; r[168] = 15; r[29] = 1;
        Say(c, " plain");
    }
    r[139] = random.Color() & 0x3f3f3f;
    r[142] = random.OneIn(2);
    r[141] = random.OneIn(2);
    for (unsigned i = 145; i <= 148; ++i) r[i] = random.Below(3);
    color(s.material.diffuse, 1); color(s.material.ambient, 1); color(s.material.specular, 1); color(s.material.emissive, .3f);
    s.material.power = random.OneIn(5) ? 0 : random.Between(1, 12);
    const unsigned lights = random.Below(5);
    Say(c, " lights cv%u:%u%u%u%u viewer%u normalize%u n%d", r[141], r[145], r[146], r[147], r[148], r[142], r[143], f.normal);
    for (unsigned i = 0; i < lights; ++i)
    {
        auto &l = s.lights[random.Below(Gpu::State::Lights)];
        l.enabled = true;
        l.type = 1 + random.Below(3);
        color(l.diffuse, 1); color(l.specular, 1); color(l.ambient, .2f);
        for (float &x : l.position) x = random.Between(-1, 1);
        l.position[2] = random.Between(-2, -.5f);
        for (float &x : l.direction) x = random.Between(-.5f, .5f);
        l.direction[2] = 1;
        l.range = random.OneIn(4) ? random.Between(1, 2) : 100;
        l.attenuation[0] = random.Between(.3f, 1); l.attenuation[1] = random.OneIn(2) ? random.Between(0, .5f) : 0; l.attenuation[2] = random.OneIn(2) ? random.Between(0, .3f) : 0;
        l.phi = random.Between(.8f, 2.4f); l.theta = l.phi * random.Between(.1f, 1); l.falloff = random.Between(0, 5);
        Say(c, " %u%s", l.type, l.range < 100 ? "r" : "");
    }
}
Case Make(unsigned seed)
{
    Random random(seed * 7919 + 13);
    Case c;
    static const Format targets[] = {{16, 0x7c00, 0x3e0, 0x1f, 0, 0, false, false, "555"}, {16, 0xf800, 0x7e0, 0x1f, 0, 0, false, false, "565"},
                                     {32, 0xff0000, 0xff00, 0xff, 0, 0, false, false, "x888"}, {32, 0xff0000, 0xff00, 0xff, 0xff000000, 0, false, false, "8888"},
                                     {24, 0xff0000, 0xff00, 0xff, 0, 0, false, false, "888"}};
    const Format &t = targets[random.Below(5)];
    c.color.width = c.color.height = Size;
    c.color.bit_count = t.bits; c.color.pitch = Size * int(t.bits / 8) + (random.OneIn(3) ? 8 : 0);
    c.color.r_mask = t.r; c.color.g_mask = t.g; c.color.b_mask = t.b; c.color.a_mask = t.a;
    c.color.handle = 1; c.color.owner = 1;
    c.color_bytes.resize(size_t(c.color.pitch) * Size);
    const unsigned stride = t.bits / 8;
    for (int y = 0; y < Size; ++y)
        for (int x = 0; x < Size; ++x)
        {
            unsigned v = (unsigned(y / 16) * 0x2f1e3d + unsigned(x / 16) * 0x513a27) & 0xffffff;
            if (!t.a && stride == 4) v &= 0xffffff;
            memcpy(c.color_bytes.data() + size_t(y) * c.color.pitch + size_t(x) * stride, &v, stride);
        }
    c.with_depth = random.OneIn(2);
    if (c.with_depth)
    {
        c.depth = c.color;
        const unsigned bits = random.OneIn(2) ? 16 : 24;
        c.depth.depth = true; c.depth.handle = 2;
        c.depth.bit_count = bits == 16 ? 16 : 32; c.depth.z_bits = bits; c.depth.stencil_bits = bits == 24 && random.OneIn(2) ? 8 : 0;
        c.depth.pitch = Size * int(c.depth.bit_count / 8);
        c.depth_bytes.resize(size_t(c.depth.pitch) * Size);
        for (int i = 0; i < Size * Size; ++i)
        {
            const float z = i % Size < 32 ? .3f : .8f;
            const unsigned v = bits == 16 ? unsigned(z * 65535) : unsigned(double(z) * 0xffffff) | (c.depth.stencil_bits ? unsigned(i / 512) * 0x21000000u : 0);
            memcpy(c.depth_bytes.data() + size_t(i) * (c.depth.bit_count / 8), &v, c.depth.bit_count / 8);
        }
    }
    c.cleared = random.OneIn(2);
    c.clear_color = random.Color();
    c.clear_depth = random.Between(.2f, 1);
    Say(c, "%s%s%s", t.name, c.with_depth ? c.depth.z_bits == 16 ? " z16" : c.depth.stencil_bits ? " z24s8" : " z24" : "", c.cleared ? " cleared" : "");
    const unsigned draws = 1 + random.Below(3);
    c.draws.reserve(draws);
    for (unsigned i = 0; i < draws; ++i)
    {
        RandomDraw(c, random, seed >= InModelSpace);
        if (seed >= InModelSpace) RandomPipeline(c, c.draws.back(), random);
        else if (seed >= WithPrograms && !c.draws.back().glide) RandomPrograms(c, c.draws.back(), random);
    }
    return c;
}
void Run(Gpu::Backend &gpu, Case &c, std::vector<unsigned char> &color, std::vector<unsigned char> &depth)
{
    color = c.color_bytes;
    depth = c.depth_bytes;
    Gpu::Surface target = c.color, z = c.depth;
    target.bits = color.data();
    z.bits = depth.data();
    if (!gpu.Begin(target, c.with_depth ? &z : nullptr)) { fprintf(stderr, "%s: no batch\n", gpu.Name()); exit(1); }
    if (c.cleared)
    {
        Gpu::State state;
        gpu.Clear(c.with_depth ? 7 : 1, c.clear_color, c.clear_depth, 3, nullptr, 0, state);
    }
    for (auto &o : c.draws)
    {
        for (unsigned i = 0; i < 8; ++i) gpu.SetTexture(i, o.texture[i] >= 0 ? &c.textures[size_t(o.texture[i])].surface : nullptr);
        if (o.glide) gpu.DrawGlide(Gpu::TriangleList, o.glide_vertices.data(), unsigned(o.glide_vertices.size()), o.glide_state);
        else gpu.Draw(o.draw, o.state);
    }
    gpu.End();
    gpu.Sync(target, false);
    if (c.with_depth) gpu.SyncDepth(z);
    gpu.Release(color.data(), color.size());
    gpu.Release(depth.data(), depth.size());
    for (auto &t : c.textures) gpu.Forget(1, t.surface.handle);
}
unsigned Channel(unsigned v, unsigned mask)
{
    if (!mask) return 0;
    const unsigned shift = unsigned(__builtin_ctz(mask)), most = mask >> shift;
    return ((v & mask) >> shift) * 255 / most;
}
void Save(const std::string &path, const Case &c, const std::vector<unsigned char> &bytes)
{
    FILE *f = fopen(path.c_str(), "wb");
    if (!f) return;
    fprintf(f, "P6 %d %d 255\n", Size, Size);
    for (int y = 0; y < Size; ++y)
        for (int x = 0; x < Size; ++x)
        {
            unsigned v = 0;
            memcpy(&v, bytes.data() + size_t(y) * c.color.pitch + size_t(x) * (c.color.bit_count / 8), c.color.bit_count / 8);
            for (const unsigned mask : {c.color.r_mask, c.color.g_mask, c.color.b_mask}) fputc(int(Channel(v, mask)), f);
        }
    fclose(f);
}
// The pictures of Vulkan in a file, one case after another.
FILE *kept = nullptr;
void Keep(unsigned seed, const std::vector<unsigned char> &color, const std::vector<unsigned char> &depth)
{
    const unsigned head[] = {seed, unsigned(color.size()), unsigned(depth.size())};
    if (fwrite(head, sizeof(head), 1, kept) != 1 || fwrite(color.data(), 1, color.size(), kept) != color.size() ||
        fwrite(depth.data(), 1, depth.size(), kept) != depth.size()) { perror("NEO98_GLES_RANDOM_SAVE"); exit(1); }
}
void Take(unsigned seed, std::vector<unsigned char> &color, std::vector<unsigned char> &depth)
{
    unsigned head[3];
    while (fread(head, sizeof(head), 1, kept) == 1)
    {
        if (head[0] != seed) { fseek(kept, long(head[1]) + long(head[2]), SEEK_CUR); continue; }
        if (head[1] != color.size() || head[2] != depth.size()) break;
        if (fread(color.data(), 1, color.size(), kept) == color.size() && fread(depth.data(), 1, depth.size(), kept) == depth.size()) return;
        break;
    }
    fprintf(stderr, "case %u is not in the file\n", seed);
    exit(1);
}
struct Difference
{
    unsigned pixels = 0, depths = 0;
    double Part() const { return std::max(pixels, depths) / double(Size * Size); }
};
// Rounding is multiplied by the stages; what an edge runs through belongs to
// either side.
Difference Compare(Gpu::Backend *vulkan, Gpu::Backend &gles, Case &c, const std::string &save = {}, unsigned seed = 0)
{
    std::vector<unsigned char> color[2] = {c.color_bytes, {}}, depth[2] = {c.depth_bytes, {}};
    if (vulkan) Run(*vulkan, c, color[0], depth[0]);
    else Take(seed, color[0], depth[0]);
    Run(gles, c, color[1], depth[1]);
    Difference d;
    const unsigned stride = c.color.bit_count / 8, bytes = c.depth.bit_count / 8;
    for (int y = 0; y < Size; ++y)
        for (int x = 0; x < Size; ++x)
        {
            unsigned a = 0, b = 0;
            memcpy(&a, color[0].data() + size_t(y) * c.color.pitch + size_t(x) * stride, stride);
            memcpy(&b, color[1].data() + size_t(y) * c.color.pitch + size_t(x) * stride, stride);
            int most = 0;
            for (const unsigned mask : {c.color.r_mask, c.color.g_mask, c.color.b_mask, c.color.a_mask})
                most = std::max(most, std::abs(int(Channel(a, mask)) - int(Channel(b, mask))));
            d.pixels += most > (stride == 2 ? 20 : 14);
            if (!c.with_depth) continue;
            a = b = 0;
            memcpy(&a, depth[0].data() + size_t(y) * c.depth.pitch + size_t(x) * bytes, bytes);
            memcpy(&b, depth[1].data() + size_t(y) * c.depth.pitch + size_t(x) * bytes, bytes);
            const unsigned mask = c.depth.z_bits == 16 ? 0xffff : 0xffffff;
            // OpenGL's pixels are looked at 1/128 off their centre, on a coarse grid 1/16.
            const int allowed = (c.depth.z_bits == 16 ? 40 : 0x2800) * (coarse_grid ? 8 : 1);
            d.depths += std::abs(int(a & mask) - int(b & mask)) > allowed || (c.depth.stencil_bits && a >> 24 != b >> 24);
        }
    if (!save.empty())
    {
        Save(save + "-vulkan.ppm", c, color[0]);
        Save(save + "-gles.ppm", c, color[1]);
        const size_t middle = size_t(Size / 2) * c.color.pitch + size_t(Size / 2) * stride;
        unsigned a = 0, b = 0;
        memcpy(&a, color[0].data() + middle, stride);
        memcpy(&b, color[1].data() + middle, stride);
        printf("  in the middle %08x and %08x\n", a, b);
    }
    return d;
}
// Takes away what the difference does not need and prints the rest.
void Reduce(Gpu::Backend &vulkan, Gpu::Backend &gles, Case &c)
{
    auto differs = [&] { return Compare(&vulkan, gles, c).Part() > .02; };
    for (size_t i = c.draws.size(); i-- > 0 && c.draws.size() > 1;)
    {
        // A draw's vertices are its own memory: moving it keeps them.
        Case::One kept = std::move(c.draws[i]);
        c.draws.erase(c.draws.begin() + long(i));
        if (!differs()) c.draws.insert(c.draws.begin() + long(i), std::move(kept));
    }
    if (c.cleared) { c.cleared = false; if (!differs()) c.cleared = true; }
    for (auto &o : c.draws)
    {
        for (int &t : o.texture)
            if (t >= 0) { const int old = t; t = -1; if (!differs()) t = old; }
        if (o.glide)
        {
            auto *words = reinterpret_cast<unsigned char *>(&o.glide_state);
            for (size_t i = 0; i < sizeof o.glide_state; ++i)
                if (words[i]) { const auto old = words[i]; words[i] = 0; if (!differs()) words[i] = old; }
            const auto &g = o.glide_state;
            printf("  glide c %x,%x,%u,%u i%u a %x,%x,%u,%u i%u", g.color_function, g.color_factor, g.color_local, g.color_other, g.color_invert,
                   g.alpha_function, g.alpha_factor, g.alpha_local, g.alpha_other, g.alpha_invert);
            printf(" test %u,%u,%u fog %x z %u,%u,%u,%d blend %u,%u const %08x,%u %08x\n", g.alpha_test, g.alpha_reference, g.alpha_bit_test, g.fog_mode,
                   g.depth_mode, g.depth_function, g.depth_mask, g.depth_bias, g.rgb_source, g.rgb_destination, g.constant_color, g.constant_split, g.constant_other);
            for (unsigned i = 0; i < 2; ++i)
            {
                const auto &t = g.tmu[i];
                if (t.textured) printf("   tmu%u %x,%x,%u %x,%x,%u mip%u b%u%u bias%g detail %d,%u,%g %s\n", i, t.rgb_function, t.rgb_factor, t.rgb_invert,
                                       t.alpha_function, t.alpha_factor, t.alpha_invert, t.mipmap, t.min_bilinear, t.mag_bilinear, t.lod_bias, t.detail_bias,
                                       t.detail_scale, t.detail_max, o.texture[i] >= 0 ? c.textures[size_t(o.texture[i])].name.c_str() : "no texture");
            }
            continue;
        }
        auto drop = [&](unsigned &v, unsigned neutral) {
            if (v == neutral) return;
            const unsigned old = v;
            v = neutral;
            if (!differs()) v = old;
        };
        for (unsigned i = 8; i-- > 0;)
        {
            if (o.state.stage[i][1] > 1) drop(o.state.stage[i][1], 1);
            for (unsigned k = 0; k < 33; ++k)
                if (k != 1) drop(o.state.stage[i][k], k == 4 || k == 13 || k == 14 || (k >= 16 && k <= 18) ? 1 : k == 11 ? i : 0);
        }
        for (unsigned &v : o.state.render) drop(v, 0);
        for (const bool pixel : {false, true})
        {
            // An instruction less, and so on; nop takes its place.
            auto &program = pixel ? o.pixel_program : o.vertex_program;
            if (program.empty()) continue;
            auto &shader = pixel ? o.state.pixel_shader : o.state.vertex_shader;
            const bool lengths = (program[0] >> 8 & 0xff) > 1;
            for (size_t at = 1, end; at + 1 < program.size(); at = end)
            {
                end = at + 1;
                if (lengths) end += program[at] >> 24 & 15;
                else if (program[at] == 81) end += 5;
                else while (end + 1 < program.size() && program[end] >> 31) ++end;
                const auto kept = program;
                std::fill(program.begin() + long(at), program.begin() + long(end), 0u);
                shader.key = ++program_count;
                if (!differs()) { program = kept; shader.tokens = program.data(); shader.key = ++program_count; }
            }
            HostGles::Shaders::Unit unit;
            std::string error;
            if (HostGles::Shaders::Translate(program.data(), unsigned(program.size()), pixel, unit, error)) printf("%s%s", unit.locals.c_str(), unit.body.c_str());
            const auto &values = pixel ? o.state.ps_constants : o.state.vs_constants;
            for (size_t i = 0; i < unit.constants.size(); ++i)
                printf("  constant %zu: %g %g %g %g\n", i, values[unit.constants[i]][0], values[unit.constants[i]][1], values[unit.constants[i]][2], values[unit.constants[i]][3]);
        }
        printf("  fvf %x primitive %u,%u render", o.draw.fvf, unsigned(o.draw.primitive), o.draw.primitive_count);
        for (unsigned i = 0; i < 256; ++i)
            if (o.state.render[i]) printf(" %u=%x", i, o.state.render[i]);
        printf("\n");
        for (unsigned i = 0; i < 8; ++i)
        {
            if (o.state.stage[i][1] <= 1) break;
            printf("   stage %u", i);
            for (unsigned k = 1; k < 33; ++k)
                if (o.state.stage[i][k]) printf(" %u=%x", k, o.state.stage[i][k]);
            printf(" %s\n", o.texture[i] >= 0 ? c.textures[size_t(o.texture[i])].name.c_str() : "no texture");
        }
    }
}
} // namespace
int main(int argc, char **argv)
{
    Gpu::Backend *vulkan = nullptr;
#ifndef NEO98_WITHOUT_VULKAN
    vulkan = HostVulkan::Install();
#endif
    const unsigned first = argc > 1 ? unsigned(atoi(argv[1])) : 0, count = argc > 2 ? unsigned(atoi(argv[2])) : argc > 1 ? 1 : 400;
    if (const char *path = getenv("NEO98_GLES_RANDOM_SAVE"))
    {
        if (!vulkan || strstr(vulkan->Name(), "llvmpipe")) { puts("SKIP: this needs a GPU with Vulkan"); return 77; }
        if (!(kept = fopen(path, "wb"))) { perror(path); return 1; }
        std::vector<unsigned char> color, depth;
        for (unsigned seed = first; seed < first + count; ++seed)
        {
            Case c = Make(seed);
            Run(*vulkan, c, color, depth);
            Keep(seed, color, depth);
        }
        if (fclose(kept)) { perror(path); return 1; }
        printf("%u pictures of %s\n", count, vulkan->Name());
        return 0;
    }
    if (const char *path = getenv("NEO98_GLES_RANDOM_LOAD"))
    {
        if (!(kept = fopen(path, "rb"))) { perror(path); return 1; }
        vulkan = nullptr;
    }
    Gpu::Backend *gles = HostGles::Install(true);
    if ((!vulkan && !kept) || !gles) { puts("SKIP: this needs both renderers"); return 77; }
    printf("%s\n%s\n", vulkan ? vulkan->Name() : "Vulkan, from a file", gles->Name());
    software_vulkan = vulkan && strstr(vulkan->Name(), "llvmpipe") != nullptr;
    coarse_grid = strstr(gles->Name(), "VC4") != nullptr;
    const double allowed = argc > 3 ? atof(argv[3]) / 100 : .03;
    const char *out = getenv("NEO98_GLES_RANDOM_OUT");
    unsigned bad = 0;
    for (unsigned seed = first; seed < first + count; ++seed)
    {
        Case c = Make(seed);
        const Difference d = Compare(vulkan, *gles, c, out && argc == 2 ? std::string(out) + "/" + std::to_string(seed) : std::string(), seed);
        if (d.Part() <= allowed) continue;
        ++bad;
        printf("case %u: %u pixels and %u depths differ: %s\n", seed, d.pixels, d.depths, c.text.c_str());
        if (argc != 2 || !vulkan) continue;
        puts(" the difference needs");
        Reduce(*vulkan, *gles, c);
        Compare(vulkan, *gles, c, out ? std::string(out) + "/" + std::to_string(seed) + "-reduced" : std::string());
    }
    printf("%s: %u of %u random pictures differ between Vulkan and OpenGL ES\n", bad ? "FAIL" : "PASS", bad, count);
    return bad ? 1 : 0;
}
