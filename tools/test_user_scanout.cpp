// SPDX-License-Identifier: GPL-2.0-or-later
#include "gdi.h"
#include "user.h"
#ifdef NEO98_RUNTIME_CONTENT
#include "runner_windows_fonts.h"
#endif
#include "win98_display_modes.h"
#include "gdi_truetype.h"
#include <cstdlib>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>
#ifndef NEO98_RUNTIME_CONTENT
// This pixel fixture never measures an outline font.
namespace GdiTrueType {
bool AbcWidths(const Font &, unsigned, unsigned, int *) { std::abort(); }
}
#endif
struct Scanout
{
    unsigned reads = 0;
    unsigned short color = 0x4210;
    bool ready = true;
    static bool Access(void *context, const unsigned char *bits, bool read)
    {
        auto &s = *static_cast<Scanout *>(context);
        if (!read) return s.ready;
        ++s.reads;
        if (bits) for (int y = 0; y < 480; ++y) for (int x = 0; x < 640; ++x)
            memcpy(const_cast<unsigned char *>(bits) + y * 1280 + x * 2, &s.color, 2);
        return true;
    }
};
int main()
{
#ifdef NEO98_RUNTIME_CONTENT
    if (!RunnerWindowsData::LoadWithFonts()) return 1;
#endif
    assert(User::Initialize());
    assert(User::SetScreenMode(640, 480, 16));
    User::ShowPointer(false); User::SetPointerShape(0);
    Scanout source;
    User::SetHostScanoutProvider(&source, Scanout::Access);
    assert(User::DeferScreenRead());
    User::ScreenChanged();
    assert(source.reads == 0);
    const auto *frame = reinterpret_cast<const unsigned *>(User::Pixels());
    assert(source.reads == 1 && (frame[0] & 0xffffff) == 0x848484);
    User::Pixels(); assert(source.reads == 1);
    User::ScreenChanged(); source.color = 0x7c00;
    frame = reinterpret_cast<const unsigned *>(User::Pixels());
    assert(source.reads == 2 && (frame[0] & 0xffffff) == 0xff0000);
    // Gamma, guest pointer and overlays use the established CPU compositor.
    unsigned short gamma[768];
    for (unsigned c = 0; c < 3; ++c) for (unsigned v = 0; v < 256; ++v) gamma[c * 256 + v] = v * 128;
    User::SetGammaRamp(gamma); assert(!User::DeferScreenRead());
    // A host that applies a gamma takes a ramp that is a gamma curve; this one
    // is not, and a curve needs such a host.
    static float host_gamma = 0;
    User::SetHostGammaProvider([](float value) { host_gamma = value; });
    assert(host_gamma == 1 && !User::DeferScreenRead());
    unsigned short curve[768];
    for (unsigned c = 0; c < 3; ++c) for (unsigned v = 0; v < 256; ++v)
        curve[c * 256 + v] = (unsigned short)(std::pow(v / 255.0, 1 / 1.5) * 65535 + .5);
    User::SetGammaRamp(curve); assert(User::DeferScreenRead() && std::fabs(host_gamma - 1.5f) < .02f);
    curve[2 * 256 + 60] += 2000;   // one channel leaves the curve
    User::SetGammaRamp(curve); assert(!User::DeferScreenRead() && host_gamma == 1);
    curve[2 * 256 + 60] -= 2000; User::SetHostGammaProvider(nullptr);
    User::SetGammaRamp(curve); assert(!User::DeferScreenRead());
    User::SetGammaRamp(gamma);
    frame = reinterpret_cast<const unsigned *>(User::Pixels());
    assert((frame[0] & 0xffffff) == 0x7f0000);
    for (unsigned c = 0; c < 3; ++c) for (unsigned v = 0; v < 256; ++v) gamma[c * 256 + v] = v * 257;
    User::SetGammaRamp(gamma); assert(User::DeferScreenRead());
    User::SetPointerShape(1); assert(!User::DeferScreenRead()); User::SetPointerShape(0);
    unsigned overlay[4]{}; User::SetOverlay(overlay, 2, 2);
    assert(!User::DeferScreenRead()); User::ClearOverlay();
    // Settling a flip must materialize the current buffer before copying it.
    std::vector<unsigned char> back(640 * 480 * 2, 0);
    User::SetScanout(back.data(), 1280); User::ScreenChanged();
    source.color = 0x001f; User::SettleScanout();
    unsigned short pixel = 0; memcpy(&pixel, User::ScreenBits(), 2); assert(pixel == 0x001f);
    // Detaching a host provider leaves the last picture readable.
    source.color = 0x03e0; User::ScreenChanged();
    User::SetHostScanoutProvider(nullptr, nullptr);
    frame = reinterpret_cast<const unsigned *>(User::Pixels());
    assert((frame[0] & 0xffffff) == 0x00ff00);
    // CPU scanout must see unannounced writes, including a store AFTER the
    // scan tick but BEFORE Pixels, and a changed flipped buffer.
    auto *raw = const_cast<unsigned char *>(User::ScreenBits());
    unsigned short direct = 0x7c00;
    memcpy(raw, &direct, 2);
    User::ScreenChanged(); User::ScanoutScreen();
    direct = 0x001f; memcpy(raw, &direct, 2);
    frame = reinterpret_cast<const unsigned *>(User::Pixels());
    assert((frame[0] & 0xffffff) == 0x0000ff);
    direct = 0x03e0; memcpy(raw, &direct, 2);
    assert(User::ScanoutScreen());
    frame = reinterpret_cast<const unsigned *>(User::Pixels());
    assert((frame[0] & 0xffffff) == 0x00ff00);
    User::SetScanout(back.data(), 1280);
    User::ScreenChanged(); User::ScanoutScreen();
    direct = 0x7c00; memcpy(back.data(), &direct, 2);
    frame = reinterpret_cast<const unsigned *>(User::Pixels());
    assert((frame[0] & 0xffffff) == 0xff0000);
    User::SettleScanout();
    // Cursor composition also waits for the latest primary, and never
    // writes its pixels into the guest's direct screen memory.
    static unsigned cursor_draws=0;
    User::SetCursorProvider(nullptr, +[](void *,Gdi::HDC dc,int x,int y,unsigned){
        ++cursor_draws;
        const auto brush=Gdi::CreateSolidBrush(Gdi::RGB(255,255,255));
        const Gdi::RECT rect{x,y,x+1,y+1};
        const bool ok=Gdi::FillRect(dc,&rect,brush);
        Gdi::DeleteObject(brush);return ok;
    });
    User::Mouse(0,0,false,false); User::ShowPointer(true); User::SetPointerShape(1);
    cursor_draws=0;
    User::ScreenChanged(); User::ScanoutScreen();
    direct=0x001f;memcpy(raw,&direct,2);
    assert(cursor_draws==0);
    frame=reinterpret_cast<const unsigned *>(User::Pixels());
    assert(cursor_draws==1 && (frame[0]&0xffffff)==0xffffff);
    memcpy(&pixel,raw,2);assert(pixel==0x001f);
    User::ScreenChanged();User::SetPointerShape(0);
    frame=reinterpret_cast<const unsigned *>(User::Pixels());
    assert((frame[0]&0xffffff)==0x0000ff);
    User::ShowPointer(false);User::SetCursorProvider(nullptr,nullptr);
    // The full colours of a dithered 16-bit picture reach the host image, in
    // the screen's size and scaled, and where the pointer was; a
    // pixel changed since shows its own colour. The guest's bytes stay.
    static std::vector<unsigned> full(640 * 480, 0x00302010);   // red 10h, green 20h, blue 30h
    static std::vector<unsigned short> written(640 * 480, 0x0885);
    for (int i = 0; i < 640 * 480; ++i) memcpy(raw + i * 2, &written[0], 2);
    direct = 0x7c00; memcpy(raw + 2, &direct, 2);
    User::SetHostFullColor(+[](const unsigned char *bits, int w, int h, int stride, const unsigned *&f, const unsigned short *&v) {
        if (bits != User::ScreenBits() || w != 640 || h != 480 || stride != 1280) return false;
        f = full.data(); v = written.data(); return true;
    });
    User::ScreenChanged();
    frame = reinterpret_cast<const unsigned *>(User::Pixels());
    // The host image has its own size; every pixel but the changed one is full.
    const auto all_full = [](const unsigned *image) {
        int w = 0, h = 0;
        User::PixelsSize(w, h);
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x)
            if ((image[y * w + x] & 0xffffff) != (x * 640 / w == 1 && y * 480 / h == 0 ? 0xff0000u : 0x102030u)) return false;
        return true;
    };
    assert(all_full(frame));
    memcpy(&pixel, raw, 2); assert(pixel == 0x0885);
    User::SetCursorProvider(nullptr, +[](void *, Gdi::HDC, int, int, unsigned) { return true; });
    User::ShowPointer(true); User::SetPointerShape(1); User::Mouse(100, 100, false, false);
    User::Mouse(200, 200, false, false);
    frame = reinterpret_cast<const unsigned *>(User::Pixels());
    assert(all_full(frame));
    User::SetPointerShape(0); User::ShowPointer(false); User::SetCursorProvider(nullptr, nullptr);
    const Win98DisplayModes::Surface shown{raw, 640, 480, 1280, 16, nullptr, full.data(), written.data()};
    std::vector<unsigned> scaled(1280 * 960);
    Win98DisplayModes::Publish(shown, reinterpret_cast<unsigned char *>(scaled.data()), 1280, 960, 1280 * 4);
    assert(scaled[0] == 0x102030 && scaled[2] == 0xff0000 && scaled[1280 + 3] == 0xff0000 && scaled[4] == 0x102030);
    User::SetHostFullColor(nullptr);
    User::ScreenChanged();
    frame = reinterpret_cast<const unsigned *>(User::Pixels());
    assert((frame[0] & 0xffffff) == 0x102129);
