// SPDX-License-Identifier: GPL-2.0-or-later
// Windows 11 ARM64 host: SDL window, Win32 menu, clipboard, seamless windows.
#define private public
#include "../src/x86_app.h"
#undef private
#include "../src/usb_keys.h"
#include "../src/host_clipboard.h"
#include "../src/sound.h"
#include "../src/sound_synth.h"
#include "../src/files.h"
#include "../src/registry.h"
#include "../src/cd_audio.h"
#include "host_audio.h"
#include "host_gpu.h"
#include "host_keymap_machine.h"
#include "linux_session.h"
#include "guest_screen_scale.h"
#include "host_mouse_buttons.h"
#include "windows_host_ui.h"
#include "windows_states.h"
#ifdef PostMessage
#undef PostMessage
#endif
#ifdef FindWindow
#undef FindWindow
#endif
#ifdef SendMessage
#undef SendMessage
#endif
#include "host_devices/service.h"
#include "host_hang.h"
#include "host_volume.h"
#include "host_cd_image.h"
#include "host_settings.h"
#include "host_soundfont.h"
#ifdef NEO98_WITH_DOSBOX
#include "host_dos_vm.h"
#endif
#ifdef NEO98_WITH_VULKAN
#include "host_vulkan.h"
#endif

#include <SDL.h>
#include <SDL_syswm.h>
#ifdef _WIN32
#include <fcntl.h>
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#ifdef PostMessage
#undef PostMessage
#endif
#ifdef FindWindow
#undef FindWindow
#endif
#ifdef SendMessage
#undef SendMessage
#endif
#endif
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <map>
#include <memory>
#include <string>

