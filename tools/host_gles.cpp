// SPDX-License-Identifier: GPL-2.0-or-later
// The OpenGL ES 2.0 renderer (host_gles.h). It follows tools/host_vulkan.cpp
// in what a picture looks like and in when pictures move between the GPU and
// the guest's bytes, and differs where a small GPU beside a slow CPU wants it:
// - A shader holds one pipeline and nothing else (gles_shaders.h).
// - Vertices that are transformed already go to the GPU as the guest wrote
//   them, and consecutive draws with the same state become one.
// - Pictures and depth buffers wait with their upload until something is
//   drawn on them: a clear, or a buffer of one value, needs none.
// - A texture that was drawn is sampled where it lies.
#include "host_gles.h"
#include "../src/gpu_backend.h"
#include "../src/render_profile.h"
#include "gles_shaders.h"
#include "gles_shared_picture.h"
#include "host_surface_pixels.h"
#include "vulkan_fixed.h"
#include "vulkan_texture.h"
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2.h>
#include <GLES2/gl2ext.h>
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <gbm.h>
#include <memory>
#include <string>
#include <unistd.h>
#include <unordered_map>
#include <vector>
// Of OpenGL ES 3 and of extensions gl2ext.h may not name.
#ifndef GL_TEXTURE_MIN_LOD
#define GL_TEXTURE_MIN_LOD 0x813A
#endif
#ifndef GL_TEXTURE_MAX_LEVEL_APPLE
#define GL_TEXTURE_MAX_LEVEL_APPLE 0x813D
#endif
namespace HostGles
{
namespace
{
namespace Fixed = HostVulkan::Fixed;
namespace Decoder = HostVulkan::Texture;
using Shaders::Recipe;

// Direct3D puts pixel centres on whole numbers, and an edge that goes through
// one belongs to the pixel right of it or below it. OpenGL leaves that open,
// so the picture moves by a little less than half a pixel and no edge between
// whole numbers meets a centre. A GPU with a coarse grid for its corners (1/16
// of a pixel on the VideoCore IV) needs one step of that grid.
float PixelCentre(int subpixel_bits) { return subpixel_bits > 0 && subpixel_bits < 7 ? .5f - 1.0f / float(1 << subpixel_bits) : 63.0f / 128; }

// What a vertex attribute of a program is called.
enum Where : unsigned char { AtPosition, AtDiffuse, AtSpecular, AtPointSize, AtColor, AtNormal, AtSet, WhereEnd = AtSet + 16 };

// Everything a draw needs besides its vertices, zeroed as a whole and compared
// by its bytes: draws with the same Setup are one draw.
struct Setup
{
    Recipe recipe;
    struct Item { unsigned char where, floats /* 0: four bytes of colour */; unsigned short offset; } items[WhereEnd];
    unsigned item_count, stride;
    GLuint texture[8];
    unsigned cube;   // bit per stage
    int viewport[4], scissor[4];
    unsigned scissored;
    float z_min, z_max;
    unsigned depth_test, depth_write, depth_function;
    unsigned stencil_test, stencil_function, stencil_reference, stencil_read, stencil_write, stencil_fail, stencil_depth_fail, stencil_pass;
    unsigned cull;
    int depth_bias;
    unsigned blend, source, destination, source_alpha, destination_alpha, equation, equation_alpha, color_mask;
    float uniform[Shaders::UEnd][4];
};

struct Program
{
    GLuint name = 0;
    GLint uniform[Shaders::UEnd], attribute[WhereEnd];
    float value[Shaders::UEnd][4] = {};
    // The constants of the vertex and the pixel program, four floats each,
    // and where the first one of the pixel program is.
    std::vector<GLint> constant_at;
    std::vector<float> constants;
    size_t pixel_constants = 0;
};
// A Direct3D program the renderer was given, and what it was made for:
// `integers` and `booleans` are the constants its loops and conditions read.
struct Translated
{
    std::vector<unsigned> tokens;
    bool pixel = false, good = false;
    Shaders::Unit unit;
    struct Made { int integers[16][4] = {}; unsigned booleans = 0; unsigned number = 0; };
    std::vector<Made> made;
};

struct Sampler
{
    GLenum wrap_s = GL_REPEAT, wrap_t = GL_REPEAT, mag = GL_LINEAR, min = GL_NEAREST_MIPMAP_LINEAR;
    float anisotropy = 1, min_level = -1000;
    bool operator==(const Sampler &o) const
    {
        return wrap_s == o.wrap_s && wrap_t == o.wrap_t && mag == o.mag && min == o.min && anisotropy == o.anisotropy &&
               min_level == o.min_level;
    }
};

// A colour picture the GPU keeps for a surface.
struct Color
{
    Gpu::Surface surface;
    GLuint texture = 0;
    int width = 0, height = 0;
    bool bgra = false;     // blue in the lowest byte, as X8R8G8B8 has it
    bool loaded = false;   // the texture holds the picture; else the guest's bytes do
    bool dirty = false;    // newer than the guest's bytes
    int area[4] = {};      // where it is newer: left, top, right, bottom
    // Drawn with D3DRENDERSTATE_DITHERENABLE. It stays until the whole picture
    // is cleared or replaced: the same picture may be read more than once.
    bool dither = false;
    unsigned long long used = 0;
    unsigned long long serial = 0;   // a new one for every new picture
    Sampler sampler;
};
// Depth and stencil, 24 and 8 bits, of the size of the picture it is used
// with: Direct3D allows a larger surface, whose upper left part this is.
struct Depth
{
    Gpu::Surface surface;
    GLuint texture = 0;
    int width = 0, height = 0;
    bool loaded = false, dirty = false;
    bool filled = false;   // FillDepth was here: the driver raises the generation once more
    unsigned long long used = 0;
};
struct Texture
{
    Gpu::Surface surface;
    GLuint name = 0;
    bool current = false;
    int width = 0, height = 0;
    unsigned levels = 0;
    size_t bytes = 0;
    GLenum format = 0, type = 0;
    unsigned long long used = 0;
    int largest = 0;   // the size the memory of the GPU allows
    Sampler sampler;
};

class Gles final : public Gpu::Backend
{
    int node = -1;
    gbm_device *gbm = nullptr;
    EGLDisplay display = EGL_NO_DISPLAY;
    EGLContext context = EGL_NO_CONTEXT;
    char name[320] = {};
    bool failed = false, active = false;
    const bool debug = getenv("NEO98_GLES_DEBUG") != nullptr;
    struct
    {
        bool bgra = false, frag_depth = false, derivatives = false, s3tc = false, max_level = false, minmax = false;
        bool read_depth = false, anisotropy = false, es3 = false;
        int size = 2048, attributes = 8, varyings = 8, vertex_uniforms = 128;
        float points[2] = {1, 1}, max_anisotropy = 1;
    } has;
    // Draws in model space with at least so many vertices are the GPU's to
    // transform. Smaller ones cost it more than they cost the processor, which
    // can put several with different matrices into one.
    // NEO98_GLES_TRANSFORM_FROM: another number, 1 for a test.
    unsigned transform_from = 24;
    float pixel_centre = PixelCentre(0), grid = 0;   // grid: a step of it, for Shaders::Recipe::round_corners

    // The context belongs to the thread that draws. Another one that is
    // current there (a window system's) comes back after every call.
    class Use
    {
        EGLDisplay other = EGL_NO_DISPLAY;
        EGLContext saved = EGL_NO_CONTEXT;
        EGLSurface draw = EGL_NO_SURFACE, read = EGL_NO_SURFACE;

      public:
        explicit Use(Gles &g)
        {
            const EGLContext now = eglGetCurrentContext();
            if (now == g.context) return;
            if (now != EGL_NO_CONTEXT)
            {
                other = eglGetCurrentDisplay();
                saved = now;
                draw = eglGetCurrentSurface(EGL_DRAW);
                read = eglGetCurrentSurface(EGL_READ);
            }
            if (!eglMakeCurrent(g.display, EGL_NO_SURFACE, EGL_NO_SURFACE, g.context))
            {
                if (!g.failed) fprintf(stderr, "OpenGL ES: the context cannot be used here (0x%x)\n", eglGetError());
                g.failed = true;
            }
        }
        ~Use() { if (saved != EGL_NO_CONTEXT) eglMakeCurrent(other, draw, read, saved); }
        Use(const Use &) = delete;
        Use &operator=(const Use &) = delete;
    };

    static constexpr size_t MostColors = 4, MostDepths = 3;
    std::vector<std::unique_ptr<Color>> colors;
    std::vector<std::unique_ptr<Depth>> depths;
    Color *target = nullptr;
    Depth *depth = nullptr;
    unsigned long long clock = 0;
    struct Framebuffer { GLuint name, color, depth; };
    std::vector<Framebuffer> framebuffers;
    Gpu::Surface bound[8];
    bool textured[8] = {};
    unsigned fresh_texture = 0;   // stages set since the last triangle that read them

    struct TextureKey
    {
        unsigned owner, handle;
        const unsigned char *bits;
        bool operator==(const TextureKey &o) const { return owner == o.owner && handle == o.handle && bits == o.bits; }
    };
    struct TextureHash
    {
        size_t operator()(const TextureKey &k) const
        { return std::hash<const void *>{}(k.bits) ^ (size_t(k.owner) * size_t(0x9e3779b9u)) ^ k.handle; }
    };
    std::unordered_map<TextureKey, std::unique_ptr<Texture>, TextureHash> textures;
    size_t texture_bytes = 0, texture_budget = 0;
    std::unordered_map<std::string, std::unique_ptr<Program>> programs;
    struct { Recipe recipe; Program *program = nullptr; } recent[4];   // of `programs`, the last ones asked for
    unsigned oldest = 0;
    std::vector<std::unique_ptr<Translated>> translated;
    std::unordered_map<unsigned long long, Translated *> translated_by_key[2];
    std::vector<Shaders::Variant> variants = std::vector<Shaders::Variant>(1);   // by the numbers in a recipe; 0 is none
    std::vector<float> next_constants;           // of the draw being prepared, as Program::constants
    GLuint fog_texture = 0;
    unsigned char fog_table[64] = {};
    bool fog_ready = false;

    // What OpenGL was told last.
    struct
    {
        GLuint framebuffer = ~0u, program = 0, texture[8] = {}, cube[8] = {};
        unsigned unit = ~0u, arrays = 0;
        int viewport[4] = {-1, -1, -1, -1}, scissor[4] = {-1, -1, -1, -1};
        float z_min = -1, z_max = -1, bias = 0;
        unsigned caps[6] = {};   // 0 unknown, 1 off, 2 on
        unsigned depth_write = ~0u, depth_function = 0, color_mask = ~0u, stencil_write = ~0u, cull = 0;
        unsigned stencil[6] = {~0u, ~0u, ~0u, ~0u, ~0u, ~0u}, blend[6] = {~0u, ~0u, ~0u, ~0u, ~0u, ~0u};
    } gl;
    enum Cap : unsigned { Blending, Culling, DepthTest, StencilTest, ScissorTest, DepthBias };
    void Enable(Cap cap, bool on)
    {
        static const GLenum names[] = {GL_BLEND, GL_CULL_FACE, GL_DEPTH_TEST, GL_STENCIL_TEST, GL_SCISSOR_TEST, GL_POLYGON_OFFSET_FILL};
        const unsigned wanted = on ? 2 : 1;
        if (gl.caps[cap] == wanted) return;
        gl.caps[cap] = wanted;
        if (on) glEnable(names[cap]);
        else glDisable(names[cap]);
    }
    void Bind(GLuint framebuffer)
    {
        if (gl.framebuffer == framebuffer) return;
        gl.framebuffer = framebuffer;
        glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    }
    void BindTexture(unsigned unit, GLenum kind, GLuint texture)
    {
        auto &now = kind == GL_TEXTURE_2D ? gl.texture[unit] : gl.cube[unit];
        // An upload that follows works on the active unit.
        if (gl.unit != unit) { gl.unit = unit; glActiveTexture(GL_TEXTURE0 + unit); }
        if (now == texture) return;
        now = texture;
        glBindTexture(kind, texture);
    }
    void SetScissor(bool on, const int (&r)[4])   // left, top, right, bottom
    {
        Enable(ScissorTest, on);
        if (!on || !memcmp(gl.scissor, r, sizeof r)) return;
        memcpy(gl.scissor, r, sizeof r);
        glScissor(r[0], r[1], r[2] - r[0], r[3] - r[1]);
    }
    void SetColorMask(unsigned mask)
    {
        if (gl.color_mask == mask) return;
        gl.color_mask = mask;
        glColorMask(mask & 1, (mask >> 1) & 1, (mask >> 2) & 1, (mask >> 3) & 1);
    }
    void SetDepthWrite(bool on)
    {
        if (gl.depth_write == unsigned(on)) return;
        gl.depth_write = on;
        glDepthMask(on);
    }
    void SetStencilWrite(unsigned mask)
    {
        if (gl.stencil_write == mask) return;
        gl.stencil_write = mask;
        glStencilMask(mask);
    }

    // The draws that wait to become one: the vertices of the guest and
    // triangles of them.
    struct
    {
        Setup setup;
        std::vector<float> constants;
        std::vector<unsigned char> vertices;
        std::vector<unsigned short> indices;
        unsigned count = 0;
    } batch;
    unsigned long long draw_count = 0, submitted = 0, uploads = 0, readbacks = 0, quick_readbacks = 0, picture_loads = 0;

    std::vector<unsigned char> scratch;
    std::vector<unsigned> words;
    std::vector<unsigned short> wire;
    std::vector<Fixed::Vertex> converted, flat_vertices;
    std::vector<unsigned char> packed;
    std::vector<unsigned> vertex_remap;
    std::vector<unsigned short> index_data;
    Setup next;

    // NEO98_D3D_DITHER, as on the Mac: unset follows the render state, 1
    // dithers every 16-bit target as a Voodoo did, 0 never dithers.
    static bool Dithers(const Gpu::Surface &s, bool drawn)
    {
        static const int choice = [] {
            const char *v = getenv("NEO98_D3D_DITHER");
            return !v || !*v ? -1 : *v == '0' ? 0 : 1;
        }();
        return s.bit_count == 16 && (choice < 0 ? drawn : choice != 0);
    }
    // The full colours of the 16-bit pictures that were dithered last, as in
    // tools/host_vulkan.cpp: the screen shows them, and a picture the CPU
    // changed in part keeps them where it did not.
    struct FullPicture
    {
        const unsigned char *bits = nullptr;
        int width = 0, height = 0, pitch = 0;
        unsigned long long serial = 0;
        std::vector<unsigned> full;
        std::vector<unsigned short> written;
    } full_pictures[4];
    const FullPicture *FindFull(const unsigned char *bits, int w, int h, int pitch) const
    {
        for (const auto &f : full_pictures)
            if (bits && f.bits == bits && f.width == w && f.height == h && f.pitch == pitch) return &f;
        return nullptr;
    }
    void KeepFull(const Color &c, const unsigned *full)
    {
        FullPicture *to = &full_pictures[0];
        for (auto &f : full_pictures)
        {
            if (f.bits == c.surface.bits) { to = &f; break; }
            if (!f.bits ? to->bits != nullptr : to->bits && f.serial < to->serial) to = &f;
        }
        to->bits = c.surface.bits;
        to->width = c.width; to->height = c.height; to->pitch = c.surface.pitch;
        to->serial = ++clock;
        const size_t count = size_t(c.width) * c.height;
        to->full.assign(full, full + count);
        to->written.resize(count);
        for (int y = 0; y < c.height; ++y)
            memcpy(to->written.data() + size_t(y) * c.width, c.surface.bits + size_t(y) * c.surface.pitch, size_t(c.width) * 2);
    }
    // The decoded guest picture in `scratch` gets back the colours that were
    // dithered away, except where the CPU wrote since. Alpha is the guest's.
    bool RestoreFull(const Gpu::Surface &s)
    {
        const auto *f = s.bit_count == 16 && !s.indexed ? FindFull(s.bits, s.width, s.height, s.pitch) : nullptr;
        if (!f || scratch.size() < f->full.size() * 4) return false;
        for (int y = 0; y < s.height; ++y)
            for (int x = 0; x < s.width; ++x)
            {
                const size_t i = size_t(y) * s.width + x;
                unsigned short now;
                memcpy(&now, s.bits + size_t(y) * s.pitch + size_t(x) * 2, 2);
                if (now == f->written[i]) memcpy(&scratch[i * 4], &f->full[i], 3);
            }
        return true;
    }

    // ---- Pictures and depth buffers ------------------------------------