#if defined(__APPLE__) && defined(__aarch64__)
    // Several GDI notifications can precede one 32-bit flip. Pixels takes
    // one snapshot of the latest scanout and leaves it stable until the
    // next notification, even while the guest reuses its back buffer.
    User::SetHostFrameFollowsMode(true);
    assert(User::SetScreenMode(640,480,32));
    std::vector<unsigned> front(640*480,0xff111111), next(640*480,0xff222222);
    User::SetScanout(reinterpret_cast<const unsigned char *>(front.data()),640*4);
    User::ScreenChanged(); User::ScreenChanged();
    User::SetScanout(reinterpret_cast<const unsigned char *>(next.data()),640*4);
    User::ScreenChanged();
    next[0]=0xff334455;
    assert(User::PresentationPixels()==reinterpret_cast<const unsigned char *>(next.data()));
    frame=reinterpret_cast<const unsigned *>(User::Pixels());
    assert(frame[0]==next[0] && frame[639]==next[639]);
    next[0]=0xffabcdef;
    assert(frame[0]==0xff334455);
    User::SetOverlay(overlay,2,2); User::ScreenChanged();
    assert(User::PresentationPixels()!=User::ScanoutBits());
    User::ClearOverlay();
    User::SetPointerShape(1); User::ScreenChanged();
    assert(User::PresentationPixels()!=User::ScanoutBits());
    User::SetPointerShape(0);
    User::ScreenChanged();
    assert(User::PresentationPixels()==User::ScanoutBits());
    // A view supplies finished GPU pixels directly. Taking a screenshot
    // must still synchronize the guest and take a stable CPU snapshot.
    static std::vector<unsigned> resident(640*480,0xff445566);
    unsigned downloads=0;
    User::SetHostScanoutProvider(&downloads,
        [](void *p,const unsigned char *bits,bool read) {
            if (read) {
                ++*static_cast<unsigned *>(p);
                memcpy(const_cast<unsigned char *>(bits),resident.data(),resident.size()*4);
            }
            return true;
        }, [](const unsigned char *,int w,int h) {
            assert(w==640 && h==480);
            return reinterpret_cast<const unsigned char *>(resident.data());
        });
    User::ScreenChanged();
    assert(User::PresentationPixels()==reinterpret_cast<const unsigned char *>(resident.data()));
    assert(downloads==0 && next[0]==0xffabcdef);
    frame=reinterpret_cast<const unsigned *>(User::Pixels());
    assert(downloads==1 && frame[0]==resident[0] && next[0]==resident[0]);
    resident[0]=0xff112233;
    assert(frame[0]==0xff445566);
    User::ScreenChanged();
    User::SetHostScanoutProvider(nullptr,nullptr);
    assert(downloads==2 && next[0]==resident[0]);
    User::ScreenChanged(); User::SettleScanout();
    frame=reinterpret_cast<const unsigned *>(User::Pixels());
    assert(frame[0]==next[0] && User::ScanoutBits()==User::ScreenBits());
    User::SetHostFrameFollowsMode(false);
