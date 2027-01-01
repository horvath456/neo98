// SPDX-License-Identifier: GPL-2.0-or-later
// GLIDE2X.DLL, the Glide 2 driver of a 3dfx card, as a native provider on the
// one rasterizer of the port.
// Glide is no part of Windows 98 but the driver a card vendor shipped, like
// the HAL in a display driver, so it has the route Native in
// src/dll_routes.h. Every export is a gate of the pseudo module GLIDE2X.DLL
// with the name, ordinal and argument bytes of the driver 2.61.00.0658 of a
// Voodoo 3 (src/win98_glide_exports.h). A program's own glide2x.dll, wherever
// it lies, is a driver for real hardware and cannot run here; the loader
// takes the native one by the name alone (src/x86_modules.cpp).
// The gates end in Glide::Context (src/glide_context.cpp), which knows
// neither Unicorn nor the guest; this file is its Glide::Host: guest memory,
// the display mode of grSstWinOpen, the picture on the screen and the
// vertical blank. There is a driver only when a rasterizer that draws Glide
// is installed; NEO98_NO_GLIDE=1 hides it, and a program then finds no
// glide2x.dll, as on a machine without a 3dfx card.
#include "x86_app.h"
#include <stdio.h>
#include "win98_glide_exports.h"
#include "win98_glide3_exports.h"
// Standalone builds without the rendering context use the stub below.
#if __has_include(<vector>)
#include "glide_context.h"
#include "user.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <vector>

