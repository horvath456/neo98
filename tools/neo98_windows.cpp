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
#ifdef FindWindow
#undef FindWindow
#endif
#ifdef GetWindowText
#undef GetWindowText
#endif
#ifdef GetClassName
#undef GetClassName
#endif
#include "host_seamless.h"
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
#include <propsys.h>
#ifdef PostMessage
#undef PostMessage
#endif
#ifdef FindWindow
#undef FindWindow
#endif
#ifdef SendMessage
#undef SendMessage
#endif
#ifdef GetClassName
#undef GetClassName
#endif
#ifdef GetWindowText
#undef GetWindowText
#endif
#endif
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

struct LiveMedia;
bool ResolveHostFileToGuest(LinuxHost::Session *session, LiveMedia *media, const std::string &drive_c,
                            const std::wstring &host_w, std::string &guest_ansi);
bool GuestFileToHostWide(const LiveMedia *media, const std::string &drive_c,
                         const char *guest_ansi, std::wstring &host_w);

namespace
{
struct ClipState
{
    std::u16string text;
    std::string drive_c;
    LinuxHost::Session *session = nullptr;
    LiveMedia *media = nullptr;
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

bool ClipFiles(void *context, char **list, unsigned *bytes)
{
    auto *state = static_cast<ClipState *>(context);
    if (!list || !bytes)
        return false;
    wchar_t *wide_list = nullptr;
    unsigned wide_chars = 0;
    if (!neo98_win_clipboard_get_files_wide(&wide_list, &wide_chars) || !wide_list)
        return false;
    std::string out;
    for (const wchar_t *at = wide_list; *at; at += wcslen(at) + 1)
    {
        std::string guest;
        if (!ResolveHostFileToGuest(state ? state->session : nullptr, state ? state->media : nullptr,
                                    state ? state->drive_c : std::string(), at, guest))
            continue;
        out.append(guest);
        out.push_back('\0');
    }
    free(wide_list);
    if (out.empty())
        return false;
    out.push_back('\0');
    *bytes = unsigned(out.size());
    *list = static_cast<char *>(malloc(out.size()));
    if (!*list)
        return false;
    memcpy(*list, out.data(), out.size());
    return true;
}

bool ClipImage(void *, unsigned char **dib, unsigned *bytes)
{
    return neo98_win_clipboard_image(dib, bytes) != 0;
}

unsigned OfferHostClipboard(ClipState &clip)
{
    uint16_t *units = nullptr;
    unsigned count = 0;
    clip.text.clear();
    if (neo98_win_clipboard_get(&units, &count) && units)
    {
        clip.text.assign(reinterpret_cast<char16_t *>(units), count);
        free(units);
    }
    const unsigned kinds = neo98_win_clipboard_kinds() | (clip.text.empty() ? 0 : X86::HostClipboard::Text);
    X86::HostClipboard::Offer(kinds);
    return kinds;
}

void TakeGuestClipboard(const ClipState &clip)
{
    const auto &guest = X86::HostClipboard::Guest();
    const bool has_text = guest.text && guest.text_units;
    const bool has_dib = guest.image && guest.image_bytes;
    const bool has_files = guest.files && *guest.files;
    if (!has_text && !has_dib && !has_files)
        return;
    std::wstring wide_files;
    if (has_files)
    {
        for (const char *at = guest.files; *at; at += strlen(at) + 1)
        {
            std::wstring host_w;
            if (!GuestFileToHostWide(clip.media, clip.drive_c, at, host_w) || host_w.empty())
                continue;
            wide_files.append(host_w);
            wide_files.push_back(L'\0');
        }
        if (!wide_files.empty())
            wide_files.push_back(L'\0');
    }
    if (!has_text && !has_dib && wide_files.empty())
        return;
    neo98_win_clipboard_put_guest_wide(guest.text, guest.text_units,
                                       wide_files.empty() ? nullptr : wide_files.data(),
                                       guest.image, guest.image_bytes);
}

std::wstring Utf8ToWide(const char *text)
{
    if (!text || !*text)
        return {};
    const int need = MultiByteToWideChar(CP_UTF8, 0, text, -1, nullptr, 0);
    if (need <= 0)
        return {};
    std::wstring out(size_t(need), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text, -1, &out[0], need);
    out.resize(wcslen(out.c_str()));
    return out;
}

std::wstring AnsiToWide(const char *text)
{
    if (!text || !*text)
        return {};
    const int need = MultiByteToWideChar(CP_ACP, 0, text, -1, nullptr, 0);
    if (need <= 0)
        return {};
    std::wstring out(size_t(need), L'\0');
    MultiByteToWideChar(CP_ACP, 0, text, -1, &out[0], need);
    out.resize(wcslen(out.c_str()));
    return out;
}

std::string WideToUtf8(const std::wstring &text)
{
    if (text.empty())
        return {};
    const int need = WideCharToMultiByte(CP_UTF8, 0, text.c_str(), -1, nullptr, 0, nullptr, nullptr);
    if (need <= 0)
        return {};
    std::string out(size_t(need), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.c_str(), -1, &out[0], need, nullptr, nullptr);
    out.resize(strlen(out.c_str()));
    return out;
}

std::string WideToAnsi(const std::wstring &text, bool *lossy = nullptr)
{
    if (lossy)
        *lossy = false;
    if (text.empty())
        return {};
    BOOL used_default = FALSE;
    const int need = WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, text.c_str(), -1,
                                         nullptr, 0, nullptr, &used_default);
    if (need <= 0)
        return {};
    std::string out(size_t(need), '\0');
    WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, text.c_str(), -1,
                        &out[0], need, nullptr, &used_default);
    out.resize(strlen(out.c_str()));
    if (lossy && used_default)
        *lossy = true;
    return out;
}

std::string Utf8ToAnsi(const char *text)
{
    return WideToAnsi(Utf8ToWide(text));
}

std::string WideToGuestAnsi(const std::wstring &text, bool *lossy = nullptr)
{
    if (lossy)
        *lossy = false;
    std::string out;
    out.reserve(text.size() * 2);
    for (wchar_t ch : text)
    {
        char buf[4];
        unsigned written = 0;
        if (Win98CjkFont::AppendAnsi(buf, written, sizeof buf, unsigned(ch)))
        {
            if (lossy && written == 1 && buf[0] == '?' && ch != L'?')
                *lossy = true;
            out.append(buf, written);
        }
        else
        {
            if (lossy)
                *lossy = true;
            out.push_back('?');
        }
    }
    return out;
}

std::wstring GuestAnsiToWide(const char *text)
{
    if (!text || !*text)
        return {};
    std::wstring out;
    const bool mb = Win98CjkFont::page.Multibyte();
    for (const unsigned char *p = reinterpret_cast<const unsigned char *>(text); *p; ++p)
    {
        unsigned c = 0;
        if (mb && p[1] && Win98CjkFont::Pair(p[0], p[1]))
        {
            c = Win98CjkFont::page.Wide((unsigned(p[0]) << 8) | p[1]);
            ++p;
        }
        else if (mb && p[0] >= 0x80)
            c = Win98CjkFont::page.Wide(p[0]);
        else
            c = Win98CodePages::Wide(*Win98CodePages::session.ansi, p[0]);
        out.push_back(wchar_t(c ? c : L'?'));
    }
    return out;
}

bool FullPathWide(const std::wstring &path, std::wstring &out)
{
    if (path.empty())
        return false;
    std::vector<wchar_t> buf(32768, L'\0');
    if (!_wfullpath(buf.data(), path.c_str(), buf.size()))
        return false;
    out.assign(buf.data());
    for (wchar_t &c : out)
        if (c == L'/')
            c = L'\\';
    return true;
}

bool RelativeUnderWide(const std::wstring &file_w, const std::wstring &root_w, std::wstring &rel_w)
{
    std::wstring file_full, root_full;
    if (!FullPathWide(file_w, file_full) || !FullPathWide(root_w, root_full))
        return false;
    while (root_full.size() > 3 && root_full.back() == L'\\')
        root_full.pop_back();
    const bool root_slash = !root_full.empty() && root_full.back() == L'\\';
    if (_wcsnicmp(file_full.c_str(), root_full.c_str(), root_full.size()) != 0)
        return false;
    if (!root_slash && file_full.size() > root_full.size() && file_full[root_full.size()] != L'\\')
        return false;
    size_t pos = root_full.size();
    while (pos < file_full.size() && file_full[pos] == L'\\')
        ++pos;
    rel_w = file_full.substr(pos);
    return true;
}