#endif
    // A host that reads late gets a 16-bit screen in its own size by the rows
    // that changed. Each look must still be the whole picture, whatever drew
    // on the last one: the pointer, a gamma ramp, another mode.
    User::SetHostFrameFollowsMode(true);
    User::SetLatePublishing(true);
    unsigned seed = 7;
    const auto next_random = [&seed] { return (seed = seed * 1664525u + 1013904223u) >> 8; };
    unsigned bands_seen = 0;
    const auto look = [&](int w, int h, bool pointer) {
        const auto *now = reinterpret_cast<const unsigned *>(User::Pixels());
        const Win98DisplayModes::Surface whole{User::ScanoutBits(), w, h, w * 2, 16, nullptr};
        std::vector<unsigned> want(size_t(w) * h);
        Win98DisplayModes::Publish(whole, reinterpret_cast<unsigned char *>(want.data()), w, h, w * 4);
        if (pointer) want[size_t(9) * w + 5] = 0xffffff;
        for (size_t i = 0; i < want.size(); ++i) if ((now[i] ^ want[i]) & 0xffffff) return false;
        unsigned char bands[User::PublishedBands];
        User::TakePublishedBands(bands);
        bands_seen = 0;
        for (unsigned char band : bands) bands_seen += band != 0;
        return true;
    };
    User::SetCursorProvider(nullptr, +[](void *, Gdi::HDC dc, int x, int y, unsigned) {
        const auto white = Gdi::CreateSolidBrush(Gdi::RGB(255, 255, 255));
        const Gdi::RECT dot{x, y, x + 1, y + 1};
        const bool ok = Gdi::FillRect(dc, &dot, white);
        Gdi::DeleteObject(white);
        return ok;
    });
    for (int round = 0; round < 3; ++round)
    {
        const int w = round == 1 ? 800 : 640, h = round == 1 ? 600 : 480;
        assert(User::SetScreenMode(w, h, 16));
        auto *screen = const_cast<unsigned char *>(User::ScreenBits());
        for (int i = 0; i < w * h * 2; ++i) screen[i] = (unsigned char)next_random();
        User::ScreenChanged(); assert(look(w, h, false));
        User::ScreenChanged(); assert(look(w, h, false) && !bands_seen);
        screen[size_t(w) * 2 * 100 + 7] ^= 0x55;
        User::ScreenChanged(); assert(look(w, h, false) && bands_seen == 1);
        User::Mouse(5, 9, false, false); User::ShowPointer(true); User::SetPointerShape(1);
        User::ScreenChanged(); assert(look(w, h, true));
        User::ScreenChanged(); assert(look(w, h, true));
        User::SetPointerShape(0); User::ShowPointer(false);
        User::ScreenChanged(); assert(look(w, h, false));
        User::SetGammaRamp(curve); User::ScreenChanged(); User::Pixels();
        User::SetGammaRamp(gamma); User::ScreenChanged(); assert(look(w, h, false));
        // The same picture in another depth, and back.
        assert(User::SetScreenMode(w, h, 32)); User::ScreenChanged(); User::Pixels();
        assert(User::SetScreenMode(w, h, 16)); User::ScreenChanged(); assert(look(w, h, false));
        std::vector<unsigned char> flipped(size_t(w) * h * 2);
        for (auto &byte : flipped) byte = (unsigned char)next_random();
        User::SetScanout(flipped.data(), w * 2); User::ScreenChanged(); assert(look(w, h, false));
        User::SettleScanout(); User::ScreenChanged(); assert(look(w, h, false));
    }
    User::SetCursorProvider(nullptr, nullptr);
    User::SetLatePublishing(false);
    User::SetHostFrameFollowsMode(false);
    // GDI supplies the access notification before reading or changing bytes.
    static unsigned char pixels[16]{};
    static unsigned reads = 0, writes = 0;
    Gdi::SetSurfaceAccessSink(+[](const unsigned char *bits, bool write) {
        if (bits != pixels) return;
        if (write) ++writes; else ++reads;
    });
    auto dc = Gdi::CreateSurfaceDC({pixels, 2, 2, 8, 32}); assert(dc);
    const auto brush = Gdi::CreateSolidBrush(Gdi::RGB(255, 0, 0));
    const Gdi::RECT rect{0, 0, 1, 1}; assert(Gdi::FillRect(dc, &rect, brush));
    assert(writes && Gdi::GetPixel(dc, 0, 0) == Gdi::RGB(255, 0, 0) && reads);
    Gdi::SetSurfaceAccessSink(nullptr); assert(Gdi::DeleteDC(dc) && Gdi::DeleteObject(brush));
    User::Shutdown(); Gdi::ShutdownBitmaps();
    puts("USER SCANOUT PASS: deferred reads, screenshot pixels, gamma, cursor, overlay, settle, detach, full colours, late rows, GDI access");
}