namespace
{
struct ClipState
{
    std::u16string text;
};

bool ClipText(void *context, uint16_t **units, unsigned *count)
{
    auto *state = static_cast<ClipState *>(context);
    if (state->text.empty())
        return false;
    *count = unsigned(state->text.size());
    *units = static_cast<uint16_t *>(malloc((*count) * sizeof(uint16_t)));
    if (!*units)
        return false;
    memcpy(*units, state->text.data(), (*count) * sizeof(uint16_t));
    return true;
}

bool ClipFiles(void *, char **list, unsigned *bytes)
{
    return neo98_win_clipboard_files(list, bytes) != 0;
}

bool ClipImage(void *, unsigned char **dib, unsigned *bytes)
{
    return neo98_win_clipboard_image(dib, bytes) != 0;
}

void OfferHostClipboard(ClipState &clip)
{
    uint16_t *units = nullptr;
    unsigned count = 0;
    clip.text.clear();
    if (neo98_win_clipboard_get(&units, &count) && units)
    {
        clip.text.assign(reinterpret_cast<char16_t *>(units), count);
        free(units);
    }
    X86::HostClipboard::Offer(neo98_win_clipboard_kinds() | (clip.text.empty() ? 0 : X86::HostClipboard::Text));
}

void TakeGuestClipboard()
{
    const auto &guest = X86::HostClipboard::Guest();
    neo98_win_clipboard_put_guest(guest.text, guest.text_units, guest.files, guest.image, guest.image_bytes);
}

struct SeamlessWindow
{
    SDL_Window *window = nullptr;
    SDL_Renderer *renderer = nullptr;
    SDL_Texture *texture = nullptr;
    int width = 0, height = 0;
    int win_x = 0, win_y = 0, win_w = 0, win_h = 0;
    unsigned last_serial = ~0u;
    std::string title;
};

void DestroySeamless(SeamlessWindow &slot)
{
    if (slot.texture) SDL_DestroyTexture(slot.texture);
    if (slot.renderer) SDL_DestroyRenderer(slot.renderer);
    if (slot.window) SDL_DestroyWindow(slot.window);
    slot = {};
}

void SyncSeamless(std::map<unsigned, SeamlessWindow> &windows, bool enabled)
{
    if (!enabled)
    {
        for (auto &entry : windows)
            DestroySeamless(entry.second);
        windows.clear();
        return;
    }
    std::map<unsigned, bool> live;
    const unsigned serial = User::FrameSerial();
    for (unsigned hwnd = User::GetTopWindow(User::GetDesktopWindow()); hwnd; hwnd = User::GetWindow(hwnd, 2))
    {
        if (!User::IsVisible(hwnd))
            continue;
        Gdi::RECT rect{};
        if (!User::GetWindowRect(hwnd, &rect))
            continue;
        const int width = rect.right - rect.left, height = rect.bottom - rect.top;
        if (width <= 0 || height <= 0)
            continue;
        live[hwnd] = true;
        auto &slot = windows[hwnd];
        char title[128] = "Neo98";
        User::CaptionText(hwnd, title, sizeof title);
        if (!slot.window)
        {
            slot.window = SDL_CreateWindow(title, rect.left, rect.top, width, height, SDL_WINDOW_SHOWN);
            slot.renderer = slot.window ? SDL_CreateRenderer(slot.window, -1, SDL_RENDERER_ACCELERATED) : nullptr;
            slot.win_x = rect.left;
            slot.win_y = rect.top;
            slot.win_w = width;
            slot.win_h = height;
            slot.title = title;
        }
        else
        {
            if (slot.win_x != rect.left || slot.win_y != rect.top)
            {
                SDL_SetWindowPosition(slot.window, rect.left, rect.top);
                slot.win_x = rect.left;
                slot.win_y = rect.top;
            }
            if (slot.win_w != width || slot.win_h != height)
            {
                SDL_SetWindowSize(slot.window, width, height);
                slot.win_w = width;
                slot.win_h = height;
            }
            if (slot.title != title)
            {
                SDL_SetWindowTitle(slot.window, title);
                slot.title = title;
            }
        }
        int pw = 0, ph = 0, stride = 0;
        const unsigned char *pixels = User::HostWindowPixels(hwnd, pw, ph, stride);
        if (!pixels || !slot.renderer || pw <= 0 || ph <= 0)
            continue;
        bool need_upload = slot.last_serial != serial;
        if (!slot.texture || slot.width != pw || slot.height != ph)
        {
            if (slot.texture) SDL_DestroyTexture(slot.texture);
            slot.texture = SDL_CreateTexture(slot.renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, pw, ph);
            slot.width = pw;
            slot.height = ph;
            need_upload = true;
        }
        if (slot.texture && need_upload)
        {
            SDL_UpdateTexture(slot.texture, nullptr, pixels, stride ? stride : pw * 4);
            SDL_RenderClear(slot.renderer);
            SDL_RenderCopy(slot.renderer, slot.texture, nullptr, nullptr);
            SDL_RenderPresent(slot.renderer);
            slot.last_serial = serial;
        }
    }
    for (auto it = windows.begin(); it != windows.end();)
    {
        if (live.count(it->first))
        {
            ++it;
            continue;
        }
        DestroySeamless(it->second);
        it = windows.erase(it);
    }
}

// The Win32 menu sits inside the SDL window, so a client asked for the
// guest size comes out shorter and the taskbar is clipped. Grow the window
// until the client holds the whole guest picture.
void FitClient(SDL_Window *window, int want_w, int want_h)
{
    SDL_SysWMinfo info;
    SDL_VERSION(&info.version);
    if (!window || !SDL_GetWindowWMInfo(window, &info) || info.subsystem != SDL_SYSWM_WINDOWS)
        return;
    RECT client{};
    GetClientRect(info.info.win.window, &client);
    const int have_w = client.right - client.left, have_h = client.bottom - client.top;
    if (have_w == want_w && have_h == want_h)
        return;
    int window_w = 0, window_h = 0;
    SDL_GetWindowSize(window, &window_w, &window_h);
    SDL_SetWindowSize(window, window_w + (want_w - have_w), window_h + (want_h - have_h));
}

void MapPointer(SDL_Window *window, int &x, int &y)
{
    int window_w = 0, window_h = 0, canvas_w = 0, canvas_h = 0, guest_w = 0, guest_h = 0, depth = 0;
    SDL_GetWindowSize(window, &window_w, &window_h);
    User::PixelsSize(canvas_w, canvas_h);
    User::ScreenMode(guest_w, guest_h, depth);
    if (window_w > 0 && window_h > 0)
    {
        x = int((long long)x * canvas_w / window_w);
        y = int((long long)y * canvas_h / window_h);
    }
    GuestScreenScale::CanvasToGuest(x, y, guest_w, guest_h, canvas_w, canvas_h);
}

// The guest holds the mouse: DirectInput took it exclusively, a pointer clip
// is smaller than the screen, or a program puts the pointer back after every
// movement. Same rule as the Mac and Linux hosts.
struct MouseHold
{
    std::chrono::steady_clock::time_point warps[4]{};
    unsigned next = 0;
    bool released = false;
    unsigned released_for = 0;
    bool released_clip = false;
    int shown = -1;
};
MouseHold mouse_hold;
int last_mouse_x = -1, last_mouse_y = -1;
unsigned last_mouse_buttons = 0;
SDL_Window *mouse_window = nullptr;
bool warp_echo = false;
int warp_x = 0, warp_y = 0;

bool MouseRecentres()
{
    if (mouse_hold.next < 4)
        return false;
    const auto oldest = mouse_hold.warps[mouse_hold.next & 3];
    const auto newest = mouse_hold.warps[(mouse_hold.next + 3) & 3];
    return newest - oldest < std::chrono::seconds(1) &&
           std::chrono::steady_clock::now() - newest < std::chrono::seconds(3);
}

bool MouseHeld()
{
    if (X86::Application::DinputMouseExclusive())
        return true;
    if (User::PointerClipActive())
    {
        Gdi::RECT clip{};
        int sw = 0, sh = 0, depth = 0;
        User::ScreenMode(sw, sh, depth);
        if (User::PointerClip(&clip) && (clip.right - clip.left < sw || clip.bottom - clip.top < sh))
            return true;
    }
    return MouseRecentres();
}

void MouseRelease(const char *why)
{
    if (mouse_hold.released || !MouseHeld())
        return;
    mouse_hold.released = true;
    mouse_hold.released_for = User::GetForegroundWindow();
    mouse_hold.released_clip = User::PointerClipActive();
    printf("NEO98 HOST mouse released (%s)\n", why);
    fflush(stdout);
}

void MouseCapture(const char *why)
{
    if (!mouse_hold.released)
        return;
    mouse_hold.released = false;
    printf("NEO98 HOST mouse captured (%s)\n", why);
    fflush(stdout);
}

void WindowFromGuest(SDL_Window *window, int x, int y, int &wx, int &wy)
{
    int guest_w = 0, guest_h = 0, depth = 0, canvas_w = 0, canvas_h = 0, window_w = 0, window_h = 0;
    User::ScreenMode(guest_w, guest_h, depth);
    User::PixelsSize(canvas_w, canvas_h);
    SDL_GetWindowSize(window, &window_w, &window_h);
    GuestScreenScale::GuestToCanvas(x, y, guest_w, guest_h, canvas_w, canvas_h);
    wx = canvas_w > 0 ? int((long long)x * window_w / canvas_w) : x;
    wy = canvas_h > 0 ? int((long long)y * window_h / canvas_h) : y;
}

void FollowGuestCursor(void *, int x, int y)
{
    if (!mouse_window)
        return;
    mouse_hold.warps[mouse_hold.next++ & 3] = std::chrono::steady_clock::now();
    if (mouse_hold.released)
        return;
    int wx = 0, wy = 0;
    WindowFromGuest(mouse_window, x, y, wx, wy);
    // Relative mode already hides the host pointer. A warp there is only a
    // jump the next motion would report as the hand.
    if (SDL_GetRelativeMouseMode())
        return;
    warp_echo = true;
    warp_x = wx;
    warp_y = wy;
    SDL_WarpMouseInWindow(mouse_window, wx, wy);
}

void ServeMouseHold(SDL_Window *window, bool paused, bool seamless)
{
    if (mouse_hold.released && mouse_hold.released_for && !User::IsWindow(mouse_hold.released_for) && !MouseHeld())
        MouseCapture("the window that held it is gone");
    if (mouse_hold.released && mouse_hold.released_clip && !MouseHeld())
        MouseCapture("the pointer clip is gone");
    const bool focused = (SDL_GetWindowFlags(window) & SDL_WINDOW_INPUT_FOCUS) != 0;
    const bool hold = !seamless && !paused && !mouse_hold.released && focused && MouseHeld();
    // A held game keeps looking after the host pointer would have reached the
    // window edge. Clip, DirectInput and a recentring pointer all hold it.
    if (SDL_GetRelativeMouseMode() != hold)
        SDL_SetRelativeMouseMode(hold ? SDL_TRUE : SDL_FALSE);
    SDL_SetWindowGrab(window, hold ? SDL_TRUE : SDL_FALSE);
    const bool over_guest = !seamless && (SDL_GetMouseFocus() == window || hold);
    SDL_ShowCursor(over_guest ? SDL_DISABLE : SDL_ENABLE);
    const int now = mouse_hold.released ? 2 : MouseHeld() ? 1 : 0;
    if (now != mouse_hold.shown)
    {
        mouse_hold.shown = now;
        printf("NEO98 HOST mouse hold=%d released=%d\n", now ? 1 : 0, now == 2 ? 1 : 0);
        fflush(stdout);
    }
}

void DeliverMotion(X86::Application &app, SDL_Window *window, int window_x, int window_y, int rel_x, int rel_y,
                   unsigned buttons)
{
    const Gdi::POINT motion{rel_x, rel_y};
    int mx = window_x, my = window_y;
    MapPointer(window, mx, my);
    if (SDL_GetRelativeMouseMode() || MouseRecentres() || X86::Application::DinputMouseExclusive())
    {
        // The guest owns the motion: the pointer moves by the hand's distance,
        // accelerated as Windows 98 does. DirectInput keeps the mickeys.
        Gdi::POINT at{};
        User::CursorPosition(&at);
        int dx = motion.x, dy = motion.y;
        User::AccelerateMouse(dx, dy);
        mx = at.x + dx;
        my = at.y + dy;
        User::ConfinePointer(mx, my);
    }
    const unsigned guest_buttons = HostMouseButtons::Motion(User::PhysicalMouseButtons(), last_mouse_buttons, buttons);
    last_mouse_buttons = buttons;
    last_mouse_x = mx;
    last_mouse_y = my;
    app.MouseButtons(mx, my, guest_buttons, &motion);
}

bool MapSeamless(const std::map<unsigned, SeamlessWindow> &windows, Uint32 window_id, int &x, int &y)
{
    for (const auto &entry : windows)
    {
        if (!entry.second.window || SDL_GetWindowID(entry.second.window) != window_id)
            continue;
        Gdi::RECT rect{};
        if (!User::GetWindowRect(entry.first, &rect))
            return false;
        x += rect.left;
        y += rect.top;
        return true;
    }
    return false;
}

unsigned UsbModifiers(SDL_Keymod mods, unsigned language)
{
    unsigned usb = (mods & KMOD_LCTRL ? 1 : 0) | (mods & KMOD_LSHIFT ? 2 : 0) |
                   (mods & KMOD_LALT ? 4 : 0) | (mods & KMOD_LGUI ? 8 : 0) |
                   (mods & KMOD_RCTRL ? 16 : 0) | (mods & KMOD_RSHIFT ? 32 : 0) |
                   (mods & KMOD_RALT ? 64 : 0) | (mods & KMOD_RGUI ? 128 : 0);
    // AltGr is Ctrl and Alt on every layout but US English, as on Linux.
    if (language != 0x409 && (mods & KMOD_RALT))
        usb |= 1;
    return usb;
}

struct SessionEnd
{
    bool requested = false;
    unsigned flags = 0, code = 0;
};

void EndSession(void *context, X86::Application &, unsigned flags, unsigned code)
{
    auto &end = *static_cast<SessionEnd *>(context);
    end.requested = true;
    end.flags = flags;
    end.code = code;
}

std::string DriveRoot(int argc, char **argv)
{
    const auto mounted = HostVolume::Scan(argc, argv);
    const char *root = mounted.drive_c ? mounted.drive_c : HostVolume::DefaultDriveC();
    return root ? root : "build/win98-c";
}

bool PlaceDropped(const std::string &root, const char *host, std::string &guest)
{
    std::error_code error;
    const auto absolute = std::filesystem::absolute(host, error);
    const auto base = std::filesystem::absolute(root, error);
    auto relative = absolute.lexically_relative(base);
    if (!relative.empty() && *relative.begin() != "..")
    {
        guest = "C:\\" + relative.generic_string();
        for (char &c : guest)
            if (c == '/')
                c = '\\';
        return true;
    }
    const auto desktop = std::filesystem::path(root) / "WINDOWS" / "DESKTOP";
    if (!std::filesystem::is_directory(desktop))
        return false;
    const auto target = desktop / absolute.filename();
    if (std::filesystem::is_directory(absolute, error))
        std::filesystem::copy(absolute, target,
                              std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing,
                              error);
    else
        std::filesystem::copy_file(absolute, target, std::filesystem::copy_options::overwrite_existing, error);
    if (error)
        return false;
    guest = "C:\\WINDOWS\\DESKTOP\\" + absolute.filename().string();
    return true;
}

bool ShouldAutoOpenDrop(const std::string &path)
{
    const auto ext = std::filesystem::path(path).extension().string();
    return !_stricmp(ext.c_str(), ".exe") || !_stricmp(ext.c_str(), ".com") || !_stricmp(ext.c_str(), ".bat") ||
           !_stricmp(ext.c_str(), ".pif") || !_stricmp(ext.c_str(), ".lnk") || !_stricmp(ext.c_str(), ".msi");
}

int Relaunch(LinuxHost::Session &session, bool exitwindows, bool dos_mode)
{
    Files::System().Flush();
    Registry::Flush();
    if (exitwindows)
        X86::Application::SystemExitHives();
    if (exitwindows && dos_mode && *X86::Application::DosModeProgram())
    {
        _putenv_s("NEO98_DOS_MODE", X86::Application::DosModeProgram());
        _putenv_s("NEO98_DOS_MODE_COMMAND", X86::Application::DosModeCommand());
    }
    session.PrepareRestart();
    session.Stop();
    if (!neo98_win_relaunch_self(nullptr))
    {
        fprintf(stderr, "Restart failed\n");
        return 1;
    }
    return 0;
}
}