std::string GuestTextToUtf8(const char *text)
{
    if (!text || !*text)
        return {};
    std::string out;
    const bool mb = Win98CjkFont::page.Multibyte();
    for (const unsigned char *p = reinterpret_cast<const unsigned char *>(text); *p; ++p)
    {
        unsigned c = 0;
        if (mb && p[1] && Win98CjkFont::Pair(p[0], p[1]))
        {
            c = Win98CjkFont::page.Wide((unsigned(p[0]) << 8) | p[1]);
            ++p;
        }
        else if (mb && p[0] >= 0x80)
            c = Win98CjkFont::page.Wide(p[0]);
        else
            c = Win98CodePages::Wide(*Win98CodePages::session.ansi, p[0]);
        if (c < 0x80)
            out += char(c);
        else if (c < 0x800)
        {
            out += char(0xc0 | (c >> 6));
            out += char(0x80 | (c & 0x3f));
        }
        else
        {
            out += char(0xe0 | (c >> 12));
            out += char(0x80 | ((c >> 6) & 0x3f));
            out += char(0x80 | (c & 0x3f));
        }
    }
    return out;
}

std::string GuestWindowTitle(unsigned guest)
{
    char raw[256] = {};
    User::GetWindowText(guest, raw, sizeof raw);
    if (!raw[0])
        User::CaptionText(guest, raw, sizeof raw);
    return GuestTextToUtf8(raw);
}

bool SeamlessClassIs(unsigned guest, const char *name)
{
    if (!guest || guest >= 0xffff0000u)
        return false;
    char klass[64] = {};
    User::GetClassName(guest, klass, sizeof klass);
    return _stricmp(klass, name) == 0;
}

bool SeamlessIsPopup(unsigned guest)
{
    if (!guest || guest >= 0xffff0000u)
        return false;
    char klass[64] = {};
    User::GetClassName(guest, klass, sizeof klass);
    if (_stricmp(klass, "Shell_TrayWnd") == 0)
        return false;
    for (const char *name : {"#32768", "BaseBar", "ComboLBox", "tooltips_class32", "Auto-Suggest Dropdown"})
        if (_stricmp(klass, name) == 0)
            return true;
    const unsigned style = User::Style(guest);
    const unsigned ex = User::ExtendedStyle(guest);
    return (style & WS_POPUP) && !(style & WS_CAPTION) &&
           ((ex & WS_EX_NOACTIVATE) || ((ex & WS_EX_TOPMOST) && (ex & WS_EX_TOOLWINDOW)));
}

bool SeamlessIsDesktopShell(unsigned guest)
{
    if (!guest || guest >= 0xffff0000u)
        return false;
    if (guest == User::RegisteredShellWindow())
        return true;
    char klass[64] = {};
    User::GetClassName(guest, klass, sizeof klass);
    for (const char *name : {"Progman", "WorkerW", "SHELLDLL_DefView"})
        if (_stricmp(klass, name) == 0)
            return true;
    return false;
}

HWND NativeHwnd(SDL_Window *window)
{
    SDL_SysWMinfo info;
    SDL_VERSION(&info.version);
    if (!window || !SDL_GetWindowWMInfo(window, &info) || info.subsystem != SDL_SYSWM_WINDOWS)
        return nullptr;
    return info.info.win.window;
}

void DisableWin11Rounding(HWND hwnd)
{
    using Fn = HRESULT(WINAPI *)(HWND, DWORD, LPCVOID, DWORD);
    static Fn set_attr = []() -> Fn {
        HMODULE mod = LoadLibraryA("dwmapi.dll");
        return mod ? reinterpret_cast<Fn>(GetProcAddress(mod, "DwmSetWindowAttribute")) : nullptr;
    }();
    if (!set_attr)
        return;
    const DWORD corner = 1; // DWMWCP_DONOTROUND
    set_attr(hwnd, 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */, &corner, sizeof corner);
    const DWORD ncrp = 1; // DWMNCRP_DISABLED
    set_attr(hwnd, 2 /* DWMWA_NCRENDERING_POLICY */, &ncrp, sizeof ncrp);
}

struct SeamlessWindow
{
    SDL_Window *window = nullptr;
    SDL_Renderer *renderer = nullptr;
    SDL_Texture *texture = nullptr;
    HostSeamless::Item item;
    std::vector<unsigned> pixels;
    std::vector<HostSeamless::Rect> shape;
    std::vector<unsigned> icon_pixels;
    int width = 0, height = 0;
    int icon_w = 0, icon_h = 0;
    unsigned icon_checked = 0;
    unsigned last_serial = ~0u;
    bool popup = false, taskbar = false, minimized = false, full_rgn = false;
    std::string title;
    std::string app_id;
};

struct SeamlessState
{
    std::map<unsigned, SeamlessWindow> windows;
    HostSeamless::Mask mask;
    std::vector<HostSeamless::Item> items;
    std::vector<HWND> last_topmost;
    std::vector<HWND> last_normal;
    SDL_Rect area{};
    SDL_Cursor *cursor = nullptr;
    std::vector<unsigned> cursor_pixels;
    unsigned cursor_handle = 0;
    unsigned foreground = 0;
    HWND drag_shield = nullptr;
    bool drag_shield_shown = false;
};

LRESULT CALLBACK DragShieldProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg)
    {
    case WM_NCHITTEST:
        return HTCLIENT;
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_LBUTTONDOWN:
    case WM_LBUTTONUP:
    case WM_RBUTTONDOWN:
    case WM_RBUTTONUP:
    case WM_MBUTTONDOWN:
    case WM_MBUTTONUP:
    case WM_MOUSEMOVE:
    case WM_SETCURSOR:
        return msg == WM_SETCURSOR ? TRUE : 0;
    default:
        return DefWindowProcW(hwnd, msg, wp, lp);
    }
}

HWND CreateDragShield(const SDL_Rect &area)
{
    static ATOM atom = []() -> ATOM {
        WNDCLASSW cls{};
        cls.lpfnWndProc = DragShieldProc;
        cls.hInstance = GetModuleHandleW(nullptr);
        cls.lpszClassName = L"Neo98DragShield";
        cls.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
        cls.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32646)); // IDC_SIZEALL
        return RegisterClassW(&cls);
    }();
    if (!atom)
        return nullptr;
    HWND hwnd = CreateWindowExW(
        WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST | WS_EX_LAYERED,
        L"Neo98DragShield", L"", WS_POPUP,
        area.x, area.y, area.w, area.h,
        nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (hwnd)
    {
        DisableWin11Rounding(hwnd);
        SetLayeredWindowAttributes(hwnd, 0, 1, LWA_ALPHA);
    }
    return hwnd;
}

bool seamless_active = false;
SDL_Rect seamless_area{};

LRESULT CALLBACK SeamlessWindowProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    const auto orig = reinterpret_cast<WNDPROC>(GetPropW(hwnd, L"Neo98OrigProc"));
    if (msg == WM_SYSCOMMAND)
    {
        const unsigned cmd = unsigned(wp & 0xfff0u);
        const unsigned guest = unsigned(reinterpret_cast<uintptr_t>(GetPropW(hwnd, L"Neo98Guest")));
        if (guest && guest < 0xffff0000u)
        {
            if (cmd == SC_CLOSE)
            {
                User::PostMessage(guest, 0x10 /* WM_CLOSE */, 0, 0);
                return 0;
            }
            if (cmd == SC_MINIMIZE || cmd == SC_MAXIMIZE || cmd == SC_RESTORE ||
                cmd == SC_MOVE || cmd == SC_SIZE)
            {
                User::PostMessage(guest, 0x112 /* WM_SYSCOMMAND */, cmd, 0);
                return 0;
            }
        }
    }
    return orig ? CallWindowProcW(orig, hwnd, msg, wp, lp) : DefWindowProcW(hwnd, msg, wp, lp);
}

void DestroySeamless(SeamlessWindow &slot)
{
    if (slot.window)
    {
        if (HWND hwnd = NativeHwnd(slot.window))
        {
            if (auto orig = reinterpret_cast<WNDPROC>(RemovePropW(hwnd, L"Neo98OrigProc")))
                SetWindowLongPtrW(hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(orig));
            RemovePropW(hwnd, L"Neo98Guest");
        }
    }
    if (slot.texture) SDL_DestroyTexture(slot.texture);
    if (slot.renderer) SDL_DestroyRenderer(slot.renderer);
    if (slot.window) SDL_DestroyWindow(slot.window);
    slot = {};
}