namespace X86
{
const char *Application::GlideModule() { return "GLIDE2X.DLL"; }
const char *Application::Glide3Module() { return "GLIDE3X.DLL"; }
const char *Application::GlideMiniGlModule() { return "3DFXVGL.DLL"; }
const char *Application::GlideMiniGlAliasModule() { return "3DFXGL.DLL"; }

// Glide 3 exports (src/win98_glide3_exports.h) with flexible vertex layout
// and grGet/grGetString backed by the shared Glide::Context.
unsigned Application::Glide3Entry(const char *name)
{
    if (!name) return ~0u;
    for (const auto &e : Win98Glide3::Exports)
        if (!strcmp(e.name, name)) return e.ordinal;
    return GlideEntry(name);
}
unsigned Application::Glide3ArgumentCount(const char *name)
{
    if (!name) return ~0u;
    for (const auto &e : Win98Glide3::Exports)
        if (!strcmp(e.name, name)) return e.argument_bytes / 4;
    return GlideArgumentCount(name);
}
const char *Application::Glide3ExportName(unsigned ordinal)
{
    for (const auto &e : Win98Glide3::Exports)
        if (e.ordinal == ordinal) return e.name;
    return GlideExportName(ordinal);
}

unsigned Application::GlideEntry(const char *name)
{
    for (const auto &e : Win98Glide::Exports)
        if (!strcmp(e.name, name)) return e.ordinal;
    return ~0u;
}

unsigned Application::GlideArgumentCount(const char *name)
{
    for (const auto &e : Win98Glide::Exports)
        if (!strcmp(e.name, name)) return e.argument_bytes / 4;
    return ~0u;
}

const char *Application::GlideExportName(unsigned ordinal)
{
    for (const auto &e : Win98Glide::Exports)
        if (e.ordinal == ordinal) return e.name;
    return nullptr;
}

// A string value of the driver's settings key, the one where the Glide
// driver of the Voodoo 3 kept its own settings (the string in GLIDE2X.DLL
// 2.61): HKLM System\CurrentControlSet\Services\3Dfx\Device0\glide.
bool Application::GlideRegistryString(const char *value, char *out, unsigned capacity)
{
    out[0] = 0;
    const unsigned text = Allocate(600);
    if (!text) return false;
    PutString(text, "System\\CurrentControlSet\\Services\\3Dfx\\Device0\\glide");
    PutString(text + 300, value);
    const unsigned open[] = {0x80000002u, text, 0, 0x20019, text + 400};
    bool found = false;
    if (!Api("RegOpenKeyExA", open))
    {
        const unsigned key = Read32(text + 400);
        Write32(text + 404, 64);
        const unsigned query[] = {key, text + 300, 0, 0, text + 408, text + 404};
        if (!Api("RegQueryValueExA", query))
        {
            snprintf(out, capacity, "%s", ReadString(text + 408));
            found = true;
        }
        const unsigned close[] = {key};
        Api("RegCloseKey", close);
    }
    Free(text);
    return found;
}

bool Application::GlideAvailable()
{
    return gpu_backend != nullptr && gpu_backend->Glide() && !getenv("NEO98_NO_GLIDE");
}

bool Application::GlideEnabled()
{
    if (!GlideAvailable()) return false;
    char text[32];
    if (GlideRegistryString("NEO98_GLIDE_ENABLE", text, sizeof text))
        return atoi(text) != 0;
    return true;
}

bool Application::GlideMiniGlEnabled()
{
    if (!OpenGLAvailable() || getenv("NEO98_NO_3DFXVGL")) return false;
    char text[32];
    if (GlideRegistryString("NEO98_3DFX_MINIGL", text, sizeof text))
        return atoi(text) != 0;
    return true;
}

// The calls that may wait, change the display mode or return on the FPU
// stack take the ordinary way; every other one is served from the gate.
bool Application::GlideFastEntry(unsigned ordinal)
{
    using namespace Win98Glide;
    switch (ordinal)
    {
    case grSstWinOpen: case grSstWinClose: case grGlideShutdown: case grBufferSwap:
    case guFogTableIndexToW: case grLfbLock: case grLfbUnlock:
        return false;
    default:
        // The entries of GLIDEPAG.DLL call back into the property sheet.
        return ordinal < 0x1000;
    }
}

struct Application::GlideState
{
    std::unique_ptr<Glide::Context> context;
    std::vector<unsigned short> scanout;   // the picture the monitor shows
    int previous_width = 0, previous_height = 0, previous_depth = 0;
    bool screen = false;
    bool direct = false;   // the monitor has the GPU's picture, scanout not
    // GLIDEPAG.DLL: the method tables, the class factory and the dialog
    // templates of the pages in guest memory (src/x86_glide_page.inc).
    unsigned page_tables = 0, page_factory = 0, page_template = 0, color_template = 0, info_template = 0;
    bool settings_loaded = false;
    bool vsync_enabled = true;
    // Glide 3 flexible vertex layout (grVertexLayout / grGlideSetVertexLayout).
    struct Glide3Layout
    {
        int offset[12] = {};
        unsigned enabled = 0;
    } g3_layout;
};

class GlideHost final : public Glide::Host
{
  public:
    GlideHost(Application &app, Application::GlideState &state) : app(app), state(state) {}
    bool Read(unsigned address, void *out, unsigned bytes) override { return !bytes || app.Read(address, out, bytes); }
    bool Write(unsigned address, const void *in, unsigned bytes) override { return !bytes || app.Store(address, in, bytes); }
    unsigned Allocate(unsigned bytes) override { return app.Allocate(bytes); }
    // grSstWinOpen takes the screen as an exclusive DirectDraw program does:
    // the 16-bit mode of its resolution, and back at grSstWinClose.
    bool OpenScreen(int width, int height) override
    {
        if (!state.screen) User::ScreenMode(state.previous_width, state.previous_height, state.previous_depth);
        if (app.ApplyDisplayMode(width, height, 16, 0) != 0) return false;
        state.screen = true;
        state.scanout.assign(size_t(width) * size_t(height), 0);
        User::SetScanout(reinterpret_cast<const unsigned char *>(state.scanout.data()), width * 2, true);
        User::ScreenChanged();
        return true;
    }
    void CloseScreen() override
    {
        if (!state.screen) return;
        state.screen = false;
        User::ResetScanout();
        User::ClearOverlay();
        // A process on its way out has no thread left to answer the
        // WM_DISPLAYCHANGE broadcast; the mode goes back without it.
        if (quiet) User::SetScreenMode(state.previous_width, state.previous_height, state.previous_depth);
        else app.ApplyDisplayMode(state.previous_width, state.previous_height, state.previous_depth, 0);
        User::ScreenChanged();
    }
    bool quiet = false;
    // NEO98_GLIDE_SCALE, then the value NEO98_SCALE the display properties
    // keep where the 3dfx driver kept its settings, then the largest whole
    // multiple of the program's resolution that fits the host's output.
    // Edge smoothing (NEO98_GLIDE_ANTIALIAS or NEO98_ANTIALIAS) doubles the
    // multiple; the host shrinks the picture to its window with a linear
    // filter, which at half the size is the mean of four samples.
    int Scale(int width, int height) override
    {
        int scale = Setting("NEO98_GLIDE_SCALE", "NEO98_SCALE");
        if (scale < 1)
        {
            int host_width = 0, host_height = 0;
            User::HostOutput(host_width, host_height);
            scale = host_width > 0 && host_height > 0 && width > 0 && height > 0
                        ? std::min(host_width / width, host_height / height) : 1;
        }
        if (scale < 1) scale = 1;
        if (Setting("NEO98_GLIDE_ANTIALIAS", "NEO98_ANTIALIAS") > 0) scale *= 2;
        return scale > 8 ? 8 : scale;
    }
    bool Show(const Gpu::Surface &front, int width, int height, float gamma) override
    {
        if (!state.screen || state.scanout.size() < size_t(width) * size_t(height)) return false;
        const auto *screen = reinterpret_cast<const unsigned char *>(state.scanout.data());
        auto *gpu = Application::gpu_backend;
        if (!gpu->ShowAs(screen, &front, gamma, [](void *context) { static_cast<Application *>(context)->GlideReadScreen(); }, &app))
        {
            state.direct = false;
            return false;
        }
        User::ClearOverlay();
        User::SetScanout(screen, width * 2, true);
        // A pointer or a ramp of Windows that is no gamma curve is on the
        // picture: only the copy has it.
        if (!User::DeferScreenRead())
        {
            gpu->ShowAs(screen, nullptr, 1, nullptr, nullptr);
            state.direct = false;
            return false;
        }
        state.direct = true;
        app.CountHalPresent();
        User::ScreenChanged();
        return true;
    }
    void Present(const unsigned *bits, int width, int height, const unsigned *full, int full_width, int full_height) override
    {
        if (!state.screen) return;
        Fill(bits, width, height);
        User::SetScanout(reinterpret_cast<const unsigned char *>(state.scanout.data()), width * 2, true);
        // The picture at the resolution the driver renders at goes to the
        // host's window as it is.
        if (full && (full_width != width || full_height != height)) User::SetOverlay(full, full_width, full_height);
        else User::ClearOverlay();
        app.CountHalPresent();
        User::ScreenChanged();
    }
    void Fill(const unsigned *bits, int width, int height) override
    {
        // The card shows its own front buffer; nothing GDI draws is seen
        // while the window is open, as with the pass-through of a Voodoo.
        // The 16-bit mode of the display driver is 555, as the DIB engine
        // of Windows 98 has it (src/win98_display_modes.h).
        const size_t count = size_t(width) * size_t(height);
        if (state.scanout.size() < count) state.scanout.resize(count);
        for (size_t i = 0; i < count; ++i)
        {
            const unsigned c = bits[i];
            state.scanout[i] = (unsigned short)(((c >> 9) & 0x7c00) | ((c >> 6) & 0x03e0) | ((c >> 3) & 0x001f));
        }
    }
    void Pace(unsigned periods) override { app.PaceFrame(periods); }
    unsigned long long Microseconds() override { return Application::Now(); }
    unsigned long long RefreshMicroseconds() override { return Application::RefreshMicroseconds(); }
    void Fail(const char *message) override { app.Fail(message); }
    void Trace(const char *line) override { if (app.log) app.log(line); }