// Explorer starts the host with its own folder as the working directory.
// The Win98 drive and the session files live under the repository.
void UseRepositoryFolder()
{
    if (GetFileAttributesA("neo98.py") != INVALID_FILE_ATTRIBUTES)
        return;
    char exe[MAX_PATH] = {};
    const DWORD length = GetModuleFileNameA(nullptr, exe, MAX_PATH);
    if (!length || length >= MAX_PATH)
        return;
    char *slash = strrchr(exe, '\\');
    if (!slash)
        return;
    *slash = 0;
    slash = strrchr(exe, '\\');
    if (!slash || _stricmp(slash + 1, "native-app"))
        return;
    *slash = 0;
    slash = strrchr(exe, '\\');
    if (!slash || _stricmp(slash + 1, "build"))
        return;
    *slash = 0;
    char script[MAX_PATH] = {};
    if (snprintf(script, sizeof script, "%s\\neo98.py", exe) >= int(sizeof script))
        return;
    if (GetFileAttributesA(script) != INVALID_FILE_ATTRIBUTES)
        SetCurrentDirectoryA(exe);
}

bool DriveReady()
{
    return GetFileAttributesA("build\\win98-c\\WINDOWS\\EXPLORER.EXE") != INVALID_FILE_ATTRIBUTES;
}

// Discs and drive D: inserted from the Machine menu stay here until the host
// exits. The startup mounts in HostVolume keep their own providers.
struct LiveMedia
{
    std::unique_ptr<HostVolume::Drive> drive_d;
    std::unique_ptr<HostVolume::Drive> cd_folder;
    std::unique_ptr<HostCdImage::Image> cd_image;
    char cd_letter = 0;
    std::string cd_path;
    std::map<char, std::string> roots;
};

bool CdImagePath(const std::string &path)
{
    if (path.size() < 5)
        return false;
    const char *ext = path.c_str() + path.size() - 4;
    return !_stricmp(ext, ".iso") || !_stricmp(ext, ".cue");
}

char FreeLetter()
{
    for (char letter = 'D'; letter <= 'Z'; ++letter)
        if (!Volume::Exists(letter))
            return letter;
    return 0;
}

void RefreshDosDrives(LinuxHost::Session &session, const LiveMedia &media)
{
#ifdef NEO98_WITH_DOSBOX
    session.RefreshDos(&media.roots);
#else
    (void)session;
    (void)media;
#endif
}

void Notice(SDL_Window *window, const char *title, const char *text)
{
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, title, text, window);
}