    static bool SameLayout(const Gpu::Surface &a, const Gpu::Surface &b)
    {
        return a.bit_count == b.bit_count && a.pitch == b.pitch && a.r_mask == b.r_mask && a.g_mask == b.g_mask &&
               a.b_mask == b.b_mask && a.a_mask == b.a_mask;
    }
    static bool SameSurface(const Gpu::Surface &a, const Gpu::Surface &b)
    { return a.bits == b.bits && a.owner == b.owner && a.handle == b.handle; }
    GLuint FramebufferOf(GLuint color, GLuint depth_texture)
    {
        for (const auto &f : framebuffers)
            if (f.color == color && f.depth == depth_texture) return f.name;
        Framebuffer f{0, color, depth_texture};
        glGenFramebuffers(1, &f.name);
        Bind(f.name);
        if (color) glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color, 0);
        if (depth_texture)
        {
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, depth_texture, 0);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_STENCIL_ATTACHMENT, GL_TEXTURE_2D, depth_texture, 0);
        }
        const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
        if (status != GL_FRAMEBUFFER_COMPLETE)
        {
            fprintf(stderr, "OpenGL ES: no framebuffer (0x%x)\n", status);
            glDeleteFramebuffers(1, &f.name);
            gl.framebuffer = ~0u;
            return 0;
        }
        framebuffers.push_back(f);
        return f.name;
    }
    void DropTextureName(GLuint texture)
    {
        for (size_t i = 0; i < framebuffers.size(); ++i)
            if (framebuffers[i].color == texture || framebuffers[i].depth == texture)
            {
                if (gl.framebuffer == framebuffers[i].name) gl.framebuffer = ~0u;
                glDeleteFramebuffers(1, &framebuffers[i].name);
                framebuffers.erase(framebuffers.begin() + long(i--));
            }
        for (unsigned i = 0; i < 8; ++i)
        {
            if (gl.texture[i] == texture) gl.texture[i] = 0;
            if (gl.cube[i] == texture) gl.cube[i] = 0;
        }
        glDeleteTextures(1, &texture);
    }
    GLuint MakePicture(int w, int h, GLenum format, GLenum type)
    {
        GLuint texture = 0;
        glGenTextures(1, &texture);
        BindTexture(0, GL_TEXTURE_2D, texture);
        glTexImage2D(GL_TEXTURE_2D, 0, GLint(format), w, h, 0, format, type, nullptr);
        GLenum error = glGetError();
        if (error == GL_OUT_OF_MEMORY)
        {
            // Textures come again from the guest's bytes.
            FlushBatch();
            KeepTextures(0);
            glFinish();
            BindTexture(0, GL_TEXTURE_2D, texture);
            glTexImage2D(GL_TEXTURE_2D, 0, GLint(format), w, h, 0, format, type, nullptr);
            error = glGetError();
        }
        for (const auto &p : {std::make_pair(GL_TEXTURE_MIN_FILTER, GL_NEAREST), std::make_pair(GL_TEXTURE_MAG_FILTER, GL_NEAREST),
                              std::make_pair(GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE), std::make_pair(GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE)})
            glTexParameteri(GL_TEXTURE_2D, p.first, p.second);
        if (error == GL_NO_ERROR) return texture;
        fprintf(stderr, "OpenGL ES: no %dx%d picture (0x%x)\n", w, h, error);
        DropTextureName(texture);
        return 0;
    }
    void StaleTextures(const unsigned char *bits)
    {
        for (auto &t : textures)
            if (t.second->surface.bits == bits) t.second->current = false;
    }
    // Something is about to be drawn inside of `r`.
    void Mark(Color &c, const int (&r)[4])
    {
        c.serial = ++clock;
        for (unsigned i = 0; i < 4; ++i) c.area[i] = !c.dirty ? r[i] : i < 2 ? std::min(c.area[i], r[i]) : std::max(c.area[i], r[i]);
        c.dirty = true;
    }

    // Copies for the CPU to read, where that is quicker (gles_shared_picture.h).
    enum Copying : unsigned { AsItIs, RedFirst, ForScreen, ForScreenSteps, To565, To555, CopyingEnd };
    bool shares = false;
    size_t share_from = 16384;   // pixels: a small part is quicker without the copy
    std::vector<std::unique_ptr<SharedPicture>> shared;
    // The copy the screen reads (Shown), and the picture it shows.
    const SharedPicture *lent = nullptr;
    unsigned long long lent_serial = 0;
    std::vector<unsigned> shown;
    // One the GPU still works on.
    const SharedPicture *coming = nullptr;
    unsigned long long coming_serial = 0;
    EGLSyncKHR coming_fence = EGL_NO_SYNC_KHR;
    void TakeBack()
    {
        if (lent) lent->EndRead();
        lent = nullptr;
        lent_serial = 0;
    }
    void ForgetComing()
    {
        if (coming_fence != EGL_NO_SYNC_KHR) destroy_sync(display, coming_fence);
        coming_fence = EGL_NO_SYNC_KHR;
        coming = nullptr;
    }
    GLuint copy_program[CopyingEnd] = {};
    GLuint CopyProgram(Copying how)
    {
        GLuint &program = copy_program[how];
        if (program) return program;
        // The same rounding as Decoder::Encode16. Five bits of green go into
        // the 5-6-5 picture's bits as they lie in a 5-5-5 one.
        static const char *const last[] = {
            "gl_FragColor=c;", "gl_FragColor=c.bgra;", "gl_FragColor=vec4(c.rgb,0.0);",
            // What Win98DisplayModes::Publish makes of five bits, as whole
            // steps of 255: a VideoCore IV rounds what lies between.
            "gl_FragColor=vec4(floor((floor((floor(c.rgb*255.0+0.5)*31.0+127.5)/255.0)*255.0+15.5)/31.0)/255.0,0.0);",
            "gl_FragColor=vec4(floor((floor(c.rgb*255.0+0.5)*vec3(31.0,63.0,31.0)+127.5)/255.0)/vec3(31.0,63.0,31.0),1.0);",
            "vec3 v=floor((floor(c.rgb*255.0+0.5)*31.0+127.5)/255.0);float high=floor(v.r*0.5);"
            "gl_FragColor=vec4(high/31.0,((v.r-high*2.0)*32.0+v.g)/63.0,v.b/31.0,1.0);"};
        const GLuint vertex = Compile(GL_VERTEX_SHADER, "precision highp float;\nattribute vec2 position;\nvarying vec2 at;\n"
                                                        "void main(){at=position*0.5+0.5;gl_Position=vec4(position,0.0,1.0);}\n");
        const GLuint fragment = Compile(GL_FRAGMENT_SHADER, std::string("precision highp float;\nuniform sampler2D s0;\nvarying vec2 at;\n"
                                                                        "void main(){vec4 c=texture2D(s0,at);") + last[how] + "}\n");
        if (!vertex || !fragment) return 0;
        program = glCreateProgram();
        glAttachShader(program, vertex);
        glAttachShader(program, fragment);
        glBindAttribLocation(program, 0, "position");
        glLinkProgram(program);
        glDeleteShader(vertex);
        glDeleteShader(fragment);
        GLint good = 0;
        glGetProgramiv(program, GL_LINK_STATUS, &good);
        if (!good) { glDeleteProgram(program); program = 0; }
        return program;
    }
    SharedPicture *SharedOf(int width, int height, bool narrow)
    {
        for (auto &p : shared)
            if (p->width == width && p->height == height && p->narrow == narrow) { p->used = ++clock; return p.get(); }
        if (shared.size() >= 2)
        {
            const size_t oldest = shared[0]->used < shared[1]->used ? 0 : 1;
            if (lent == shared[oldest].get()) TakeBack();
            if (coming == shared[oldest].get()) ForgetComing();
            DropTextureName(shared[oldest]->texture);
            shared.erase(shared.begin() + long(oldest));
        }
        auto made = std::make_unique<SharedPicture>();
        BindTexture(0, GL_TEXTURE_2D, 0);
        const bool good = made->Create(display, width, height, narrow);
        gl.texture[0] = ~0u;
        if (!good || !FramebufferOf(made->texture, 0))
        {
            // No memory for it, or a driver that does not draw on one.
            if (made->texture) DropTextureName(made->texture);
            while (glGetError() != GL_NO_ERROR) {}
            shares = false;
            return nullptr;
        }
        made->used = ++clock;
        shared.push_back(std::move(made));
        return shared.back().get();
    }
    SharedPicture *CopyToShared(Color &c, const int (&r)[4], Copying how, bool finish = true)
    {
        if (!shares) return nullptr;
        SharedPicture *to = SharedOf(c.width, c.height, how >= To565);
        const GLuint program = to ? CopyProgram(how) : 0;
        if (!program) return nullptr;
        if (lent == to) TakeBack();
        if (coming == to) ForgetComing();
        Sampler plain;
        plain.wrap_s = plain.wrap_t = GL_CLAMP_TO_EDGE;
        plain.mag = plain.min = GL_NEAREST;
        SetSampler(GL_TEXTURE_2D, c.texture, c.sampler, plain);
        BindTexture(0, GL_TEXTURE_2D, c.texture);
        Bind(FramebufferOf(to->texture, 0));
        for (const Cap cap : {Blending, Culling, DepthTest, StencilTest, DepthBias}) Enable(cap, false);
        SetColorMask(15);
        const int whole[4] = {0, 0, c.width, c.height};
        if (memcmp(gl.viewport, whole, sizeof whole)) { memcpy(gl.viewport, whole, sizeof whole); glViewport(0, 0, c.width, c.height); }
        const bool part = memcmp(r, whole, sizeof whole) != 0;
        SetScissor(part, r);
        // Nothing of the last copy has to be fetched.
        if (!part) glClear(GL_COLOR_BUFFER_BIT);
        gl.program = program;
        glUseProgram(program);
        static const float corners[] = {-1, -1, 1, -1, -1, 1, 1, 1};
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, corners);
        for (unsigned change = gl.arrays ^ 1; change; change &= change - 1)
        {
            const unsigned at = unsigned(__builtin_ctz(change));
            if (at) glDisableVertexAttribArray(at);
            else glEnableVertexAttribArray(0);
        }
        gl.arrays = 1;
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        if (finish) glFinish();
        return to;
    }
    // The picture of the GPU goes into the guest's bytes.
    void Download(Color &c)
    {
        if (&c == target) FlushBatch();
        if (!c.dirty || !c.surface.bits) return;
        RenderProfile::Scope profile(RenderProfile::GpuReadback);
        c.dirty = false;
        ++readbacks;
        StaleTextures(c.surface.bits);
        const Gpu::Surface &s = c.surface;
        const bool dithered = Dithers(s, c.dither);
        const int whole[4] = {0, 0, c.width, c.height};
        int r[4];
        memcpy(r, dithered ? whole : c.area, sizeof r);
        const int width = r[2] - r[0], height = r[3] - r[1];
        if (width <= 0 || height <= 0) return;
        const unsigned stride = (s.bit_count + 7) / 8;
        const bool five_six_five = s.b_mask == 0x1f && !s.a_mask && s.r_mask == 0xf800 && s.g_mask == 0x7e0;
        const bool five_five_five = s.b_mask == 0x1f && !s.a_mask && s.r_mask == 0x7c00 && s.g_mask == 0x3e0;
        const bool narrow = !dithered && stride == 2 && (five_six_five || five_five_five);
        const size_t count = size_t(width) * size_t(height);
        Gpu::Surface part = s;
        part.bits += size_t(r[1]) * size_t(s.pitch) + size_t(r[0]) * stride;
        part.width = width; part.height = height;
        const SharedPicture *from = count < share_from ? nullptr
                                                       : CopyToShared(c, r, narrow ? five_six_five ? To565 : To555 : c.bgra ? AsItIs : RedFirst);
        const unsigned char *in = nullptr;
        size_t pitch = size_t(width) * 4;
        struct Reading { const SharedPicture *from; ~Reading() { if (from) from->EndRead(); } } reading{from};
        if (from)
        {
            ++quick_readbacks;
            pitch = size_t(from->pitch);
            in = from->BeginRead() + size_t(r[1]) * pitch + size_t(r[0]) * (from->narrow ? 2 : 4);
            if (narrow)
            {
                for (int y = 0; y < height; ++y) memcpy(part.bits + size_t(y) * size_t(s.pitch), in + size_t(y) * pitch, size_t(width) * 2);
                ForgetFull(s.bits);
                return;
            }
        }
        else
        {
            const GLuint framebuffer = FramebufferOf(c.texture, &c == target && depth ? depth->texture : 0);
            if (!framebuffer) return;
            Bind(framebuffer);
            words.resize(count);
            glReadPixels(r[0], r[1], width, height, c.bgra ? GL_BGRA_EXT : GL_RGBA, GL_UNSIGNED_BYTE, words.data());
            in = reinterpret_cast<const unsigned char *>(words.data());
        }
        if (c.bgra)
        {
            ForgetFull(s.bits);
            // An X8 surface keeps zeros where another one has alpha.
            const unsigned mask = s.a_mask ? ~0u : 0xffffffu;
            for (int y = 0; y < height; ++y)
            {
                const auto *row = reinterpret_cast<const unsigned *>(in + size_t(y) * pitch);
                unsigned char *out = part.bits + size_t(y) * size_t(s.pitch);
                if (stride == 3)
                    for (int x = 0; x < width; ++x) memcpy(out + size_t(x) * 3, row + x, 3);
                else
                    for (int x = 0; x < width; ++x)
                    {
                        const unsigned v = row[x] & mask;
                        memcpy(out + size_t(x) * 4, &v, 4);
                    }
            }
            return;
        }
        if (from)
        {
            words.resize(count);
            for (int y = 0; y < height; ++y) memcpy(words.data() + size_t(y) * size_t(width), in + size_t(y) * pitch, size_t(width) * 4);
        }
        if (dithered)
        {
            HostSurfacePixels::FromBgraDithered(s, words.data(), true);
            KeepFull(c, words.data());
            return;
        }
        ForgetFull(s.bits);
        const auto *input = reinterpret_cast<const unsigned char *>(words.data());
        if (stride == 2 && five_six_five) Decoder::Encode16<6>(input, part);
        else if (stride == 2 && five_five_five) Decoder::Encode16<5>(input, part);
        else
        {
            const unsigned mask = s.a_mask ? 0xff00ff00u : 0xff00u;
            for (unsigned &v : words) v = (v & mask) | ((v & 0xff) << 16) | ((v >> 16) & 0xff);
            HostSurfacePixels::FromBgra(part, words.data());
        }
    }
    void ForgetFull(const unsigned char *bits)
    {
        for (auto &f : full_pictures)
            if (f.bits == bits) f.bits = nullptr;
    }
    // And the guest's bytes into the picture. One colour is a clear.
    void Load(Color &c)
    {
        if (c.loaded) return;
        c.loaded = true;
        c.serial = ++clock;
        ++picture_loads;
        const Gpu::Surface &s = c.surface;
        const size_t count = size_t(c.width) * c.height;
        const unsigned char *pixels = nullptr;
        if (c.bgra)
        {
            words.resize(count);
            if (s.bit_count == 32)
                for (int y = 0; y < c.height; ++y)
                {
                    memcpy(words.data() + size_t(y) * c.width, s.bits + size_t(y) * s.pitch, size_t(c.width) * 4);
                    if (!s.a_mask)
                        for (int x = 0; x < c.width; ++x) words[size_t(y) * c.width + x] |= 0xff000000u;
                }
            else
                for (int y = 0; y < c.height; ++y)
                    for (int x = 0; x < c.width; ++x)
                    {
                        unsigned v = 0xff000000u;
                        memcpy(&v, s.bits + size_t(y) * s.pitch + size_t(x) * 3, 3);
                        words[size_t(y) * c.width + x] = v;
                    }
            pixels = reinterpret_cast<const unsigned char *>(words.data());
        }
        else
        {
            Gpu::Surface plain = s;
            plain.color_key = false;
            if (!Decoder::Decode(plain, scratch)) return;
            c.dither = RestoreFull(s);
            pixels = scratch.data();
        }
        unsigned first;
        memcpy(&first, pixels, 4);
        bool one = true;
        for (size_t y = 0; one && y < size_t(c.height); ++y)
        {
            unsigned different = 0;
            for (size_t x = 0; x < size_t(c.width); ++x)
            {
                unsigned v;
                memcpy(&v, pixels + (y * c.width + x) * 4, 4);
                different |= v ^ first;
            }
            one = !different;
        }
        if (one)
        {
            const GLuint framebuffer = FramebufferOf(c.texture, &c == target && depth ? depth->texture : 0);
            if (framebuffer)
            {
                Bind(framebuffer);
                Enable(ScissorTest, false);
                SetColorMask(15);
                auto part = [&](unsigned shift) { return float((first >> shift) & 255) / 255; };
                glClearColor(part(c.bgra ? 16 : 0), part(8), part(c.bgra ? 0 : 16), part(24));
                glClear(GL_COLOR_BUFFER_BIT);
                return;
            }
        }
        BindTexture(0, GL_TEXTURE_2D, c.texture);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, c.width, c.height, c.bgra ? GL_BGRA_EXT : GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    }
    void ClearDepth(unsigned value /* 24 bits of depth, 8 of stencil */)
    {
        SetDepthWrite(true);
        SetStencilWrite(255);
        glClearDepthf(float((value >> 8) / double(0xffffff)));
        glClearStencil(GLint(value & 255));
        glClear(GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    }
    static unsigned DepthBits(const Gpu::Surface &s) { return s.z_bits ? s.z_bits : s.bit_count; }
    void Load(Depth &d)
    {
        if (d.loaded) return;
        d.loaded = true;
        const GLuint framebuffer = FramebufferOf(&d == depth && target ? target->texture : 0, d.texture);
        const Gpu::Surface &s = d.surface;
        // The depth of an OpenGL context has no bytes; it starts at 1.
        unsigned first = 0xffffff00u;
        bool one = true;
        if (!s.gpu_only_depth)
        {
            const unsigned bits = DepthBits(s), bytes = (s.bit_count + 7) / 8;
            const uint64_t mask = bits == 32 ? 0xffffffffull : (1ull << bits) - 1;
            words.resize(size_t(d.width) * d.height);
            unsigned different = 0;
            for (int y = 0; y < d.height; ++y)
                for (int x = 0; x < d.width; ++x)
                {
                    unsigned v = 0;
                    memcpy(&v, s.bits + size_t(y) * s.pitch + size_t(x) * bytes, bytes);
                    const unsigned z = bits == 24   ? v & 0xffffff
                                       : bits == 16 ? unsigned((uint64_t(v & 0xffff) * 0xffffff + 0x7fff) / 0xffff)
                                                    : unsigned((uint64_t(v & mask) * 0xffffff + mask / 2) / mask);
                    const unsigned both = z << 8 | (s.stencil_bits ? (v >> bits) & 255 : 0);
                    if (!x && !y) first = both;
                    different |= both ^ first;
                    words[size_t(y) * d.width + x] = both;
                }
            one = !different;
            ++picture_loads;
        }
        if (one)
        {
            if (!framebuffer) return;
            Bind(framebuffer);
            Enable(ScissorTest, false);
            ClearDepth(first);
            return;
        }
        BindTexture(0, GL_TEXTURE_2D, d.texture);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, d.width, d.height, GL_DEPTH_STENCIL_OES, GL_UNSIGNED_INT_24_8_OES, words.data());
        if (const GLenum error = glGetError(); error != GL_NO_ERROR)
        {
            static bool told = false;
            if (!told) fprintf(stderr, "OpenGL ES: depth buffers cannot be written (0x%x), a program's own depth values are lost\n", error);
            told = true;
            if (framebuffer) { Bind(framebuffer); Enable(ScissorTest, false); ClearDepth(0xffffff00u); }
        }
    }
    void Download(Depth &d)
    {
        if (&d == depth) FlushBatch();
        const Gpu::Surface &s = d.surface;
        if (!d.dirty || !s.bits || s.gpu_only_depth) return;
        d.dirty = false;
        ++readbacks;
        const GLuint framebuffer = has.read_depth ? FramebufferOf(&d == depth && target ? target->texture : 0, d.texture) : 0;
        if (!framebuffer) return;
        RenderProfile::Scope profile(RenderProfile::GpuReadback);
        Bind(framebuffer);
        words.resize(size_t(d.width) * d.height);
        glReadPixels(0, 0, d.width, d.height, GL_DEPTH_STENCIL_OES, GL_UNSIGNED_INT_24_8_OES, words.data());
        if (const GLenum error = glGetError(); error != GL_NO_ERROR)
        {
            fprintf(stderr, "OpenGL ES: depth buffers cannot be read (0x%x)\n", error);
            has.read_depth = false;
            return;
        }
        const unsigned bits = DepthBits(s), bytes = (s.bit_count + 7) / 8;
        const uint64_t mask = bits == 32 ? 0xffffffffull : (1ull << bits) - 1;
        for (int y = 0; y < d.height; ++y)
            for (int x = 0; x < d.width; ++x)
            {
                const unsigned v = words[size_t(y) * d.width + x], z = v >> 8;
                unsigned value = bits == 24   ? z
                                 : bits == 16 ? (z - (z >> 16) + 128) >> 8
                                              : unsigned((uint64_t(z) * mask + 0x7fffff) / 0xffffff);
                if (s.stencil_bits) value |= (v & 255) << bits;
                memcpy(s.bits + size_t(y) * s.pitch + size_t(x) * bytes, &value, bytes);
            }
    }
    void Drop(Color *c)
    {
        if (c == target) { ForgetBatch(); target = nullptr; active = false; }
        for (size_t i = 0; i < colors.size(); ++i)
            if (colors[i].get() == c)
            {
                DropTextureName(c->texture);
                colors.erase(colors.begin() + long(i));
                return;
            }
    }
    void Drop(Depth *d)
    {
        if (d == depth) { ForgetBatch(); depth = nullptr; active = false; }
        for (size_t i = 0; i < depths.size(); ++i)
            if (depths[i].get() == d)
            {
                DropTextureName(d->texture);
                depths.erase(depths.begin() + long(i));
                return;
            }
    }
    static bool TakesBgra(const Gpu::Surface &s)
    {
        return (s.bit_count == 32 || s.bit_count == 24) && s.r_mask == 0xff0000 && s.g_mask == 0xff00 && s.b_mask == 0xff &&
               (!s.a_mask || (s.a_mask == 0xff000000u && s.bit_count == 32));
    }
    Color *ColorFor(const Gpu::Surface &s)
    {
        const bool bgra = has.bgra && TakesBgra(s);
        for (size_t i = 0; i < colors.size(); ++i)
        {
            Color &c = *colors[i];
            if (c.surface.bits != s.bits) continue;
            if (SameSurface(c.surface, s) && c.width == s.width && c.height == s.height && c.bgra == bgra) return &c;
            // Another surface at the same place, or another size of this one.
            FlushBatch();
            Download(c);
            Drop(&c);
            --i;
        }
        if (colors.size() >= MostColors)
        {
            Color *oldest = colors.front().get();
            for (auto &c : colors)
                if (c->used < oldest->used) oldest = c.get();
            // Its bytes may be read later.
            FlushBatch();
            Download(*oldest);
            Drop(oldest);
        }
        auto made = std::make_unique<Color>();
        made->width = s.width; made->height = s.height; made->bgra = bgra;
        made->texture = MakePicture(s.width, s.height, bgra ? GL_BGRA_EXT : GL_RGBA, GL_UNSIGNED_BYTE);
        if (!made->texture) return nullptr;
        made->sampler = {GL_CLAMP_TO_EDGE, GL_CLAMP_TO_EDGE, GL_NEAREST, GL_NEAREST, 1, -1000};
        colors.push_back(std::move(made));
        return colors.back().get();
    }
    Depth *DepthFor(const Gpu::Surface &z, int width, int height)
    {
        size_t in_memory = 0;
        Depth *oldest = nullptr;
        for (size_t i = 0; i < depths.size(); ++i)
        {
            Depth &d = *depths[i];
            if (d.surface.bits == z.bits)
            {
                if (SameSurface(d.surface, z) && d.width == width && d.height == height) return &d;
                FlushBatch();
                Download(d);
                Drop(&d);
                --i;
                continue;
            }
            if (d.surface.gpu_only_depth) continue;
            ++in_memory;
            if (!oldest || d.used < oldest->used) oldest = &d;
        }
        if (!z.gpu_only_depth && in_memory >= MostDepths)
        {
            FlushBatch();
            Download(*oldest);
            Drop(oldest);
        }
        auto made = std::make_unique<Depth>();
        made->width = width; made->height = height;
        made->texture = MakePicture(width, height, GL_DEPTH_STENCIL_OES, GL_UNSIGNED_INT_24_8_OES);
        if (!made->texture) return nullptr;
        depths.push_back(std::move(made));
        return depths.back().get();
    }

    // ---- Textures ------------------------------------------------------

    enum class Pixels { Decoded, Rgb565, Rgb555, Argb1555, Argb4444, Bgr32, Luminance, LuminanceAlpha, Compressed, Unpacked565, Unpacked5551 };
    struct Layout
    {
        Pixels pixels = Pixels::Decoded;
        GLenum format = GL_RGBA, type = GL_UNSIGNED_BYTE;
        unsigned bytes = 4;
    };
    // Whether a DXT1 picture has pixels to see through.
    static bool Transparent(const Gpu::Surface &s)
    {
        for (int y = 0; s.bits && y < (s.height + 3) / 4; ++y)
            for (int x = 0; x < (s.width + 3) / 4; ++x)
            {
                unsigned short color[2];
                unsigned pixels;
                memcpy(color, s.bits + size_t(y) * size_t(s.pitch) + size_t(x) * 8, 4);
                memcpy(&pixels, s.bits + size_t(y) * size_t(s.pitch) + size_t(x) * 8 + 4, 4);
                if (color[0] <= color[1] && (pixels & pixels >> 1 & 0x55555555u)) return true;
            }
        return false;
    }
    // The narrowest layout that holds a texture's own bits: less to convert,
    // less to upload, less for the GPU to read.
    Layout LayoutOf(const Gpu::Surface &s) const
    {
        if (s.fourcc)
        {
            const unsigned version = s.fourcc >> 24;
            if (!has.s3tc)
            {
                // A large one on a GPU with little memory: the two colours of
                // a DXT1 block have 16 bits anyway.
                if (version != '1' || s.faces || size_t(s.width) * size_t(s.height) * 4 <= texture_budget / 16 || !texture_budget) return {};
                if (Transparent(s)) return {Pixels::Unpacked5551, GL_RGBA, GL_UNSIGNED_SHORT_5_5_5_1, 2};
                return {Pixels::Unpacked565, GL_RGB, GL_UNSIGNED_SHORT_5_6_5, 2};
            }
            return {Pixels::Compressed,
                    GLenum(version == '1' ? GL_COMPRESSED_RGBA_S3TC_DXT1_EXT
                           : version <= '3' ? GL_COMPRESSED_RGBA_S3TC_DXT3_EXT : GL_COMPRESSED_RGBA_S3TC_DXT5_EXT),
                    0, version == '1' ? 8u : 16u};
        }
        if (s.indexed || s.bump) return {};
        auto masks = [&](unsigned r, unsigned g, unsigned b, unsigned a) { return s.r_mask == r && s.g_mask == g && s.b_mask == b && s.a_mask == a; };
        if (s.bit_count == 16)
        {
            if (masks(0xf800, 0x7e0, 0x1f, 0) && !s.color_key) return {Pixels::Rgb565, GL_RGB, GL_UNSIGNED_SHORT_5_6_5, 2};
            if (masks(0x7c00, 0x3e0, 0x1f, 0)) return {Pixels::Rgb555, GL_RGBA, GL_UNSIGNED_SHORT_5_5_5_1, 2};
            if (masks(0x7c00, 0x3e0, 0x1f, 0x8000)) return {Pixels::Argb1555, GL_RGBA, GL_UNSIGNED_SHORT_5_5_5_1, 2};
            if (masks(0xf00, 0xf0, 0xf, 0xf000) && !s.color_key) return {Pixels::Argb4444, GL_RGBA, GL_UNSIGNED_SHORT_4_4_4_4, 2};
            if (masks(0xff, 0xff, 0xff, 0xff00) && !s.color_key) return {Pixels::LuminanceAlpha, GL_LUMINANCE_ALPHA, GL_UNSIGNED_BYTE, 2};
        }
        if (s.bit_count == 32 && has.bgra && !s.color_key && (masks(0xff0000, 0xff00, 0xff, 0) || masks(0xff0000, 0xff00, 0xff, 0xff000000u)))
            return {Pixels::Bgr32, GL_BGRA_EXT, GL_UNSIGNED_BYTE, 4};
        if (s.bit_count == 8 && masks(0xff, 0xff, 0xff, 0) && !s.color_key) return {Pixels::Luminance, GL_LUMINANCE, GL_UNSIGNED_BYTE, 1};
        return {};
    }
    // One level in its layout, rows without gaps. Null when the bytes do not
    // make one.
    const unsigned char *Convert(const Gpu::Surface &s, const Layout &l)
    {
        if (!s.bits || s.width <= 0 || s.height <= 0 || s.pitch <= 0) return nullptr;
        if (l.pixels == Pixels::Decoded) return Decoder::Decode(s, scratch) ? scratch.data() : nullptr;
        if (l.pixels == Pixels::Unpacked565 || l.pixels == Pixels::Unpacked5551)
        {
            if (!Decoder::Decode(s, scratch)) return nullptr;
            const bool see_through = l.pixels == Pixels::Unpacked5551;
            for (size_t i = 0; i < size_t(s.width) * size_t(s.height); ++i)
            {
                const unsigned char *in = scratch.data() + i * 4;
                auto bits = [&](unsigned c, unsigned most) { return (in[c] * most + 127u) / 255u; };
                const auto v = (unsigned short)(see_through ? bits(0, 31) << 11 | bits(1, 31) << 6 | bits(2, 31) << 1 | unsigned(in[3] >= 128)
                                                            : bits(0, 31) << 11 | bits(1, 63) << 5 | bits(2, 31));
                memcpy(scratch.data() + i * 2, &v, 2);
            }
            return scratch.data();
        }
        const bool blocks = l.pixels == Pixels::Compressed;
        const size_t row = blocks ? size_t((s.width + 3) / 4) * l.bytes : size_t(s.width) * l.bytes;
        const int rows = blocks ? (s.height + 3) / 4 : s.height;
        if (size_t(s.pitch) < row) return nullptr;
        const bool plain = blocks || l.pixels == Pixels::Rgb565 || l.pixels == Pixels::Luminance ||
                           l.pixels == Pixels::LuminanceAlpha || (l.pixels == Pixels::Bgr32 && s.a_mask);
        if (plain && size_t(s.pitch) == row) return s.bits;
        scratch.resize(row * rows);
        for (int y = 0; y < rows; ++y)
        {
            const unsigned char *in = s.bits + size_t(y) * s.pitch;
            unsigned char *out = scratch.data() + row * y;
            if (plain) { memcpy(out, in, row); continue; }
            if (l.pixels == Pixels::Bgr32)
            {
                for (int x = 0; x < s.width; ++x)
                {
                    unsigned v;
                    memcpy(&v, in + size_t(x) * 4, 4);
                    v |= 0xff000000u;
                    memcpy(out + size_t(x) * 4, &v, 4);
                }
                continue;
            }
            for (int x = 0; x < s.width; ++x)
            {
                unsigned short v;
                memcpy(&v, in + size_t(x) * 2, 2);
                unsigned short w = l.pixels == Pixels::Argb4444   ? (unsigned short)(v << 4 | v >> 12)
                                   : l.pixels == Pixels::Argb1555 ? (unsigned short)(v << 1 | v >> 15)
                                                                  : (unsigned short)(v << 1 | 1);
                if (s.color_key && v >= s.key_low && v <= s.key_high) w &= 0xfffe;
                memcpy(out + size_t(x) * 2, &w, 2);
            }
        }
        return scratch.data();
    }
    // Half the size, for levels a GPU without GL_APPLE_texture_max_level
    // wants and for textures larger than it takes. Only on RGBA bytes.
    static void Halve(std::vector<unsigned char> &pixels, int &width, int &height)
    {
        const int w = std::max(width / 2, 1), h = std::max(height / 2, 1);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
                for (unsigned c = 0; c < 4; ++c)
                {
                    const int x1 = std::min(x * 2 + 1, width - 1), y1 = std::min(y * 2 + 1, height - 1);
                    auto at = [&](int px, int py) { return unsigned(pixels[(size_t(py) * width + px) * 4 + c]); };
                    pixels[(size_t(y) * w + x) * 4 + c] =
                        (unsigned char)((at(x * 2, y * 2) + at(x1, y * 2) + at(x * 2, y1) + at(x1, y1) + 2) / 4);
                }
        width = w;
        height = h;
        pixels.resize(size_t(w) * h * 4);
    }
    static Gpu::Surface Level(const Gpu::Surface &s, unsigned level)
    {
        Gpu::Surface out = s;
        if (level)
        {
            const auto &l = s.levels[level - 1];
            out.bits = l.bits; out.width = l.width; out.height = l.height; out.pitch = l.pitch;
        }
        return out;
    }
    void DropTexture(Texture &t)
    {
        if (!t.name) return;
        DropTextureName(t.name);
        t.name = 0;
        t.current = false;
        texture_bytes -= t.bytes;
        t.bytes = 0;
    }
    // Room for a new texture: those not used for the longest time go first.
    // `most` 0: all that the next triangles do not need.
    void MakeRoom(size_t bytes) { if (texture_budget) KeepTextures(texture_budget > bytes ? texture_budget - bytes : 0); }
    void KeepTextures(size_t most)
    {
        while (texture_bytes > most)
        {
            Texture *oldest = nullptr;
            for (auto &t : textures)
                if (t.second->name && t.second->used + 8 < clock && (!oldest || t.second->used < oldest->used)) oldest = t.second.get();
            if (!oldest) return;
            DropTexture(*oldest);
        }
    }
    Texture *TextureOf(const Gpu::Surface &given)
    {
        RenderProfile::Scope profile(RenderProfile::GpuTextures);
        if (given.width <= 0 || given.height <= 0 || given.width > 4096 || given.height > 4096 || given.slices ||
            (given.faces && given.width != given.height))
            return nullptr;
        const unsigned layers = given.faces ? 6 : 1;
        unsigned levels = given.level_count + 1, most = 1;
        for (int size = std::max(given.width, given.height); size > 1; size >>= 1) ++most;
        if (levels > most || given.level_count > Gpu::Surface::MaxLevels) return nullptr;
        auto &slot = textures[{given.owner, given.handle, given.bits}];
        if (!slot) slot = std::make_unique<Texture>();
        Texture &t = *slot;
        t.used = ++clock;
        if (t.name && t.current && t.surface.generation == given.generation && t.surface.color_key == given.color_key &&
            t.surface.key_low == given.key_low && t.surface.key_high == given.key_high && t.surface.width == given.width &&
            t.surface.height == given.height && t.surface.level_count == given.level_count &&
            bool(t.surface.faces) == bool(given.faces) && t.surface.fourcc == given.fourcc)
            return &t;
        for (unsigned layer = 0; layer < layers; ++layer)
        {
            const Gpu::Surface &face = given.faces ? given.faces[layer] : given;
            if (face.level_count + 1 < levels) return nullptr;
            for (unsigned level = 0; level < levels; ++level)
            {
                const Gpu::Surface source = Level(face, level);
                if (source.width != std::max(given.width >> level, 1) || source.height != std::max(given.height >> level, 1)) return nullptr;
            }
        }
        // Triangles that wait may use the texture as it was.
        FlushBatch();
        if (t.surface.width != given.width || t.surface.height != given.height) t.largest = has.size;
        for (bool cleared = false;;)
        {
            const GLenum error = Fill(t, given, levels, most);
            ++uploads;
            if (error == GL_NO_ERROR) return &t;
            DropTexture(t);
            if (error != GL_OUT_OF_MEMORY) return nullptr;
            if (!cleared)
            {
                // The GPU lets go of a texture when it has drawn with it.
                KeepTextures(0);
                glFinish();
                cleared = true;
                continue;
            }
            t.largest = std::min(t.largest, std::max(given.width, given.height)) / 2;
            if (t.largest < 64) return nullptr;
            fprintf(stderr, "OpenGL ES: no memory for a %dx%d texture, %d instead\n", given.width, given.height, t.largest);
        }
    }
    // The bytes of the guest into `t`, no larger than `t.largest`. The result
    // is an error of OpenGL, GL_INVALID_VALUE for bytes that make no picture.
    GLenum Fill(Texture &t, const Gpu::Surface &given, unsigned levels, unsigned most)
    {
        const unsigned layers = given.faces ? 6 : 1;
        Layout layout = LayoutOf(given);
        // Too large for the GPU or for its memory: a smaller level of it, or a
        // smaller picture. No texture takes more than a quarter of the memory.
        int width = given.width, height = given.height;
        unsigned skipped = 0;
        for (; std::max(width, height) > t.largest ||
               (texture_budget && std::max(width, height) > 64 && size_t(width) * size_t(height) * layers * layout.bytes > texture_budget / 4 &&
                layout.pixels != Pixels::Compressed); ++skipped)
        {
            width = std::max(width / 2, 1);
            height = std::max(height / 2, 1);
        }
        const bool shrink = skipped >= levels;
        const bool complete = levels > 1 && levels < most && !has.max_level;
        if (shrink || complete) layout = {};
        const unsigned first = std::min(skipped, levels - 1);
        const GLenum kind = given.faces ? GL_TEXTURE_CUBE_MAP : GL_TEXTURE_2D;
        const unsigned kept = std::max(levels - first, 1u);
        size_t bytes = 0;
        for (unsigned level = 0; level < kept; ++level)
        {
            const size_t w = size_t(std::max(width >> level, 1)), h = size_t(std::max(height >> level, 1));
            bytes += layers * (layout.pixels == Pixels::Compressed ? (w + 3) / 4 * ((h + 3) / 4) * layout.bytes : w * h * layout.bytes);
        }
        const bool fresh = !t.name || t.width != width || t.height != height || t.levels != kept || t.format != layout.format ||
                           t.type != layout.type || bool(t.surface.faces) != bool(given.faces);
        if (fresh)
        {
            DropTexture(t);
            MakeRoom(bytes);
            glGenTextures(1, &t.name);
            t.sampler = {};
        }
        BindTexture(0, kind, t.name);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        bool good = true;
        for (unsigned layer = 0; good && layer < layers; ++layer)
        {
            const Gpu::Surface &face = given.faces ? given.faces[layer] : given;
            const GLenum image = given.faces ? GLenum(GL_TEXTURE_CUBE_MAP_POSITIVE_X + layer) : GLenum(GL_TEXTURE_2D);
            const unsigned end = complete ? most - first : kept;
            for (unsigned level = 0; good && level < end; ++level)
            {
                int w = std::max(width >> level, 1), h = std::max(height >> level, 1);
                const unsigned char *data;
                if (level < kept)
                {
                    Gpu::Surface source = Level(face, first + level);
                    source.color_key = given.color_key; source.key_low = given.key_low; source.key_high = given.key_high;
                    data = Convert(source, layout);
                    if (!data) { good = false; break; }
                    int from_w = source.width, from_h = source.height;
                    while (shrink && (from_w > w || from_h > h)) { Halve(scratch, from_w, from_h); data = scratch.data(); }
                }
                else
                {
                    int from_w = std::max(width >> (level - 1), 1), from_h = std::max(height >> (level - 1), 1);
                    Halve(scratch, from_w, from_h);
                    data = scratch.data();
                }
                if (layout.pixels == Pixels::Compressed)
                {
                    const GLsizei size = GLsizei((w + 3) / 4 * ((h + 3) / 4) * int(layout.bytes));
                    if (fresh) glCompressedTexImage2D(image, GLint(level), layout.format, w, h, 0, size, data);
                    else glCompressedTexSubImage2D(image, GLint(level), 0, 0, w, h, layout.format, size, data);
                }
                else if (fresh) glTexImage2D(image, GLint(level), GLint(layout.format), w, h, 0, layout.format, layout.type, data);
                else glTexSubImage2D(image, GLint(level), 0, 0, w, h, layout.format, layout.type, data);
            }
        }
        if (fresh && kept > 1 && has.max_level) glTexParameteri(kind, GL_TEXTURE_MAX_LEVEL_APPLE, GLint(kept - 1));
        const GLenum error = glGetError();
        if (error != GL_NO_ERROR && error != GL_OUT_OF_MEMORY) fprintf(stderr, "OpenGL ES: no %dx%d texture (0x%x)\n", width, height, error);
        t.width = width; t.height = height; t.levels = kept; t.format = layout.format; t.type = layout.type;
        if (fresh) { t.bytes = bytes; texture_bytes += bytes; }
        t.surface = given;
        t.current = good && error == GL_NO_ERROR;
        return t.current ? GL_NO_ERROR : error != GL_NO_ERROR ? error : GL_INVALID_VALUE;
    }
    // The filters and edges of a stage. They belong to the texture in OpenGL
    // ES 2, so triangles that wait with other ones are drawn first.
    void SetSampler(GLenum kind, GLuint texture, Sampler &now, const Sampler &wanted)
    {
        if (now == wanted) return;
        FlushBatch();
        BindTexture(0, kind, texture);
        if (now.wrap_s != wanted.wrap_s) glTexParameteri(kind, GL_TEXTURE_WRAP_S, GLint(wanted.wrap_s));
        if (now.wrap_t != wanted.wrap_t) glTexParameteri(kind, GL_TEXTURE_WRAP_T, GLint(wanted.wrap_t));
        if (now.mag != wanted.mag) glTexParameteri(kind, GL_TEXTURE_MAG_FILTER, GLint(wanted.mag));
        if (now.min != wanted.min) glTexParameteri(kind, GL_TEXTURE_MIN_FILTER, GLint(wanted.min));
        if (now.anisotropy != wanted.anisotropy) glTexParameterf(kind, GL_TEXTURE_MAX_ANISOTROPY_EXT, wanted.anisotropy);
        if (now.min_level != wanted.min_level) glTexParameterf(kind, GL_TEXTURE_MIN_LOD, wanted.min_level);
        now = wanted;
    }
    // The texture of a stage into `next`. `s` are its D3DTSS_ values.
    struct Resolved { bool good = false, opaque = false; unsigned levels = 1; int width = 1, height = 1; };
    Resolved Resolve(unsigned stage, const unsigned *s, bool keyed)
    {
        Gpu::Surface &source = bound[stage];
        Gpu::Surface given = source;
        given.color_key = source.color_key && keyed;
        // The picture being drawn as a texture: what it showed when the
        // texture was set. Programs leave it set without reading it, so this
        // waits for a triangle that does.
        const bool fresh = fresh_texture >> stage & 1;
        fresh_texture &= ~(1u << stage);
        GLuint texture = 0;
        Sampler *sampler = nullptr;
        Resolved out;
        for (unsigned face = 0; face < (given.faces ? 6u : 1u); ++face)
        {
            const Gpu::Surface &image = given.faces ? given.faces[face] : given;
            for (unsigned level = 0; level <= std::min(image.level_count, Gpu::Surface::MaxLevels); ++level)
                for (auto &held : colors)
                {
                    Color &c = *held;
                    if (!c.dirty || c.surface.bits != (level ? image.levels[level - 1].bits : image.bits)) continue;
                    if (&c == target)
                    {
                        if (fresh) Download(c);
                        continue;
                    }
                    if (!given.faces && !given.level_count && !given.color_key && !given.fourcc && !given.bump && !given.indexed &&
                        c.width == given.width && c.height == given.height && SameLayout(c.surface, given))
                    {
                        // Drawn before, and sampled where it lies.
                        texture = c.texture;
                        sampler = &c.sampler;
                        out.opaque = !given.a_mask;
                        out.width = c.width; out.height = c.height;
                        c.used = ++clock;
                        // Its last triangles may still wait, on another
                        // target: they were flushed when it changed.
                    }
                    else Download(c);
                }
        }
        if (!texture)
        {
            Texture *t = TextureOf(given);
            if (!t) return out;
            texture = t->name;
            sampler = &t->sampler;
            out.levels = t->levels;
            out.width = t->width; out.height = t->height;
        }
        Sampler wanted;
        auto wrap = [](unsigned a) { return GLenum(a == 2 ? GL_MIRRORED_REPEAT : a == 3 || a == 4 ? GL_CLAMP_TO_EDGE : GL_REPEAT); };
        wanted.wrap_s = wrap(s[13] ? s[13] : s[12]);
        wanted.wrap_t = wrap(s[14] ? s[14] : s[12]);
        wanted.mag = s[16] >= 2 ? GL_LINEAR : GL_NEAREST;
        const bool linear = s[17] >= 2, mipmapped = s[18] >= 2 && out.levels > 1;
        wanted.min = !mipmapped ? (linear ? GL_LINEAR : GL_NEAREST)
                     : s[18] == 3 ? (linear ? GL_LINEAR_MIPMAP_LINEAR : GL_NEAREST_MIPMAP_LINEAR)
                                  : (linear ? GL_LINEAR_MIPMAP_NEAREST : GL_NEAREST_MIPMAP_NEAREST);
        if (!mipmapped) out.levels = 1;
        if (has.anisotropy && (s[17] == 3 || s[16] == 5))
            wanted.anisotropy = std::clamp(float(s[21] ? s[21] : 1), 1.0f, has.max_anisotropy);
        // D3DTSS_MAXMIPLEVEL: OpenGL ES 2 has nothing like it.
        if (has.es3 && mipmapped && s[20]) wanted.min_level = float(std::min(s[20], out.levels - 1));
        const GLenum kind = given.faces ? GL_TEXTURE_CUBE_MAP : GL_TEXTURE_2D;
        SetSampler(kind, texture, *sampler, wanted);
        next.texture[stage] = texture;
        if (given.faces) next.cube |= 1u << stage;
        out.good = true;
        return out;
    }

    // ---- Programs and state --------------------------------------------

    GLuint Compile(GLenum kind, const std::string &source)
    {
        const GLuint shader = glCreateShader(kind);
        const char *text = source.c_str();
        glShaderSource(shader, 1, &text, nullptr);
        glCompileShader(shader);
        GLint good = 0;
        glGetShaderiv(shader, GL_COMPILE_STATUS, &good);
        if (good && !debug) return shader;
        char log[2048] = {};
        glGetShaderInfoLog(shader, sizeof log, nullptr, log);
        fprintf(stderr, "OpenGL ES shader%s: %s\n%s\n", good ? "" : " failed", log, text);
        if (good) return shader;
        glDeleteShader(shader);
        return 0;
    }
    Program *ProgramFor(const Recipe &recipe)
    {
        for (const auto &r : recent)
            if (r.program && !memcmp(&r.recipe, &recipe, sizeof recipe)) return r.program;
        const std::string key(reinterpret_cast<const char *>(&recipe), sizeof recipe);
        auto &slot = programs[key];
        const bool known = slot != nullptr;
        if (!known) slot = std::make_unique<Program>();
        recent[oldest] = {recipe, slot.get()};
        oldest = (oldest + 1) % 4;
        if (known) return slot.get();
        Program &p = *slot;
        std::fill(std::begin(p.uniform), std::end(p.uniform), -1);
        std::fill(std::begin(p.attribute), std::end(p.attribute), -1);
        const Shaders::Variant *vertex_program = recipe.vertex_program ? &variants[recipe.vertex_program] : nullptr;
        const Shaders::Variant *pixel_program = recipe.pixel_program ? &variants[recipe.pixel_program] : nullptr;
        const Shaders::Source source = Shaders::Write(recipe, vertex_program, pixel_program);
        const GLuint vertex = Compile(GL_VERTEX_SHADER, source.vertex), fragment = Compile(GL_FRAGMENT_SHADER, source.fragment);
        if (!vertex || !fragment) return &p;
        const GLuint program = glCreateProgram();
        glAttachShader(program, vertex);
        glAttachShader(program, fragment);
        glLinkProgram(program);
        glDeleteShader(vertex);
        glDeleteShader(fragment);
        GLint good = 0;
        glGetProgramiv(program, GL_LINK_STATUS, &good);
        if (!good)
        {
            char log[2048] = {};
            glGetProgramInfoLog(program, sizeof log, nullptr, log);
            fprintf(stderr, "OpenGL ES program failed: %s\n%s\n%s\n", log, source.vertex.c_str(), source.fragment.c_str());
            glDeleteProgram(program);
            return &p;
        }
        p.name = program;
        for (unsigned i = 0; i < Shaders::UEnd; ++i)
            if (const std::string uniform = Shaders::Name(recipe, i); !uniform.empty())
                p.uniform[i] = glGetUniformLocation(program, uniform.c_str());
        static const char *const names[] = {"position", "diffuse", "specular", "point_size", "color", "normal"};
        for (unsigned i = 0; i < AtSet; ++i) p.attribute[i] = glGetAttribLocation(program, names[i]);
        const char *const set = recipe.vertices == Shaders::Packed ? "p" : recipe.vertices == Shaders::Programmed ? "v" : "c";
        for (unsigned i = 0; AtSet + i < WhereEnd; ++i)
            p.attribute[AtSet + i] = glGetAttribLocation(program, (set + std::to_string(i)).c_str());
        const size_t vertex_constants = vertex_program ? vertex_program->unit->constants.size()
                                        : recipe.vertices == Shaders::Model ? Shaders::FixedConstants(recipe).count : 0;
        p.pixel_constants = vertex_constants;
        for (size_t i = 0, end = vertex_constants + (pixel_program ? pixel_program->unit->constants.size() : 0); i < end; ++i)
        {
            const bool pixel = i >= vertex_constants;
            p.constant_at.push_back(glGetUniformLocation(program, (Shaders::ConstantsName[pixel] + ("[" + std::to_string(pixel ? i - vertex_constants : i) + "]")).c_str()));
        }
        p.constants.assign(p.constant_at.size() * 4, 0);   // as OpenGL starts them
        gl.program = program;
        glUseProgram(program);
        for (int i = 0; i < 8; ++i)
            if (const GLint at = glGetUniformLocation(program, ("s" + std::to_string(i)).c_str()); at >= 0) glUniform1i(at, i);
        if (const GLint at = glGetUniformLocation(program, "fog_table"); at >= 0) glUniform1i(at, 2);
        return &p;
    }
    // The program of the guest's `shader`, translated once. The key is the
    // driver's; the tokens decide.
    Translated *TranslatedOf(const Gpu::Shader &shader, bool pixel)
    {
        auto same = [&](const Translated &t) {
            return t.pixel == pixel && t.tokens.size() == shader.count && !memcmp(t.tokens.data(), shader.tokens, size_t(shader.count) * 4);
        };
        auto &slot = translated_by_key[pixel][shader.key];
        if (slot && same(*slot)) return slot;
        if (shader.count < 2 || shader.count > 65536) return nullptr;
        for (auto &t : translated)
            if (same(*t)) return slot = t.get();
        translated.push_back(std::make_unique<Translated>());
        Translated &t = *(slot = translated.back().get());
        t.tokens.assign(shader.tokens, shader.tokens + shader.count);
        t.pixel = pixel;
        std::string error;
        t.good = Shaders::Translate(shader.tokens, shader.count, pixel, t.unit, error);
        if (t.good && !pixel && __builtin_popcount(t.unit.inputs) > has.attributes)
        {
            t.good = false;
            error = "more inputs than the " + std::to_string(has.attributes) + " of this GPU";
        }
        if (!t.good) fprintf(stderr, "OpenGL ES: %s program: %s\n", pixel ? "pixel" : "vertex", error.c_str());
        return &t;
    }
    // The number of the program for a recipe, with its constants added to
    // next_constants; 0 when it cannot be used.
    unsigned Programmed(const Gpu::Shader &shader, bool pixel, const Gpu::State &state, const Shaders::Unit *&unit)
    {
        Translated *t = TranslatedOf(shader, pixel);
        if (!t || !t->good) return 0;
        const Shaders::Unit &u = t->unit;
        unit = &u;
        const auto &integers = pixel ? state.ps_integers : state.vs_integers;
        const unsigned *booleans = pixel ? state.ps_booleans : state.vs_booleans;
        Translated::Made wanted;
        for (unsigned i = 0; i < 16; ++i)
        {
            if (u.integers >> i & 1) memcpy(wanted.integers[i], integers[i], sizeof wanted.integers[i]);
            if (u.booleans >> i & 1 && booleans[i]) wanted.booleans |= 1u << i;
        }
        for (const auto &made : t->made)
            if (made.booleans == wanted.booleans && !memcmp(made.integers, wanted.integers, sizeof made.integers)) wanted.number = made.number;
        if (!wanted.number)
        {
            if (variants.size() > 0xffff) return 0;
            Shaders::Variant v;
            v.unit = &u;
            for (unsigned i = 0; i < 16; ++i)
            {
                const std::string n = std::to_string(i);
                if (u.booleans >> i & 1) v.numbers += "const int kb_" + n + "=" + (wanted.booleans >> i & 1 ? "1" : "0") + ";\n";
                if (!(u.integers >> i & 1)) continue;
                v.numbers += "const ivec4 ki_" + n + "=ivec4(";
                for (unsigned c = 0; c < 4; ++c) v.numbers += (c ? "," : "") + std::to_string(wanted.integers[i][c]);
                v.numbers += ");\n";
            }
            wanted.number = unsigned(variants.size());
            variants.push_back(std::move(v));
            t->made.push_back(wanted);
        }
        const float (*const values)[4] = pixel ? state.ps_constants : state.vs_constants;
        const unsigned most = pixel ? Gpu::State::PixelConstants : Gpu::State::VertexConstants;
        const size_t at = next_constants.size();
        next_constants.resize(at + u.constants.size() * 4);
        float *out = next_constants.data() + at;
        for (const unsigned n : u.constants)
        {
            if (n < most) memcpy(out, values[n], 16);
            out += 4;
        }
        for (const auto &d : u.definitions) memcpy(next_constants.data() + at + d.at * 4, d.value, 16);
        return wanted.number;
    }
    // The constants that changed, in one call for each program.
    void ApplyConstants(Program &p, const std::vector<float> &wanted)
    {
        const size_t count = std::min(p.constant_at.size(), wanted.size() / 4);
        if (!count || !memcmp(p.constants.data(), wanted.data(), count * 16)) return;
        for (const bool pixel : {false, true})
        {
            size_t first = pixel ? p.pixel_constants : 0, last = pixel ? count : std::min(p.pixel_constants, count);
            auto same = [&](size_t i) { return !memcmp(&p.constants[i * 4], &wanted[i * 4], 16); };
            while (first < last && same(first)) ++first;
            while (first < last && same(last - 1)) --last;
            if (first == last) continue;
            memcpy(&p.constants[first * 4], &wanted[first * 4], (last - first) * 16);
            glUniform4fv(p.constant_at[first], GLsizei(last - first), &wanted[first * 4]);
        }
    }
    bool Apply(const Setup &s, const std::vector<float> &constants)
    {
        const GLuint framebuffer = target ? FramebufferOf(target->texture, depth ? depth->texture : 0) : 0;
        if (!framebuffer) return false;
        Program &p = *ProgramFor(s.recipe);
        if (!p.name) return false;
        Bind(framebuffer);
        if (gl.program != p.name) { gl.program = p.name; glUseProgram(p.name); }
        for (unsigned i = 0; i < Shaders::UEnd; ++i)
            if (p.uniform[i] >= 0 && memcmp(p.value[i], s.uniform[i], sizeof p.value[i]))
            {
                memcpy(p.value[i], s.uniform[i], sizeof p.value[i]);
                glUniform4fv(p.uniform[i], 1, s.uniform[i]);
            }
        ApplyConstants(p, constants);
        for (unsigned i = 0; i < 8; ++i)
            if (s.texture[i]) BindTexture(i, s.cube & (1u << i) ? GL_TEXTURE_CUBE_MAP : GL_TEXTURE_2D, s.texture[i]);
        if (memcmp(gl.viewport, s.viewport, sizeof gl.viewport))
        {
            memcpy(gl.viewport, s.viewport, sizeof gl.viewport);
            glViewport(s.viewport[0], s.viewport[1], s.viewport[2], s.viewport[3]);
        }
        SetScissor(s.scissored, s.scissor);
        if (gl.z_min != s.z_min || gl.z_max != s.z_max)
        {
            gl.z_min = s.z_min; gl.z_max = s.z_max;
            glDepthRangef(s.z_min, s.z_max);
        }
        SetColorMask(s.color_mask);
        Enable(DepthTest, s.depth_test);
        if (s.depth_test)
        {
            SetDepthWrite(s.depth_write);
            if (gl.depth_function != s.depth_function) { gl.depth_function = s.depth_function; glDepthFunc(s.depth_function); }
        }
        Enable(StencilTest, s.stencil_test);
        if (s.stencil_test)
        {
            SetStencilWrite(s.stencil_write);
            if (memcmp(gl.stencil, &s.stencil_function, 12))
            {
                memcpy(gl.stencil, &s.stencil_function, 12);
                glStencilFunc(s.stencil_function, GLint(s.stencil_reference), s.stencil_read);
            }
            if (memcmp(gl.stencil + 3, &s.stencil_fail, 12))
            {
                memcpy(gl.stencil + 3, &s.stencil_fail, 12);
                glStencilOp(s.stencil_fail, s.stencil_depth_fail, s.stencil_pass);
            }
        }
        Enable(Culling, s.cull);
        if (s.cull && gl.cull != s.cull) { gl.cull = s.cull; glCullFace(s.cull); }
        Enable(DepthBias, s.depth_bias);
        if (s.depth_bias && gl.bias != float(s.depth_bias)) { gl.bias = float(s.depth_bias); glPolygonOffset(0, gl.bias); }
        Enable(Blending, s.blend);
        if (s.blend)
        {
            if (memcmp(gl.blend, &s.source, 16))
            {
                memcpy(gl.blend, &s.source, 16);
                glBlendFuncSeparate(s.source, s.destination, s.source_alpha, s.destination_alpha);
            }
            if (memcmp(gl.blend + 4, &s.equation, 8))
            {
                memcpy(gl.blend + 4, &s.equation, 8);
                glBlendEquationSeparate(s.equation, s.equation_alpha);
            }
        }
        return true;
    }
    void Submit(const Setup &s, const std::vector<float> &constants, GLenum mode, const unsigned char *vertices, unsigned first, unsigned count,
                const unsigned short *indices)
    {
        if (!Apply(s, constants)) return;
        const Program &p = *ProgramFor(s.recipe);
        unsigned arrays = 0;
        for (unsigned i = 0; i < s.item_count; ++i)
        {
            const auto &item = s.items[i];
            const GLint at = p.attribute[item.where];
            if (at < 0) continue;
            arrays |= 1u << at;
            glVertexAttribPointer(GLuint(at), item.floats ? GLint(item.floats) : 4, item.floats ? GL_FLOAT : GL_UNSIGNED_BYTE,
                                  item.floats ? GL_FALSE : GL_TRUE, GLsizei(s.stride), vertices + item.offset);
        }
        for (unsigned change = arrays ^ gl.arrays; change; change &= change - 1)
        {
            const unsigned at = unsigned(__builtin_ctz(change));
            if (arrays & (1u << at)) glEnableVertexAttribArray(at);
            else glDisableVertexAttribArray(at);
        }
        gl.arrays = arrays;
        if (indices) glDrawElements(mode, GLsizei(count), GL_UNSIGNED_SHORT, indices);
        else glDrawArrays(mode, GLint(first), GLsizei(count));
        ++submitted;
        if (debug)
            if (const GLenum error = glGetError(); error != GL_NO_ERROR) fprintf(stderr, "OpenGL ES draw failed (0x%x)\n", error);
    }
    void ForgetBatch()
    {
        batch.vertices.clear();
        batch.indices.clear();
        batch.count = 0;
    }
    // Mesa keeps a copy of the vertices until the GPU has drawn them. On a GPU
    // with little memory only so many wait: 3DMark2001's point sprites are 30
    // MB of them in each picture.
    static constexpr size_t VerticesAtOnce = 8u << 20, VerticesWaiting = 16u << 20;
    struct Sent { EGLSyncKHR fence; size_t bytes; };
    std::vector<Sent> sent;
    size_t sent_bytes = 0, unsent_bytes = 0;
    PFNEGLCREATESYNCKHRPROC create_sync = nullptr;
    PFNEGLCLIENTWAITSYNCKHRPROC wait_sync = nullptr;
    PFNEGLDESTROYSYNCKHRPROC destroy_sync = nullptr;
    void CountVertices(size_t bytes)
    {
        if (!texture_budget) return;
        unsent_bytes += bytes;
        if (unsent_bytes >= VerticesAtOnce) FlushToGpu();
    }
    void FlushToGpu()
    {
        const EGLSyncKHR fence = unsent_bytes && create_sync ? create_sync(display, EGL_SYNC_FENCE_KHR, nullptr) : EGL_NO_SYNC_KHR;
        if (unsent_bytes >= VerticesAtOnce && fence == EGL_NO_SYNC_KHR) glFinish();
        else glFlush();
        if (fence != EGL_NO_SYNC_KHR) { sent.push_back({fence, unsent_bytes}); sent_bytes += unsent_bytes; }
        unsent_bytes = 0;
        size_t done = 0;
        for (; done < sent.size(); ++done)
        {
            const bool wait = sent_bytes > VerticesWaiting;
            if (wait_sync(display, sent[done].fence, 0, wait ? EGL_FOREVER_KHR : 0) == EGL_TIMEOUT_EXPIRED_KHR) break;
            destroy_sync(display, sent[done].fence);
            sent_bytes -= sent[done].bytes;
        }
        sent.erase(sent.begin(), sent.begin() + std::ptrdiff_t(done));
    }
    void FlushBatch()
    {
        if (!batch.count) return;
        batch.count = 0;   // Submit does not come back here, but its helpers might
        Submit(batch.setup, batch.constants, GL_TRIANGLES, batch.vertices.data(), 0, unsigned(batch.indices.size()), batch.indices.data());
        CountVertices(batch.vertices.size() + batch.indices.size() * 2);
        ForgetBatch();
    }
    template <class Emit> static void ForTriangles(unsigned primitive, unsigned count, Emit &&emit)
    {
        if (primitive == Gpu::TriangleList)
            for (unsigned i = 0; i + 2 < count; i += 3) emit(i, i + 1, i + 2);
        else if (primitive == Gpu::TriangleFan)
            for (unsigned i = 1; i + 1 < count; ++i) emit(0u, i, i + 1);
        else if (primitive == Gpu::TriangleStrip)
            for (unsigned i = 0; i + 2 < count; ++i)
                emit(i, i & 1 ? i + 2 : i + 1, i & 1 ? i + 1 : i + 2);
    }
    // `count` vertices with the state in `next`: `vertices` is vertex 0, the
    // ones used lie between `low` and `high`.
    void Issue(unsigned primitive, const unsigned char *vertices, unsigned stride, unsigned first, unsigned count,
               const unsigned short *indices, unsigned low, unsigned high, unsigned fill_mode)
    {
        ++draw_count;
        next.stride = stride;
        const bool triangles = primitive >= Gpu::TriangleList;
        const unsigned span = high - low + 1;
        auto index = [&](unsigned i) { return indices ? unsigned(indices[i]) : first + i; };
        if (triangles && fill_mode != 1 && fill_mode != 2 && count <= 12288 && span <= 8192)
        {
            // A few vertices out of a large buffer: only those.
            const bool sparse = span > count * 4 + 64;
            const unsigned adds = sparse ? count : span;
            if (batch.count && (batch.count + adds > 65535 || memcmp(&batch.setup, &next, sizeof next) || batch.constants != next_constants))
                FlushBatch();
            if (!batch.count) { batch.setup = next; batch.constants = next_constants; }
            const size_t at = batch.vertices.size();
            batch.vertices.resize(at + size_t(adds) * stride);
            if (sparse)
                for (unsigned i = 0; i < count; ++i)
                    memcpy(batch.vertices.data() + at + size_t(i) * stride, vertices + size_t(index(i)) * stride, stride);
            else memcpy(batch.vertices.data() + at, vertices + size_t(low) * stride, size_t(span) * stride);
            const unsigned base = batch.count;
            ForTriangles(primitive, count, [&](unsigned a, unsigned b, unsigned c) {
                for (const unsigned i : {a, b, c}) batch.indices.push_back((unsigned short)(base + (sparse ? i : index(i) - low)));
            });
            batch.count += adds;
            return;
        }
        FlushBatch();
        if (triangles && fill_mode == 2 && span <= 65536)
        {
            // Wire frames: OpenGL ES draws no outlines.
            wire.clear();
            ForTriangles(primitive, count, [&](unsigned a, unsigned b, unsigned c) {
                for (const unsigned i : {a, b, b, c, c, a}) wire.push_back((unsigned short)(index(i) - low));
            });
            if (!wire.empty())
                Submit(next, next_constants, GL_LINES, vertices + size_t(low) * stride, 0, unsigned(wire.size()), wire.data());
            CountVertices(size_t(span) * stride + wire.size() * 2);
            return;
        }
        static const GLenum modes[] = {GL_POINTS, GL_POINTS, GL_LINES, GL_LINE_STRIP, GL_TRIANGLES, GL_TRIANGLE_STRIP, GL_TRIANGLE_FAN};
        Submit(next, next_constants, triangles && fill_mode == 1 ? GL_POINTS : modes[primitive], vertices, first, count, indices);
        CountVertices(size_t(span) * stride + (indices ? size_t(count) * 2 : 0));
    }

    // The D3DRENDERSTATE_ values that are neither the shader's nor the
    // vertices' into `next`, as tools/host_vulkan.cpp maps them.
    void SetState(const unsigned *render, const int (&viewport)[4], const int *scissor, float z_min, float z_max)
    {
        static const GLenum compare[] = {GL_ALWAYS, GL_NEVER, GL_LESS, GL_EQUAL, GL_LEQUAL, GL_GREATER, GL_NOTEQUAL, GL_GEQUAL, GL_ALWAYS};
        static const GLenum stencil[] = {GL_KEEP, GL_KEEP, GL_ZERO, GL_REPLACE, GL_INCR, GL_DECR, GL_INVERT, GL_INCR_WRAP, GL_DECR_WRAP};
        static const GLenum factor[] = {GL_ONE, GL_ZERO, GL_ONE, GL_SRC_COLOR, GL_ONE_MINUS_SRC_COLOR, GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA,
                                        GL_DST_ALPHA, GL_ONE_MINUS_DST_ALPHA, GL_DST_COLOR, GL_ONE_MINUS_DST_COLOR, GL_SRC_ALPHA_SATURATE,
                                        GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA};
        memcpy(next.viewport, viewport, sizeof next.viewport);
        const int width = target->width, height = target->height;
        int left = std::clamp(viewport[0], 0, width), top = std::clamp(viewport[1], 0, height),
            right = std::clamp(viewport[0] + viewport[2], left, width), bottom = std::clamp(viewport[1] + viewport[3], top, height);
        if (scissor)
        {
            left = std::clamp(scissor[0], left, right);
            top = std::clamp(scissor[1], top, bottom);
            right = std::clamp(scissor[2], left, right);
            bottom = std::clamp(scissor[3], top, bottom);
        }
        next.scissored = left || top || right != width || bottom != height;
        if (next.scissored) { next.scissor[0] = left; next.scissor[1] = top; next.scissor[2] = right; next.scissor[3] = bottom; }
        next.z_min = z_min;
        next.z_max = z_max;
        next.recipe.round_corners = grid != 0;
        if (grid) Uniform(Shaders::UGrid, grid / float(std::max(viewport[2], 1)), grid / float(std::max(viewport[3], 1)));
        if (depth && render[7])
        {
            next.depth_test = 1;
            next.depth_write = render[14] != 0;
            next.depth_function = compare[render[23] <= 8 ? render[23] : 0];
            if (next.depth_write) depth->dirty = true;
        }
        if (depth && depth->surface.stencil_bits && render[52])
        {
            auto op = [&](unsigned v) { return stencil[v < 9 ? v : 0]; };
            next.stencil_test = 1;
            next.stencil_function = compare[render[56] <= 8 ? render[56] : 0];
            next.stencil_reference = render[57] & 255;
            next.stencil_read = render[58] & 255;
            next.stencil_write = render[59] & 255;
            next.stencil_fail = op(render[53]);
            next.stencil_depth_fail = op(render[54]);
            next.stencil_pass = op(render[55]);
            depth->dirty = true;
        }
        // Row 0 of a picture is OpenGL's lowest one, so what turns clockwise
        // on the screen turns the other way for it.
        next.cull = render[22] == 2 ? GL_FRONT : render[22] == 3 ? GL_BACK : 0;
        next.depth_bias = -int(render[47]);
        next.color_mask = render[168] & 15;
        if (render[27])
        {
            auto blend = [&](unsigned v) { return v < 14 ? factor[v] : GLenum(GL_ONE); };
            auto alpha = [&](unsigned v) {
                const GLenum f = blend(v);
                return f == GL_SRC_COLOR ? GL_SRC_ALPHA : f == GL_ONE_MINUS_SRC_COLOR ? GL_ONE_MINUS_SRC_ALPHA
                       : f == GL_DST_COLOR ? GL_DST_ALPHA : f == GL_ONE_MINUS_DST_COLOR ? GL_ONE_MINUS_DST_ALPHA : f;
            };
            auto equation = [&](unsigned v) {
                static const GLenum equations[] = {GL_FUNC_ADD, GL_FUNC_ADD, GL_FUNC_SUBTRACT, GL_FUNC_REVERSE_SUBTRACT, GL_MIN_EXT, GL_MAX_EXT};
                return v < (has.minmax ? 6u : 4u) ? equations[v] : GLenum(GL_FUNC_ADD);
            };
            // BOTHSRCALPHA and BOTHINVSRCALPHA name both factors.
            const unsigned destination = render[19] == 12 ? 6 : render[19] == 13 ? 5 : render[20];
            next.source = blend(render[19]);
            next.destination = blend(destination);
            next.source_alpha = alpha(render[206] ? render[207] : render[19]);
            next.destination_alpha = alpha(render[19] == 12 || render[19] == 13 ? destination : render[206] ? render[208] : render[20]);
            next.equation = equation(render[171]);
            next.equation_alpha = equation(render[206] ? render[209] : render[171]);
            // OpenGL ES 2 saturates only the source.
            if (next.destination == GL_SRC_ALPHA_SATURATE) next.destination = GL_ONE;
            if (next.destination_alpha == GL_SRC_ALPHA_SATURATE) next.destination_alpha = GL_ONE;
            next.blend = !(next.source == GL_ONE && next.destination == GL_ZERO && next.source_alpha == GL_ONE &&
                           next.destination_alpha == GL_ZERO && next.equation == GL_FUNC_ADD && next.equation_alpha == GL_FUNC_ADD);
            if (!next.blend)
                next.source = next.destination = next.source_alpha = next.destination_alpha = next.equation = next.equation_alpha = 0;
        }
    }
    void Uniform(unsigned at, float a, float b = 0, float c = 0, float d = 0)
    {
        float *u = next.uniform[at];
        u[0] = a; u[1] = b; u[2] = c; u[3] = d;
    }
    void Uniform(unsigned at, const Fixed::Vec &v) { memcpy(next.uniform[at], v.v, 16); }
    void Item(unsigned where, unsigned floats, unsigned offset)
    { next.items[next.item_count++] = {(unsigned char)where, (unsigned char)floats, (unsigned short)offset}; }
    // Before anything is drawn on it, the picture has to be there.
    void Prepare()
    {
        Load(*target);
        if (depth) Load(*depth);
        const int whole[4] = {0, 0, target->width, target->height};
        Mark(*target, next.scissored ? next.scissor : whole);
    }

    // ---- EGL -----------------------------------------------------------

    bool OpenDisplay(EGLDisplay with)
    {
        if (with == EGL_NO_DISPLAY || !eglInitialize(with, nullptr, nullptr)) return false;
        display = with;
        eglBindAPI(EGL_OPENGL_ES_API);
        const EGLint wanted[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_SURFACE_TYPE, 0, EGL_NONE};
        const EGLint version[] = {EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE};
        EGLConfig config = nullptr;
        EGLint count = 0;
        if (!eglChooseConfig(display, wanted, &config, 1, &count) || !count) config = nullptr;
        context = eglCreateContext(display, config, EGL_NO_CONTEXT, version);
        if (context != EGL_NO_CONTEXT && eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, context)) return true;
        CloseDisplay();
        return false;
    }
    void CloseDisplay()
    {
        if (display != EGL_NO_DISPLAY)
        {
            eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
            for (const Sent &s : sent) destroy_sync(display, s.fence);
            sent.clear();
            ForgetComing();
            if (context != EGL_NO_CONTEXT) eglDestroyContext(display, context);
            eglTerminate(display);
        }
        display = EGL_NO_DISPLAY;
        context = EGL_NO_CONTEXT;
    }
    bool OpenNode(const char *path)
    {
        node = open(path, O_RDWR | O_CLOEXEC);
        if (node < 0) return false;
        gbm = gbm_create_device(node);
        if (gbm && OpenDisplay(eglGetPlatformDisplay(EGL_PLATFORM_GBM_KHR, gbm, nullptr))) return true;
        if (gbm) gbm_device_destroy(gbm);
        close(node);
        gbm = nullptr;
        node = -1;
        return false;
    }
    static bool OnTheCpu(const char *renderer)
    { return strstr(renderer, "llvmpipe") || strstr(renderer, "softpipe") || strstr(renderer, "swrast"); }

  public:
    ~Gles() override
    {
        // The process ends: the driver may be gone already, and the system
        // takes back what the context holds.
        if (getenv("NEO98_GPU_STATS"))
            fprintf(stderr, "GLES STATS draws=%llu submitted=%llu programs=%zu texture_uploads=%llu picture_loads=%llu readbacks=%llu quick=%llu\n",
                    draw_count, submitted, programs.size(), uploads, picture_loads, readbacks, quick_readbacks);
    }
    bool Open(bool software)
    {
        const EGLContext before = eglGetCurrentContext();
        const EGLDisplay before_display = eglGetCurrentDisplay();
        const EGLSurface before_draw = eglGetCurrentSurface(EGL_DRAW), before_read = eglGetCurrentSurface(EGL_READ);
        const char *chosen = getenv("NEO98_GLES_DEVICE");   // a render node, or "software"
        const bool only_software = chosen && !strcmp(chosen, "software");
        bool open = false;
        if (only_software) setenv("LIBGL_ALWAYS_SOFTWARE", "1", 1);   // Mesa reads it when a display opens
        if (chosen && *chosen && !only_software) open = OpenNode(chosen);
        else if (!only_software)
            for (int i = 128; i < 136 && !open; ++i)
                open = OpenNode(("/dev/dri/renderD" + std::to_string(i)).c_str());
        if (open && !software && OnTheCpu(reinterpret_cast<const char *>(glGetString(GL_RENDERER)))) { CloseDisplay(); open = false; }
        if (!open && software) open = OpenDisplay(eglGetPlatformDisplay(EGL_PLATFORM_SURFACELESS_MESA, nullptr, nullptr));
        if (open) open = Start();
        if (before != EGL_NO_CONTEXT) eglMakeCurrent(before_display, before_draw, before_read, before);
        return open;
    }
    bool Start()
    {
        const char *renderer = reinterpret_cast<const char *>(glGetString(GL_RENDERER));
        const char *version = reinterpret_cast<const char *>(glGetString(GL_VERSION));
        const char *extensions = reinterpret_cast<const char *>(glGetString(GL_EXTENSIONS));
        if (!renderer || !version || !extensions) return false;
        snprintf(name, sizeof name, "OpenGL ES: %s", renderer);
        // NEO98_GLES_WITHOUT names extensions to do without, to test on a PC
        // what a smaller GPU gets.
        const char *without = getenv("NEO98_GLES_WITHOUT");
        auto listed = [](const char *list, const char *wanted) {
            const size_t n = strlen(wanted);
            for (const char *at = list; at && (at = strstr(at, wanted)); at += n)
                if ((at == list || at[-1] == ' ' || at[-1] == ',') && (!at[n] || at[n] == ' ' || at[n] == ',')) return true;
            return false;
        };
        auto extension = [&](const char *wanted) { return listed(extensions, wanted) && !listed(without, wanted); };
        // Pictures need a depth buffer with a stencil that is a texture; the
        // renderer has no other way to fill one.
        if (!extension("GL_OES_packed_depth_stencil") || !extension("GL_OES_depth_texture"))
        {
            fprintf(stderr, "%s: no depth textures\n", name);
            return false;
        }
        has.bgra = extension("GL_EXT_texture_format_BGRA8888") && extension("GL_EXT_read_format_bgra");
        has.frag_depth = extension("GL_EXT_frag_depth");
        has.derivatives = extension("GL_OES_standard_derivatives");
        // Mesa's driver for the VideoCore IV unpacks them, and keeps the packed
        // ones beside them.
        has.s3tc = extension("GL_EXT_texture_compression_s3tc") && !strstr(renderer, "VC4");
        has.max_level = extension("GL_APPLE_texture_max_level");
        has.minmax = extension("GL_EXT_blend_minmax");
        has.read_depth = extension("GL_NV_read_depth_stencil");
        has.anisotropy = extension("GL_EXT_texture_filter_anisotropic");
        has.es3 = !strncmp(version, "OpenGL ES 3", 11) && !listed(without, "ES3");
        glGetIntegerv(GL_MAX_TEXTURE_SIZE, &has.size);
        glGetIntegerv(GL_MAX_VERTEX_ATTRIBS, &has.attributes);
        glGetIntegerv(GL_MAX_VARYING_VECTORS, &has.varyings);
        glGetIntegerv(GL_MAX_VERTEX_UNIFORM_VECTORS, &has.vertex_uniforms);
        glGetFloatv(GL_ALIASED_POINT_SIZE_RANGE, has.points);
        GLint subpixel_bits = 0;
        glGetIntegerv(GL_SUBPIXEL_BITS, &subpixel_bits);
        pixel_centre = PixelCentre(subpixel_bits);
        // Mesa's driver for it cuts towards the middle of the viewport.
        grid = strstr(renderer, "VC4") ? 1.0f / float(1 << subpixel_bits) : 0;
        if (has.anisotropy) glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &has.max_anisotropy);
        if (listed(eglQueryString(display, EGL_EXTENSIONS), "EGL_KHR_fence_sync"))
        {
            create_sync = reinterpret_cast<PFNEGLCREATESYNCKHRPROC>(eglGetProcAddress("eglCreateSyncKHR"));
            wait_sync = reinterpret_cast<PFNEGLCLIENTWAITSYNCKHRPROC>(eglGetProcAddress("eglClientWaitSyncKHR"));
            destroy_sync = reinterpret_cast<PFNEGLDESTROYSYNCKHRPROC>(eglGetProcAddress("eglDestroySyncKHR"));
            if (!wait_sync || !destroy_sync) create_sync = nullptr;
        }
        // Tried on this GPU only. NEO98_GLES_COPY_FROM: how many pixels make
        // the copy worth it, 1 for a test with small pictures.
        shares = strstr(renderer, "VC4") && !listed(without, "EGL_EXT_image_dma_buf_import") && SharedPicture::Available(display);
        if (const char *from = getenv("NEO98_GLES_COPY_FROM")) share_from = strtoul(from, nullptr, 10);
        // The VideoCore IV takes its memory from the 64 to 256 MB the board
        // sets aside for it, and the screen's pictures lie there too.
        if (const char *from = getenv("NEO98_GLES_TRANSFORM_FROM")) transform_from = unsigned(strtoul(from, nullptr, 10));
        const char *budget = getenv("NEO98_GLES_TEXTURE_MB");
        texture_budget = size_t(budget ? strtoul(budget, nullptr, 10) : strstr(renderer, "VC4") ? 48 : 0) << 20;
        glDisable(GL_DITHER);
        glPixelStorei(GL_PACK_ALIGNMENT, 4);
        if (debug) fprintf(stderr, "%s\n%s\n", version, extensions);
        return glGetError() == GL_NO_ERROR;
    }

    // ---- Gpu::Backend --------------------------------------------------

    const char *Name() const override { return name; }
    unsigned Limit(Capability kind, unsigned value) const override
    {
        if (kind == Capability::Filter && !has.anisotropy) return value & ~(0x400u | 0x4000000u);
        if (kind == Capability::Anisotropy) return has.anisotropy ? std::min(value, unsigned(has.max_anisotropy)) : 1;
        if (kind == Capability::Raster && !has.frag_depth) return value & ~0x40000u;   // D3DPRASTERCAPS_WBUFFER
        return value;
    }
    bool CompressedTextures() const override { return true; }
    bool TransformAndLight() const override { return true; }
    bool SignedByteTextures() const override { return true; }
    bool DriverModel8() const override { return !getenv("NEO98_D3D_DX7_DRIVER"); }
    bool DriverModel9() const override { return DriverModel8() && !getenv("NEO98_D3D_DX8_DRIVER"); }
    bool PixelShaders() const override { return !getenv("NEO98_D3D_NO_PIXEL_SHADERS"); }
    bool VertexShaders() const override { return !getenv("NEO98_D3D_NO_VERTEX_SHADERS"); }
    // Sixteen inputs, eight sets of coordinates beside two colours and the
    // depth, and room for the 256 constants. The VideoCore IV has half of it.
    bool ShaderModel2() const override { return has.derivatives && has.attributes >= 16 && has.varyings >= 11 && has.vertex_uniforms >= 270; }
    bool VolumeTextures() const override { return false; }
    bool Glide() const override { return !getenv("NEO98_NO_GLIDE"); }

    bool Begin(const Gpu::Surface &surface, const Gpu::Surface *z) override
    {
        if (active || failed || !surface.bits || surface.width <= 0 || surface.height <= 0 || surface.width > has.size ||
            surface.height > has.size || (surface.bit_count != 16 && surface.bit_count != 24 && surface.bit_count != 32) ||
            surface.pitch < surface.width * int((surface.bit_count + 7) / 8) || !surface.r_mask || !surface.g_mask || !surface.b_mask)
            return false;
        if (z && (!z->bits || z->width < surface.width || z->height < surface.height || !z->bit_count || z->bit_count > 32 ||
                  (!z->gpu_only_depth && z->pitch < z->width * int((z->bit_count + 7) / 8)) ||
                  (z->z_bits && (z->z_bits > z->bit_count || z->z_bits + z->stencil_bits > z->bit_count)) || z->stencil_bits > 8 ||
                  (z->stencil_bits && !z->z_bits)))
            return false;
        Use use(*this);
        if (failed) return false;
        Color *c = ColorFor(surface);
        if (!c) return false;
        c->used = ++clock;
        if (c->loaded && (c->surface.generation != surface.generation || !SameLayout(c->surface, surface)))
        {
            Download(*c);
            c->loaded = c->dither = false;
        }
        if (!c->loaded) c->dither = false;
        Depth *d = nullptr;
        if (z)
        {
            d = DepthFor(*z, surface.width, surface.height);
            if (!d) return false;
            d->used = ++clock;
            if (d->loaded && !z->gpu_only_depth && d->surface.generation != z->generation &&
                !(d->filled && d->surface.generation + 1 == z->generation))
            {
                Download(*d);
                d->loaded = false;
            }
        }
        if (c != target || d != depth)
        {
            FlushBatch();
            target = c;
            depth = d;
        }
        c->surface = surface;
        if (d) { d->surface = *z; d->filled = false; }
        for (bool &t : textured) t = false;
        active = FramebufferOf(c->texture, d ? d->texture : 0) != 0;
        return active;
    }
    void Clear(unsigned flags, unsigned color, float z, unsigned stencil, const int *rects, unsigned count, const Gpu::State &state) override
    {
        if (!active) return;
        Use use(*this);
        FlushBatch();
        const int width = target->width, height = target->height;
        if (!depth) flags &= ~6u;
        // A buffer without stencil has the GPU's cleared with its depth:
        // both together are quicker.
        else if (!depth->surface.stencil_bits) flags = (flags & ~4u) | ((flags & 2) << 1);
        if (!(flags & 7)) return;
        for (unsigned i = 0; i < (count && rects ? count : 1); ++i)
        {
            int r[4];
            if (count && rects) memcpy(r, rects + i * 4, sizeof r);
            else
            {
                r[0] = state.viewport_x;
                r[1] = state.viewport_y;
                r[2] = r[0] + (state.viewport_width ? state.viewport_width : width);
                r[3] = r[1] + (state.viewport_height ? state.viewport_height : height);
            }
            r[0] = std::clamp(r[0], 0, width);
            r[1] = std::clamp(r[1], 0, height);
            r[2] = std::clamp(r[2], r[0], width);
            r[3] = std::clamp(r[3], r[1], height);
            if (r[0] == r[2] || r[1] == r[3]) continue;
            const bool whole = !r[0] && !r[1] && r[2] == width && r[3] == height;
            GLbitfield what = 0;
            if (flags & 1)
            {
                if (whole) { target->loaded = true; target->dither = false; }
                else Load(*target);
                Mark(*target, r);
                what |= GL_COLOR_BUFFER_BIT;
            }
            if (flags & 6)
            {
                if (whole && (flags & 6) == 6) depth->loaded = true;
                else Load(*depth);
                depth->dirty = true;
                what |= ((flags & 2) ? GL_DEPTH_BUFFER_BIT : 0) | ((flags & 4) ? GL_STENCIL_BUFFER_BIT : 0);
            }
            Bind(FramebufferOf(target->texture, depth ? depth->texture : 0));
            SetScissor(!whole, r);
            if (what & GL_COLOR_BUFFER_BIT)
            {
                const Fixed::Vec c = Fixed::Color(color);
                SetColorMask(15);
                glClearColor(c[0], c[1], c[2], c[3]);
            }
            if (what & GL_DEPTH_BUFFER_BIT) { SetDepthWrite(true); glClearDepthf(std::clamp(z, 0.0f, 1.0f)); }
            if (what & GL_STENCIL_BUFFER_BIT) { SetStencilWrite(255); glClearStencil(GLint(stencil & 255)); }
            glClear(what);
        }
    }
    void SetTexture(unsigned stage, const Gpu::Surface *s) override
    {
        if (stage >= 8) return;
        textured[stage] = s != nullptr;
        if (!s) return;
        bound[stage] = *s;
        fresh_texture |= 1u << stage;
    }
    void Draw(const Gpu::Draw &draw, const Gpu::State &state) override
    {
        RenderProfile::Scope profile(RenderProfile::GpuDraw);
        const auto f = Gpu::VertexLayout::Of(draw.fvf);
        const bool programmed = state.vertex_shader.tokens != nullptr;
        if (!active || failed || !draw.vertices || draw.primitive < Gpu::PointList || draw.primitive > Gpu::TriangleFan || draw.vertex_count > 1000000 ||
            (programmed ? !draw.shader_inputs || draw.stride < 16 || draw.stride > 256 || draw.stride % 16 : draw.stride < f.stride))
            return;
        unsigned count = draw.index_count, low = 0, high = 0;
        if (!draw.indices)
        {
            if (!draw.primitive_count || draw.first_vertex >= draw.vertex_count) return;
            uint64_t wanted = draw.primitive_count;
            switch (draw.primitive)
            {
            case Gpu::PointList: break;
            case Gpu::LineList: wanted *= 2; break;
            case Gpu::LineStrip: wanted += 1; break;
            case Gpu::TriangleList: wanted *= 3; break;
            default: wanted += 2; break;
            }
            count = unsigned(std::min<uint64_t>(wanted, draw.vertex_count - draw.first_vertex));
            low = draw.first_vertex;
            high = low + count - 1;
        }
        if (!count || count > 1000000) return;
        if (draw.indices)
        {
            unsigned short least = 0xffff, most = 0;
            for (unsigned i = 0; i < count; ++i)
            {
                least = std::min(least, draw.indices[i]);
                most = std::max(most, draw.indices[i]);
            }
            if (uint64_t(most) + draw.base_vertex >= draw.vertex_count) return;
            low = least;
            high = most;
        }
        Use use(*this);
        const unsigned *render = state.render;
        memset(&next, 0, sizeof next);
        next_constants.clear();
        Recipe &r = next.recipe;
        const int viewport[4] = {state.viewport_x, state.viewport_y, state.viewport_width ? state.viewport_width : target->width,
                                 state.viewport_height ? state.viewport_height : target->height};
        const float vw = float(viewport[2]), vh = float(viewport[3]);
        const Shaders::Unit *vertex_unit = nullptr, *pixel_unit = nullptr;
        if (programmed && !(r.vertex_program = (unsigned short)Programmed(state.vertex_shader, false, state, vertex_unit))) return;
        if (state.pixel_shader.tokens && !(r.pixel_program = (unsigned short)Programmed(state.pixel_shader, true, state, pixel_unit))) return;
        // The stages that matter: those that compute something, or those the
        // pixel program reads coordinates or a texture of.
        unsigned stages = 0;
        const unsigned read = pixel_unit ? pixel_unit->coordinates | pixel_unit->samplers | pixel_unit->matrices : 0;
        while (stages < 8 && (pixel_unit ? read >> stages : state.stage[stages][1] > 1)) ++stages;
        const unsigned with_coordinates = programmed ? 0 : pixel_unit ? pixel_unit->coordinates : (1u << stages) - 1;
        // Which vertices go to the GPU as they are. OpenGL ES 2 has no flat
        // shading, and what a vertex program computes is known only there.
        const bool flat = render[9] == 1 && draw.primitive != Gpu::PointList && !programmed;
        unsigned transforms = 0;
        // Vertices that come transformed carry their texture coordinates as
        // they are, whatever matrix the stage still has set.
        for (unsigned i = 0; i < stages && (!f.transformed || f.clip_space); ++i)
            if (with_coordinates >> i & 1 && state.stage[i][24] & 255)
                for (unsigned k = 0; k < 16; ++k)
                    if (state.texture[i][k] != (k % 5 == 0 ? 1.0f : 0.0f)) { transforms |= 1u << i; break; }
        unsigned sets = 0;
        for (unsigned i = 0; i < stages; ++i)
            if (with_coordinates >> i & 1 && f.texture[state.stage[i][11] & 7] >= 0) sets |= 1u << (state.stage[i][11] & 7);
        const bool raw = !programmed && f.transformed && !flat && !transforms && 4 + __builtin_popcount(sets) <= has.attributes;
        const unsigned char *vertices = draw.vertices + (draw.indices ? size_t(draw.base_vertex) * draw.stride : 0);
        // The choice must not depend on anything that differs between passes
        // over the same triangles: their depth has to be the same bit by bit.
        const bool model = !programmed && !f.transformed && !flat && high - low + 1 >= transform_from && count >= transform_from &&
                           draw.primitive >= Gpu::TriangleList && render[8] != 1 && !(render[151] && f.weights) &&
                           4 + __builtin_popcount(sets) <= has.attributes && ForTheGpu(state, stages);
        r.vertices = programmed ? Shaders::Programmed : model ? Shaders::Model : !raw ? Shaders::Packed : f.clip_space ? Shaders::Clip : Shaders::Screen;
        r.stages = (unsigned char)stages;
        r.points = draw.primitive == Gpu::PointList || (draw.primitive >= Gpu::TriangleList && render[8] == 1);
        if (render[15] && render[25] >= 1 && render[25] <= 7)
        {
            r.alpha_function = (unsigned char)render[25];
            Uniform(Shaders::UAlphaReference, float(render[24] & 255));
        }
        r.add_specular = render[29] != 0;
        if (render[28])
        {
            r.fog = (unsigned char)(1 + (render[35] <= 3 ? render[35] : 0));
            Uniform(Shaders::UFogColor, Fixed::Color(render[34]));
            const float start = Fixed::Float(render[36]), end = Fixed::Float(render[37]);
            if (r.fog > 1) Uniform(Shaders::UFog, 1 / std::max(end - start, 1e-6f), end, Fixed::Float(render[38]));
        }
        r.w_buffer = depth && render[7] == 2 && has.frag_depth;
        if (r.w_buffer)
            Uniform(Shaders::UWRange, state.w_near, 1 / std::max((state.w_far > state.w_near ? state.w_far : state.w_near + 1) - state.w_near, 1e-6f));
        bool factor = false, second = r.add_specular || r.fog == 1 || (pixel_unit && pixel_unit->colors & 2);
        for (unsigned i = 0; i < stages; ++i)
        {
            const unsigned *s = state.stage[i];
            auto &stage = r.stage[i];
            if (pixel_unit)
            {
                if (pixel_unit->matrices >> i & 1)
                    Uniform(Shaders::UBump + i, Fixed::Float(s[7]), Fixed::Float(s[8]), Fixed::Float(s[9]), Fixed::Float(s[10]));
                if (pixel_unit->luminance >> i & 1) Uniform(Shaders::ULuminance + i, Fixed::Float(s[22]), Fixed::Float(s[23]));
            }
            else
            {
                const Gpu::StageOperation color(state, i, false, textured[i]), alpha(state, i, true, textured[i]);
                stage.op = (unsigned char)color.op; stage.arg1 = (unsigned char)color.arg1; stage.arg2 = (unsigned char)color.arg2;
                stage.alpha_op = (unsigned char)alpha.op; stage.alpha_arg1 = (unsigned char)alpha.arg1; stage.alpha_arg2 = (unsigned char)alpha.arg2;
                for (const unsigned arg : {color.arg1, color.arg2, alpha.arg1, alpha.arg2})
                {
                    factor |= (arg & 15) == 3;
                    second |= (arg & 15) == 4;
                }
                factor |= color.op == 14 || alpha.op == 14;
                if (color.op == 22 || color.op == 23)
                {
                    Uniform(Shaders::UBump + i, Fixed::Float(s[7]), Fixed::Float(s[8]), Fixed::Float(s[9]), Fixed::Float(s[10]));
                    if (color.op == 23) Uniform(Shaders::ULuminance + i, Fixed::Float(s[22]), Fixed::Float(s[23]));
                }
            }
            const unsigned set = s[11] & 7;
            if (raw && pixel_unit && pixel_unit->coordinates >> i & 1)
            {
                stage.set = (unsigned char)set;
                stage.size = f.texture[set] >= 0 ? (unsigned char)f.texture_size[set] : 0;
            }
            if (!textured[i] || bound[i].slices || (pixel_unit && !(pixel_unit->samplers >> i & 1))) continue;
            const Resolved found = Resolve(i, s, render[41] != 0);
            if (!found.good) return;
            stage.kind = bound[i].faces ? Shaders::Cube : Shaders::Flat;
            if (!pixel_unit && bound[i].color_key && render[41]) stage.flags |= Shaders::ColorKey;
            // Texture::Decode makes them bytes from 0 to 255.
            if (pixel_unit && bound[i].bump) stage.is_signed = bound[i].SignedBytes() ? 4 : 2;
            if (found.opaque) stage.flags |= Shaders::Opaque;
            if ((s[13] ? s[13] : s[12]) == 4) stage.flags |= Shaders::BorderU;
            if ((s[14] ? s[14] : s[12]) == 4) stage.flags |= Shaders::BorderV;
            if ((stage.flags & (Shaders::BorderU | Shaders::BorderV)) && s[16] >= 2)
            {
                stage.flags |= Shaders::SoftBorder;
                next.uniform[Shaders::ULuminance + i][2] = float(found.width);
                next.uniform[Shaders::ULuminance + i][3] = float(found.height);
            }
            if (const float bias = Fixed::Float(s[19]); bias != 0 && found.levels > 1)
            {
                stage.flags |= Shaders::Biased;
                next.uniform[i < 4 ? Shaders::UBiasLow : Shaders::UBiasHigh][i & 3] = std::clamp(bias, -16.0f, 16.0f);
            }
            const unsigned projected = (s[24] & 256) ? s[24] & 255 : 0;
            if (stage.kind == Shaders::Flat && projected >= 1 && projected <= 4) stage.divisor = (unsigned char)projected;
            if (!raw) continue;
            stage.set = (unsigned char)set;
            stage.size = f.texture[set] >= 0 ? (unsigned char)f.texture_size[set] : 0;
            // The divisor of a set that does not carry it is one or nothing.
            if (stage.divisor > stage.size) stage.divisor = 0;
            if (stage.divisor)
            {
                const unsigned char *at = vertices + size_t(low) * draw.stride + f.texture[set] + (stage.divisor - 1) * 4;
                const unsigned char *const end = vertices + size_t(high) * draw.stride + draw.stride;
                float one, other;
                memcpy(&one, at, 4);
                bool same = true;
                for (at += draw.stride; same && at < end; at += draw.stride)
                {
                    memcpy(&other, at, 4);
                    same = other == one;
                }
                if (same && one == 1) stage.divisor = 0;
                else if (same && !pixel_unit) stage.flags |= Shaders::DivideEarly;
            }
        }
        if (factor) Uniform(Shaders::UFactor, Fixed::Color(render[60]));
        SetState(render, viewport, render[174] ? state.scissor : nullptr, state.z_min, state.z_max);
        Prepare();
        if (render[26]) target->dither = true;
        const bool w_depth = (state.projection[15] == 0 && state.projection[11] != 0) || state.w_far > 1;
        if (programmed)
        {
            if (r.fog > 1) r.depth = Shaders::DepthZ;
            r.diffuse = 1;
            r.specular = second;
            // Half a pixel, as far as pixel_centre goes.
            Uniform(Shaders::UScreen, 2 * pixel_centre / vw, 2 * pixel_centre / vh, has.points[0], has.points[1]);
            for (unsigned i = 0; i < 16 && i * 16 < draw.stride; ++i)
                if (vertex_unit->inputs >> i & 1) Item(AtSet + i, 4, i * 16);
            Issue(draw.primitive, vertices, draw.stride, draw.first_vertex, count, draw.indices, low, high, render[8]);
            return;
        }
        if (raw)
        {
            if (r.fog > 1) r.depth = f.clip_space || !w_depth ? Shaders::DepthZ : Shaders::DepthW;
            if (!f.clip_space)
                Uniform(Shaders::UScreen, 2 / vw, 2 / vh, (pixel_centre - float(viewport[0])) * 2 / vw - 1, (pixel_centre - float(viewport[1])) * 2 / vh - 1);
            Item(AtPosition, 4, 0);
            r.diffuse = f.diffuse >= 0;
            if (r.diffuse) Item(AtDiffuse, 0, unsigned(f.diffuse));
            r.specular = f.specular >= 0 && second;
            if (r.specular) Item(AtSpecular, 0, unsigned(f.specular));
            r.point_size = r.points && f.point_size >= 0;
            if (r.point_size) Item(AtPointSize, 1, unsigned(f.point_size));
            for (unsigned set = 0; set < 8; ++set)
                if (sets & (1u << set)) Item(AtSet + set, f.texture_size[set], unsigned(f.texture[set]));
            Issue(draw.primitive, vertices, draw.stride, draw.first_vertex, count, draw.indices, low, high, render[8]);
            return;
        }
        unsigned coordinates = with_coordinates;
        for (unsigned i = 0; i < stages && !pixel_unit; ++i)
            if (r.stage[i].kind == Shaders::NoTexture) coordinates &= ~(1u << i);
        if (model)
        {
            const Setup before = next;
            const size_t constants = next_constants.size();
            Transform(state, f, stages, coordinates, transforms, second, vw, vh);
            if (ProgramFor(r)->name)
            {
                Issue(draw.primitive, vertices, draw.stride, draw.first_vertex, count, draw.indices, low, high, render[8]);
                return;
            }
            // Too much for this GPU.
            next = before;
            r.vertices = Shaders::Packed;
            next_constants.erase(next_constants.begin(), next_constants.end() - std::ptrdiff_t(constants));
        }
        Convert(draw, state, f, count, flat, stages, coordinates, transforms, second, vw, vh);
    }
    // Whether Transform knows the lights and the generated coordinates.
    static bool ForTheGpu(const Gpu::State &state, unsigned stages)
    {
        unsigned lights = 0;
        if (state.render[137])
            for (const auto &l : state.lights) lights += l.enabled && l.type >= 1 && l.type <= 3;
        for (unsigned i = 0; i < stages; ++i)
            if (state.stage[i][11] >> 16 > 3) return false;
        return lights <= Shaders::Fixed::MostLights;
    }
    // The recipe, the constants and the vertices of a draw the GPU transforms
    // and lights (Shaders::FixedConstants), with what Convert of vulkan_fixed.h
    // works out for each vertex.
    void Transform(const Gpu::State &state, const Gpu::VertexLayout &f, unsigned stages, unsigned coordinates, unsigned transforms,
                   bool second, float vw, float vh)
    {
        Recipe &r = next.recipe;
        Shaders::Fixed &fixed = r.fixed;
        const unsigned *render = state.render;
        const bool lighting = render[137] != 0;
        const float *p = state.projection;
        if (r.fog > 1) r.depth = p[15] == 0 && p[11] != 0 ? Shaders::DepthEye : Shaders::DepthZ;
        const unsigned vertex_fog = second && render[28] && !render[35] ? render[140] : 0;
        fixed.fog = (unsigned char)(vertex_fog ? vertex_fog == 3 ? 3 : vertex_fog == 1 ? 1 : 2 : 0);
        fixed.range_fog = fixed.fog && render[48];
        bool normals = lighting;
        for (unsigned i = 0; i < stages; ++i)
        {
            auto &stage = r.stage[i];
            if (!(coordinates >> i & 1)) continue;
            const unsigned index = state.stage[i][11];
            stage.generated = (unsigned char)(index >> 16);
            stage.moved = transforms >> i & 1;
            stage.set = index & 7;
            stage.size = !stage.generated && f.texture[index & 7] >= 0 ? (unsigned char)f.texture_size[index & 7] : 0;
            normals |= stage.generated & 1;
        }
        fixed.normal = normals && f.normal >= 0;
        fixed.normalize = fixed.normal && render[143];
        const Fixed::Vec white = {{1, 1, 1, 1}};
        Fixed::Vec emissive, ambient, diffuse, specular, ambient_light = Fixed::Color(render[139]);
        unsigned lights[Shaders::Fixed::MostLights] = {};
        if (lighting)
        {
            // A colour the vertex does not carry is the material's; one that
            // comes from the vertex is multiplied there.
            auto from = [&](unsigned state_number, const float *material, unsigned char &source, Fixed::Vec &value) {
                const unsigned wanted = render[141] ? render[state_number] : 0;
                source = wanted == 1 && f.diffuse >= 0 ? 1 : wanted == 2 && f.specular >= 0 ? 2 : 0;
                value = source ? white : Fixed::Load(material);
            };
            from(145, state.material.diffuse, fixed.diffuse_from, diffuse);
            from(147, state.material.ambient, fixed.ambient_from, ambient);
            from(148, state.material.emissive, fixed.emissive_from, emissive);
            fixed.highlights = second && render[29];
            if (fixed.highlights) from(146, state.material.specular, fixed.specular_from, specular);
            fixed.local_viewer = fixed.highlights && render[142];
            fixed.lighting = 1;
            for (unsigned i = 0; i < Gpu::State::Lights; ++i)
            {
                const auto &l = state.lights[i];
                if (!l.enabled || l.type < 1 || l.type > 3) continue;
                lights[fixed.lights] = i;
                fixed.light[fixed.lights++] = (unsigned char)l.type;
                if (l.type == 3) ambient_light = Fixed::Add(ambient_light, Fixed::Load(l.ambient));
            }
        }
        const unsigned sources = 1u << fixed.diffuse_from | 1u << fixed.ambient_from | 1u << fixed.emissive_from | 1u << fixed.specular_from;
        fixed.diffuse = f.diffuse >= 0 && (!lighting || sources & 2);
        fixed.specular = f.specular >= 0 && (lighting ? sources & 4 : second);
        r.diffuse = lighting || fixed.diffuse;
        r.specular = second && (lighting || fixed.specular || fixed.fog);
        if (render[136])
            for (unsigned i = 0; i < 6; ++i) r.planes += render[152] >> i & 1;

        const Shaders::FixedConstants at(r);
        next_constants.insert(next_constants.begin(), size_t(at.count) * 4, 0.0f);
        auto put = [&](unsigned where, const Fixed::Vec &v) { memcpy(&next_constants[size_t(where) * 4], v.v, 16); };
        auto column = [](const float *m, unsigned j) { return Fixed::Vec{{m[j], m[4 + j], m[8 + j], m[12 + j]}}; };
        float world_view[16], clip[16];
        Fixed::Multiply(state.world[0], state.view, world_view);
        Fixed::Multiply(world_view, state.projection, clip);
        // As the other vertices come out: moved by pixel_centre, y down, and z
        // from -w to w.
        const Fixed::Vec x = column(clip, 0), y = column(clip, 1), z = column(clip, 2), w = column(clip, 3);
        put(at.Clip, Fixed::Add(x, Fixed::Mul(w, 2 * pixel_centre / vw)));
        put(at.Clip + 1, Fixed::Add(Fixed::Mul(y, -1), Fixed::Mul(w, 2 * pixel_centre / vh)));
        put(at.Clip + 2, Fixed::Add(Fixed::Mul(z, 2), Fixed::Mul(w, -1)));
        put(at.Clip + 3, w);
        for (unsigned j = 0; j < 3 && at.eye; ++j) put(at.eye + j, column(world_view, j));
        for (unsigned axis = 0; axis < 3 && at.normal; ++axis)
        {
            Fixed::Vec basis;
            basis[axis] = 1;
            const Fixed::Vec n = Fixed::TransformNormal(basis, world_view);
            for (unsigned j = 0; j < 3; ++j) next_constants[(at.normal + j) * 4 + axis] = n[j];
        }
        if (lighting)
        {
            Fixed::Vec base = fixed.emissive_from ? Fixed::Vec{} : emissive;
            if (!fixed.ambient_from) base = Fixed::Add(base, Fixed::Product(ambient_light, ambient));
            base[3] = diffuse[3];
            put(at.base, base);
            if (at.ambient) put(at.ambient, ambient_light);
            if (at.highlight) { specular[3] = state.material.power; put(at.highlight, specular); }
        }
        for (unsigned i = 0; i < fixed.lights; ++i)
        {
            const auto &l = state.lights[lights[i]];
            const auto &where = at.light[i];
            Fixed::Vec direction;
            memcpy(direction.v, l.direction, 12);
            direction = Fixed::Normal(Fixed::Transform(direction, state.view));
            direction[3] = 0;
            put(where.diffuse, Fixed::Product(Fixed::Load(l.diffuse), diffuse));
            if (where.specular) put(where.specular, Fixed::Load(l.specular));
            if (l.type == 3) { put(where.at, Fixed::Mul(direction, -1)); continue; }
            Fixed::Vec place = Fixed::Transform({{l.position[0], l.position[1], l.position[2], 1}}, state.view);
            place[3] = l.range > 0 ? l.range : 1e30f;
            put(where.at, place);
            put(where.ambient, Fixed::Product(Fixed::Load(l.ambient), ambient));
            put(where.attenuation, {{l.attenuation[0], l.attenuation[1], l.attenuation[2], 0}});
            if (l.type != 2) continue;
            const float outer = std::cos(l.phi * 0.5f), inner = std::cos(l.theta * 0.5f);
            direction[3] = outer;
            put(where.direction, direction);
            put(where.cone, {{1 / std::max(inner - outer, 1e-6f), l.falloff, 0, 0}});
        }
        if (at.fog)
        {
            const float start = Fixed::Float(render[36]), end = Fixed::Float(render[37]);
            put(at.fog, {{1 / std::max(end - start, 1e-6f), end, Fixed::Float(render[38]), 0}});
        }
        for (unsigned i = 0, n = 0; i < 6 && n < r.planes; ++i)
            if (render[152] >> i & 1)
            {
                Fixed::Vec plane;
                for (unsigned k = 0; k < 4; ++k)
                    for (unsigned j = 0; j < 4; ++j) plane[k] += state.world[0][k * 4 + j] * state.clip_plane[i][j];
                put(at.planes + n++, plane);
            }
        for (unsigned i = 0; i < stages; ++i)
            for (unsigned j = 0; j < 4 && at.texture[i]; ++j) put(at.texture[i] + j, column(state.texture[i], j));

        Item(AtPosition, 3, 0);
        if (fixed.normal) Item(AtNormal, 3, unsigned(f.normal));
        if (fixed.diffuse) Item(AtDiffuse, 0, unsigned(f.diffuse));
        if (fixed.specular) Item(AtSpecular, 0, unsigned(f.specular));
        unsigned carried = 0;
        for (unsigned i = 0; i < stages; ++i)
            if (r.stage[i].size && !(carried >> r.stage[i].set & 1))
            {
                carried |= 1u << r.stage[i].set;
                Item(AtSet + r.stage[i].set, r.stage[i].size, unsigned(f.texture[r.stage[i].set]));
            }
    }
    // Vertices the CPU transforms and lights (vulkan_fixed.h), and those whose
    // colour or coordinates it has to change.
    void Convert(const Gpu::Draw &draw, const Gpu::State &state, const Gpu::VertexLayout &f, unsigned count, bool flat, unsigned stages,
                 unsigned coordinates, unsigned transforms, bool second, float vw, float vh)
    {
        Recipe &r = next.recipe;
        const unsigned *render = state.render;
        converted.clear();
        converted.reserve(count);
        index_data.clear();
        const bool indexed = draw.indices && !flat;
        if (indexed) vertex_remap.assign(size_t(draw.vertex_count), ~0u);
        std::unique_ptr<Fixed::Prepared> prepared;
        if (!f.transformed) prepared = std::make_unique<Fixed::Prepared>(state);
        for (unsigned i = 0; i < count; ++i)
        {
            const unsigned index = draw.indices ? unsigned(draw.indices[i]) + draw.base_vertex : i + draw.first_vertex;
            if (indexed)
            {
                if (vertex_remap[index] == ~0u) vertex_remap[index] = unsigned(converted.size());
                index_data.push_back((unsigned short)vertex_remap[index]);
                if (vertex_remap[index] != converted.size()) continue;
            }
            converted.push_back(Fixed::Convert(draw.vertices + size_t(index) * draw.stride, f, state, target->width, target->height,
                                               prepared.get(), stages, transforms));
        }
        unsigned primitive = draw.primitive;
        if (flat)
        {
            flat_vertices.clear();
            auto emit = [&](unsigned first, unsigned vertex) {
                flat_vertices.push_back(converted[vertex]);
                flat_vertices.back().color = converted[first].color;
                flat_vertices.back().specular = converted[first].specular;
            };
            if (primitive >= Gpu::TriangleList)
                // The first vertex of a triangle gives its colour, also in
                // the middle of a fan and in a strip.
                ForTriangles(primitive, count, [&](unsigned a, unsigned b, unsigned c) { emit(a, a); emit(a, b); emit(a, c); });
            else
                for (unsigned i = 0; i + 1 < count; i += primitive == Gpu::LineList ? 2 : 1) { emit(i, i); emit(i, i + 1); }
            converted.swap(flat_vertices);
            primitive = primitive >= Gpu::TriangleList ? Gpu::TriangleList : Gpu::LineList;
        }
        if (converted.empty()) return;
        // Position and colours, then the floats this pipeline uses, four to
        // an attribute.
        r.diffuse = 1;
        r.specular = second;
        if (r.fog > 1) { r.depth = Shaders::DepthPacked; ++r.floats; }
        if (r.points) { r.point_size = 1; ++r.floats; }
        unsigned planes[6];
        if (!f.transformed && render[136])
            for (unsigned i = 0; i < 6; ++i)
                if (render[152] & (1u << i)) planes[r.planes++] = i;
        r.floats += r.planes;
        for (unsigned i = 0; i < stages; ++i)
        {
            auto &stage = r.stage[i];
            if (!(coordinates >> i & 1)) continue;
            stage.set = r.floats;
            stage.size = (unsigned char)(r.pixel_program ? 4 : Shaders::Detail::Direct3DPipeline::Coordinates(stage));
            r.floats += stage.size;
        }
        Item(AtPosition, 4, 0);
        Item(AtDiffuse, 0, 16);
        if (second) Item(AtSpecular, 0, 20);
        const unsigned start = second ? 24 : 20, stride = start + r.floats * 4;
        for (unsigned i = 0; i < r.floats; i += 4) Item(AtSet + i / 4, std::min(r.floats - i, 4u), start + i * 4);
        packed.resize(converted.size() * stride);
        unsigned char *out = packed.data();
        auto color = [](const Fixed::Vec &v) {
            auto part = [&](unsigned i) { return unsigned(std::clamp(v[i], 0.0f, 1.0f) * 255 + 0.5f); };
            return part(3) << 24 | part(0) << 16 | part(1) << 8 | part(2);
        };
        // Convert moves by half a pixel, this renderer by pixel_centre.
        const float back_x = f.clip_space ? 0 : (0.5f - pixel_centre) * 2 / vw, back_y = f.clip_space ? 0 : (0.5f - pixel_centre) * 2 / vh;
        for (const auto &v : converted)
        {
            const float position[] = {v.position[0] - v.position[3] * back_x, v.position[1] - v.position[3] * back_y, v.position[2], v.position[3]};
            const unsigned colors[] = {color(v.color), color(v.specular)};
            memcpy(out, position, 16);
            memcpy(out + 16, colors, start - 16);
            float floats[8 + 8 * 4];
            unsigned n = 0;
            if (r.depth) floats[n++] = v.depth;
            if (r.points) floats[n++] = std::clamp(v.point_size, has.points[0], has.points[1]);
            for (unsigned i = 0; i < r.planes; ++i) floats[n++] = v.clip[planes[i]];
            for (unsigned i = 0; i < stages; ++i)
            {
                const auto &stage = r.stage[i];
                if (!(coordinates >> i & 1)) continue;
                const Fixed::Vec &t = v.tex[i];
                floats[n++] = t[0];
                floats[n++] = t[1];
                if (r.pixel_program) { floats[n++] = t[2]; floats[n++] = t[3]; }
                else if (stage.kind == Shaders::Cube) floats[n++] = t[2];
                else if (stage.divisor) floats[n++] = t[stage.divisor - 1u] != 0 ? t[stage.divisor - 1u] : 1;
            }
            memcpy(out + start, floats, n * 4);
            out += stride;
        }
        const unsigned last = unsigned(converted.size()) - 1;
        if (indexed) Issue(primitive, packed.data(), stride, 0, count, index_data.data(), 0, last, render[8]);
        else Issue(primitive, packed.data(), stride, 0, unsigned(converted.size()), nullptr, 0, last, render[8]);
    }
    void DrawGlide(unsigned primitive, const Gpu::GlideVertex *vertices, unsigned count, const Gpu::GlideState &g) override
    {
        if (!active || failed || !Glide() || !vertices || !count || count > 1000000 ||
            (primitive != Gpu::PointList && primitive != Gpu::LineList && primitive != Gpu::TriangleList))
            return;
        Use use(*this);
        memset(&next, 0, sizeof next);
        next_constants.clear();
        Recipe &r = next.recipe;
        r.vertices = Shaders::Glide;
        r.points = primitive == Gpu::PointList;
        const unsigned color[] = {g.color_function, g.color_factor, g.color_local, g.color_other};
        const unsigned alpha[] = {g.alpha_function, g.alpha_factor, g.alpha_local, g.alpha_other};
        for (unsigned i = 0; i < 4; ++i)
        {
            r.color[i] = (unsigned char)color[i];
            r.alpha[i] = (unsigned char)alpha[i];
        }
        r.color_invert = g.color_invert;
        r.alpha_invert = g.alpha_invert;
        r.chroma_key = g.chroma_key;
        r.alpha_mask = g.alpha_bit_test;
        r.alpha_function = g.alpha_test & 7;
        r.fog_mode = (unsigned char)(g.fog_mode & 255);
        if (r.fog_mode > 4) r.fog_mode = 2;
        r.fog_flags = (unsigned char)((g.fog_mode >> 8) & 3);
        r.depth_mode = (unsigned char)(depth ? g.depth_mode : 0);
        r.w_buffer = has.frag_depth;
        for (unsigned i = 0; i < 2; ++i)
        {
            const auto &t = g.tmu[i];
            auto &unit = r.tmu[i];
            unit.rgb_function = (unsigned char)t.rgb_function;
            unit.rgb_factor = (unsigned char)t.rgb_factor;
            unit.alpha_function = (unsigned char)t.alpha_function;
            unit.alpha_factor = (unsigned char)t.alpha_factor;
            unit.rgb_invert = t.rgb_invert;
            unit.alpha_invert = t.alpha_invert;
            Uniform(Shaders::UDetail0 + i, float(t.detail_bias), std::exp2(float(t.detail_scale)) / 255, t.detail_max);
            if (!t.textured || !textured[i]) continue;
            auto divisor = [&](unsigned v) { return i ? vertices[v].q1 : vertices[v].q0; };
            const float one = divisor(0);
            bool same = true;
            for (unsigned v = 1; same && v < count; ++v) same = divisor(v) == one;
            // Without a divisor the card reads nothing.
            if (same && one == 0) continue;
            unsigned stage[Gpu::State::StageStates] = {};
            stage[13] = t.clamp_s ? 3 : 1;
            stage[14] = t.clamp_t ? 3 : 1;
            stage[16] = t.mag_bilinear ? 2 : 1;
            stage[17] = t.min_bilinear ? 2 : 1;
            stage[18] = t.mipmap ? 2 : 1;
            const Resolved found = Resolve(i, stage, false);
            if (!found.good) return;
            unit.textured = 1;
            unit.mipmapped = t.mipmap != 0 && found.levels > 1;
            unit.divide_early = same;
            const float w = float(std::max(t.width, 1)), h = float(std::max(t.height, 1));
            // The card chose the level at the program's resolution; the
            // target has more pixels in each direction.
            Uniform(Shaders::UScale0 + i, (w >= h ? 1 : h / w) / 256, (h >= w ? 1 : w / h) / 256,
                    t.lod_bias + (g.scale > 1 ? std::log2(g.scale) : 0));
            next.uniform[Shaders::USize][i * 2] = float(found.width);
            next.uniform[Shaders::USize][i * 2 + 1] = float(found.height);
            unit.slopes = !has.derivatives && Shaders::WantsLevel(unit);
        }
        if (r.fog_mode == 2)
        {
            if (!fog_ready || memcmp(fog_table, g.fog_table, sizeof fog_table))
            {
                FlushBatch();
                memcpy(fog_table, g.fog_table, sizeof fog_table);
                if (!fog_texture) fog_texture = MakePicture(64, 1, GL_LUMINANCE, GL_UNSIGNED_BYTE);
                BindTexture(0, GL_TEXTURE_2D, fog_texture);
                glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
                glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 64, 1, GL_LUMINANCE, GL_UNSIGNED_BYTE, fog_table);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                fog_ready = true;
            }
            next.texture[2] = fog_texture;
        }
        Uniform(Shaders::UConstant, Fixed::Color(g.constant_color));
        Uniform(Shaders::UOther, Fixed::Color(g.constant_split ? g.constant_other : g.constant_color));
        Uniform(Shaders::UFogColor, Fixed::Color(g.fog_color));
        Uniform(Shaders::UAlphaReference, float(g.alpha_reference & 255));
        Uniform(Shaders::UChroma, float((g.chroma_value >> 16) & 255), float((g.chroma_value >> 8) & 255), float(g.chroma_value & 255));
        Uniform(Shaders::UDepth, float(g.depth_bias), std::clamp(g.scale, has.points[0], has.points[1]));
        Uniform(Shaders::UScreen, g.scale * 2 / float(target->width), g.scale * 2 / float(target->height), -1, -1);
        unsigned render[Gpu::State::RenderStates] = {};
        render[7] = g.depth_mode != 0;
        render[14] = g.depth_mask;
        render[23] = (g.depth_function & 7) + 1;
        render[22] = 1;
        render[168] = (g.rgb_mask ? 7 : 0) | (g.alpha_mask ? 8 : 0);
        auto blend = [](unsigned v, bool destination) {
            // GR_BLEND_ to D3DBLEND_, with separate colour and alpha factors.
            static const unsigned factors[] = {1, 5, 9, 7, 2, 6, 10, 8};
            if (v == 2) return destination ? 3u : 9u;
            if (v == 6) return destination ? 4u : 10u;
            if (v == 15) return destination ? 3u : 11u;
            return v < 8 ? factors[v] : 1u;
        };
        render[27] = !(g.rgb_source == 4 && g.rgb_destination == 0 && g.alpha_source == 4 && g.alpha_destination == 0);
        render[19] = blend(g.rgb_source, false);
        render[20] = blend(g.rgb_destination, true);
        render[206] = 1;
        render[207] = blend(g.alpha_source, false);
        render[208] = blend(g.alpha_destination, true);
        SetState(render, {0, 0, target->width, target->height}, g.clip, 0, 1);
        Prepare();
        Item(AtPosition, 4, offsetof(Gpu::GlideVertex, x));
        Item(AtColor, 4, offsetof(Gpu::GlideVertex, r));
        Item(AtSet, 3, offsetof(Gpu::GlideVertex, s0));
        Item(AtSet + 1, 3, offsetof(Gpu::GlideVertex, s1));
        if (!r.tmu[0].slopes && !r.tmu[1].slopes)
        {
            Issue(primitive, reinterpret_cast<const unsigned char *>(vertices), sizeof(Gpu::GlideVertex), 0, count, nullptr, 0, count - 1, 0);
            return;
        }
        const unsigned stride = sizeof(Gpu::GlideVertex) + sizeof(float[2][4]);
        packed.resize(size_t(count) * stride);
        for (unsigned v = 0; v < count; ++v)
        {
            float slopes[2][4] = {};
            for (unsigned i = 0; i < 2 && primitive == Gpu::TriangleList && v - v % 3 + 2 < count; ++i)
                if (r.tmu[i].slopes) Slopes(vertices + (v - v % 3), v % 3, i, r.tmu[i].divide_early, g.scale, slopes[i]);
            memcpy(packed.data() + size_t(v) * stride, vertices + v, sizeof(Gpu::GlideVertex));
            memcpy(packed.data() + size_t(v) * stride + sizeof(Gpu::GlideVertex), slopes, sizeof slopes);
        }
        for (unsigned i = 0; i < 2; ++i)
            if (r.tmu[i].slopes) Item(AtSet + 2 + i, 4, unsigned(sizeof(Gpu::GlideVertex) + i * sizeof(float[4])));
        Issue(primitive, packed.data(), stride, 0, count, nullptr, 0, count - 1, 0);
    }
    // How fast s/q and t/q change to the right and downwards at a corner of a
    // triangle, times the square of q: that is linear on the screen, so it can
    // go through a varying. With one q for all it is divided here.
    static void Slopes(const Gpu::GlideVertex *corners, unsigned at, unsigned unit, bool divided, float scale, float (&out)[4])
    {
        struct { float s, t, q; } c[3];
        for (unsigned i = 0; i < 3; ++i)
            if (unit) c[i] = {corners[i].s1, corners[i].t1, corners[i].q1};
            else c[i] = {corners[i].s0, corners[i].t0, corners[i].q0};
        const float x1 = corners[1].x - corners[0].x, y1 = corners[1].y - corners[0].y;
        const float x2 = corners[2].x - corners[0].x, y2 = corners[2].y - corners[0].y;
        const float area = (x1 * y2 - x2 * y1) * scale;
        if (area == 0) return;
        auto right = [&](float a, float b, float d) { return ((b - a) * y2 - (d - a) * y1) / area; };
        auto down = [&](float a, float b, float d) { return ((d - a) * x1 - (b - a) * x2) / area; };
        const auto &v = c[at];
        const float by = divided ? 1 / (v.q * v.q) : 1;
        const float qx = right(c[0].q, c[1].q, c[2].q), qy = down(c[0].q, c[1].q, c[2].q);
        out[0] = (right(c[0].s, c[1].s, c[2].s) * v.q - v.s * qx) * by;
        out[1] = (right(c[0].t, c[1].t, c[2].t) * v.q - v.t * qx) * by;
        out[2] = (down(c[0].s, c[1].s, c[2].s) * v.q - v.s * qy) * by;
        out[3] = (down(c[0].t, c[1].t, c[2].t) * v.q - v.t * qy) * by;
    }
    void End() override { active = false; }
    void Flush() override
    {
        Use use(*this);
        FlushBatch();
        FlushToGpu();
    }
    void Sync(const Gpu::Surface &surface, bool will_write) override
    {
        if (!surface.bits) return;
        bool known = false;
        for (auto &c : colors) known |= c->surface.bits == surface.bits;
        for (auto &d : depths) known |= d->surface.bits == surface.bits;
        if (known)
        {
            Use use(*this);
            for (auto &c : colors)
                if (c->surface.bits == surface.bits)
                {
                    Download(*c);
                    if (will_write) c->loaded = false;
                }
            for (auto &d : depths)
                if (d->surface.bits == surface.bits && !d->surface.gpu_only_depth)
                {
                    Download(*d);
                    if (will_write) d->loaded = false;
                }
        }
        if (will_write) StaleTextures(surface.bits);
    }
    void Discard(const Gpu::Surface &surface) override
    {
        if (!surface.bits) return;
        for (auto &c : colors)
            if (c->surface.bits == surface.bits)
            {
                // What waits to be drawn on it need not be, but for its depths.
                if (c.get() == target && depth) { Use use(*this); FlushBatch(); }
                else if (c.get() == target) ForgetBatch();
                c->loaded = c->dirty = c->dither = false;
            }
        for (auto &d : depths)
            if (d->surface.bits == surface.bits && !d->surface.gpu_only_depth)
            {
                if (d.get() == depth) { Use use(*this); FlushBatch(); }
                d->loaded = d->dirty = false;
            }
        StaleTextures(surface.bits);
    }
    void CpuAccess(const unsigned char *bits, bool write) override
    {
        Gpu::Surface surface;
        surface.bits = const_cast<unsigned char *>(bits);
        for (auto &c : colors)
            if (bits && c->surface.bits == bits) { Sync(surface, write); return; }
        for (auto &d : depths)
            if (bits && d->surface.bits == bits) { Sync(surface, write); return; }
    }
    // A picture the screen can show without the guest's bytes: five bits a
    // channel or eight, as Win98DisplayModes::Publish takes them.
    Color *ScreenPicture(const unsigned char *bits) const
    {
        for (auto &c : colors)
        {
            const Gpu::Surface &s = c->surface;
            if (!bits || s.bits != bits) continue;
            const bool fits = (s.bit_count == 16 && s.r_mask == 0x7c00 && s.g_mask == 0x3e0 && s.b_mask == 0x1f) ||
                              (s.bit_count == 32 && s.r_mask == 0xff0000 && s.g_mask == 0xff00 && s.b_mask == 0xff);
            return fits && !s.indexed && c->loaded && !failed ? c.get() : nullptr;
        }
        return nullptr;
    }
    bool CanScanout(const unsigned char *bits) const override { return ScreenPicture(bits) != nullptr; }
    // Its pixels as the screen wants them, blue in the lowest byte and the
    // highest one 0. They stay valid until the next call of the renderer.
    const unsigned *Shown(const unsigned char *bits, int w, int h, unsigned long long &serial, Progress *progress)
    {
        if (progress) *progress = Progress::Newest;
        Color *c = ScreenPicture(bits);
        if (!c || c->width != w || c->height != h || c->surface.width != w || c->surface.height != h) return nullptr;
        if (progress && coming && coming->width == w && coming->height == h)
        {
            if (wait_sync(display, coming_fence, 0, 0) == EGL_TIMEOUT_EXPIRED_KHR) { *progress = Progress::Underway; return nullptr; }
            TakeBack();
            lent = coming;
            serial = lent_serial = coming_serial;
            ForgetComing();
            if (serial != c->serial) *progress = Progress::Older;
            return reinterpret_cast<const unsigned *>(lent->BeginRead());
        }
        Use use(*this);
        if (c == target) FlushBatch();
        serial = c->serial;
        if (lent_serial == serial) return lent ? reinterpret_cast<const unsigned *>(lent->Pixels()) : shown.data();
        RenderProfile::Scope profile(RenderProfile::GpuReadback);
        TakeBack();
        const bool steps = c->surface.bit_count == 16 && !Dithers(c->surface, c->dither);
        const int whole[4] = {0, 0, w, h};
        const bool later = progress && create_sync;
        if (const SharedPicture *copy = CopyToShared(*c, whole, steps ? ForScreenSteps : ForScreen, !later); copy && copy->pitch == w * 4)
        {
            if (later && (coming_fence = create_sync(display, EGL_SYNC_FENCE_KHR, nullptr)) != EGL_NO_SYNC_KHR)
            {
                glFlush();
                coming = copy;
                coming_serial = serial;
                *progress = Progress::Underway;
                return nullptr;
            }
            if (later) glFinish();
            lent = copy;
            lent_serial = serial;
            return reinterpret_cast<const unsigned *>(copy->BeginRead());
        }
        const GLuint framebuffer = FramebufferOf(c->texture, c == target && depth ? depth->texture : 0);
        if (!framebuffer) return nullptr;
        Bind(framebuffer);
        shown.resize(size_t(w) * size_t(h));
        glReadPixels(0, 0, w, h, c->bgra ? GL_BGRA_EXT : GL_RGBA, GL_UNSIGNED_BYTE, shown.data());
        auto step = [](unsigned v) { return (((v * 31 + 127) / 255) * 255 + 15) / 31; };
        for (unsigned &v : shown)
        {
            if (!c->bgra) v = (v & 0xff00) | ((v & 0xff) << 16) | ((v >> 16) & 0xff);
            v &= 0xffffff;
            if (steps) v = step(v >> 16) << 16 | step((v >> 8) & 255) << 8 | step(v & 255);
        }
        lent_serial = serial;
        return shown.data();
    }
    bool FullColor(const unsigned char *bits, int w, int h, int pitch, const unsigned *&full, const unsigned short *&written) const override
    {
        const auto *f = FindFull(bits, w, h, pitch);
        if (!f) return false;
        full = f->full.data();
        written = f->written.data();
        return true;
    }
    void SyncDepth(const Gpu::Surface &s) override
    {
        for (auto &d : depths)
            if (s.bits && d->surface.bits == s.bits && !d->surface.gpu_only_depth)
            {
                Use use(*this);
                Download(*d);
                d->loaded = false;
            }
    }
    void FillDepth(const Gpu::Surface &s, const int *rect, float value) override
    {
        if (!s.bits || !s.bit_count || s.bit_count > 32 || DepthBits(s) > 32) return;
        const unsigned bits = DepthBits(s), stride = (s.bit_count + 7) / 8;
        const unsigned mask = unsigned(bits == 32 ? 0xffffffffull : (1ull << bits) - 1);
        const unsigned filled = unsigned(std::clamp(value, 0.0f, 1.0f) * double(mask) + 0.5);
        const int left = rect ? std::clamp(rect[0], 0, s.width) : 0, top = rect ? std::clamp(rect[1], 0, s.height) : 0;
        const int right = rect ? std::clamp(rect[2], left, s.width) : s.width, bottom = rect ? std::clamp(rect[3], top, s.height) : s.height;
        if (!s.gpu_only_depth)
            for (int y = top; y < bottom; ++y)
                for (int x = left; x < right; ++x)
                {
                    auto *p = s.bits + size_t(y) * s.pitch + size_t(x) * stride;
                    unsigned old = 0;
                    memcpy(&old, p, stride);
                    const unsigned v = (old & ~mask) | filled;
                    memcpy(p, &v, stride);
                }
        for (auto &d : depths)
        {
            // One that is not loaded gets the bytes at the next draw, and a
            // buffer of one value is a clear then.
            if (d->surface.bits != s.bits || !d->loaded) continue;
            Use use(*this);
            FlushBatch();
            const GLuint framebuffer = FramebufferOf(d.get() == depth && target ? target->texture : 0, d->texture);
            if (!framebuffer) continue;
            const int r[4] = {std::min(left, d->width), std::min(top, d->height), std::min(right, d->width), std::min(bottom, d->height)};
            if (r[0] >= r[2] || r[1] >= r[3]) continue;
            Bind(framebuffer);
            SetScissor(r[0] || r[1] || r[2] != d->width || r[3] != d->height, r);
            SetDepthWrite(true);
            glClearDepthf(std::clamp(value, 0.0f, 1.0f));
            glClear(GL_DEPTH_BUFFER_BIT);
            d->surface.generation = s.generation;
            d->filled = true;
        }
    }
    void Forget(unsigned owner, unsigned handle) override
    { DropWhere([&](const Gpu::Surface &s) { return s.owner == owner && s.handle == handle; }); }
    void Release(const unsigned char *bits, unsigned long bytes) override
    {
        auto inside = [&](const unsigned char *p) { return uintptr_t(p) >= uintptr_t(bits) && uintptr_t(p) - uintptr_t(bits) < bytes; };
        for (auto &f : full_pictures)
            if (inside(f.bits)) f.bits = nullptr;
        DropWhere([&](const Gpu::Surface &s) { return inside(s.bits); });
    }

  private:
    // Surfaces that are gone, without writing anything back.
    template <class Gone> void DropWhere(Gone &&gone)
    {
        Use use(*this);
        FlushBatch();
        active = false;
        for (size_t i = colors.size(); i--;)
            if (gone(colors[i]->surface)) Drop(colors[i].get());
        for (size_t i = depths.size(); i--;)
            if (gone(depths[i]->surface)) Drop(depths[i].get());
        for (auto t = textures.begin(); t != textures.end();)
            if (gone(t->second->surface))
            {
                DropTexture(*t->second);
                t = textures.erase(t);
            }
            else ++t;
    }
};
} // namespace

namespace
{
Gles *installed = nullptr;
}
Gpu::Backend *Install(bool software)
{
    static std::unique_ptr<Gles> backend = [&] {
        auto value = std::make_unique<Gles>();
        if (!value->Open(software)) value.reset();
        return value;
    }();
    return installed = backend.get();
}
Gpu::Backend *Installed() { return installed; }
bool CanPresent(const unsigned char *bits) { return installed && installed->CanScanout(bits); }
void ReadScanout(const unsigned char *bits)
{
    if (!installed) return;
    Gpu::Surface s;
    s.bits = const_cast<unsigned char *>(bits);
    installed->Sync(s, false);
}
const unsigned *Picture(const unsigned char *bits, int width, int height, unsigned long long &serial, Progress *progress)
{ return installed ? installed->Shown(bits, width, height, serial, progress) : nullptr; }
} // namespace HostGles