  private:
    // The number in the environment variable, else in the registry value;
    // 0 when neither is there.
    int Setting(const char *variable, const char *value)
    {
        if (const char *text = getenv(variable)) return atoi(text);
        char text[32];
        return app.GlideRegistryString(value, text, sizeof text) ? atoi(text) : 0;
    }
    Application &app;
    Application::GlideState &state;
};

// A saved state carries the buffers of the card as bytes; the rasterizer
// holds the newer picture (src/x86_state_machine.cpp).
void Application::GlideStateSync()
{
    if (!glide || !glide->context) return;
    glide->context->StateSync();
    if (glide->direct) GlideReadScreen();
}
void Application::GlideReadScreen()
{
    if (!glide || !glide->context) return;
    GlideHost host(*this, *glide);
    glide->context->ReadFront(host);
}
void Application::GlideRelease()
{
    if (!glide) return;
    if (glide->context && glide->context->Open())
    {
        GlideHost host(*this, *glide);
        host.quiet = true;
        glide->context->Close(host);
    }
    delete glide;
    glide = nullptr;
}

void Application::ApplyGlideRegistrySettings()
{
    if (!gpu_backend) return;
    if (!glide) glide = new GlideState;
    if (glide->settings_loaded) return;
    glide->settings_loaded = true;
    auto read_int = [&](const char *name, int fallback) {
        char buf[32];
        return GlideRegistryString(name, buf, sizeof buf) ? atoi(buf) : fallback;
    };
    const int aniso = read_int("NEO98_ANISOTROPY", 0);
    const int prof = read_int("NEO98_D3D_PROFILE", 0);
    const int osd = read_int("NEO98_FPS_OSD", 0);
    const int vsync = read_int("NEO98_VSYNC", 1);
    glide->vsync_enabled = vsync != 0;
    Gpu::preferences.anisotropy = unsigned(aniso < 0 ? 0 : aniso);
    Gpu::preferences.fixed_function = prof > 0;
    Gpu::preferences.frame_rate = osd > 0;
}

bool Application::VsyncEnabled()
{
    if (const char *env = getenv("NEO98_VSYNC"))
        return atoi(env) != 0;
    if (!glide) glide = new GlideState;
    if (!glide->settings_loaded)
        ApplyGlideRegistrySettings();
    return glide->vsync_enabled;
}

unsigned Application::GlideApi(unsigned ordinal, const unsigned *a)
{
    if (!GlideAvailable()) return 0;
    if (!glide) glide = new GlideState;
    ApplyGlideRegistrySettings();
    if (ordinal >= Win98Glide3::Base) return Glide3Api(ordinal, a);
    if (ordinal >= 0x1000) return GlidePageApi(ordinal, a);
    // The owner keeps the driver's textures apart from the Direct3D surfaces
    // and the OpenGL objects of the same process in the backend's caches.
    if (!glide->context) glide->context.reset(new Glide::Context(*gpu_backend, process_id | 0x40000000u));
    GlideHost host(*this, *glide);
    if (ordinal == Win98Glide::guFogTableIndexToW)
    {
        // float guFogTableIndexToW(int i) returns in ST(0): 2^(3 + i/4) / (8 - i%4).
        const int i = int(a[0]);
        const float w = float(std::pow(2.0, 3.0 + double(i >> 2)) / double(8 - (i & 3)));
        const double wide = w;
        unsigned long long bits;
        memcpy(&bits, &wide, 8);
        ReturnDoubleBits(bits);
        return 0;
    }
    return glide->context->Call(ordinal, a, host);
}

unsigned Application::Glide3Api(unsigned ordinal, const unsigned *a)
{
    if (!GlideEnabled()) return 0;
    if (!glide) glide = new GlideState;
    ApplyGlideRegistrySettings();
    if (!glide->context) glide->context.reset(new Glide::Context(*gpu_backend, process_id | 0x40000000u));
    auto map_to_g2 = [&](unsigned g3) -> unsigned {
        using G3 = Win98Glide3::Export;
        using G2 = Win98Glide::Export;
        switch (g3)
        {
        case G3::grAlphaBlendFunction: return G2::grAlphaBlendFunction;
        case G3::grAlphaCombine: return G2::grAlphaCombine;
        case G3::grAlphaTestFunction: return G2::grAlphaTestFunction;
        case G3::grAlphaTestReferenceValue: return G2::grAlphaTestReferenceValue;
        case G3::grBufferClear: return G2::grBufferClear;
        case G3::grBufferSwap: return G2::grBufferSwap;
        case G3::grChromakeyMode: return G2::grChromakeyMode;
        case G3::grChromakeyValue: return G2::grChromakeyValue;
        case G3::grClipWindow: return G2::grClipWindow;
        case G3::grColorCombine: return G2::grColorCombine;
        case G3::grColorMask: return G2::grColorMask;
        case G3::grConstantColorValue: return G2::grConstantColorValue;
        case G3::grCullMode: return G2::grCullMode;
        case G3::grDepthBiasLevel: return G2::grDepthBiasLevel;
        case G3::grDepthBufferFunction: return G2::grDepthBufferFunction;
        case G3::grDepthBufferMode: return G2::grDepthBufferMode;
        case G3::grDepthMask: return G2::grDepthMask;
        case G3::grDisableAllEffects: return G2::grDisableAllEffects;
        case G3::grDitherMode: return G2::grDitherMode;
        case G3::grFogColorValue: return G2::grFogColorValue;
        case G3::grFogMode: return G2::grFogMode;
        case G3::grFogTable: return G2::grFogTable;
        case G3::grGlideGetState: return G2::grGlideGetState;
        case G3::grGlideInit: return G2::grGlideInit;
        case G3::grGlideSetState: return G2::grGlideSetState;
        case G3::grGlideShutdown: return G2::grGlideShutdown;
        case G3::grLfbLock: return G2::grLfbLock;
        case G3::grLfbUnlock: return G2::grLfbUnlock;
        case G3::grRenderBuffer: return G2::grRenderBuffer;
        case G3::grSstOrigin: return G2::grSstOrigin;
        case G3::grSstScreenHeight: return G2::grSstScreenHeight;
        case G3::grSstScreenWidth: return G2::grSstScreenWidth;
        case G3::grSstSelect: return G2::grSstSelect;
        case G3::grSstWinClose: return G2::grSstWinClose;
        case G3::grSstWinOpen: return G2::grSstWinOpen;
        case G3::grTexCalcMemRequired: return G2::grTexCalcMemRequired;
        case G3::grTexClampMode: return G2::grTexClampMode;
        case G3::grTexCombine: return G2::grTexCombine;
        case G3::grTexDetailControl: return G2::grTexDetailControl;
        case G3::grTexDownloadMipMap: return G2::grTexDownloadMipMap;
        case G3::grTexDownloadMipMapLevel: return G2::grTexDownloadMipMapLevel;
        case G3::grTexFilterMode: return G2::grTexFilterMode;
        case G3::grTexLodBiasValue: return G2::grTexLodBiasValue;
        case G3::grTexMaxAddress: return G2::grTexMaxAddress;
        case G3::grTexMinAddress: return G2::grTexMinAddress;
        case G3::grTexMipMapMode: return G2::grTexMipMapMode;
        case G3::grTexSource: return G2::grTexSource;
        case G3::grTexTextureMemRequired: return G2::grTexTextureMemRequired;
        case G3::guFogTableIndexToW: return G2::guFogTableIndexToW;
        default: return 0;
        }
    };
    if (ordinal < Win98Glide3::Base) return GlideApi(ordinal, a);
    using G3 = Win98Glide3::Export;
    switch (ordinal)
    {
    case G3::grGet:
    {
        const unsigned pname = a[0], plen = a[1], params = a[2];
        if (!params || !plen) return 0;
        auto put1 = [&](unsigned v) { Write32(params, v); return 4u; };
        switch (pname)
        {
        case 0x01: return put1(16);                      // GR_BITS_DEPTH
        case 0x04: return put1(64);                      // GR_FOG_TABLE_ENTRIES
        case 0x05: return put1(256);                     // GR_GAMMA_TABLE_ENTRIES
        case 0x06: return put1(1024);                    // GR_GLIDE_STATE_SIZE
        case 0x07: return put1(64);                      // GR_GLIDE_VERTEXLAYOUT_SIZE
        case 0x0a: return put1(256);                     // GR_MAX_TEXTURE_SIZE
        case 0x0b: return put1(8);                       // GR_MAX_TEXTURE_ASPECT_RATIO
        case 0x0c: return put1(Glide::Card::FrameBufferMegabytes << 20); // GR_MEMORY_FB
        case 0x0d: return put1(Glide::Card::TmuBytes);   // GR_MEMORY_TMU
        case 0x0f: return put1(1);                       // GR_NUM_BOARDS
        case 0x11: return put1(2);                       // GR_NUM_FB
        case 0x13: return put1(Glide::Card::Tmus);       // GR_NUM_TMU
        case 0x14: return put1(0);                       // GR_PENDING_BUFFERSWAPS
        case 0x15: return put1(Glide::Card::FbiRevision);// GR_REVISION_FB
        case 0x16: return put1(Glide::Card::TmuRevision);// GR_REVISION_TMU
        case 0x24: return put1(8);                       // GR_TEXTURE_ALIGN
        default: return 0;
        }
    }
    case G3::grGetString:
    {
        const char *text = "";
        switch (a[0])
        {
        case 0x01: text = "3Dfx Interactive"; break;     // GR_VENDOR
        case 0x02: text = "Voodoo3"; break;              // GR_HARDWARE
        case 0x03: text = "Glide"; break;                // GR_RENDERER
        case 0x04: text = "3.00"; break;                 // GR_VERSION
        case 0x05: text = ""; break;                     // GR_EXTENSION
        default: break;
        }
        return String(text);
    }
    case G3::grGetProcAddress:
    {
        const char *name = ReadString(a[0]);
        unsigned addr = 0;
        if (name && NativeProcedure(Glide3Module(), name, 0, &addr, false)) return addr;
        return 0;
    }
    case G3::grFinish:
    case G3::grFlush:
        return 0;
    case G3::grSelectContext:
        return 1;
    case G3::grEnable:
    case G3::grDisable:
    case G3::grReset:
    case G3::grCoordinateSpace:
    case G3::grViewport:
    case G3::grVertexLayout:
    {
        auto g3_slot = [](unsigned p) -> int {
            switch (p)
            {
            case 0x01: return 1;  // GR_PARAM_XY
            case 0x02: return 2;  // GR_PARAM_Z
            case 0x03: return 3;  // GR_PARAM_W
            case 0x04: return 4;  // GR_PARAM_Q
            case 0x05: return 5;  // GR_PARAM_FOG_EXT
            case 0x10: return 10; // GR_PARAM_A
            case 0x20: return 6;  // GR_PARAM_RGB
            case 0x30: return 7;  // GR_PARAM_PARGB
            case 0x40: return 8;  // GR_PARAM_ST0
            case 0x41: return 9;  // GR_PARAM_ST1
            case 0x42: return 11; // GR_PARAM_ST2
            default: return -1;
            }
        };
        const int slot = g3_slot(a[0]);
        const unsigned mode = a[2];
        const int offset = int(a[1]);
        if (slot >= 0)
        {
            glide->g3_layout.offset[slot] = offset;
            if (mode) glide->g3_layout.enabled |= (1u << slot);
            else glide->g3_layout.enabled &= ~(1u << slot);
        }
        return 0;
    }
    case G3::grGlideGetVertexLayout:
        if (a[0]) Store(a[0], &glide->g3_layout, sizeof glide->g3_layout);
        return 0;
    case G3::grGlideSetVertexLayout:
        if (a[0]) Read(a[0], &glide->g3_layout, sizeof glide->g3_layout);
        return 0;
    case G3::grDrawPoint:
    case G3::grDrawLine:
    case G3::grDrawTriangle:
    case G3::grDrawVertexArray:
    case G3::grDrawVertexArrayContiguous:
    {
        auto read_f = [&](unsigned addr) -> float {
            unsigned bits = Read32(addr);
            float f = 0.0f;
            memcpy(&f, &bits, 4);
            return f;
        };
        const auto &L = glide->g3_layout;
        auto decode_vertex = [&](unsigned ptr) -> Gpu::GlideVertex {
            Gpu::GlideVertex v;
            v.r = v.g = v.b = v.a = 255.0f;
            v.oow = 1.0f;
            if (!ptr) return v;
            // GR_PARAM_XY=1, Z=2, W=3, Q=4, FOG_EXT=5, A=0x10->10, RGB=0x20->6, PARGB=0x30->7, ST0=0x40->8, ST1=0x41->9
            auto has = [&](unsigned p) { return p < 12 && (L.enabled & (1u << p)); };
            if (has(1)) { v.x = read_f(ptr + L.offset[1]); v.y = read_f(ptr + L.offset[1] + 4); }
            else { v.x = read_f(ptr); v.y = read_f(ptr + 4); }
            if (has(2)) v.ooz = read_f(ptr + L.offset[2]);
            if (has(3)) v.oow = read_f(ptr + L.offset[3]);
            if (has(4)) v.q0 = v.q1 = read_f(ptr + L.offset[4]);
            else v.q0 = v.q1 = v.oow;
            if (has(6)) { v.r = read_f(ptr + L.offset[6]); v.g = read_f(ptr + L.offset[6] + 4); v.b = read_f(ptr + L.offset[6] + 8); }
            if (has(7))
            {
                const unsigned argb = Read32(ptr + L.offset[7]);
                v.a = float((argb >> 24) & 255);
                v.r = float((argb >> 16) & 255);
                v.g = float((argb >> 8) & 255);
                v.b = float(argb & 255);
            }
            if (has(8)) { v.s0 = read_f(ptr + L.offset[8]); v.t0 = read_f(ptr + L.offset[8] + 4); }
            if (has(9)) { v.s1 = read_f(ptr + L.offset[9]); v.t1 = read_f(ptr + L.offset[9] + 4); }
            if (has(10)) v.a = read_f(ptr + L.offset[10]);
            return v;
        };
        if (ordinal == G3::grDrawPoint && a[0])
        {
            const auto v = decode_vertex(a[0]);
            glide->context->EmitGlide3(Gpu::PointList, &v, 1);
            return 0;
        }
        if (ordinal == G3::grDrawLine && a[0] && a[1])
        {
            const Gpu::GlideVertex v[2] = {decode_vertex(a[0]), decode_vertex(a[1])};
            glide->context->EmitGlide3(Gpu::LineList, v, 2);
            return 0;
        }
        if (ordinal == G3::grDrawTriangle && a[0] && a[1] && a[2])
        {
            const Gpu::GlideVertex v[3] = {decode_vertex(a[0]), decode_vertex(a[1]), decode_vertex(a[2])};
            glide->context->EmitGlide3(Gpu::TriangleList, v, 3);
            return 0;
        }
        if (ordinal == G3::grDrawVertexArray || ordinal == G3::grDrawVertexArrayContiguous)
        {
            const unsigned mode = a[0], count = std::min<unsigned>(a[1], 65536u), ptrs = a[2];
            const unsigned stride = (ordinal == G3::grDrawVertexArrayContiguous) ? a[3] : 0;
            if (!count || !ptrs) return 0;
            std::vector<Gpu::GlideVertex> in;
            in.reserve(count);
            for (unsigned i = 0; i < count; ++i)
            {
                const unsigned addr = (ordinal == G3::grDrawVertexArrayContiguous) ? (ptrs + i * stride) : Read32(ptrs + i * 4);
                in.push_back(decode_vertex(addr));
            }
            std::vector<Gpu::GlideVertex> out;
            // GR_POINTS=0, GR_LINE_STRIP=1, GR_LINES=2, GR_POLYGON=3, GR_TRIANGLE_STRIP=4, GR_TRIANGLE_FAN=5, GR_TRIANGLES=6
            if (mode == 0)
                glide->context->EmitGlide3(Gpu::PointList, in.data(), unsigned(in.size()));
            else if (mode == 2)
                glide->context->EmitGlide3(Gpu::LineList, in.data(), unsigned(in.size() & ~1u));
            else if (mode == 1)
            {
                for (size_t i = 0; i + 1 < in.size(); ++i) { out.push_back(in[i]); out.push_back(in[i + 1]); }
                glide->context->EmitGlide3(Gpu::LineList, out.data(), unsigned(out.size()));
            }
            else if (mode == 6)
                glide->context->EmitGlide3(Gpu::TriangleList, in.data(), unsigned(in.size() - (in.size() % 3)));
            else if (mode == 4)
            {
                for (size_t i = 0; i + 2 < in.size(); ++i)
                {
                    if (i & 1) { out.push_back(in[i + 1]); out.push_back(in[i]); out.push_back(in[i + 2]); }
                    else { out.push_back(in[i]); out.push_back(in[i + 1]); out.push_back(in[i + 2]); }
                }
                glide->context->EmitGlide3(Gpu::TriangleList, out.data(), unsigned(out.size()));
            }
            else if (mode == 3 || mode == 5)
            {
                for (size_t i = 1; i + 1 < in.size(); ++i) { out.push_back(in[0]); out.push_back(in[i]); out.push_back(in[i + 1]); }
                glide->context->EmitGlide3(Gpu::TriangleList, out.data(), unsigned(out.size()));
            }
        }
        return 0;
    }
    case G3::grTexDownloadTable:
        return GlideApi(Win98Glide::grTexDownloadTable, a);
    default:
        if (const unsigned g2 = map_to_g2(ordinal)) return GlideApi(g2, a);
        return 0;
    }
}

#include "x86_glide_page.inc"
} // namespace X86
#else
namespace X86
{
struct Application::GlideState {};
const char *Application::GlideModule() { return "GLIDE2X.DLL"; }
const char *Application::Glide3Module() { return "GLIDE3X.DLL"; }
const char *Application::GlideMiniGlModule() { return "3DFXVGL.DLL"; }
const char *Application::GlideMiniGlAliasModule() { return "3DFXGL.DLL"; }
unsigned Application::GlideEntry(const char *) { return ~0u; }
unsigned Application::Glide3Entry(const char *) { return ~0u; }
unsigned Application::GlideArgumentCount(const char *) { return ~0u; }
unsigned Application::Glide3ArgumentCount(const char *) { return ~0u; }
const char *Application::GlideExportName(unsigned) { return nullptr; }
const char *Application::Glide3ExportName(unsigned) { return nullptr; }
bool Application::GlideAvailable() { return false; }
bool Application::GlideEnabled() { return false; }
bool Application::GlideMiniGlEnabled() { return false; }
bool Application::VsyncEnabled() { return true; }
bool Application::GlideFastEntry(unsigned) { return false; }
void Application::GlideRelease() {}
void Application::GlideStateSync() {}
void Application::GlideReadScreen() {}
unsigned Application::GlideApi(unsigned, const unsigned *) { return 0; }
unsigned Application::Glide3Api(unsigned, const unsigned *) { return 0; }
bool Application::GlideRegistryString(const char *, char *, unsigned) { return false; }
void Application::ApplyGlideRegistrySettings() {}
const char *Application::GlidePageModule() { return "GLIDEPAG.DLL"; }
unsigned Application::GlidePageEntry(const char *) { return ~0u; }
unsigned Application::GlidePageArgumentCount(const char *) { return ~0u; }
} // namespace X86
#endif