// Puts `path` in the CD-ROM drive. A folder is read-only; an ISO or CUE sheet
// is the disc image. Windows 98 is told afterwards and keeps running.
bool InsertCd(LinuxHost::Session &session, SDL_Window *window, LiveMedia &media, const std::string &path)
{
    char letter = media.cd_letter ? media.cd_letter : FreeLetter();
    if (!letter)
    {
        Notice(window, "CD-ROM", "No drive letter is available.");
        return false;
    }
    std::string error;
    auto image = std::make_unique<HostCdImage::Image>();
    auto folder = std::make_unique<HostVolume::Drive>();
    CdAudio::Stop(letter);
    CdAudio::Insert(letter, nullptr);
    if (HostSettings::IsDirectory(path) && folder->Open(path.c_str(), false, "CDROM"))
    {
        Volume::Mount(letter, folder.get(), Volume::Cdrom, false);
        media.cd_image.reset();
        media.cd_folder = std::move(folder);
        media.roots[letter] = path;
    }
    else if (CdImagePath(path) && image->Open(path.c_str(), error))
    {
        Volume::Mount(letter, image.get(), Volume::Cdrom, false);
        CdAudio::Insert(letter, image.get());
        media.cd_folder.reset();
        media.cd_image = std::move(image);
        media.roots.erase(letter);
    }
    else
    {
        Notice(window, "CD-ROM", error.empty() ? "Could not open the disc." : error.c_str());
        return false;
    }
    media.cd_letter = letter;
    media.cd_path = path;
    session.app->ChangeMedium(letter);
    RefreshDosDrives(session, media);
    printf("NEO98 HOST medium %c: cdrom %s\n", letter, path.c_str());
    fflush(stdout);
    return true;
}

bool EjectCd(LinuxHost::Session &session, LiveMedia &media)
{
    if (!media.cd_letter)
        return false;
    const char letter = media.cd_letter;
    CdAudio::Stop(letter);
    CdAudio::Insert(letter, nullptr);
    Volume::Mount(letter, nullptr, Volume::Cdrom, false);
    session.app->ChangeMedium(letter);
    media.cd_image.reset();
    media.cd_folder.reset();
    media.cd_path.clear();
    media.roots.erase(letter);
    RefreshDosDrives(session, media);
    printf("NEO98 HOST medium %c: cdrom (none)\n", letter);
    fflush(stdout);
    return true;
}

bool ChooseDriveD(LinuxHost::Session &session, SDL_Window *window, LiveMedia &media, const std::string &path)
{
    if (!HostSettings::IsDirectory(path))
    {
        Notice(window, "Drive D:", "Choose a folder.");
        return false;
    }
    const bool cd_on_d = media.cd_letter == 'D';
    std::string cd_path = media.cd_path;
    auto drive = std::make_unique<HostVolume::Drive>();
    if (!drive->Open(path.c_str(), true, "HOST"))
    {
        Notice(window, "Drive D:", "Could not mount the folder.");
        return false;
    }
    CdAudio::Stop('D');
    CdAudio::Insert('D', nullptr);
    Volume::Mount('D', drive.get(), Volume::Fixed, true);
    media.drive_d = std::move(drive);
    media.roots['D'] = path;
    session.app->ChangeMedium('D');
    printf("NEO98 HOST medium D: fixed %s\n", path.c_str());
    fflush(stdout);
    if (cd_on_d)
    {
        media.cd_letter = 0;
        media.cd_path.clear();
        media.cd_image.reset();
        media.cd_folder.reset();
        if (!cd_path.empty())
            InsertCd(session, window, media, cd_path);
        else
        {
            const char moved = FreeLetter();
            if (moved)
            {
                Volume::Mount(moved, nullptr, Volume::Cdrom, false);
                session.app->ChangeMedium(moved);
                media.cd_letter = moved;
            }
        }
    }
    RefreshDosDrives(session, media);
    return true;
}

void RememberMedia(int argc, char **argv, LiveMedia &media)
{
    const auto mounted = HostVolume::Scan(argc, argv);
    for (unsigned i = 0; i < mounted.count; ++i)
    {
        const auto &extra = mounted.extra[i];
        if (!extra.letter || !extra.directory)
            continue;
        if (extra.cdrom)
        {
            media.cd_letter = extra.letter;
            media.cd_path = extra.directory;
        }
        else
            media.roots[extra.letter] = extra.directory;
    }
}

#ifdef _WIN32
static LONG WINAPI LogUnhandledException(EXCEPTION_POINTERS *pointers)
{
    const EXCEPTION_RECORD *rec = pointers->ExceptionRecord;
    const CONTEXT *ctx = pointers->ContextRecord;
    char dir[MAX_PATH] = {};
    const DWORD n = GetEnvironmentVariableA("LOCALAPPDATA", dir, MAX_PATH);
    char path[MAX_PATH] = {};
    if (n > 0 && n < MAX_PATH - 40)
    {
        snprintf(path, sizeof path, "%s\\Neo98", dir);
        CreateDirectoryA(path, nullptr);
        snprintf(path, sizeof path, "%s\\Neo98\\Logs", dir);
        CreateDirectoryA(path, nullptr);
        snprintf(path, sizeof path, "%s\\Neo98\\Logs\\crash.log", dir);
    }
    else
    {
        CreateDirectoryA("build\\Logs", nullptr);
        snprintf(path, sizeof path, "build\\Logs\\crash.log");
    }
    char mod_name[MAX_PATH] = "unknown";
    uintptr_t mod_offset = reinterpret_cast<uintptr_t>(rec->ExceptionAddress);
    HMODULE mod = nullptr;
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCSTR>(rec->ExceptionAddress), &mod) &&
        mod)
    {
        GetModuleFileNameA(mod, mod_name, MAX_PATH);
        mod_offset -= reinterpret_cast<uintptr_t>(mod);
    }
    const ULONG_PTR access_type = rec->NumberParameters > 0 ? rec->ExceptionInformation[0] : 0;
    const uintptr_t addr = rec->NumberParameters > 1 ? static_cast<uintptr_t>(rec->ExceptionInformation[1]) : 0;
    const char *op = access_type == 1 ? "write" : access_type == 8 ? "exec" : "read";
    MEMORY_BASIC_INFORMATION mbi{};
    const bool has_mbi = addr && VirtualQuery(reinterpret_cast<LPCVOID>(addr), &mbi, sizeof mbi) == sizeof mbi;
    if (FILE *f = fopen(path, "a"))
    {
#if defined(_M_ARM64) || defined(__aarch64__)
        fprintf(f,
                "UNHANDLED code=0x%08lx op=%s pc=0x%llx (%s+0x%llx) addr=0x%llx mbi_state=0x%lx mbi_prot=0x%lx "
                "x0=0x%llx x8=0x%llx x10=0x%llx lr=0x%llx sp=0x%llx fp=0x%llx x25=0x%llx\n",
                static_cast<unsigned long>(rec->ExceptionCode), op,
                static_cast<unsigned long long>(ctx->Pc), mod_name, static_cast<unsigned long long>(mod_offset),
                static_cast<unsigned long long>(addr),
                static_cast<unsigned long>(has_mbi ? mbi.State : 0),
                static_cast<unsigned long>(has_mbi ? mbi.Protect : 0),
                static_cast<unsigned long long>(ctx->X0),
                static_cast<unsigned long long>(ctx->X8),
                static_cast<unsigned long long>(ctx->X10),
                static_cast<unsigned long long>(ctx->Lr),
                static_cast<unsigned long long>(ctx->Sp),
                static_cast<unsigned long long>(ctx->Fp),
                static_cast<unsigned long long>(ctx->X25));
#else
        fprintf(f,
                "UNHANDLED code=0x%08lx op=%s rip=0x%llx (%s+0x%llx) addr=0x%llx mbi_state=0x%lx mbi_prot=0x%lx "
                "rax=0x%llx rbx=0x%llx rcx=0x%llx rdx=0x%llx rsp=0x%llx rbp=0x%llx rsi=0x%llx rdi=0x%llx\n",
                static_cast<unsigned long>(rec->ExceptionCode), op,
                static_cast<unsigned long long>(ctx->Rip), mod_name, static_cast<unsigned long long>(mod_offset),
                static_cast<unsigned long long>(addr),
                static_cast<unsigned long>(has_mbi ? mbi.State : 0),
                static_cast<unsigned long>(has_mbi ? mbi.Protect : 0),
                static_cast<unsigned long long>(ctx->Rax),
                static_cast<unsigned long long>(ctx->Rbx),
                static_cast<unsigned long long>(ctx->Rcx),
                static_cast<unsigned long long>(ctx->Rdx),
                static_cast<unsigned long long>(ctx->Rsp),
                static_cast<unsigned long long>(ctx->Rbp),
                static_cast<unsigned long long>(ctx->Rsi),
                static_cast<unsigned long long>(ctx->Rdi));
#endif
        fflush(f);
        fclose(f);
    }
    return EXCEPTION_CONTINUE_SEARCH;
}
#endif