void ClearSeamless(SeamlessState &state)
{
    for (auto &entry : state.windows)
        DestroySeamless(entry.second);
    state.windows.clear();
    state.items.clear();
    state.mask = {};
    state.last_topmost.clear();
    state.last_normal.clear();
    state.foreground = 0;
    if (state.cursor)
    {
        SDL_SetCursor(SDL_GetDefaultCursor());
        SDL_FreeCursor(state.cursor);
        state.cursor = nullptr;
    }
    state.cursor_pixels.clear();
    state.cursor_handle = 0;
    if (state.drag_shield)
    {
        DestroyWindow(state.drag_shield);
        state.drag_shield = nullptr;
        state.drag_shield_shown = false;
    }
    seamless_active = false;
    User::SetHostPointerWindow(0);
}

void UpdateSeamlessShape(HWND hwnd, SeamlessWindow &slot, int mask_w, int mask_h)
{
    if (!hwnd)
        return;
    const int w = slot.item.frame.right - slot.item.frame.left;
    const int h = slot.item.frame.bottom - slot.item.frame.top;
    if (slot.item.rects.size() == 1)
    {
        const auto c = HostSeamless::Clipped(slot.item.rects[0], mask_w, mask_h);
        if (c.left == slot.item.frame.left && c.top == slot.item.frame.top &&
            c.right == slot.item.frame.right && c.bottom == slot.item.frame.bottom)
        {
            if (!slot.full_rgn)
            {
                SetWindowRgn(hwnd, nullptr, TRUE);
                slot.full_rgn = true;
            }
            return;
        }
    }
    HRGN combined = CreateRectRgn(0, 0, 0, 0);
    if (!combined)
        return;
    for (const auto &rect : slot.item.rects)
    {
        auto c = HostSeamless::Clipped(rect, mask_w, mask_h);
        const int left = std::max(0, c.left - slot.item.frame.left);
        const int top = std::max(0, c.top - slot.item.frame.top);
        const int right = std::min(w, c.right - slot.item.frame.left);
        const int bottom = std::min(h, c.bottom - slot.item.frame.top);
        if (right > left && bottom > top)
        {
            HRGN part = CreateRectRgn(left, top, right, bottom);
            if (part)
            {
                CombineRgn(combined, combined, part, RGN_OR);
                DeleteObject(part);
            }
        }
    }
    SetWindowRgn(hwnd, combined, TRUE);
    slot.full_rgn = false;
}

void ApplySeamlessAppId(HWND hwnd, const std::string &app_id)
{
    if (!hwnd || app_id.empty())
        return;
    using Fn = HRESULT(WINAPI *)(HWND, REFIID, void **);
    static Fn get_store = []() -> Fn {
        HMODULE mod = LoadLibraryA("shell32.dll");
        return mod ? reinterpret_cast<Fn>(GetProcAddress(mod, "SHGetPropertyStoreForWindow")) : nullptr;
    }();
    if (!get_store)
        return;
    static const IID iid_store = {0x886d8eeb, 0x8cf2, 0x4446, {0x8d, 0x02, 0xcd, 0xba, 0x1d, 0xbd, 0xcf, 0x99}};
    static const PROPERTYKEY key_id = {{0x9f4c2855, 0x9f79, 0x4b39, {0xa8, 0xd0, 0xe1, 0xd4, 0x2d, 0xe1, 0xd5, 0xf3}}, 5};
    static const PROPERTYKEY key_prevent_pin = {{0x9f4c2855, 0x9f79, 0x4b39, {0xa8, 0xd0, 0xe1, 0xd4, 0x2d, 0xe1, 0xd5, 0xf3}}, 9};
    IPropertyStore *store = nullptr;
    if (FAILED(get_store(hwnd, iid_store, reinterpret_cast<void **>(&store))) || !store)
        return;
    std::wstring wide(app_id.begin(), app_id.end());
    PROPVARIANT pv_id{};
    pv_id.vt = VT_LPWSTR;
    pv_id.pwszVal = wide.data();
    store->SetValue(key_id, pv_id);
    PROPVARIANT pv_pin{};
    pv_pin.vt = VT_BOOL;
    pv_pin.boolVal = VARIANT_TRUE;
    store->SetValue(key_prevent_pin, pv_pin);
    store->Commit();
    store->Release();
}

void UpdateSeamlessIdentity(HWND hwnd, SeamlessWindow &slot)
{
    unsigned process = 0;
    char program[256] = {};
    int iw = 0, ih = 0;
    unsigned picture[128 * 128];
    const bool have_icon = X86::Application::HostWindowProgram(slot.item.id, process, program, sizeof program, iw, ih, picture, 128 * 128);
    std::string app_id;
    if (program[0])
    {
        std::string name;
        for (const char *p = program; *p; ++p)
        {
            unsigned char c = static_cast<unsigned char>(*p);
            if (c == '\\' || c == '/')
                name.clear();
            else if (c >= 'a' && c <= 'z')
                name.push_back(char(c - 32));
            else if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '-' || c == '_')
                name.push_back(char(c));
            else
                name.push_back('_');
        }
        if (!name.empty())
            app_id = "Neo98.Guest." + name;
    }
    else if (process)
    {
        app_id = "Neo98.Guest.PID." + std::to_string(process);
    }
    if (!app_id.empty() && app_id != slot.app_id)
    {
        ApplySeamlessAppId(hwnd, app_id);
        slot.app_id = std::move(app_id);
    }
    if (!have_icon || iw <= 0 || ih <= 0 || iw > 128 || ih > 128)
        return;
    const size_t count = size_t(iw) * size_t(ih);
    if (iw == slot.icon_w && ih == slot.icon_h && slot.icon_pixels.size() == count &&
        std::equal(slot.icon_pixels.begin(), slot.icon_pixels.end(), picture))
        return;
    SDL_Surface *surface = SDL_CreateRGBSurfaceWithFormatFrom(picture, iw, ih, 32, iw * 4, SDL_PIXELFORMAT_ARGB8888);
    if (surface)
    {
        SDL_SetWindowIcon(slot.window, surface);
        SDL_FreeSurface(surface);
        slot.icon_w = iw;
        slot.icon_h = ih;
        slot.icon_pixels.assign(picture, picture + count);
    }
}

void UpdateSeamlessCursor(SeamlessState &state)
{
    unsigned identifier = 0, handle = 0, argb[128 * 128];
    int w = 0, h = 0, hot_x = 0, hot_y = 0;
    const bool shown = X86::Application::HostPointer(identifier, handle, w, h, hot_x, hot_y, argb, 128 * 128);
    SDL_ShowCursor(shown ? SDL_ENABLE : SDL_DISABLE);
    if (!shown || w <= 0 || h <= 0 || w > 128 || h > 128)
        return;
    std::vector<unsigned> picture(argb, argb + size_t(w) * size_t(h));
    if (handle == state.cursor_handle && picture == state.cursor_pixels)
        return;
    SDL_Surface *surface = SDL_CreateRGBSurfaceWithFormatFrom(picture.data(), w, h, 32, w * 4, SDL_PIXELFORMAT_ARGB8888);
    SDL_Cursor *made = surface ? SDL_CreateColorCursor(surface, std::clamp(hot_x, 0, w - 1), std::clamp(hot_y, 0, h - 1)) : nullptr;
    if (surface)
        SDL_FreeSurface(surface);
    if (made)
    {
        SDL_SetCursor(made);
        if (state.cursor)
            SDL_FreeCursor(state.cursor);
        state.cursor = made;
        state.cursor_handle = handle;
        state.cursor_pixels = std::move(picture);
    }
}

bool SeamlessContains(const SeamlessState &state, Uint32 window_id)
{
    for (const auto &entry : state.windows)
        if (entry.second.window && SDL_GetWindowID(entry.second.window) == window_id)
            return true;
    return false;
}

unsigned SeamlessGuest(const SeamlessState &state, Uint32 window_id)
{
    for (const auto &entry : state.windows)
        if (entry.second.window && SDL_GetWindowID(entry.second.window) == window_id)
            return entry.first;
    return 0;
}

bool SeamlessHasFocus(const SeamlessState &state)
{
    SDL_Window *focused = SDL_GetKeyboardFocus();
    return focused && SeamlessContains(state, SDL_GetWindowID(focused));
}

