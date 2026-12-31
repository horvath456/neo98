// SPDX-License-Identifier: GPL-2.0-or-later
// neo98-kms: NEO98 as the only graphics program of the computer, without X11
// or a Wayland desktop. It shows Windows through DRM/KMS
// (tools/host_kms/output.h), reads keyboard, mouse and touch through libinput
// (tools/host_kms/input.h) and plays sound through SDL without a window.
// Ctrl+Alt+Backspace ends it.
// The host adapter reaches the runtime's host service methods, as
// tools/neo98_linux.cpp does.
#define private public
#include "../src/x86_app.h"
#undef private
#include "linux_session.h"
#include "linux_read_ahead.h"
#include "linux_thread_dump.h"
#include "../src/usb_keys.h"
#include "host_audio.h"
#include "host_gpu.h"
#include "host_devices/service.h"
#include "../src/host_media_abi.h"
#ifdef NEO98_WITH_HOST_MEDIA
#include "host_media/service.h"
#include "host_media/seed.h"
#endif
#include "host_kms/input.h"
#include "host_kms/output.h"
#include "host_kms/script.h"
#include "host_kms/web.h"
#include "host_wayland/compositor.h"
#include "host_wayland/video.h"
#include <algorithm>
#include <poll.h>
#include <thread>
#include <utility>
namespace
{
volatile sig_atomic_t interrupted = 0;
void Signal(int) { interrupted = 1; }
volatile sig_atomic_t dump_requested = 0;
void DumpSignal(int) { dump_requested = 1; }
struct SessionEnd { bool requested = false; };
void EndSession(void *context, X86::Application &, unsigned, unsigned) { static_cast<SessionEnd *>(context)->requested = true; }

bool WritePng(const std::string &path, const HostKms::Frame &frame)
{
    std::vector<uint32_t> rows(size_t(frame.width) * frame.height);
    for (unsigned y = 0; y < frame.height; ++y)
        memcpy(&rows[size_t(y) * frame.width], frame.pixels + size_t(y) * frame.stride, frame.width * 4);
    FILE *file = fopen(path.c_str(), "wb");
    if (!file) return false;
    CrashFiles::FileSink sink(file);
    const bool okay = CrashReport::WritePng(sink, reinterpret_cast<const unsigned char *>(rows.data()), int(frame.width), int(frame.height));
    fclose(file);
    return okay;
}
} // namespace