int main(int argc, char **argv)
{
#ifdef _WIN32
    _fmode = _O_BINARY;
    UseRepositoryFolder();
    SetUnhandledExceptionFilter(LogUnhandledException);
#endif
    if (const int command = WindowsHost::Command(argc, argv); command >= 0)
        return command;
    if (!WindowsHost::Apply(argc, argv))
        return 1;
    LinuxHost::Options options;
    if (!LinuxHost::Parse(argc, argv, options) || options.help)
    {
        if (options.help)
            LinuxHost::Help(true);
        else
            fprintf(stderr, "Neo98 Windows ARM64 host\n");
        return options.help ? 0 : 1;
    }
    if (const char *program = getenv("NEO98_DOS_MODE"); program && *program)
    {
        options.exe = program;
        const char *line = getenv("NEO98_DOS_MODE_COMMAND");
        options.command = line ? line : "";
        _putenv_s("NEO98_DOS_MODE", "");
        _putenv_s("NEO98_DOS_MODE_COMMAND", "");
        X86::Application::SetDosModeBoot(true);
        printf("NEO98 HOST MS-DOS mode: %s\n", options.exe.c_str());
        fflush(stdout);
    }
#ifdef _WIN32
    // Opt into per-monitor DPI awareness so Windows does not bitmap-scale the
    // window at non-100% display scaling (e.g. 125% / 150%).
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
#endif
    // A game that recentres the pointer must keep ordinary warps. SDL would
    // otherwise turn those warps into relative mode and leave the pointer caught.
    SDL_SetHint(SDL_HINT_WINDOWS_DPI_AWARENESS, "permonitorv2");
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
    SDL_SetHint("SDL_MOUSE_EMULATE_WARP_WITH_RELATIVE", "0");
    SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "0");
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS))
    {
        fprintf(stderr, "%s\n", SDL_GetError());
        return 1;
    }
    SDL_EventState(SDL_DROPFILE, SDL_ENABLE);
    if (argc <= 1 && !DriveReady())
    {
        neo98_win_setup_assistant();
        char iso[512] = {}, key[64] = {};
        if (!neo98_win_setup_dialog(iso, sizeof iso, key, sizeof key) || !neo98_win_run_setup(iso, key))
        {
            SecureZeroMemory(key, sizeof key);
            SDL_Quit();
            return 1;
        }
        SecureZeroMemory(key, sizeof key);
        if (!DriveReady())
        {
            MessageBoxW(nullptr, L"Windows 98 setup did not finish.", L"Neo98 setup", MB_OK | MB_ICONERROR);
            SDL_Quit();
            return 1;
        }
    }
    static LinuxHost::Session session(argc, argv, options);
    static HostAudio::Device audio;
    audio.Install();
    static HostDeviceService::Service hardware;
    hardware.Install();
    hardware.SetWifi(options.wifi);
    Sound::Microphone::SetEnabled(options.microphone);
    Gpu::Backend *gpu = HostGpu::Install();
    X86::Application::SetGpuBackend(gpu);
    static WindowsHost::States states(WindowsHost::game_folder);
    static SessionEnd session_end;
    X86::Application::SetSessionEndHook(&session_end, EndSession);
    X86::Application::SetFaultBox(true);
#ifdef _WIN32
    // Opt out of Windows 11 EcoQoS / Efficiency Mode throttling on ARM64 and x64,
    // keep the foreground emulator responsive ahead of background apps, and request
    // a 1 ms multimedia timer period so frame pacing and SDL_Delay(1) stay accurate.
    {
        SetPriorityClass(GetCurrentProcess(), ABOVE_NORMAL_PRIORITY_CLASS);
        PROCESS_POWER_THROTTLING_STATE pts{};
        pts.Version = PROCESS_POWER_THROTTLING_CURRENT_VERSION;
        pts.ControlMask = PROCESS_POWER_THROTTLING_EXECUTION_SPEED | PROCESS_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION;
        pts.StateMask = 0;
        SetProcessInformation(GetCurrentProcess(), ProcessPowerThrottling, &pts, sizeof pts);
        SetThreadExecutionState(ES_CONTINUOUS | ES_SYSTEM_REQUIRED | ES_DISPLAY_REQUIRED);
        if (HMODULE winmm = LoadLibraryA("winmm.dll"))
            if (auto begin_period = reinterpret_cast<unsigned(WINAPI *)(unsigned)>(GetProcAddress(winmm, "timeBeginPeriod")))
                begin_period(1);
    }
#endif
    X86::Application::SetCrashHook(&session, [](void *context, X86::Application &process, const char *reason) {
        static_cast<LinuxHost::Session *>(context)->Report(reason, process);
    });
    if (!session.Start(true, [&]() { return states.Prepare(options.load_state); },
                       [&](X86::Application &app, const unsigned short *clock) { return states.BeforeStart(app, clock); }))
    {
        if (!session.forwarded)
            neo98_win_setup_assistant();
        SDL_Quit();
        return session.forwarded ? 0 : 1;
    }
    const std::string drive_c = DriveRoot(argc, argv);
    neo98_win_set_drive_c(drive_c.c_str());
    LiveMedia media;
    RememberMedia(argc, argv, media);
    states.Attach(*session.app);
    if (!states.Rebuilt() && options.command.empty() && !_stricmp(options.exe.c_str(), "C:\\WINDOWS\\EXPLORER.EXE"))
        session.app->PlayStartupSound();
    if (!options.open_host.empty())
        X86::Application::RequestOpen(options.open_host.c_str());

    SDL_Rect usable{};
    if (SDL_GetDisplayUsableBounds(0, &usable) == 0 && usable.w >= 640 && usable.h >= 480)
        User::SetScreenPanel(usable.w, usable.h);
    int width = 0, height = 0;
    User::PixelsSize(width, height);
    const int scale = int(options.scale ? options.scale : 1);
    int win_w = width * scale, win_h = height * scale;
    GuestScreenScale::WindowForCanvas(width, height, scale, usable.w, usable.h, win_w, win_h);
    Uint32 window_flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI;
    if (options.fullscreen)
        window_flags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