void SyncSeamless(SeamlessState &state, SDL_Window *anchor, bool enabled)
{
    if (!enabled)
    {
        if (!state.windows.empty() || state.cursor)
            ClearSeamless(state);
        return;
    }
    const unsigned char *pixels = User::Pixels();
    if (!pixels)
        return;
    const unsigned serial = User::FrameSerial();
    const unsigned now = SDL_GetTicks();
    int display = anchor ? SDL_GetWindowDisplayIndex(anchor) : 0;
    if (SDL_GetDisplayUsableBounds(std::max(0, display), &state.area))
        SDL_GetDisplayBounds(0, &state.area);
    seamless_active = true;
    seamless_area = state.area;

    HostSeamless::View view;
    view.taskbar = true;
    view.icons = false;
    view.pixels = pixels;
    view.now = now;
    HostSeamless::Collect(state.mask, view);
    HostSeamless::Plan(state.mask, state.items);

    std::set<unsigned> live;
    std::vector<HWND> topmost_order;
    std::vector<HWND> normal_order;
    bool any_created = false;

    for (auto item : state.items)
    {
        if (item.id == HostSeamless::PointerItem || SeamlessIsDesktopShell(item.id))
            continue;
        if (!item.minimized)
            item.frame = HostSeamless::Clipped(item.frame, state.mask.width, state.mask.height);
        if (!item.minimized && (item.frame.Empty() || item.rects.empty()))
            continue;
        if (item.id < 0xffff0000u)
            item.title = GuestWindowTitle(item.id);
        const bool popup = SeamlessIsPopup(item.id);
        const bool taskbar = SeamlessClassIs(item.id, "Shell_TrayWnd");
        if (taskbar || popup || (item.through && !item.minimized))
            item.listed = false;

        live.insert(item.id);
        auto &slot = state.windows[item.id];
        const bool fresh = !slot.window;
        if (fresh)
        {
            if (item.minimized && !item.listed)
            {
                state.windows.erase(item.id);
                live.erase(item.id);
                continue;
            }
            const int x = item.minimized ? state.area.x : state.area.x + item.frame.left;
            const int y = item.minimized ? state.area.y : state.area.y + item.frame.top;
            const int w = item.minimized ? 160 : item.frame.right - item.frame.left;
            const int h = item.minimized ? 40 : item.frame.bottom - item.frame.top;
            unsigned flags = SDL_WINDOW_BORDERLESS | SDL_WINDOW_HIDDEN | SDL_WINDOW_ALLOW_HIGHDPI;
            if (!item.listed)
                flags |= SDL_WINDOW_SKIP_TASKBAR;
            // Do not pass SDL_WINDOW_POPUP_MENU or SDL_WINDOW_TOOLTIP: SDL2 on Windows
            // assigns an unrelated active/recent SDL window as GWLP_HWNDPARENT (owner),
            // causing unowned topmost tool windows (e.g. Neko98 AlwaysOnTop) to move
            // or hide whenever that unrelated window moves or minimizes. We apply the
            // exact WS_EX_* styles and guest owner explicitly below.
            slot.window = SDL_CreateWindow(item.title.empty() ? "Neo98" : item.title.c_str(),
                                           x, y, w, h, flags);
            if (!slot.window)
            {
                state.windows.erase(item.id);
                live.erase(item.id);
                continue;
            }
            slot.renderer = SDL_CreateRenderer(slot.window, -1, SDL_RENDERER_SOFTWARE);
            if (!slot.renderer)
            {
                DestroySeamless(slot);
                state.windows.erase(item.id);
                live.erase(item.id);
                continue;
            }
            slot.popup = popup;
            slot.taskbar = taskbar;
            slot.full_rgn = true;
            if (HWND hwnd = NativeHwnd(slot.window))
            {
                LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_STYLE);
                style &= ~(WS_CAPTION | WS_THICKFRAME | WS_BORDER | WS_DLGFRAME | WS_SYSMENU | WS_MINIMIZEBOX | WS_MAXIMIZEBOX);
                style |= WS_POPUP;
                if (item.listed)
                    style |= WS_SYSMENU | WS_MINIMIZEBOX | WS_MAXIMIZEBOX;
                SetWindowLongPtrW(hwnd, GWL_STYLE, style);

                LONG_PTR ex = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
                if (item.id == HostSeamless::OutlineItem)
                    ex = (ex | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST | WS_EX_TRANSPARENT) & ~WS_EX_APPWINDOW & ~WS_EX_LAYERED;
                else if (item.through && !item.minimized)
                    ex = (ex | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST | WS_EX_TRANSPARENT | WS_EX_LAYERED) & ~WS_EX_APPWINDOW;
                else if (popup)
                    ex = (ex | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST) & ~WS_EX_APPWINDOW;
                else if (taskbar)
                    ex = (ex | WS_EX_TOOLWINDOW | WS_EX_TOPMOST) & ~WS_EX_APPWINDOW;
                else if (!item.listed)
                    ex = (ex | WS_EX_TOOLWINDOW) & ~WS_EX_APPWINDOW;
                else
                    ex = (ex | WS_EX_APPWINDOW) & ~WS_EX_TOOLWINDOW;
                SetWindowLongPtrW(hwnd, GWL_EXSTYLE, ex);
                if (item.through && !item.minimized && item.id != HostSeamless::OutlineItem)
                    SetLayeredWindowAttributes(hwnd, 0, 255, LWA_ALPHA);
                DisableWin11Rounding(hwnd);
                if (item.listed)
                {
                    SetPropW(hwnd, L"Neo98Guest", reinterpret_cast<HANDLE>(uintptr_t(item.id)));
                    const auto prev = SetWindowLongPtrW(hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(SeamlessWindowProc));
                    SetPropW(hwnd, L"Neo98OrigProc", reinterpret_cast<HANDLE>(prev));
                }
                HWND owner_hwnd = nullptr;
                if (!popup && !taskbar && item.id < 0xffff0000u)
                {
                    if (const unsigned owner_id = User::Owner(item.id))
                        if (auto it = state.windows.find(owner_id); it != state.windows.end() && it->second.window)
                            owner_hwnd = NativeHwnd(it->second.window);
                }
                SetWindowLongPtrW(hwnd, GWLP_HWNDPARENT, reinterpret_cast<LONG_PTR>(owner_hwnd));
                SetWindowPos(hwnd, (popup || item.through || taskbar) ? HWND_TOPMOST : HWND_NOTOPMOST,
                             x, y, w, h, SWP_NOACTIVATE | SWP_FRAMECHANGED);
            }
            slot.title = item.title;
            slot.item = item;
            if (!item.minimized)
                any_created = true;
        }

        if (item.minimized)
        {
            HWND hwnd = NativeHwnd(slot.window);
            if (slot.title != item.title)
            {
                SDL_SetWindowTitle(slot.window, item.title.empty() ? "Neo98" : item.title.c_str());
                slot.title = item.title;
            }
            slot.item = item;
            if (item.listed && (fresh || slot.app_id.empty() || now - slot.icon_checked >= 1000))
            {
                UpdateSeamlessIdentity(hwnd, slot);
                slot.icon_checked = now;
            }
            if (fresh || !slot.minimized)
            {
                if (hwnd)
                    ShowWindow(hwnd, SW_SHOWMINNOACTIVE);
                else
                    SDL_MinimizeWindow(slot.window);
                slot.minimized = true;
            }
            continue;
        }

        const int w = item.frame.right - item.frame.left;
        const int h = item.frame.bottom - item.frame.top;
        const bool moved = fresh || slot.minimized || slot.item.frame.left != item.frame.left || slot.item.frame.top != item.frame.top;
        const bool resized = fresh || slot.minimized || w != slot.width || h != slot.height;
        const bool shape_changed = fresh || slot.shape.size() != item.rects.size() ||
                                   (!item.rects.empty() && memcmp(slot.shape.data(), item.rects.data(),
                                                                  item.rects.size() * sizeof(HostSeamless::Rect)) != 0);
        const bool title_changed = fresh || slot.title != item.title;
        slot.item = item;

        if (slot.minimized)
        {
            if (HWND hwnd = NativeHwnd(slot.window))
                ShowWindow(hwnd, (slot.popup || item.through || slot.taskbar) ? SW_SHOWNA : SW_RESTORE);
            else
                SDL_RestoreWindow(slot.window);
            slot.minimized = false;
        }
        if (moved && !fresh)
            SDL_SetWindowPosition(slot.window, state.area.x + item.frame.left, state.area.y + item.frame.top);
        if (resized)
        {
            if (!fresh)
                SDL_SetWindowSize(slot.window, w, h);
            slot.width = w;
            slot.height = h;
            if (slot.texture)
                SDL_DestroyTexture(slot.texture);
            slot.texture = SDL_CreateTexture(slot.renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, w, h);
        }
        if (title_changed)
        {
            SDL_SetWindowTitle(slot.window, item.title.empty() ? "Neo98" : item.title.c_str());
            slot.title = item.title;
        }
        HWND hwnd = NativeHwnd(slot.window);
        if (item.listed && (fresh || title_changed || slot.app_id.empty() || now - slot.icon_checked >= 1000))
        {
            UpdateSeamlessIdentity(hwnd, slot);
            slot.icon_checked = now;
        }
        if (shape_changed || moved || resized)
        {
            UpdateSeamlessShape(hwnd, slot, state.mask.width, state.mask.height);
            slot.shape = item.rects;
        }
        const bool need_paint = fresh || shape_changed || resized || slot.last_serial != serial;
        if (slot.texture && need_paint)
        {
            if (item.id == HostSeamless::OutlineItem)
            {
                slot.pixels.assign(size_t(w) * size_t(h), 0u);
                for (int y = 0; y < h; ++y)
                    for (int x = 0; x < w; ++x)
                        slot.pixels[size_t(y) * size_t(w) + size_t(x)] =
                            (((x + item.frame.left) ^ (y + item.frame.top)) & 1) ? 0xffffffffu : 0xff000000u;
            }
            else
            {
                int pw = 0, ph = 0, stride = 0;
                const unsigned char *bits = (item.id < 0xffff0000u && User::HostWindowSurfaces())
                                                ? User::HostWindowPixels(item.id, pw, ph, stride)
                                                : nullptr;
                if (bits && pw == w && ph == h && stride > 0)
                {
                    slot.pixels.resize(size_t(w) * size_t(h));
                    for (int y = 0; y < h; ++y)
                    {
                        const auto *src = reinterpret_cast<const unsigned *>(bits + size_t(y) * stride);
                        unsigned *dst = slot.pixels.data() + size_t(y) * size_t(w);
                        for (int x = 0; x < w; ++x)
                            dst[x] = src[x] | 0xff000000u;
                    }
                }
                else
                {
                    HostSeamless::ComposeItem(item, pixels, state.mask.width, state.mask.height, slot.pixels);
                }
            }
            SDL_UpdateTexture(slot.texture, nullptr, slot.pixels.data(), w * 4);
            SDL_RenderClear(slot.renderer);
            SDL_RenderCopy(slot.renderer, slot.texture, nullptr, nullptr);
            SDL_RenderPresent(slot.renderer);
            slot.last_serial = serial;
        }
        if (fresh && hwnd)
            ShowWindow(hwnd, (slot.popup || item.through || slot.taskbar) ? SW_SHOWNA : SW_SHOWNOACTIVATE);
        if (hwnd)
        {
            if (slot.popup || item.through || slot.taskbar)
                topmost_order.push_back(hwnd);
            else
                normal_order.push_back(hwnd);
        }
    }

    for (auto it = state.windows.begin(); it != state.windows.end();)
    {
        if (live.count(it->first))
        {
            ++it;
            continue;
        }
        // Keep a listed window's native HWND alive while HostSeamless temporarily
        // omits it during first-paint wait after restore, preventing taskbar churn.
        if (it->first < 0xffff0000u && it->second.window && it->second.item.listed &&
            User::IsWindow(it->first) && User::IsVisible(it->first))
        {
            ++it;
            continue;
        }
        DestroySeamless(it->second);
        it = state.windows.erase(it);
    }

    const bool dragging = User::DragOutline(nullptr, nullptr, nullptr);
    if (dragging)
    {
        if (!state.drag_shield)
            state.drag_shield = CreateDragShield(state.area);
        if (state.drag_shield && !state.drag_shield_shown)
        {
            SetWindowPos(state.drag_shield, HWND_TOPMOST,
                         state.area.x, state.area.y, state.area.w, state.area.h,
                         SWP_NOACTIVATE | SWP_SHOWWINDOW);
            state.drag_shield_shown = true;
        }
        if (state.drag_shield)
        {
            auto it = state.windows.find(HostSeamless::OutlineItem);
            HWND outline_hwnd = (it != state.windows.end()) ? NativeHwnd(it->second.window) : nullptr;
            if (outline_hwnd)
            {
                topmost_order.erase(std::remove(topmost_order.begin(), topmost_order.end(), outline_hwnd), topmost_order.end());
                topmost_order.insert(topmost_order.begin(), state.drag_shield);
                topmost_order.insert(topmost_order.begin(), outline_hwnd);
            }
            else
                topmost_order.insert(topmost_order.begin(), state.drag_shield);
        }
    }
    else if (state.drag_shield && state.drag_shield_shown)
    {
        ShowWindow(state.drag_shield, SW_HIDE);
        state.drag_shield_shown = false;
    }

    if (any_created || topmost_order != state.last_topmost)
    {
        HWND after = HWND_TOPMOST;
        for (HWND h : topmost_order)
        {
            SetWindowPos(h, after, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            after = h;
        }
        state.last_topmost = std::move(topmost_order);
    }
    // Only bring the newly selected guest window to the front. Re-stacking
    // all normal guest windows below HWND_TOP would yank unrelated
    // background Win98 windows above interleaved Win11 windows.
    state.last_normal = std::move(normal_order);
    const unsigned selected = User::GetForegroundWindow();
    if (selected != state.foreground)
    {
        state.foreground = selected;
        auto found = state.windows.find(selected);
        if (found != state.windows.end() && found->second.window && !found->second.popup && !found->second.taskbar && !found->second.minimized)
            SDL_RaiseWindow(found->second.window);
    }

    SDL_Window *hover = SDL_GetMouseFocus();
    if (hover && SeamlessContains(state, SDL_GetWindowID(hover)))
        UpdateSeamlessCursor(state);
    else
    {
        if (state.cursor)
            SDL_SetCursor(SDL_GetDefaultCursor());
        SDL_ShowCursor(SDL_ENABLE);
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
    if (window_w > 0 && window_h > 0 && canvas_w > 0 && canvas_h > 0)
    {
        SDL_Rect dst{};
        GuestScreenScale::PictureInWindow(window_w, window_h, canvas_w, canvas_h, dst.x, dst.y, dst.w, dst.h);
        x = dst.w > 0 ? int((long long)(x - dst.x) * canvas_w / dst.w) : 0;
        y = dst.h > 0 ? int((long long)(y - dst.y) * canvas_h / dst.h) : 0;
        x = std::clamp(x, 0, canvas_w - 1);
        y = std::clamp(y, 0, canvas_h - 1);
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
        Gdi::RECT clip{}, work{};
        int sw = 0, sh = 0, depth = 0;
        User::ScreenMode(sw, sh, depth);
        if (User::PointerClip(&clip) && (clip.right - clip.left < sw || clip.bottom - clip.top < sh))
        {
            const bool is_work_area = User::WorkArea(&work) &&
                                      clip.left == work.left && clip.top == work.top &&
                                      clip.right == work.right && clip.bottom == work.bottom;
            if (!is_work_area && !User::DragOutline(nullptr, nullptr, nullptr))
                return true;
        }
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
    SDL_Rect dst{};
    GuestScreenScale::PictureInWindow(window_w, window_h, canvas_w, canvas_h, dst.x, dst.y, dst.w, dst.h);
    wx = canvas_w > 0 ? dst.x + int(((long long)x * dst.w + dst.w / 2) / canvas_w) : x;
    wy = canvas_h > 0 ? dst.y + int(((long long)y * dst.h + dst.h / 2) / canvas_h) : y;
}

void FollowGuestCursor(void *, int x, int y)
{
    if (seamless_active)
    {
        SDL_WarpMouseGlobal(seamless_area.x + x, seamless_area.y + y);
        return;
    }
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
    const bool was_relative = SDL_GetRelativeMouseMode() != SDL_FALSE;
    if (was_relative != hold)
    {
        SDL_SetRelativeMouseMode(hold ? SDL_TRUE : SDL_FALSE);
        if (was_relative && !hold)
        {
            Gdi::POINT at{};
            User::CursorPosition(&at);
            int wx = 0, wy = 0;
            WindowFromGuest(window, at.x, at.y, wx, wy);
            warp_echo = true;
            warp_x = wx;
            warp_y = wy;
            SDL_WarpMouseInWindow(window, wx, wy);
        }
    }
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

bool MapSeamless(const SeamlessState &state, Uint32 window_id, int &x, int &y)
{
    for (const auto &entry : state.windows)
    {
        const auto &slot = entry.second;
        if (!slot.window || SDL_GetWindowID(slot.window) != window_id)
            continue;
        if (slot.item.through || slot.item.frame.Empty())
            return false;
        int win_w = 0, win_h = 0;
        SDL_GetWindowSize(slot.window, &win_w, &win_h);
        const int frame_w = slot.item.frame.right - slot.item.frame.left;
        const int frame_h = slot.item.frame.bottom - slot.item.frame.top;
        if (win_w > 0 && win_h > 0 && frame_w > 0 && frame_h > 0)
        {
            x = int((long long)x * frame_w / win_w);
            y = int((long long)y * frame_h / win_h);
        }
        x += slot.item.frame.left;
        y += slot.item.frame.top;
        User::SetHostPointerWindow(entry.first);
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

bool PlaceDropped(const std::string &root, const char *host_utf8, std::string &guest,
                  bool force_desktop = false, std::string *error_out = nullptr)
{
    const std::wstring host_w = Utf8ToWide(host_utf8);
    const std::wstring root_w = AnsiToWide(root.c_str());
    if (host_w.empty() || root_w.empty())
    {
        if (error_out)
            *error_out = "Invalid path.";
        return false;
    }
    std::error_code error;
    const auto absolute = std::filesystem::absolute(std::filesystem::path(host_w), error);
    if (error)
    {
        if (error_out)
            *error_out = error.message();
        return false;
    }
    const auto base = std::filesystem::absolute(std::filesystem::path(root_w), error);
    if (error)
    {
        if (error_out)
            *error_out = error.message();
        return false;
    }
    std::wstring rel_w;
    if (!force_desktop && RelativeUnderWide(absolute.wstring(), base.wstring(), rel_w) && !rel_w.empty())
    {
        guest = WideToGuestAnsi(L"C:\\" + rel_w);
        return true;
    }
    const auto desktop = base / L"WINDOWS" / L"DESKTOP";
    if (!std::filesystem::is_directory(desktop, error))
    {
        if (error_out)
            *error_out = "Windows 98 Desktop folder not found.";
        return false;
    }
    const auto name = absolute.filename();
    if (name.empty())
    {
        if (error_out)
            *error_out = "Cannot copy a drive root directly.";
        return false;
    }
    const auto target = desktop / name;
    std::wstring abs_full, target_full;
    FullPathWide(absolute.wstring(), abs_full);
    FullPathWide(target.wstring(), target_full);
    if (abs_full.empty() || target_full.empty() || _wcsicmp(abs_full.c_str(), target_full.c_str()) != 0)
    {
        if (std::filesystem::is_directory(absolute, error))
            std::filesystem::copy(absolute, target,
                                  std::filesystem::copy_options::recursive |
                                      std::filesystem::copy_options::overwrite_existing,
                                  error);
        else
            std::filesystem::copy_file(absolute, target,
                                       std::filesystem::copy_options::overwrite_existing, error);
        if (error)
        {
            if (error_out)
                *error_out = error.message();
            return false;
        }
    }
    guest = WideToGuestAnsi(L"C:\\WINDOWS\\DESKTOP\\" + name.wstring());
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
    std::vector<std::unique_ptr<HostVolume::Drive>> clip_drives;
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

bool ResolveHostFileToGuest(LinuxHost::Session *session, LiveMedia *media, const std::string &drive_c,
                            const std::wstring &host_w, std::string &guest_ansi)
{
    std::wstring full_w;
    if (!FullPathWide(host_w, full_w))
        return false;
    auto try_root = [&](char letter, const std::wstring &root_w) {
        std::wstring rel_w;
        if (!RelativeUnderWide(full_w, root_w, rel_w))
            return false;
        bool lossy = false;
        const std::wstring mapped_w = std::wstring(1, letter) + L":\\" + rel_w;
        guest_ansi = WideToGuestAnsi(mapped_w, &lossy);
        if (lossy)
        {
            fprintf(stderr, "NEO98 HOST clipboard file skipped (unmappable characters): %s\n",
                    WideToUtf8(full_w).c_str());
            fflush(stderr);
            guest_ansi.clear();
            return false;
        }
        return true;
    };
    if (!drive_c.empty() && try_root('C', AnsiToWide(drive_c.c_str())))
    {
        fprintf(stderr, "NEO98 HOST clipboard file %s -> %s\n", WideToUtf8(full_w).c_str(), guest_ansi.c_str());
        fflush(stderr);
        return true;
    }
    if (media)
    {
        for (const auto &entry : media->roots)
        {
            if (try_root(entry.first, AnsiToWide(entry.second.c_str())))
            {
                fprintf(stderr, "NEO98 HOST clipboard file %s -> %s\n",
                        WideToUtf8(full_w).c_str(), guest_ansi.c_str());
                fflush(stderr);
                return true;
            }
        }
    }
    if (!session || !session->app || !media)
        return false;
    std::wstring parent_w = std::filesystem::path(full_w).parent_path().wstring();
    if (parent_w.empty())
        return false;
    while (parent_w.size() > 3 && parent_w.back() == L'\\')
        parent_w.pop_back();
    bool parent_lossy = false;
    const std::string parent_ansi = WideToAnsi(parent_w, &parent_lossy);
    if (parent_ansi.empty() || parent_lossy)
    {
        fprintf(stderr, "NEO98 HOST clipboard folder skipped (unmappable path): %s\n",
                WideToUtf8(parent_w).c_str());
        fflush(stderr);
        return false;
    }
    const char letter = FreeLetter();
    if (!letter)
    {
        fprintf(stderr, "NEO98 HOST clipboard file skipped (no free drive letter): %s\n",
                WideToUtf8(full_w).c_str());
        fflush(stderr);
        return false;
    }
    auto drive = std::make_unique<HostVolume::Drive>();
    if (!drive->Open(parent_ansi.c_str(), false, "HOST"))
    {
        fprintf(stderr, "NEO98 HOST clipboard folder mount failed: %s\n", WideToUtf8(parent_w).c_str());
        fflush(stderr);
        return false;
    }
    Volume::Mount(letter, drive.get(), Volume::Fixed, false);
    media->clip_drives.push_back(std::move(drive));
    media->roots[letter] = parent_ansi;
    session->app->ChangeMedium(letter);
    RefreshDosDrives(*session, *media);
    fprintf(stderr, "NEO98 HOST medium %c: clipboard read-only %s\n", letter, WideToUtf8(parent_w).c_str());
    const bool ok = try_root(letter, parent_w);
    fprintf(stderr, "NEO98 HOST clipboard file %s -> %s\n",
            WideToUtf8(full_w).c_str(), ok ? guest_ansi.c_str() : "(failed)");
    fflush(stderr);
    return ok;
}

bool GuestFileToHostWide(const LiveMedia *media, const std::string &drive_c,
                         const char *guest_ansi, std::wstring &host_w)
{
    if (!guest_ansi || !*guest_ansi)
        return false;
    const char *rest = guest_ansi;
    char letter = 'C';
    if (((rest[0] >= 'A' && rest[0] <= 'Z') || (rest[0] >= 'a' && rest[0] <= 'z')) && rest[1] == ':')
    {
        letter = char(rest[0] >= 'a' ? rest[0] - 32 : rest[0]);
        rest += 2;
    }
    std::wstring root_w;
    if (letter == 'C')
        root_w = AnsiToWide(drive_c.c_str());
    else if (media)
    {
        const auto it = media->roots.find(letter);
        if (it != media->roots.end())
            root_w = AnsiToWide(it->second.c_str());
    }
    if (root_w.empty())
        return false;
    while (*rest == '\\' || *rest == '/')
        ++rest;
    while (root_w.size() > 3 && (root_w.back() == L'\\' || root_w.back() == L'/'))
        root_w.pop_back();
    std::wstring rel_w = GuestAnsiToWide(rest);
    for (wchar_t &c : rel_w)
        if (c == L'/')
            c = L'\\';
    host_w = (!root_w.empty() && root_w.back() == L'\\') ? (root_w + rel_w) : (root_w + L"\\" + rel_w);
    for (wchar_t &c : host_w)
        if (c == L'/')
            c = L'\\';
    return true;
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
    auto offer_host_screen = [&]() {
        if (options.desktop_width)
            return;
        SDL_Rect full{};
        const int display = std::max(0, SDL_GetWindowDisplayIndex(window));
        if (SDL_GetDisplayBounds(display, &full) == 0 && full.w >= 640 && full.h >= 480)
            X86::Application::OfferHostScreen(full.w, full.h);
    };
    if (!options.seamless)
        offer_host_screen();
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
    clip.drive_c = drive_c;
    clip.session = &session;
    clip.media = &media;
    static X86::HostClipboard::Provider provider;
    provider = {&clip, ClipText, ClipFiles, ClipImage};
    X86::HostClipboard::SetProvider(&provider);
    OfferHostClipboard(clip);

    const unsigned language = HostKeymap::Language();
    bool running = true, paused = false, seamless = options.seamless, fullscreen = options.fullscreen;
    bool reboot = false, exitwindows_reboot = false, dos_mode_next = false, dos_mode_end = false;
    unsigned buttons = 0;
    unsigned guest_clip = X86::HostClipboard::Guest().generation;
    bool guest_active = true;
    SeamlessState seamless_state;
    int saved_host_w = 0, saved_host_h = 0;
    bool seamless_display_saved = false;
    bool keep_window_on_resize = false;
    bool force_present = true;
    unsigned last_present_serial = ~0u;
    const unsigned char *last_present_pixels = nullptr;
    int last_present_w = -1, last_present_h = -1, last_present_ow = -1, last_present_oh = -1;
    auto last_console_present = std::chrono::steady_clock::time_point{};
    int last_menu_paused = -1, last_menu_seamless = -1, last_menu_fullscreen = -1;
    auto nudge_guest = [&]() {
        unsigned handles[User::WindowCapacity], count = 0;
        if (!User::WindowSnapshot(0, handles, User::WindowCapacity, count))
            return;
        for (unsigned i = 0; i < count; ++i)
            if (User::IsWindow(handles[i]))
                User::PostMessage(handles[i], 0, 0, 0);
    };
    auto set_seamless = [&](bool next) {
        if (next == seamless && (next ? !seamless_state.windows.empty() : true) && seamless_display_saved == next)
            return;
        seamless = next;
        SDL_SetHint(SDL_HINT_MOUSE_FOCUS_CLICKTHROUGH, seamless ? "1" : "0");
        User::SetHostWindowSurfaces(seamless);
        User::ShowPointer(!seamless);
        User::SetHostPointerWindow(0);
        if (seamless)
        {
            if (!seamless_display_saved)
            {
                X86::Application::HostDisplay(saved_host_w, saved_host_h);
                seamless_display_saved = true;
            }
            SDL_Rect area{};
            const int display = std::max(0, SDL_GetWindowDisplayIndex(window));
            if (SDL_GetDisplayUsableBounds(display, &area))
                SDL_GetDisplayBounds(0, &area);
            if (area.w >= 640 && area.h >= 480)
            {
                int hw = 0, hh = 0;
                X86::Application::HostDisplay(hw, hh);
                if (hw != area.w || hh != area.h)
                {
                    X86::Application::SetHostDisplay(area.w, area.h, true);
                    nudge_guest();
                    fprintf(stderr, "NEO98 HOST seamless desktop %dx%d asked\n", area.w, area.h);
                    fflush(stderr);
                }
            }
            SDL_SetRelativeMouseMode(SDL_FALSE);
            SDL_SetWindowGrab(window, SDL_FALSE);
            SDL_HideWindow(window);
            SyncSeamless(seamless_state, window, true);
        }
        else
        {
            if (seamless_display_saved)
            {
                X86::Application::SetHostDisplay(saved_host_w, saved_host_h, true);
                seamless_display_saved = false;
                offer_host_screen();
                nudge_guest();
            }
            SyncSeamless(seamless_state, window, false);
            SDL_SetCursor(SDL_GetDefaultCursor());
            SDL_ShowCursor(SDL_ENABLE);
            SDL_ShowWindow(window);
            SDL_RaiseWindow(window);
            force_present = true;
        }
    };
    if (seamless)
        set_seamless(true);
    else
    {
        User::SetHostWindowSurfaces(seamless);
        User::ShowPointer(true);
    }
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
                std::string guest, err;
                const bool ok = PlaceDropped(drive_c, event.drop.file, guest, false, &err);
                if (ok && ShouldAutoOpenDrop(guest))
                    X86::Application::RequestOpen(guest.c_str());
                fprintf(stderr, "NEO98 HOST drop %s -> %s%s%s\n", event.drop.file,
                        ok ? guest.c_str() : "(failed)", err.empty() ? "" : ": ", err.c_str());
                fflush(stderr);
                if (!ok)
                    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Copy to Windows 98",
                                             err.empty() ? "Could not copy the dropped file." : err.c_str(), window);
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
                if (event.type == SDL_KEYDOWN && (event.key.keysym.mod & KMOD_CTRL) && (event.key.keysym.mod & KMOD_SHIFT) &&
                    event.key.keysym.sym == SDLK_s)
                {
                    set_seamless(!seamless);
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
                if (seamless)
                {
                    const unsigned h = SeamlessGuest(seamless_state, event.window.windowID);
                    if (h && h < 0xffff0000u && !SeamlessIsPopup(h))
                        X86::Application::RequestForeground(h);
                }
            }
            else if (event.type == SDL_WINDOWEVENT && seamless &&
                     SeamlessContains(seamless_state, event.window.windowID) &&
                     (event.window.event == SDL_WINDOWEVENT_CLOSE ||
                      event.window.event == SDL_WINDOWEVENT_MINIMIZED ||
                      event.window.event == SDL_WINDOWEVENT_RESTORED))
            {
                const unsigned h = SeamlessGuest(seamless_state, event.window.windowID);
                if (h && h < 0xffff0000u)
                    User::PostMessage(h, event.window.event == SDL_WINDOWEVENT_CLOSE ? 0x10 : 0x112,
                                      event.window.event == SDL_WINDOWEVENT_MINIMIZED ? 0xf020 : 0xf120, 0);
            }
            else if (event.type == SDL_WINDOWEVENT &&
                     event.window.windowID == SDL_GetWindowID(window) &&
                     (event.window.event == SDL_WINDOWEVENT_EXPOSED ||
                      event.window.event == SDL_WINDOWEVENT_SIZE_CHANGED ||
                      event.window.event == SDL_WINDOWEVENT_RESIZED ||
                      event.window.event == SDL_WINDOWEVENT_RESTORED ||
                      event.window.event == SDL_WINDOWEVENT_SHOWN))
            {
                force_present = true;
            }
            else if (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_CLOSE &&
                     event.window.windowID == SDL_GetWindowID(window))
            {
                running = false;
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
                    if (!MapSeamless(seamless_state, event.motion.windowID, x, y))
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
                    if (!MapSeamless(seamless_state, event.button.windowID, x, y))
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
                    if (!MapSeamless(seamless_state, event.wheel.windowID, x, y))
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
                if (!seamless || !SeamlessHasFocus(seamless_state))
                    session.app->KeyboardModifiers(0);
                if (!seamless)
                {
                    SDL_SetRelativeMouseMode(SDL_FALSE);
                    SDL_SetWindowGrab(window, SDL_FALSE);
                    SDL_ShowCursor(SDL_ENABLE);
                }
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
                set_seamless(!seamless);
                break;
            case NEO98_WIN_FULLSCREEN:
                fullscreen = !fullscreen;
                SDL_SetWindowFullscreen(window, fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
                break;
            case NEO98_WIN_MATCH_WINDOW:
                if (!seamless)
                {
                    int out_w = 0, out_h = 0;
                    if (renderer && SDL_GetRendererOutputSize(renderer, &out_w, &out_h) == 0)
                        ;
                    else
                        SDL_GetWindowSize(window, &out_w, &out_h);
                    if (out_w >= 640 && out_h >= 480)
                    {
                        keep_window_on_resize = true;
                        X86::Application::SetHostDisplay(out_w, out_h, true);
                        nudge_guest();
                        fprintf(stderr, "NEO98 HOST match window %dx%d asked\n", out_w, out_h);
                        fflush(stderr);
                    }
                }
                break;
            case NEO98_WIN_CLIP_TO_GUEST:
            {
                const unsigned kinds = OfferHostClipboard(clip);
                nudge_guest();
                fprintf(stderr, "NEO98 HOST clipboard offered kinds=%u text=%u\n",
                        kinds, unsigned(clip.text.size()));
                fflush(stderr);
                if (!kinds)
                    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "Paste host clipboard",
                                             "The Windows clipboard is empty or holds an unsupported format.", window);
                break;
            }
            case NEO98_WIN_CLIP_FROM_GUEST:
                TakeGuestClipboard(clip);
                break;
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
                    ChooseDriveD(session, window, media, Utf8ToAnsi(path));
                break;
            }
            case NEO98_WIN_CD_IMAGE:
            {
                char path[1024] = {};
                if (neo98_win_pick_cd(window, path, sizeof path))
                    InsertCd(session, window, media, Utf8ToAnsi(path));
                break;
            }
            case NEO98_WIN_CD_FOLDER:
            {
                char path[1024] = {};
                if (neo98_win_pick_folder(window, path, sizeof path))
                    InsertCd(session, window, media, Utf8ToAnsi(path));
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
                    unsigned copied = 0, failed = 0;
                    std::string first_error;
                    for (const char *p = paths.data(); *p; p += strlen(p) + 1)
                    {
                        std::string guest, err;
                        if (PlaceDropped(drive_c, p, guest, true, &err))
                        {
                            ++copied;
                            fprintf(stderr, "NEO98 HOST copy file %s -> %s\n", p, guest.c_str());
                        }
                        else
                        {
                            ++failed;
                            if (first_error.empty())
                                first_error = std::string(p) + (err.empty() ? "" : (": " + err));
                            fprintf(stderr, "NEO98 HOST copy file FAILED %s: %s\n", p, err.c_str());
                        }
                    }
                    fflush(stderr);
                    char msg[512];
                    if (failed)
                    {
                        snprintf(msg, sizeof msg, "Copied %u file(s), %u failed.\n%s",
                                 copied, failed, first_error.c_str());
                        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Copy file(s) to Desktop", msg, window);
                    }
                    else if (copied)
                    {
                        snprintf(msg, sizeof msg,
                                 "Copied %u file(s) to the Windows 98 Desktop.\nPress F5 on the Desktop if not shown yet.",
                                 copied);
                        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "Copy file(s) to Desktop", msg, window);
                    }
                }
                break;
            }
            case NEO98_WIN_COPY_FOLDER:
            {
                char path[1024] = {};
                std::string guest, err;
                if (neo98_win_pick_folder(window, path, sizeof path))
                {
                    if (PlaceDropped(drive_c, path, guest, true, &err))
                    {
                        fprintf(stderr, "NEO98 HOST copy folder %s -> %s\n", path, guest.c_str());
                        fflush(stderr);
                        SDL_ShowSimpleMessageBox(
                            SDL_MESSAGEBOX_INFORMATION, "Copy folder to Desktop",
                            "Copied folder to the Windows 98 Desktop.\nPress F5 on the Desktop if not shown yet.",
                            window);
                    }
                    else
                    {
                        fprintf(stderr, "NEO98 HOST copy folder FAILED %s: %s\n", path, err.c_str());
                        fflush(stderr);
                        SDL_ShowSimpleMessageBox(
                            SDL_MESSAGEBOX_ERROR, "Copy folder to Desktop",
                            err.empty() ? "Could not copy the folder." : err.c_str(), window);
                    }
                }
                break;
            }
            case NEO98_WIN_OPEN_DRIVE_C:
            {
                std::error_code ec;
                const auto folder = std::filesystem::absolute(std::filesystem::path(AnsiToWide(drive_c.c_str())), ec);
                const std::wstring wfolder = ec ? AnsiToWide(drive_c.c_str()) : folder.wstring();
                if (!neo98_win_open_folder(WideToUtf8(wfolder).c_str()))
                    Notice(window, "Open Drive C:", "Could not open the Drive C: folder.");
                break;
            }
            case NEO98_WIN_OPEN_CRASH_REPORTS:
            {
                std::error_code ec;
                const auto reports = std::filesystem::absolute(std::filesystem::path(AnsiToWide(options.reports.c_str())), ec);
                if (!ec)
                    std::filesystem::create_directories(reports, ec);
                const std::wstring wreports = reports.wstring();
                if (!neo98_win_open_folder(WideToUtf8(wreports).c_str()))
                    Notice(window, "Crash reports", "Could not open the crash reports folder.");
                break;
            }
            case NEO98_WIN_MIDI_SOUNDFONT:
            {
                char path[1024] = {};
                if (neo98_win_pick_soundfont(window, path, sizeof path))
                {
                    std::string sf_err;
                    HostSoundFont::Choose(Utf8ToAnsi(path), sf_err);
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
        if (seamless)
        {
            if (HWND fg = ::GetForegroundWindow())
            {
                DWORD pid = 0;
                GetWindowThreadProcessId(fg, &pid);
                const bool any_focused = (pid == GetCurrentProcessId());
                if (any_focused != guest_active)
                {
                    guest_active = any_focused;
                    X86::Application::HostActivation(guest_active);
                    nudge_guest();
                }
            }
        }
        else if (!guest_active)
        {
            guest_active = true;
            X86::Application::HostActivation(true);
        }

        ServeMouseHold(window, paused, seamless);
        if (seamless && !paused && User::DragOutline(nullptr, nullptr, nullptr))
        {
            int gx = 0, gy = 0;
            const Uint32 gmask = SDL_GetGlobalMouseState(&gx, &gy);
            const unsigned gbuttons = ((gmask & SDL_BUTTON(SDL_BUTTON_LEFT)) ? 1u : 0u) |
                                      ((gmask & SDL_BUTTON(SDL_BUTTON_RIGHT)) ? 2u : 0u) |
                                      ((gmask & SDL_BUTTON(SDL_BUTTON_MIDDLE)) ? 4u : 0u);
            const int x = gx - seamless_area.x, y = gy - seamless_area.y;
            if (x != last_mouse_x || y != last_mouse_y || gbuttons != last_mouse_buttons)
            {
                last_mouse_x = x;
                last_mouse_y = y;
                last_mouse_buttons = buttons = gbuttons;
                session.app->MouseButtons(x, y, gbuttons);
            }
        }
        else if (seamless && !paused && !mouse_hold.released && !buttons)
        {
            // Keep GetCursorPos() fresh while the pointer moves over Win11 windows
            // or desktop, without injecting WM_MOUSEMOVE / WM_NCHITTEST / hover.
            SDL_Window *hover = SDL_GetMouseFocus();
            if (!hover || !SeamlessContains(seamless_state, SDL_GetWindowID(hover)))
            {
                int gx = 0, gy = 0;
                SDL_GetGlobalMouseState(&gx, &gy);
                const int x = std::clamp(gx - seamless_area.x, 0, std::max(0, seamless_area.w - 1));
                const int y = std::clamp(gy - seamless_area.y, 0, std::max(0, seamless_area.h - 1));
                Gdi::POINT at{};
                User::CursorPosition(&at);
                if (x != at.x || y != at.y)
                    User::SetHostCursorPosition(x, y);
            }
        }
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
            force_present = true;
            if (!vulkan_desktop)
                ensure_fallback();
            if (keep_window_on_resize)
            {
                keep_window_on_resize = false;
            }
            else if (!seamless && !fullscreen && !(SDL_GetWindowFlags(window) & SDL_WINDOW_MAXIMIZED))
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
            const unsigned char *console_pixels = reinterpret_cast<const unsigned char *>(session.app->ConsolePixels());
            const unsigned char *pixels = console_pixels;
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
                    int out_w = width, out_h = height;
                    SDL_GetRendererOutputSize(renderer, &out_w, &out_h);
                    const unsigned serial = User::FrameSerial();
                    const auto present_now = std::chrono::steady_clock::now();
                    const bool console_due = console_pixels &&
                                             (present_now - last_console_present >= std::chrono::milliseconds(16));
                    const bool dirty = force_present || console_due ||
                                       pixels != last_present_pixels ||
                                       (!console_pixels && serial != last_present_serial) ||
                                       width != last_present_w || height != last_present_h ||
                                       out_w != last_present_ow || out_h != last_present_oh;
                    if (dirty)
                    {
                        SDL_UpdateTexture(texture, nullptr, pixels, width * 4);
                        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
                        SDL_RenderClear(renderer);
                        SDL_Rect dst{};
                        GuestScreenScale::PictureInWindow(out_w, out_h, width, height, dst.x, dst.y, dst.w, dst.h);
                        SDL_RenderCopy(renderer, texture, nullptr, &dst);
                        SDL_RenderPresent(renderer);
                        force_present = false;
                        last_present_serial = serial;
                        last_present_pixels = pixels;
                        last_present_w = width;
                        last_present_h = height;
                        last_present_ow = out_w;
                        last_present_oh = out_h;
                        if (console_pixels)
                            last_console_present = present_now;
                    }
                }
            }
        }
        SyncSeamless(seamless_state, window, seamless);
        const int menu_p = paused ? 1 : 0, menu_s = seamless ? 1 : 0, menu_f = fullscreen ? 1 : 0;
        if (menu_p != last_menu_paused || menu_s != last_menu_seamless || menu_f != last_menu_fullscreen)
        {
            neo98_win_set_menu_checks(window, menu_p, menu_s, menu_f);
            last_menu_paused = menu_p;
            last_menu_seamless = menu_s;
            last_menu_fullscreen = menu_f;
        }
        if (X86::HostClipboard::Guest().generation != guest_clip)
        {
            guest_clip = X86::HostClipboard::Guest().generation;
            TakeGuestClipboard(clip);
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
            const std::string title = stalled ? std::string(window_title) + " (not responding)" : std::string(window_title);
            SDL_SetWindowTitle(window, title.c_str());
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

    SyncSeamless(seamless_state, window, false);
    X86::Application::SetHostCursorProvider(nullptr, nullptr);
    mouse_window = nullptr;
    SDL_SetRelativeMouseMode(SDL_FALSE);
    SDL_SetWindowGrab(window, SDL_FALSE);
    SDL_ShowCursor(SDL_ENABLE);
    X86::HostClipboard::SetProvider(nullptr);
    clip.session = nullptr;
    clip.media = nullptr;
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