int main(int argc, char **argv)
{
    LinuxHost::Options options;
    if (!LinuxHost::Parse(argc, argv, options)) { LinuxHost::Help(true); return 2; }
    if (!options.state_save.empty() || !options.state_load.empty())
    { fprintf(stderr, "--state-save and --state-load are available in neo98-host only.\n"); return 2; }
    if (options.help) { LinuxHost::Help(true); return 0; }
    // As Explorer and the hosts with a window start it: a program finds its
    // files in its own folder.
    if (options.directory.empty() && HostSystemFont::GuestPath(options.exe.c_str()))
        if (const auto slash = options.exe.rfind('\\'); slash != std::string::npos)
            options.directory = options.exe.substr(0, slash == 2 ? 3 : slash);
    signal(SIGINT, Signal);
    signal(SIGTERM, Signal);
    signal(SIGUSR1, DumpSignal);
    // The screen first: without it there is nothing to start.
    auto output = HostKms::Choose();
    std::string error;
    const unsigned web_port = HostKms::Web::Port();
    bool opened = output->Open(error);
    if (!opened && web_port)
    {
        // No monitor, but a browser shows the picture (tools/host_kms/web.h).
        fprintf(stderr, "NEO98 KMS: %s, the web page shows Windows\n", error.c_str());
        output = std::make_unique<HostKms::Image>(options.desktop_width ? options.desktop_width : 800, options.desktop_height ? options.desktop_height : 600);
        opened = output->Open(error);
    }
    if (!opened) { fprintf(stderr, "NEO98 KMS: %s\n", error.c_str()); return 1; }
    HostKms::Web web;
    if (web_port && !web.Start(web_port, error)) { fprintf(stderr, "NEO98 KMS web: %s\n", error.c_str()); return 1; }
    fprintf(stderr, "NEO98 KMS output %s\n", output->Describe().c_str());
    // Kodi draws for NEO98 through a Wayland socket of its own
    // (tools/host_wayland/compositor.h); NEO98 stays the only program on the screen.
    // Only a build with host media starts Kodi, and the test of the compositor
    // brings a client of its own; for nobody else the OpenGL driver is loaded.
#ifdef NEO98_WITH_HOST_MEDIA
    const bool compose = true;
#else
    const bool compose = getenv("NEO98_TEST_COMPOSITOR") != nullptr;
#endif
    HostWayland::Compositor compositor;
    if (compose)
    {
        const auto frame = output->Back();
        if (!compositor.Start(output->RenderNode(), frame.width, frame.height, output->Refresh(), error))
            fprintf(stderr, "NEO98 KMS: no compositor for Kodi: %s\n", error.c_str());
    }
    // Kodi's picture for the video area, copied by the GPU.
    HostWayland::Video video;
    if (!compositor.Socket().empty() && !video.Start(compositor.RenderNode(), error))
        fprintf(stderr, "NEO98 KMS: Kodi's picture is copied without the GPU: %s\n", error.c_str());
    // NEO98_TEST_COMPOSITOR=fullscreen shows the client's picture over the
    // whole screen without Kodi and Media Center (tools/test_compositor_host.py).
    const bool test_fullscreen = getenv("NEO98_TEST_COMPOSITOR") && !strcmp(getenv("NEO98_TEST_COMPOSITOR"), "fullscreen");
    // The keyboard and mouse belong to the screen: a picture in memory (the
    // tests) reads none, also not the keys of a desktop that runs beside it.
    HostKms::Input input;
    if (output->Fd() >= 0 && !input.Open(error)) { fprintf(stderr, "NEO98 KMS: %s\n", error.c_str()); return 1; }
    // Sound and controllers through SDL, without its video.
    if (SDL_Init(SDL_INIT_EVENTS)) { fprintf(stderr, "%s\n", SDL_GetError()); return 1; }
    struct Sdl { ~Sdl() { SDL_Quit(); } } sdl;
    HostDeviceService::Service hardware;
    hardware.Install();
#ifdef NEO98_WITH_HOST_MEDIA
    // Kodi's catalogue for Media Center 98, only in a
    // build with NEO98_WITH_HOST_MEDIA=1. A Kodi this host starts draws into
    // the compositor, and its video shows in Media Center's video area or
    // over the whole screen; Kodi itself never takes the screen.
    HostMediaService::Service media;
    media.Install();
    if (!compositor.Socket().empty()) media.UseCompositor(compositor.Socket(), compositor.RuntimeDir());
    std::atomic<bool> kodi_inside{false};
    media.embeds = [&] { return kodi_inside.load(); };
#endif
#ifdef __aarch64__
    // Boards with a memory card and little memory.
    static LinuxHost::ReadAhead read_ahead;
    read_ahead.Start();
#endif
    static LinuxHost::Session session(argc, argv, options);
    struct SessionCleanup { LinuxHost::Session &session; ~SessionCleanup() { session.Stop(); } } session_cleanup{session};
    static SessionEnd session_end;
    X86::Application::SetSessionEndHook(&session_end, EndSession);
    static HostAudio::Device audio;
    if (web.On()) audio.listener = [&web](const short *frames, unsigned count) { web.Hear(frames, count); };
    audio.Install();
    struct AudioEnd { ~AudioEnd() { audio.End(); } } audio_end;
    Gpu::Backend *gpu = HostGpu::Install();
    X86::Application::SetGpuBackend(gpu);
    if (!session.Start(true, {}, [&](X86::Application &, const unsigned short *) {
#ifdef NEO98_WITH_HOST_MEDIA
            if (!HostMediaSeed::Seed()) fprintf(stderr, "NEO98 HOST media: Media Center 98 is missing beside the host program\n");
#endif
            return 0;
        }))
        return session.forwarded ? 0 : 1;
    {
        // The refresh rate of Windows (tools/host_refresh.h). The pictures
        // reach the screen with its page flips, whatever the rate.
        const unsigned monitor = HostRefresh::MonitorOr(int((output->Refresh() + 500) / 1000));
        X86::Application::SetRefreshRate(HostRefresh::Guest(options.refresh, monitor));
        if (options.refresh != HostRefresh::Usual)
            fprintf(stderr, "NEO98 KMS refresh choice=%s guest=%u monitor=%u\n", HostRefresh::Text(options.refresh).c_str(),
                    X86::Application::RefreshHertz(), monitor);
    }
    User::ShowPointer(true);
    // render() below reads the picture once per flip or browser picture.
    User::SetLatePublishing(true);
    // A full-screen program the GPU draws: its picture goes to the screen as
    // it is. The guest reads it back only when it looks at the bytes
    // (User::DeferScreenRead). NEO98_VULKAN_PRESENT=copy: always the copy.
    bool direct = false;
#ifdef NEO98_WITH_VULKAN
    if (gpu && !(getenv("NEO98_VULKAN_PRESENT") && !strcmp(getenv("NEO98_VULKAN_PRESENT"), "copy")))
    {
        const auto layouts = output->Layouts();
        const auto frame = output->Back();
        direct = !layouts.empty() && HostVulkan::AttachScreen(frame.width, frame.height, layouts.data(), unsigned(layouts.size()));
    }
    auto leave_direct = [&] {
        if (!direct) return;
        direct = false;
        User::SetHostScanoutProvider(nullptr, nullptr);
        User::SetHostGammaProvider(nullptr);
        HostVulkan::Detach();
    };
    if (direct)
        User::SetHostScanoutProvider(nullptr, [](void *, const unsigned char *bits, bool read) {
            if (read) { HostVulkan::ReadScanout(bits); return true; }
            return HostVulkan::CanPresent(bits);
        }), User::SetHostGammaProvider(HostVulkan::SetGamma);
    struct DirectEnd { decltype(leave_direct) &leave; ~DirectEnd() { leave(); } } direct_end{leave_direct};
#endif

    // The same without a screen of the GPU's own: its picture comes through
    // memory, but not through the 16 bits of the guest's bytes and back.
    bool gles_pictures = false;
#ifdef NEO98_WITH_GLES
    gles_pictures = gpu && gpu == HostGles::Installed();
    if (gles_pictures)
        User::SetHostScanoutProvider(nullptr, [](void *, const unsigned char *bits, bool read) {
            if (read) { HostGles::ReadScanout(bits); return true; }
            return HostGles::CanPresent(bits);
        });
    struct GlesEnd { bool on; ~GlesEnd() { if (on) User::SetHostScanoutProvider(nullptr, nullptr); } } gles_end{gles_pictures};
#endif

    unsigned modifiers = 0, buttons = 0;
    bool numlock = true, running = true;
    double pointer_x = 0, pointer_y = 0;
    HostKms::Placement placement;
    {
        const auto frame = output->Back();
        input.width = frame.width;
        input.height = frame.height;
        pointer_x = frame.width / 2.0;
        pointer_y = frame.height / 2.0;
    }
    auto send_pointer = [&] {
        if (!placement.width || !placement.height) return;
        pointer_x = std::clamp(pointer_x, double(placement.x), double(placement.x + placement.width - 1));
        pointer_y = std::clamp(pointer_y, double(placement.y), double(placement.y + placement.height - 1));
        session.app->MouseButtons(placement.GuestX(int(pointer_x)), placement.GuestY(int(pointer_y)), buttons);
    };
    HostKms::Sink sink;
    sink.key = [&](unsigned usage, bool down) {
        static const unsigned bits[8] = {1, 2, 4, 8, 16, 32, 64, 128};
        if (usage >= 0xe0 && usage <= 0xe7)
        {
            if (down) modifiers |= bits[usage - 0xe0];
            else modifiers &= ~bits[usage - 0xe0];
        }
        if (usage == 0x53 && down) numlock = !numlock;
        // Ctrl+Alt+Backspace ends NEO98, there is no window to close.
        if (down && usage == 0x2a && (modifiers & 0x11) && (modifiers & 0x44)) { running = false; return; }
        const unsigned language = HostKeymap::Language();
        unsigned usb = modifiers;
        if (language != 0x409 && (modifiers & 64)) usb |= 1;
        session.app->KeyboardModifiers(usb);
        const auto key = UsbKeys::Map(usage, language, numlock);
        if (key.vk) session.app->RawKey(key.vk, 0, down, key.scan, key.extended);
    };
    sink.move = [&](double dx, double dy) {
        // One guest pixel per unit of the mouse, whatever the screen's size.
        const double scale = placement.guest_width ? double(placement.width) / placement.guest_width : 1;
        pointer_x += dx * scale;
        pointer_y += dy * scale;
        send_pointer();
    };
    sink.place = [&](double x, double y) { pointer_x = x; pointer_y = y; send_pointer(); };
    sink.buttons = [&](unsigned held) { buttons = held; send_pointer(); };
    sink.wheel = [&](int notches) { session.app->MouseWheel(notches); };

    HostKms::Script script;
    unsigned last_serial = ~0u, last_video = ~0u;
    // Kodi's buffer on the screen without a copy, and the one before it,
    // which goes back to Kodi once the flip away from it is done.
    unsigned screen_serial = 0, release_serial = 0;
    unsigned long long direct_frames = 0;
    // The GPU's picture on the screen: the guest's may be looked at many times
    // before it draws the next one, and each time costs the GPU a whole screen.
    unsigned long long direct_serial = 0;
#ifdef NEO98_WITH_GLES
    unsigned long long copied_serial = 0;   // the same for one that came through memory
    auto copy_progress = HostGles::Progress::Newest;
#endif
    const void *last_console = nullptr;
    auto last_present = std::chrono::steady_clock::now() - std::chrono::seconds(1);
    auto render = [&](bool force) {
        if (!output->Ready()) return;
        // A picture only the browser sees is put together when the browser
        // has shown the last one, at most sixty times a second. Without a
        // browser a few a second keep the windows Neo98 draws itself painted.
        bool copying = false;
#ifdef NEO98_WITH_GLES
        copying = copy_progress == HostGles::Progress::Underway;
#endif
        if (!force && !copying && web.On() && !output->Seen())
        {
            static auto last = std::chrono::steady_clock::time_point{};
            const auto time = std::chrono::steady_clock::now();
            if (time - last < std::chrono::milliseconds(web.Waiting() ? 16 : 100)) return;
            last = time;
        }
        if (release_serial) { compositor.Unhold(release_serial); release_serial = 0; }
        bool dirty = User::Render() || force;
        dirty |= last_serial != User::FrameSerial();
        last_serial = User::FrameSerial();
        const auto *console = session.app->ConsolePixels();
        dirty |= console != last_console || console;
        last_console = console;
        dirty |= web.Behind();
#ifdef NEO98_WITH_GLES
        dirty |= std::exchange(copy_progress, HostGles::Progress::Newest) != HostGles::Progress::Newest;
#endif
        int width = 800, height = 600;
        const uint32_t *pixels = reinterpret_cast<const uint32_t *>(console);
        if (!pixels) User::PixelsSize(width, height);
        const auto frame = output->Back();
        placement = HostKms::Place(unsigned(width), unsigned(height), frame.width, frame.height);
        // Where Kodi's picture shows : Media Center 98's
        // video area in the key colour, or with `fill` the whole screen.
        struct Area { int x, y, width, height; bool fill; };
        std::vector<Area> areas;
        double aspect = 0;
        if (test_fullscreen) { if (compositor.Serial()) areas.push_back({0, 0, width, height, true}); }
#ifdef NEO98_WITH_HOST_MEDIA
        else if (!console)
        {
            for (const auto &a : media.VideoAreas()) areas.push_back({a.x, a.y, a.width, a.height, a.fill});
            aspect = media.VideoAspect();
        }
#endif
        video.Feed(compositor, aspect, !areas.empty());
        const unsigned video_serial = areas.empty() ? 0 : video.Serial();
        dirty |= video_serial != last_video;
        last_video = video_serial;
        const auto now = std::chrono::steady_clock::now();
        if (!dirty && now - last_present < std::chrono::seconds(1)) return;
        // Kodi draws at the size of the screen; the area shows the video's
        // part of it.
        compositor.Configure(frame.width, frame.height);
#ifdef NEO98_WITH_VULKAN
        // The GPU's picture itself. A screenshot needs it in memory.
        const unsigned long long on_screen = std::exchange(direct_serial, 0);
        if (direct && !pixels && areas.empty() && (!force || output->FrontHasBuffers()) && User::DeferScreenRead())
        {
            const unsigned long long serial = HostVulkan::PictureSerial(User::ScanoutBits());
            if (!force && serial && serial == on_screen && now - last_present < std::chrono::seconds(1))
            {
                direct_serial = serial;
                return;
            }
            HostVulkan::ScreenBuffer drawn;
            if (HostVulkan::Draw(User::ScanoutBits(), {placement.x, placement.y, placement.width, placement.height}, width, height, drawn) &&
                output->PresentBuffer({HostKms::Output::Gpu, drawn.fd, drawn.offset, drawn.stride, drawn.width, drawn.height, DRM_FORMAT_XRGB8888, drawn.modifier}))
            {
                if (screen_serial) { release_serial = screen_serial; screen_serial = 0; }
                last_present = now;
                direct_serial = serial;
                ++direct_frames;
                return;
            }
            fprintf(stderr, "NEO98 KMS: the GPU's pictures go through memory from now on\n");
            leave_direct();
        }
#endif
        bool from_gpu = false;
#ifdef NEO98_WITH_GLES
        const unsigned long long in_browser = std::exchange(copied_serial, 0);
        if (gles_pictures && !pixels && areas.empty() && User::DeferScreenRead())
        {
            unsigned long long serial = 0;
            // The GPU copies it while the program goes on. Waiting for that
            // took a game on a Raspberry Pi Zero 2 W from 50 pictures a second
            // to 30.
            pixels = HostGles::Picture(User::ScanoutBits(), width, height, serial, force ? nullptr : &copy_progress);
            if (copy_progress == HostGles::Progress::Underway) { copied_serial = in_browser; return; }
            from_gpu = pixels != nullptr;
            // A program that computes for a while: the picture is out already.
            if (from_gpu)
            {
                copied_serial = serial;
                if (!force && serial == in_browser && !web.Behind() && now - last_present < std::chrono::seconds(1)) return;
            }
        }
#endif
        if (!pixels) pixels = reinterpret_cast<const uint32_t *>(User::Pixels());
        // The whole screen with nothing of Windows on it: Kodi's buffer
        // itself on the real screen, no copy.
        bool covered = !areas.empty() && areas[0].fill;
        if (covered && !test_fullscreen)
            for (size_t i = 0, n = size_t(width) * height; i < n && covered; ++i) covered = (pixels[i] & 0xffffff) == HM_VIDEO_KEY;
        HostWayland::Scanout buffer;
        if (covered && compositor.Buffer(buffer) &&
            (buffer.serial == screen_serial ||
             output->PresentBuffer({HostKms::Output::Kodi, buffer.fd, buffer.offset, buffer.stride, buffer.width, buffer.height, buffer.format, buffer.modifier})))
        {
            if (buffer.serial != screen_serial)
            {
                compositor.Hold(buffer.serial);
                release_serial = screen_serial;
                screen_serial = buffer.serial;
            }
            last_present = now;
            return;
        }
        // Otherwise the GPU's copy of the video's part.
        static std::vector<uint32_t> picture;
        static unsigned picture_w = 0, picture_h = 0, picture_serial = 0;
        // Kodi's window gone: none of its pictures stays.
        if (areas.empty() || !compositor.Serial()) { picture.clear(); picture_w = picture_h = picture_serial = 0; }
        else video.Latest([&](const uint32_t *p, unsigned w, unsigned h) { picture.assign(p, p + size_t(w) * h); picture_w = w; picture_h = h; }, picture_serial);
        if (!areas.empty() && test_fullscreen) std::fill(frame.pixels, frame.pixels + size_t(frame.stride) * frame.height, HM_VIDEO_KEY);
        else if (force || output->Seen() || !web.On()) HostKms::Draw(frame, pixels, placement, !areas.empty());
        {
            unsigned char bands[User::PublishedBands];
            if (!console && !from_gpu) User::TakePublishedBands(bands);
            web.Show(pixels, unsigned(width), unsigned(height), console || from_gpu ? nullptr : bands);
        }
        for (const auto &a : areas)
        {
            const HostKms::Box box = a.fill ? HostKms::Box{0, 0, int(frame.width), int(frame.height)}
                                            : HostKms::Box{placement.ScreenX(a.x), placement.ScreenY(a.y), placement.ScreenX(a.x + a.width), placement.ScreenY(a.y + a.height)};
            HostKms::DrawKeyed(frame, picture.empty() ? nullptr : picture.data(), picture_w, picture_h, picture_w, box, HM_VIDEO_KEY,
                               a.fill ? &placement : nullptr);
        }
        output->Present();
        if (screen_serial) { release_serial = screen_serial; screen_serial = 0; }
        last_present = now;
        // NEO98_MEDIA_FPS=1: how many of Kodi's pictures reached the screen
        // each second (tools/test_media_kms.py).
        static const bool fps = getenv("NEO98_MEDIA_FPS") && !strcmp(getenv("NEO98_MEDIA_FPS"), "1");
        static unsigned shown = 0, shown_serial = 0;
        static auto second = now;
        if (fps && picture_serial && picture_serial != shown_serial) { shown_serial = picture_serial; ++shown; }
        if (fps && now - second >= std::chrono::seconds(1))
        {
            if (shown) fprintf(stderr, "NEO98 HOST video fps=%u\n", shown);
            shown = 0; second = now;
        }
    };
    auto shot = [&](const std::string &path) {
        render(true);
        // The image output shows at once; the screen after its flip.
        while (!output->Ready()) { pollfd p{output->Fd(), POLLIN, 100}; poll(&p, 1, 100); }
        return WritePng(path, output->Front());
    };

    const auto start = std::chrono::steady_clock::now();
    bool expired = false;
    while (running && !interrupted && !session.Finished())
    {
        if (dump_requested) { dump_requested = 0; LinuxThreadDump::Print(*session.app); }
        input.Dispatch(sink);
        web.Dispatch(sink, [&](int x, int y, unsigned held) {
            if (x >= 0) { pointer_x = placement.ScreenX(x); pointer_y = placement.ScreenY(y); }
            buttons = held;
            if (x >= 0) session.app->MouseButtons(x, y, buttons);
            else send_pointer();
        });
        compositor.Dispatch();
        if (getenv("NEO98_KMS_LOOP_STATS"))
        {
            static unsigned loops = 0, presents = session.app->HalPresents();
            static auto second = std::chrono::steady_clock::now();
            ++loops;
            if (std::chrono::steady_clock::now() - second >= std::chrono::seconds(1))
            {
                // Pictures a Direct3D or DirectDraw program finished in that second.
                const unsigned now = session.app->HalPresents();
                fprintf(stderr, "NEO98 KMS loops=%u presents=%u\n", loops, now - presents);
                loops = 0; presents = now; second = std::chrono::steady_clock::now();
            }
        }
        hardware.Pump(*session.app, true);
#ifdef NEO98_WITH_HOST_MEDIA
        kodi_inside = compositor.Clients() > 0;
        media.Pump();
#endif
        const auto turns = X86::Application::turns_total;
        session.app->Pump(8);
        const bool worked = X86::Application::turns_total != turns;
        render(false);
        if (!script.Pump(*session.app, HostKeymap::Language(), shot)) running = false;
        unsigned flags = 0, code = 0;
        if (session_end.requested || X86::Application::SessionCommitted(flags, code)) running = false;
        if (options.seconds && std::chrono::steady_clock::now() - start >= std::chrono::seconds(options.seconds)) { expired = true; break; }
        // Nothing to run in any program: wait for input, a flip or Kodi, at
        // most a few milliseconds for the guest's timers. The state of one
        // program is not enough: Explorer computes while its children wait,
        // and a program under Explorer computes while Explorer waits. The
        // Pump above has asked every thread of all of them; asking again here
        // (SystemRunnable) cost a small machine as much as the Pump itself.
        if (!worked)
        {
            pollfd fds[4] = {{input.Fd(), POLLIN, 0}, {output->Fd(), POLLIN, 0}, {compositor.Fd(), POLLIN, 0}, {video.Fd(), POLLIN, 0}};
            poll(fds, 4, 4);
        }
    }
    if (direct_frames) fprintf(stderr, "NEO98 KMS pictures shown without a copy: %llu\n", direct_frames);
    if (expired || !options.quiet) session.Describe();
    if (!options.screenshot.empty() && !shot(options.screenshot)) return 1;
    if (session.app->Status() == X86::Application::Failed) { fprintf(stderr, "%s\n", session.app->Error()); session.Report("guest-failed"); }
    if (interrupted) return 130;
    if (expired) return 124;
    // Ended by Ctrl+Alt+Backspace, the script or Windows' own shutdown: 0;
    // otherwise the program's code, as the other hosts answer.
    return running ? session.Result() : 0;
}