#if defined(__x86_64__) || defined(_M_X64)
    const char *window_title = "Neo98 Windows x64";
#else
    const char *window_title = "Neo98 Windows ARM64";
#endif
    SDL_Window *window = SDL_CreateWindow(window_title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                          win_w, win_h, window_flags);
    if (!window)
    {
        fprintf(stderr, "%s\n", SDL_GetError());
        return 1;
    }
    SetUnhandledExceptionFilter([](EXCEPTION_POINTERS *ep) -> LONG {
        fprintf(stderr, "NEO98 HOST CRASH code=%08lx addr=%p\n",
                ep && ep->ExceptionRecord ? ep->ExceptionRecord->ExceptionCode : 0ul,
                ep && ep->ExceptionRecord ? ep->ExceptionRecord->ExceptionAddress : nullptr);
        fflush(stderr);
        return EXCEPTION_EXECUTE_HANDLER;
    });
    neo98_win_install_menu(window);
    neo98_win_set_menu_checks(window, 0, options.seamless ? 1 : 0, options.fullscreen ? 1 : 0);
    mouse_window = window;
    X86::Application::SetHostCursorProvider(nullptr, FollowGuestCursor);
    if (!options.fullscreen)
        FitClient(window, win_w, win_h);
    if (!options.seamless)
        SDL_ShowWindow(window);
#ifdef NEO98_WITH_VULKAN
    // Direct Win32 Vulkan swapchain presentation (AttachWin32 / PresentPixels)
    // is part of the follow-up Vulkan PR; this base port presents via SDL2.
    bool vulkan_desktop = false;
    bool scanout_enabled = false;
#else
    bool vulkan_desktop = false;
#endif
    const bool had_vulkan_desktop = vulkan_desktop;
    unsigned vulkan_present_failures = 0;
    SDL_Renderer *renderer = nullptr;
    SDL_Texture *texture = nullptr;
    auto ensure_fallback = [&]() {
        if (!renderer)
        {
            if (!had_vulkan_desktop)
                renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED);
            if (!renderer)
                renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
        }
        if (renderer && !texture)
            texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, width, height);
    };
    if (!vulkan_desktop)
        ensure_fallback();

    ClipState clip;
    static X86::HostClipboard::Provider provider;
    provider = {&clip, ClipText, ClipFiles, ClipImage};
    X86::HostClipboard::SetProvider(&provider);
    OfferHostClipboard(clip);

    const unsigned language = HostKeymap::Language();
    bool running = true, paused = false, seamless = options.seamless, fullscreen = options.fullscreen;
    bool reboot = false, exitwindows_reboot = false, dos_mode_next = false, dos_mode_end = false;
    unsigned buttons = 0;
    unsigned guest_clip = X86::HostClipboard::Guest().generation;
    std::map<unsigned, SeamlessWindow> seamless_windows;
    User::SetHostWindowSurfaces(seamless);
    User::ShowPointer(!seamless);
    if (seamless)
        SDL_HideWindow(window);
    const auto started = std::chrono::steady_clock::now();
    auto last_call_time = started, last_input_time = started, waiting_since = started;
    unsigned last_calls = session.app->ApiCalls();
    bool was_waiting = false, hang_now = false;

    while (running && !session.Finished())
    {
        if (options.seconds &&
            std::chrono::steady_clock::now() - started >= std::chrono::seconds(options.seconds))
            running = false;
        SDL_Event event;
        bool have_event = false;
        if (!User::Dirty() && (paused || !session.app->SystemRunnable()))
            have_event = SDL_WaitEventTimeout(&event, 4) != 0;
        while (have_event || SDL_PollEvent(&event))
        {
            have_event = false;
            if (event.type == SDL_QUIT)
                running = false;
            else if (event.type == SDL_DROPFILE)
            {
                std::string guest;
                if (PlaceDropped(drive_c, event.drop.file, guest) && ShouldAutoOpenDrop(guest))
                    X86::Application::RequestOpen(guest.c_str());
                fprintf(stderr, "NEO98 HOST drop %s\n", event.drop.file);
                SDL_free(event.drop.file);
            }
            else if (event.type == SDL_KEYDOWN && event.key.keysym.sym == SDLK_F11)
            {
                fullscreen = !fullscreen;
                SDL_SetWindowFullscreen(window, fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
            }
            else if (event.type == SDL_KEYDOWN || event.type == SDL_KEYUP)
            {
                if (event.type == SDL_KEYDOWN && (event.key.keysym.mod & KMOD_CTRL) && (event.key.keysym.mod & KMOD_SHIFT) &&
                    event.key.keysym.sym == SDLK_m)
                {
                    paused = !paused;
                    X86::Application::PauseMachine(paused);
                    if (paused)
                        MouseRelease("pause");
                    else
                        MouseCapture("the pause is over");
                    continue;
                }
                // Ctrl+Alt lets a held mouse go, as Control-Option does on the Mac.
                // The keys still reach the guest as the modifiers they are.
                if (event.type == SDL_KEYDOWN && !event.key.repeat)
                {
                    const auto sym = event.key.keysym.sym;
                    const unsigned mod = unsigned(event.key.keysym.mod | SDL_GetModState());
                    if ((sym == SDLK_LCTRL || sym == SDLK_RCTRL || sym == SDLK_LALT || sym == SDLK_RALT) &&
                        (mod & KMOD_CTRL) && (mod & KMOD_ALT) && !(mod & (KMOD_SHIFT | KMOD_GUI)))
                        MouseRelease("ctrl+alt");
                }
                session.app->KeyboardModifiers(UsbModifiers(SDL_GetModState(), language));
                auto key = UsbKeys::Map(event.key.keysym.scancode, language, SDL_GetModState() & KMOD_NUM);
                if (key.vk)
                {
                    session.app->RawKey(key.vk, 0, event.type == SDL_KEYDOWN, key.scan, key.extended);
                    last_input_time = std::chrono::steady_clock::now();
                }
            }
            else if (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_FOCUS_GAINED)
            {
                OfferHostClipboard(clip);
            }
            else if (event.type == SDL_MOUSEMOTION)
            {
                if (paused || mouse_hold.released)
                    continue;
                if (warp_echo && !SDL_GetRelativeMouseMode() &&
                    event.motion.x >= warp_x - 1 && event.motion.x <= warp_x + 1 &&
                    event.motion.y >= warp_y - 1 && event.motion.y <= warp_y + 1)
                {
                    warp_echo = false;
                    continue;
                }
                warp_echo = false;
                if (seamless)
                {
                    int x = event.motion.x, y = event.motion.y;
                    if (!MapSeamless(seamless_windows, event.motion.windowID, x, y))
                        continue;
                    const Gdi::POINT motion{event.motion.xrel, event.motion.yrel};
                    session.app->MouseButtons(x, y, buttons, &motion);
                }
                else
                    DeliverMotion(*session.app, window, event.motion.x, event.motion.y, event.motion.xrel,
                                  event.motion.yrel, buttons);
                last_input_time = std::chrono::steady_clock::now();
            }
            else if (event.type == SDL_MOUSEBUTTONDOWN || event.type == SDL_MOUSEBUTTONUP)
            {
                if (paused)
                    continue;
                if (mouse_hold.released)
                {
                    if (event.type != SDL_MOUSEBUTTONDOWN)
                        continue;
                    MouseCapture("press");
                }
                const unsigned bit = event.button.button == SDL_BUTTON_LEFT ? 1 : event.button.button == SDL_BUTTON_RIGHT ? 2 : 4;
                if (event.type == SDL_MOUSEBUTTONDOWN) buttons |= bit;
                else buttons &= ~bit;
                int x = event.button.x, y = event.button.y;
                if (seamless)
                {
                    if (!MapSeamless(seamless_windows, event.button.windowID, x, y))
                        continue;
                }
                else if (MouseHeld() && !mouse_hold.released)
                {
                    Gdi::POINT at{};
                    User::CursorPosition(&at);
                    x = at.x;
                    y = at.y;
                }
                else
                    MapPointer(window, x, y);
                last_mouse_buttons = buttons;
                session.app->MouseButtons(x, y, buttons);
                last_input_time = std::chrono::steady_clock::now();
            }
            else if (event.type == SDL_MOUSEWHEEL)
            {
                if (paused || mouse_hold.released)
                    continue;
                int x = 0, y = 0;
                SDL_GetMouseState(&x, &y);
                if (seamless)
                {
                    if (!MapSeamless(seamless_windows, event.wheel.windowID, x, y))
                        continue;
                }
                else if (MouseHeld() && !mouse_hold.released)
                {
                    Gdi::POINT at{};
                    User::CursorPosition(&at);
                    x = at.x;
                    y = at.y;
                }
                else
                    MapPointer(window, x, y);
                session.app->MouseButtons(x, y, buttons);
                session.app->MouseWheel(event.wheel.y);
            }
            else if (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_FOCUS_LOST)
            {
                session.app->KeyboardModifiers(0);
                SDL_SetRelativeMouseMode(SDL_FALSE);
                SDL_SetWindowGrab(window, SDL_FALSE);
                SDL_ShowCursor(SDL_ENABLE);
            }
        }

        while (int command = neo98_win_take_command())
        {
            switch (command)
            {
            case NEO98_WIN_QUIT: running = false; break;
            case NEO98_WIN_PAUSE:
                paused = !paused;
                X86::Application::PauseMachine(paused);
                if (paused)
                    MouseRelease("pause");
                else
                    MouseCapture("the pause is over");
                break;
            case NEO98_WIN_MOUSE_RELEASE:
                MouseRelease("menu");
                break;
            case NEO98_WIN_SEAMLESS:
                seamless = !seamless;
                User::SetHostWindowSurfaces(seamless);
                User::ShowPointer(!seamless);
                if (seamless) SDL_HideWindow(window);
                else SDL_ShowWindow(window);
                break;
            case NEO98_WIN_FULLSCREEN:
                fullscreen = !fullscreen;
                SDL_SetWindowFullscreen(window, fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
                break;
            case NEO98_WIN_CLIP_TO_GUEST: OfferHostClipboard(clip); break;
            case NEO98_WIN_CLIP_FROM_GUEST: TakeGuestClipboard(); break;
            case NEO98_WIN_SETUP:
            {
                char iso[512] = {}, key[64] = {};
                if (neo98_win_setup_dialog(iso, sizeof iso, key, sizeof key))
                {
                    neo98_win_run_setup(iso, key);
                    SecureZeroMemory(key, sizeof key);
                }
                break;
            }
            case NEO98_WIN_RESTART:
                reboot = true;
                running = false;
                break;
            case NEO98_WIN_SAVE_STATE:
                states.Save();
                break;
            case NEO98_WIN_LOAD_STATE:
                states.LoadLast();
                break;
            case NEO98_WIN_DRIVE_D:
            {
                char path[1024] = {};
                if (neo98_win_pick_folder(window, path, sizeof path))
                    ChooseDriveD(session, window, media, path);
                break;
            }
            case NEO98_WIN_CD_IMAGE:
            {
                char path[1024] = {};
                if (neo98_win_pick_cd(window, path, sizeof path))
                    InsertCd(session, window, media, path);
                break;
            }
            case NEO98_WIN_CD_FOLDER:
            {
                char path[1024] = {};
                if (neo98_win_pick_folder(window, path, sizeof path))
                    InsertCd(session, window, media, path);
                break;
            }
            case NEO98_WIN_CD_EJECT:
                EjectCd(session, media);
                break;
            case NEO98_WIN_COPY_FILE:
            {
                std::vector<char> paths(32768, '\0');
                if (neo98_win_pick_files(window, paths.data(), unsigned(paths.size())))
                {
                    std::string guest;
                    for (const char *p = paths.data(); *p; p += strlen(p) + 1)
                        PlaceDropped(drive_c, p, guest);
                }
                break;
            }
            case NEO98_WIN_COPY_FOLDER:
            {
                char path[1024] = {};
                std::string guest;
                if (neo98_win_pick_folder(window, path, sizeof path))
                    PlaceDropped(drive_c, path, guest);
                break;
            }
            case NEO98_WIN_OPEN_DRIVE_C:
                neo98_win_open_folder(drive_c.c_str());
                break;
            case NEO98_WIN_OPEN_CRASH_REPORTS:
            {
                const auto reports = std::filesystem::path(drive_c).parent_path() / "crash-reports";
                neo98_win_open_folder(reports.string().c_str());
                break;
            }
            case NEO98_WIN_MIDI_SOUNDFONT:
            {
                char path[1024] = {};
                if (neo98_win_pick_soundfont(window, path, sizeof path))
                {
                    std::string sf_err;
                    HostSoundFont::Choose(path, sf_err);
                }
                break;
            }
            case NEO98_WIN_MIDI_BUILTIN:
            {
                std::string sf_err;
                HostSoundFont::Choose("", sf_err);
                break;
            }
            default:
                if (command >= NEO98_WIN_AUDIO_OUT_BASE && command < NEO98_WIN_AUDIO_OUT_BASE + 65)
                {
                    const int idx = command - NEO98_WIN_AUDIO_OUT_BASE - 1;
                    const char *name = idx >= 0 ? SDL_GetAudioDeviceName(idx, 0) : nullptr;
                    audio.SelectOutput(name);
                    neo98_win_set_audio_devices(HostAudio::SelectedOutputDevice().c_str(),
                                                HostAudio::SelectedInputDevice().c_str());
                }
                else if (command >= NEO98_WIN_AUDIO_IN_BASE && command < NEO98_WIN_AUDIO_IN_BASE + 65)
                {
                    const int idx = command - NEO98_WIN_AUDIO_IN_BASE - 1;
                    const char *name = idx >= 0 ? SDL_GetAudioDeviceName(idx, 1) : nullptr;
                    audio.SelectInput(name);
                    neo98_win_set_audio_devices(HostAudio::SelectedOutputDevice().c_str(),
                                                HostAudio::SelectedInputDevice().c_str());
                }
                break;
            }
        }

        if (options.pause_unfocused)
        {
            const bool focused = (SDL_GetWindowFlags(window) & SDL_WINDOW_INPUT_FOCUS) != 0;
            if (!focused && !paused)
            {
                paused = true;
                X86::Application::PauseMachine(true);
            }
        }

        ServeMouseHold(window, paused, seamless);
        if (!paused)
        {
            session.app->Pump(8);
            SDL_PumpEvents();
            X86::Application::PumpChildren(8);
            SDL_PumpEvents();
        }
        states.Poll();
        static auto next_handoff = std::chrono::steady_clock::now();
        if (std::chrono::steady_clock::now() >= next_handoff)
        {
            next_handoff = std::chrono::steady_clock::now() + std::chrono::milliseconds(200);
            std::vector<std::string> requests;
            if (HostSingle::Take(requests))
            {
                SDL_ShowWindow(window);
                SDL_RaiseWindow(window);
                for (const auto &request : requests)
                {
                    if (request.compare(0, 5, "open ") == 0)
                        X86::Application::RequestOpen(request.substr(5).c_str());
                    else if (request.compare(0, 5, "game ") == 0)
                        X86::Application::RequestOpen(request.substr(5).c_str());
                }
            }
        }
        unsigned end_flags = 0, end_code = 0;
        if (session_end.requested || (session.app->Status() == X86::Application::Exited &&
                                      X86::Application::SessionCommitted(end_flags, end_code)))
        {
            const unsigned flags = session_end.requested ? session_end.flags : end_flags;
            const unsigned code = session_end.requested ? session_end.code : end_code;
            printf("NEO98 HOST exitwindows flags=%08x code=%u\n", flags, code);
            fflush(stdout);
            reboot = !(flags & 9) || (flags & 2);
            dos_mode_next = code == X86::Application::SessionExitToDos;
            exitwindows_reboot = reboot;
            running = false;
        }
        if (!states.Restart().empty())
        {
            const std::string state = states.Restart();
            const std::string folder = WindowsHost::game_folder;
            session.Stop();
            neo98_win_relaunch_game(folder.c_str(), nullptr, state.c_str());
            break;
        }
        session.app->SyncSurfaces();
        User::Render();
        int next_w = 0, next_h = 0;
        User::PixelsSize(next_w, next_h);
        if (next_w > 0 && next_h > 0 && (next_w != width || next_h != height))
        {
            width = next_w;
            height = next_h;
            if (texture)
            {
                SDL_DestroyTexture(texture);
                texture = nullptr;
            }
            if (!vulkan_desktop)
                ensure_fallback();
            if (!seamless && !fullscreen && !(SDL_GetWindowFlags(window) & SDL_WINDOW_MAXIMIZED))
            {
                int win_w = width * scale, win_h = height * scale;
                GuestScreenScale::WindowForCanvas(width, height, scale, usable.w, usable.h, win_w, win_h);
                SDL_SetWindowSize(window, win_w, win_h);
                FitClient(window, win_w, win_h);
            }
        }
        if (!seamless)
        {
            bool gpu_shown = false;
            int out_w = width * scale, out_h = height * scale;
            SDL_GetWindowSize(window, &out_w, &out_h);
            static int last_mode = -1, last_cw = -1, last_ch = -1, last_ow = -1, last_oh = -1;
            static const unsigned char *last_scanout = nullptr;
            const unsigned char *scanout_bits = User::ScanoutBits();
            int present_mode = 0;
            const unsigned char *pixels = reinterpret_cast<const unsigned char *>(session.app->ConsolePixels());
            if (!pixels && !gpu_shown) pixels = User::Pixels();
            if (!gpu_shown && pixels && !vulkan_desktop)
            {
                present_mode = 3;
            }
            if (!gpu_shown && pixels && !vulkan_desktop)
            {
                ensure_fallback();
                if (texture)
                {
                    SDL_UpdateTexture(texture, nullptr, pixels, width * 4);
                    SDL_RenderClear(renderer);
                    if (fullscreen)
                    {
                        int out_w = width, out_h = height;
                        SDL_GetRendererOutputSize(renderer, &out_w, &out_h);
                        SDL_Rect dst{};
                        GuestScreenScale::PictureInWindow(out_w, out_h, width, height, dst.x, dst.y, dst.w, dst.h);
                        SDL_RenderCopy(renderer, texture, nullptr, &dst);
                    }
                    else
                    {
                        SDL_RenderCopy(renderer, texture, nullptr, nullptr);
                    }
                    SDL_RenderPresent(renderer);
                }
            }
        }
        SyncSeamless(seamless_windows, seamless);
        neo98_win_set_menu_checks(window, paused ? 1 : 0, seamless ? 1 : 0, fullscreen ? 1 : 0);
        if (X86::HostClipboard::Guest().generation != guest_clip)
        {
            guest_clip = X86::HostClipboard::Guest().generation;
            TakeGuestClipboard();
        }
        const auto now = std::chrono::steady_clock::now();
        if (const unsigned calls = session.app->ApiCalls(); calls != last_calls)
        {
            last_calls = calls;
            last_call_time = now;
        }
        else if (vulkan_desktop && User::ScanoutBits() && !paused)
        {
            // Active 3D frames render through Vulkan even between guest API ticks; avoid false "(not responding)".
            last_call_time = now;
        }
        const bool input_waiting = last_input_time > last_call_time;
        const bool waiting = !paused && (input_waiting || session.app->SystemRunnable());
        HostHang::Observe(waiting_since, was_waiting, now, last_call_time, last_input_time, input_waiting, waiting);
        const bool stalled = waiting && now - waiting_since >= std::chrono::seconds(3);
        if (stalled != hang_now)
        {
            hang_now = stalled;
            fprintf(stderr, "NEO98 HOST hang %s\n", stalled ? "begin" : "end");
            SDL_SetWindowTitle(window, stalled ? "Neo98 Windows ARM64 (not responding)" : "Neo98 Windows ARM64");
        }
        SDL_Delay(paused ? 10 : 1);
    }

    if (X86::Application::DosModeBoot() && !reboot &&
        (session.app->Status() == X86::Application::Exited || session.app->Status() == X86::Application::Failed))
    {
        printf("NEO98 HOST MS-DOS mode ends; Windows starts again\n");
        fflush(stdout);
        reboot = true;
        dos_mode_end = true;
    }
    if (!options.screenshot.empty() && !session.Screenshot(options.screenshot))
        fprintf(stderr, "Screenshot failed: %s\n", options.screenshot.c_str());
    if (session.app && session.app->Status() == X86::Application::Failed)
        fprintf(stderr, "%s\n", session.app->Error());

    SyncSeamless(seamless_windows, false);
    X86::Application::SetHostCursorProvider(nullptr, nullptr);
    mouse_window = nullptr;
    SDL_SetRelativeMouseMode(SDL_FALSE);
    SDL_SetWindowGrab(window, SDL_FALSE);
    SDL_ShowCursor(SDL_ENABLE);
    X86::HostClipboard::SetProvider(nullptr);
    if (texture) SDL_DestroyTexture(texture);
    if (renderer) SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    if (reboot)
    {
        const int result = Relaunch(session, exitwindows_reboot, dos_mode_next);
        SDL_Quit();
        return result;
    }
    const int result = session.app ? session.Result() : 0;
    session.Stop();
    SDL_Quit();
    (void)dos_mode_end;
    return result;
}
