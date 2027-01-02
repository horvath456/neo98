// SPDX-License-Identifier: GPL-2.0-or-later
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#include <objbase.h>
#include <SDL.h>
#include <SDL_syswm.h>
#include "windows_host_ui.h"

#include <deque>
#include <string>
#include <vector>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>

namespace
{
std::deque<int> commands;
WNDPROC previous_proc = nullptr;
HMENU audio_out_menu = nullptr;
HMENU audio_in_menu = nullptr;
HMENU controllers_menu = nullptr;
std::string active_audio_out;
std::string active_audio_in;

void PopulateControllersMenu(HMENU menu)
{
    if (!menu)
        return;
    while (GetMenuItemCount(menu) > 0)
        DeleteMenu(menu, 0, MF_BYPOSITION);
    if (!SDL_WasInit(SDL_INIT_JOYSTICK))
        SDL_InitSubSystem(SDL_INIT_JOYSTICK);
    SDL_JoystickUpdate();
    const int count = SDL_NumJoysticks();
    if (count <= 0)
    {
        AppendMenuW(menu, MF_STRING | MF_GRAYED, 0, L"No controllers detected");
        return;
    }
    for (int i = 0; i < count && i < 16; ++i)
    {
        const char *name = SDL_JoystickNameForIndex(i);
        char line[256];
        snprintf(line, sizeof line, "Joystick %d: %s", i + 1, name && *name ? name : "Controller");
        const int wide_len = MultiByteToWideChar(CP_UTF8, 0, line, -1, nullptr, 0);
        std::wstring label(size_t(wide_len > 0 ? wide_len : 1), L'\0');
        if (wide_len > 0)
            MultiByteToWideChar(CP_UTF8, 0, line, -1, &label[0], wide_len);
        AppendMenuW(menu, MF_STRING | MF_GRAYED, 0, label.c_str());
    }
}

void PopulateAudioMenu(HMENU menu, int is_capture, int base_id, const std::string &active)
{
    if (!menu)
        return;
    while (GetMenuItemCount(menu) > 0)
        DeleteMenu(menu, 0, MF_BYPOSITION);
    AppendMenuW(menu, MF_STRING | (active.empty() ? MF_CHECKED : 0), base_id, L"System default");
    if (!SDL_WasInit(SDL_INIT_AUDIO))
        SDL_InitSubSystem(SDL_INIT_AUDIO);
    const int count = SDL_GetNumAudioDevices(is_capture);
    for (int i = 0; i < count && i < 64; ++i)
    {
        const char *name = SDL_GetAudioDeviceName(i, is_capture);
        if (!name || !*name)
            continue;
        const int wide_len = MultiByteToWideChar(CP_UTF8, 0, name, -1, nullptr, 0);
        std::wstring label(size_t(wide_len > 0 ? wide_len : 1), L'\0');
        if (wide_len > 0)
            MultiByteToWideChar(CP_UTF8, 0, name, -1, &label[0], wide_len);
        const UINT flags = MF_STRING | (active == name ? MF_CHECKED : 0);
        AppendMenuW(menu, flags, UINT_PTR(base_id + 1 + i), label.c_str());
    }
}

LRESULT CALLBACK HostProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam)
{
    if (message == WM_INITMENUPOPUP)
    {
        HMENU popup = reinterpret_cast<HMENU>(wparam);
        if (popup == audio_out_menu)
            PopulateAudioMenu(audio_out_menu, 0, NEO98_WIN_AUDIO_OUT_BASE, active_audio_out);
        else if (popup == audio_in_menu)
            PopulateAudioMenu(audio_in_menu, 1, NEO98_WIN_AUDIO_IN_BASE, active_audio_in);
        else if (popup == controllers_menu)
            PopulateControllersMenu(controllers_menu);
    }
    if (message == WM_COMMAND && HIWORD(wparam) == 0)
    {
        commands.push_back(int(LOWORD(wparam)));
        return 0;
    }
    return CallWindowProcW(previous_proc, hwnd, message, wparam, lparam);
}

HWND WindowOf(void *sdl_window)
{
    SDL_SysWMinfo info;
    SDL_VERSION(&info.version);
    if (!sdl_window || !SDL_GetWindowWMInfo(static_cast<SDL_Window *>(sdl_window), &info))
        return nullptr;
    return info.info.win.window;
}
}

extern "C" void neo98_win_install_menu(void *sdl_window)
{
    HWND hwnd = WindowOf(sdl_window);
    if (!hwnd)
        return;
    HMENU bar = CreateMenu();
    HMENU machine = CreatePopupMenu();
    AppendMenuW(machine, MF_STRING, NEO98_WIN_PAUSE, L"Pause");
    AppendMenuW(machine, MF_STRING, NEO98_WIN_RESTART, L"Restart");
    AppendMenuW(machine, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(machine, MF_STRING, NEO98_WIN_SAVE_STATE, L"Save state");
    AppendMenuW(machine, MF_STRING, NEO98_WIN_LOAD_STATE, L"Load last state");
    AppendMenuW(machine, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(machine, MF_STRING, NEO98_WIN_SETUP, L"Windows 98 setup...");
    AppendMenuW(machine, MF_STRING, NEO98_WIN_QUIT, L"Exit");
    AppendMenuW(bar, MF_POPUP, UINT_PTR(machine), L"Machine");

    HMENU view = CreatePopupMenu();
    AppendMenuW(view, MF_STRING, NEO98_WIN_SEAMLESS, L"Seamless windows");
    AppendMenuW(view, MF_STRING, NEO98_WIN_FULLSCREEN, L"Fullscreen");
    AppendMenuW(view, MF_STRING, NEO98_WIN_MATCH_WINDOW, L"Match window size");
    AppendMenuW(view, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(view, MF_STRING, NEO98_WIN_MOUSE_RELEASE, L"Release mouse");
    AppendMenuW(bar, MF_POPUP, UINT_PTR(view), L"View");

    HMENU drives = CreatePopupMenu();
    AppendMenuW(drives, MF_STRING, NEO98_WIN_DRIVE_D, L"Choose drive D...");
    AppendMenuW(drives, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(drives, MF_STRING, NEO98_WIN_CD_IMAGE, L"Mount ISO, CUE or NRG as CD-ROM...");
    AppendMenuW(drives, MF_STRING, NEO98_WIN_CD_FOLDER, L"Mount folder as CD-ROM...");
    AppendMenuW(drives, MF_STRING, NEO98_WIN_CD_EJECT, L"Eject CD-ROM");
    AppendMenuW(bar, MF_POPUP, UINT_PTR(drives), L"Drives");

    HMENU devices = CreatePopupMenu();
    audio_out_menu = CreatePopupMenu();
    audio_in_menu = CreatePopupMenu();
    controllers_menu = CreatePopupMenu();
    AppendMenuW(devices, MF_POPUP, UINT_PTR(audio_out_menu), L"Audio output");
    AppendMenuW(devices, MF_POPUP, UINT_PTR(audio_in_menu), L"Audio input");
    AppendMenuW(devices, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(devices, MF_STRING, NEO98_WIN_MIDI_SOUNDFONT, L"MIDI SoundFont (.sf2)...");
    AppendMenuW(devices, MF_STRING, NEO98_WIN_MIDI_BUILTIN, L"Use built-in MIDI synth");
    AppendMenuW(devices, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(devices, MF_POPUP, UINT_PTR(controllers_menu), L"Controllers");
    AppendMenuW(bar, MF_POPUP, UINT_PTR(devices), L"Devices");

    HMENU files_menu = CreatePopupMenu();
    AppendMenuW(files_menu, MF_STRING, NEO98_WIN_COPY_FILE, L"Copy file(s) to Desktop...");
    AppendMenuW(files_menu, MF_STRING, NEO98_WIN_COPY_FOLDER, L"Copy folder to Desktop...");
    AppendMenuW(files_menu, MF_STRING, NEO98_WIN_OPEN_DRIVE_C, L"Open Drive C: folder...");
    AppendMenuW(files_menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(files_menu, MF_STRING, NEO98_WIN_CLIP_TO_GUEST, L"Paste host clipboard");
    AppendMenuW(files_menu, MF_STRING, NEO98_WIN_CLIP_FROM_GUEST, L"Copy guest clipboard");
    AppendMenuW(files_menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(files_menu, MF_STRING, NEO98_WIN_OPEN_CRASH_REPORTS, L"Open crash reports...");
    AppendMenuW(bar, MF_POPUP, UINT_PTR(files_menu), L"Files");
    SetMenu(hwnd, bar);
    DragAcceptFiles(hwnd, TRUE);
    previous_proc = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(hwnd, GWLP_WNDPROC, LONG_PTR(HostProc)));
}

extern "C" void neo98_win_set_menu_checks(void *sdl_window, int paused, int seamless, int fullscreen)
{
    HWND hwnd = WindowOf(sdl_window);
    HMENU bar = hwnd ? GetMenu(hwnd) : nullptr;
    if (!bar)
        return;
    CheckMenuItem(bar, NEO98_WIN_PAUSE, MF_BYCOMMAND | (paused ? MF_CHECKED : MF_UNCHECKED));
    CheckMenuItem(bar, NEO98_WIN_SEAMLESS, MF_BYCOMMAND | (seamless ? MF_CHECKED : MF_UNCHECKED));
    CheckMenuItem(bar, NEO98_WIN_FULLSCREEN, MF_BYCOMMAND | (fullscreen ? MF_CHECKED : MF_UNCHECKED));
    EnableMenuItem(bar, NEO98_WIN_MATCH_WINDOW, MF_BYCOMMAND | (seamless ? MF_GRAYED : MF_ENABLED));
}

extern "C" void neo98_win_set_audio_devices(const char *output_name, const char *input_name)
{
    active_audio_out = output_name ? output_name : "";
    active_audio_in = input_name ? input_name : "";
}

extern "C" int neo98_win_take_command(void)
{
    if (commands.empty())
        return 0;
    const int command = commands.front();
    commands.pop_front();
    return command;
}

extern "C" void neo98_win_setup_assistant(void)
{
    MessageBoxW(nullptr,
                L"Choose the Windows 98 Second Edition ISO and enter the product key.\n"
                L"The key is used only for this installation and is not stored.",
                L"Neo98 setup", MB_OK | MB_ICONINFORMATION);
}

static wchar_t typed_key[64]{};
static bool accepted_key = false;

extern "C" int neo98_win_setup_dialog(char *iso, unsigned iso_capacity, char *key, unsigned key_capacity)
{
    if (!iso || !key || iso_capacity < 8 || key_capacity < 30)
        return 0;
    wchar_t file[MAX_PATH] = {};
    OPENFILENAMEW open{};
    open.lStructSize = sizeof open;
    open.lpstrFilter = L"Windows 98 ISO\0*.iso\0All files\0*.*\0";
    open.lpstrFile = file;
    open.nMaxFile = MAX_PATH;
    open.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    open.lpstrTitle = L"Windows 98 Second Edition ISO";
    if (!GetOpenFileNameW(&open))
        return 0;
    WideCharToMultiByte(CP_UTF8, 0, file, -1, iso, int(iso_capacity), nullptr, nullptr);

    // A modal key prompt. The text is not written to a file.
    struct Prompt
    {
        static LRESULT CALLBACK Proc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam)
        {
            if (message == WM_COMMAND && LOWORD(wparam) == IDOK)
            {
                GetDlgItemTextW(hwnd, 100, typed_key, 64);
                accepted_key = typed_key[0] != 0;
                DestroyWindow(hwnd);
                return 0;
            }
            if (message == WM_COMMAND && LOWORD(wparam) == IDCANCEL)
            {
                DestroyWindow(hwnd);
                return 0;
            }
            if (message == WM_CLOSE)
            {
                DestroyWindow(hwnd);
                return 0;
            }
            return DefWindowProcW(hwnd, message, wparam, lparam);
        }
    };
    WNDCLASSW cls{};
    cls.lpfnWndProc = Prompt::Proc;
    cls.hInstance = GetModuleHandleW(nullptr);
    cls.lpszClassName = L"Neo98KeyPrompt";
    cls.hbrBackground = HBRUSH(COLOR_WINDOW + 1);
    RegisterClassW(&cls);
    HWND dialog = CreateWindowExW(WS_EX_DLGMODALFRAME, cls.lpszClassName, L"Windows 98 product key",
                                  WS_CAPTION | WS_SYSMENU | WS_VISIBLE, 200, 200, 420, 160,
                                  nullptr, nullptr, cls.hInstance, nullptr);
    CreateWindowW(L"STATIC", L"Product key (not stored):", WS_CHILD | WS_VISIBLE, 16, 16, 360, 20,
                  dialog, nullptr, cls.hInstance, nullptr);
    HWND edit = CreateWindowW(L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL | ES_PASSWORD,
                              16, 42, 370, 24, dialog, HMENU(100), cls.hInstance, nullptr);
    CreateWindowW(L"BUTTON", L"OK", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON, 210, 80, 80, 28,
                  dialog, HMENU(IDOK), cls.hInstance, nullptr);
    CreateWindowW(L"BUTTON", L"Cancel", WS_CHILD | WS_VISIBLE, 300, 80, 80, 28,
                  dialog, HMENU(IDCANCEL), cls.hInstance, nullptr);
    SetFocus(edit);
    typed_key[0] = 0;
    accepted_key = false;
    MSG message;
    while (IsWindow(dialog) && GetMessageW(&message, nullptr, 0, 0) > 0)
    {
        if (!IsDialogMessageW(dialog, &message))
        {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
    }
    if (!accepted_key || !typed_key[0])
    {
        SecureZeroMemory(typed_key, sizeof typed_key);
        return 0;
    }
    WideCharToMultiByte(CP_UTF8, 0, typed_key, -1, key, int(key_capacity), nullptr, nullptr);
    SecureZeroMemory(typed_key, sizeof typed_key);
    accepted_key = false;
    return 1;
}

static bool PackageRoot(wchar_t *root, DWORD capacity)
{
    wchar_t module[MAX_PATH];
    const DWORD length = GetModuleFileNameW(nullptr, module, MAX_PATH);
    if (!length || length >= MAX_PATH)
        return false;
    wchar_t *slash = wcsrchr(module, L'\\');
    if (!slash)
        return false;
    *slash = 0;
    slash = wcsrchr(module, L'\\');
    if (!slash || _wcsicmp(slash + 1, L"native-app"))
        return false;
    *slash = 0;
    slash = wcsrchr(module, L'\\');
    if (!slash || _wcsicmp(slash + 1, L"build"))
        return false;
    *slash = 0;
    if (wcslen(module) + 1 > capacity)
        return false;
    wcscpy(root, module);
    return true;
}

extern "C" int neo98_win_run_setup(const char *iso, const char *key)
{
    if (!iso || !key || !iso[0] || !key[0])
        return 0;
    wchar_t root[MAX_PATH] = {};
    if (!PackageRoot(root, MAX_PATH))
        return 0;
    wchar_t python[MAX_PATH] = {};
    swprintf(python, MAX_PATH, L"%s\\python\\bin\\python.exe", root);
    if (GetFileAttributesW(python) == INVALID_FILE_ATTRIBUTES)
    {
#if defined(_M_ARM64) || defined(__aarch64__)
        if (GetFileAttributesW(L"C:\\msys64\\clangarm64\\bin\\python.exe") != INVALID_FILE_ATTRIBUTES)
            wcscpy(python, L"C:\\msys64\\clangarm64\\bin\\python.exe");
#else
        if (GetFileAttributesW(L"C:\\msys64\\clang64\\bin\\python.exe") != INVALID_FILE_ATTRIBUTES)
            wcscpy(python, L"C:\\msys64\\clang64\\bin\\python.exe");
#endif
        else if (!SearchPathW(nullptr, L"python.exe", nullptr, MAX_PATH, python, nullptr))
            return 0;
    }
    wchar_t script[MAX_PATH];
    swprintf(script, MAX_PATH, L"%s\\tools\\setup_win98.py", root);
    if (GetFileAttributesW(script) == INVALID_FILE_ATTRIBUTES)
        return 0;
    wchar_t toolkit[MAX_PATH];
    swprintf(toolkit, MAX_PATH, L"%s\\toolkit", root);
    if (GetFileAttributesW(toolkit) != INVALID_FILE_ATTRIBUTES)
    {
        SetEnvironmentVariableW(L"NEO98_TOOLKIT", toolkit);
        wchar_t tessdata[MAX_PATH];
        swprintf(tessdata, MAX_PATH, L"%s\\share\\tessdata", toolkit);
        SetEnvironmentVariableW(L"TESSDATA_PREFIX", tessdata);
    }
    wchar_t python_home[MAX_PATH];
    swprintf(python_home, MAX_PATH, L"%s\\python", root);
    if (GetFileAttributesW(python_home) != INVALID_FILE_ATTRIBUTES)
        SetEnvironmentVariableW(L"PYTHONHOME", python_home);
    wchar_t target[MAX_PATH], work[MAX_PATH];
    swprintf(target, MAX_PATH, L"%s\\build\\win98-c", root);
    swprintf(work, MAX_PATH, L"%s\\build\\setup-win98", root);
    wchar_t iso_w[MAX_PATH];
    MultiByteToWideChar(CP_UTF8, 0, iso, -1, iso_w, MAX_PATH);
    wchar_t command[2048];
    swprintf(command, 2048,
             L"\"%s\" \"%s\" --iso \"%s\" --user --key-stdin --target \"%s\" --work \"%s\"",
             python, script, iso_w, target, work);
    SECURITY_ATTRIBUTES inherit{sizeof inherit, nullptr, TRUE};
    HANDLE reader = nullptr, writer = nullptr;
    if (!CreatePipe(&reader, &writer, &inherit, 0))
        return 0;
    SetHandleInformation(writer, HANDLE_FLAG_INHERIT, 0);
    STARTUPINFOW startup{};
    startup.cb = sizeof startup;
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdInput = reader;
    startup.hStdOutput = GetStdHandle(STD_OUTPUT_HANDLE);
    startup.hStdError = GetStdHandle(STD_ERROR_HANDLE);
    PROCESS_INFORMATION process{};
    const BOOL started = CreateProcessW(python, command, nullptr, nullptr, TRUE, CREATE_NEW_CONSOLE,
                                        nullptr, root, &startup, &process);
    CloseHandle(reader);
    if (!started)
    {
        CloseHandle(writer);
        return 0;
    }
    char line[80];
    const int length = snprintf(line, sizeof line, "%s\n", key);
    DWORD written = 0;
    if (length > 0)
        WriteFile(writer, line, DWORD(length), &written, nullptr);
    SecureZeroMemory(line, sizeof line);
    CloseHandle(writer);
    WaitForSingleObject(process.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(process.hProcess, &code);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return code == 0;
}

static int WidePath(const wchar_t *wide, char *path, unsigned capacity)
{
    if (!wide || !path || capacity < 2)
        return 0;
    return WideCharToMultiByte(CP_UTF8, 0, wide, -1, path, int(capacity), nullptr, nullptr) > 0;
}

extern "C" int neo98_win_pick_folder(void *sdl_window, char *path, unsigned capacity)
{
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    BROWSEINFOW browse{};
    browse.hwndOwner = WindowOf(sdl_window);
    browse.lpszTitle = L"Choose a folder";
    browse.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    PIDLIST_ABSOLUTE item = SHBrowseForFolderW(&browse);
    if (!item)
        return 0;
    wchar_t wide[1024] = {};
    const BOOL ok = SHGetPathFromIDListW(item, wide);
    CoTaskMemFree(item);
    return ok && WidePath(wide, path, capacity);
}

extern "C" int neo98_win_pick_file(void *sdl_window, char *path, unsigned capacity)
{
    wchar_t wide[1024] = {};
    OPENFILENAMEW open{};
    open.lStructSize = sizeof open;
    open.hwndOwner = WindowOf(sdl_window);
    open.lpstrFilter = L"All files\0*.*\0";
    open.lpstrFile = wide;
    open.nMaxFile = 1024;
    open.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    open.lpstrTitle = L"Copy file to Windows 98 Desktop";
    if (!GetOpenFileNameW(&open))
        return 0;
    return WidePath(wide, path, capacity);
}

extern "C" int neo98_win_pick_files(void *sdl_window, char *paths, unsigned capacity)
{
    if (!paths || capacity < 4)
        return 0;
    std::vector<wchar_t> wide(16384, L'\0');
    OPENFILENAMEW open{};
    open.lStructSize = sizeof open;
    open.hwndOwner = WindowOf(sdl_window);
    open.lpstrFilter = L"All files\0*.*\0";
    open.lpstrFile = wide.data();
    open.nMaxFile = DWORD(wide.size());
    open.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_ALLOWMULTISELECT | OFN_EXPLORER;
    open.lpstrTitle = L"Copy file(s) to Windows 98 Desktop";
    if (!GetOpenFileNameW(&open))
        return 0;
    // Double-NUL terminated list of UTF-8 paths (ends with an empty string).
    unsigned pos = 0;
    const wchar_t *first = wide.data();
    const size_t first_len = wcslen(first);
    const wchar_t *second = first + first_len + 1;
    auto push_utf8 = [&](const std::wstring &w) {
        const int need = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, nullptr, 0, nullptr, nullptr);
        if (need <= 0 || pos + unsigned(need) + 1 >= capacity)
            return false;
        WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, paths + pos, int(capacity - pos), nullptr, nullptr);
        pos += unsigned(need);
        return true;
    };
    if (!*second)
    {
        if (!push_utf8(first))
            return 0;
    }
    else
    {
        std::wstring dir(first);
        if (!dir.empty() && dir.back() != L'\\')
            dir.push_back(L'\\');
        for (const wchar_t *p = second; *p; p += wcslen(p) + 1)
            if (!push_utf8(dir + p))
                break;
    }
    paths[pos] = '\0';
    return pos > 0;
}

extern "C" int neo98_win_open_folder(const char *path)
{
    if (!path || !*path)
        return 0;
    const int wide_len = MultiByteToWideChar(CP_UTF8, 0, path, -1, nullptr, 0);
    if (wide_len <= 0)
        return 0;
    std::wstring wide(size_t(wide_len), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, path, -1, &wide[0], wide_len);
    for (wchar_t &c : wide)
        if (c == L'/')
            c = L'\\';
    return INT_PTR(ShellExecuteW(nullptr, L"open", wide.c_str(), nullptr, nullptr, SW_SHOWNORMAL)) > 32 ? 1 : 0;
}

extern "C" int neo98_win_pick_soundfont(void *sdl_window, char *path, unsigned capacity)
{
    wchar_t wide[1024] = {};
    OPENFILENAMEW open{};
    open.lStructSize = sizeof open;
    open.hwndOwner = WindowOf(sdl_window);
    open.lpstrFilter = L"SoundFont2 (*.sf2)\0*.sf2\0All files\0*.*\0";
    open.lpstrFile = wide;
    open.nMaxFile = 1024;
    open.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    open.lpstrTitle = L"Choose MIDI SoundFont (.sf2)";
    if (!GetOpenFileNameW(&open))
        return 0;
    return WidePath(wide, path, capacity);
}

extern "C" int neo98_win_pick_cd(void *sdl_window, char *path, unsigned capacity)
{
    wchar_t wide[1024] = {};
    OPENFILENAMEW open{};
    open.lStructSize = sizeof open;
    open.hwndOwner = WindowOf(sdl_window);
    open.lpstrFilter = L"CD images\0*.iso;*.cue\0ISO image\0*.iso\0CUE sheet\0*.cue\0All files\0*.*\0";
    open.lpstrFile = wide;
    open.nMaxFile = 1024;
    open.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    open.lpstrTitle = L"Mount ISO or CUE as CD-ROM";
    if (!GetOpenFileNameW(&open))
        return 0;
    return WidePath(wide, path, capacity);
}

extern "C" int neo98_win_clipboard_get(uint16_t **units, unsigned *count)
{
    if (!units || !count || !OpenClipboard(nullptr))
        return 0;
    int ok = 0;
    if (HANDLE data = GetClipboardData(CF_UNICODETEXT))
    {
        if (auto *text = static_cast<wchar_t *>(GlobalLock(data)))
        {
            unsigned length = 0;
            while (text[length])
                ++length;
            *units = static_cast<uint16_t *>(malloc(length * sizeof(uint16_t)));
            if (*units)
            {
                memcpy(*units, text, length * sizeof(uint16_t));
                *count = length;
                ok = length != 0;
            }
            GlobalUnlock(data);
        }
    }
    CloseClipboard();
    return ok;
}

extern "C" void neo98_win_clipboard_set(const uint16_t *units, unsigned count)
{
    if (!OpenClipboard(nullptr))
        return;
    EmptyClipboard();
    HGLOBAL block = GlobalAlloc(GMEM_MOVEABLE, (count + 1) * sizeof(wchar_t));
    if (block)
    {
        auto *out = static_cast<wchar_t *>(GlobalLock(block));
        if (units && count)
            memcpy(out, units, count * sizeof(wchar_t));
        out[count] = 0;
        GlobalUnlock(block);
        SetClipboardData(CF_UNICODETEXT, block);
    }
    CloseClipboard();
}

static char drive_c_root[MAX_PATH] = "build/win98-c";

extern "C" void neo98_win_set_drive_c(const char *drive_c)
{
    if (drive_c && *drive_c)
        snprintf(drive_c_root, sizeof drive_c_root, "%s", drive_c);
}

static bool GuestPathOf(const wchar_t *host, char *guest, unsigned capacity)
{
    if (!host || !*host || !guest || capacity < 4)
        return false;
    wchar_t root_w[MAX_PATH] = {};
    if (!MultiByteToWideChar(CP_ACP, 0, drive_c_root, -1, root_w, MAX_PATH))
        return false;
    wchar_t root_full[MAX_PATH] = {}, file_full[32768] = {};
    if (!_wfullpath(root_full, root_w, MAX_PATH) || !_wfullpath(file_full, host, 32768))
        return false;
    size_t length = wcslen(root_full);
    while (length > 3 && (root_full[length - 1] == L'\\' || root_full[length - 1] == L'/'))
        root_full[--length] = L'\0';
    const bool root_slash = length > 0 && (root_full[length - 1] == L'\\' || root_full[length - 1] == L'/');
    if (_wcsnicmp(file_full, root_full, length) != 0)
        return false;
    if (!root_slash && file_full[length] && file_full[length] != L'\\' && file_full[length] != L'/')
        return false;
    const wchar_t *rest = file_full + length;
    while (*rest == L'\\' || *rest == L'/')
        ++rest;
    std::wstring guest_w = std::wstring(L"C:\\") + rest;
    for (wchar_t &c : guest_w)
        if (c == L'/')
            c = L'\\';
    return WideCharToMultiByte(CP_ACP, 0, guest_w.c_str(), -1, guest, int(capacity), nullptr, nullptr) > 0;
}

extern "C" int neo98_win_clipboard_get_files_wide(wchar_t **list, unsigned *chars)
{
    if (!list || !chars || !OpenClipboard(nullptr))
        return 0;
    *list = nullptr;
    *chars = 0;
    int ok = 0;
    if (HDROP drop = static_cast<HDROP>(GetClipboardData(CF_HDROP)))
    {
        const UINT count = DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0);
        std::wstring out;
        for (UINT i = 0; i < count; ++i)
        {
            const UINT need = DragQueryFileW(drop, i, nullptr, 0);
            if (!need)
                continue;
            std::wstring path(size_t(need) + 1, L'\0');
            if (!DragQueryFileW(drop, i, &path[0], need + 1))
                continue;
            path.resize(wcslen(path.c_str()));
            if (path.empty())
                continue;
            out.append(path);
            out.push_back(L'\0');
        }
        if (!out.empty())
        {
            out.push_back(L'\0');
            *chars = unsigned(out.size());
            *list = static_cast<wchar_t *>(malloc(out.size() * sizeof(wchar_t)));
            if (*list)
            {
                memcpy(*list, out.data(), out.size() * sizeof(wchar_t));
                ok = 1;
            }
        }
    }
    CloseClipboard();
    return ok;
}

extern "C" unsigned neo98_win_clipboard_kinds(void)
{
    unsigned kinds = 0;
    if (IsClipboardFormatAvailable(CF_UNICODETEXT))
        kinds |= 1;
    if (IsClipboardFormatAvailable(CF_HDROP))
        kinds |= 2;
    if (IsClipboardFormatAvailable(CF_DIB))
        kinds |= 4;
    return kinds;
}

extern "C" int neo98_win_clipboard_files(char **list, unsigned *bytes)
{
    if (!list || !bytes || !OpenClipboard(nullptr))
        return 0;
    int ok = 0;
    if (HDROP drop = static_cast<HDROP>(GetClipboardData(CF_HDROP)))
    {
        const UINT count = DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0);
        std::string out;
        char guest[MAX_PATH * 3];
        for (UINT i = 0; i < count; ++i)
        {
            wchar_t path[MAX_PATH];
            if (!DragQueryFileW(drop, i, path, MAX_PATH) || !GuestPathOf(path, guest, sizeof guest))
                continue;
            out.append(guest);
            out.push_back('\0');
        }
        if (!out.empty())
        {
            out.push_back('\0');
            *bytes = unsigned(out.size());
            *list = static_cast<char *>(malloc(out.size()));
            if (*list)
            {
                memcpy(*list, out.data(), out.size());
                ok = 1;
            }
        }
    }
    CloseClipboard();
    return ok;
}

extern "C" int neo98_win_clipboard_image(unsigned char **dib, unsigned *bytes)
{
    if (!dib || !bytes || !OpenClipboard(nullptr))
        return 0;
    int ok = 0;
    if (HANDLE data = GetClipboardData(CF_DIB))
    {
        const SIZE_T size = GlobalSize(data);
        if (size && size < 64u * 1024u * 1024u)
        {
            if (auto *source = static_cast<unsigned char *>(GlobalLock(data)))
            {
                *dib = static_cast<unsigned char *>(malloc(size));
                if (*dib)
                {
                    memcpy(*dib, source, size);
                    *bytes = unsigned(size);
                    ok = 1;
                }
                GlobalUnlock(data);
            }
        }
    }
    CloseClipboard();
    return ok;
}

extern "C" void neo98_win_clipboard_put_guest_wide(const uint16_t *units, unsigned count, const wchar_t *files_w,
                                                   const unsigned char *dib, unsigned dib_bytes)
{
    const bool has_text = units && count;
    const bool has_dib = dib && dib_bytes;
    const bool has_files = files_w && *files_w;
    if (!has_text && !has_dib && !has_files)
        return;
    if (!OpenClipboard(nullptr))
        return;
    EmptyClipboard();
    if (has_text)
    {
        HGLOBAL block = GlobalAlloc(GMEM_MOVEABLE, (count + 1) * sizeof(wchar_t));
        if (block)
        {
            auto *out = static_cast<wchar_t *>(GlobalLock(block));
            memcpy(out, units, count * sizeof(wchar_t));
            out[count] = 0;
            GlobalUnlock(block);
            SetClipboardData(CF_UNICODETEXT, block);
        }
    }
    if (has_dib)
    {
        HGLOBAL block = GlobalAlloc(GMEM_MOVEABLE, dib_bytes);
        if (block)
        {
            memcpy(GlobalLock(block), dib, dib_bytes);
            GlobalUnlock(block);
            SetClipboardData(CF_DIB, block);
        }
    }
    if (has_files)
    {
        size_t chars = 0;
        while (files_w[chars])
            chars += wcslen(files_w + chars) + 1;
        ++chars;
        const SIZE_T bytes = sizeof(DROPFILES) + chars * sizeof(wchar_t);
        if (HGLOBAL block = GlobalAlloc(GMEM_MOVEABLE, bytes))
        {
            auto *drop = static_cast<DROPFILES *>(GlobalLock(block));
            drop->pFiles = sizeof(DROPFILES);
            drop->fWide = TRUE;
            memcpy(reinterpret_cast<char *>(drop) + sizeof(DROPFILES), files_w, chars * sizeof(wchar_t));
            GlobalUnlock(block);
            SetClipboardData(CF_HDROP, block);
        }
    }
    CloseClipboard();
}

extern "C" void neo98_win_clipboard_put_guest(const uint16_t *units, unsigned count, const char *files,
                                              const unsigned char *dib, unsigned dib_bytes)
{
    std::wstring wide;
    if (files && *files)
    {
        for (const char *at = files; *at; at += strlen(at) + 1)
        {
            std::string host = drive_c_root;
            const char *rest = at;
            if ((rest[0] == 'C' || rest[0] == 'c') && rest[1] == ':')
                rest += 2;
            while (*rest == '\\' || *rest == '/')
                ++rest;
            host += '\\';
            host += rest;
            for (char &c : host)
                if (c == '/')
                    c = '\\';
            const int need = MultiByteToWideChar(CP_ACP, 0, host.c_str(), -1, nullptr, 0);
            if (need > 0)
            {
                std::wstring path(size_t(need), L'\0');
                MultiByteToWideChar(CP_ACP, 0, host.c_str(), -1, &path[0], need);
                path.resize(wcslen(path.c_str()));
                wide.append(path);
                wide.push_back(0);
            }
        }
        wide.push_back(0);
    }
    neo98_win_clipboard_put_guest_wide(units, count, wide.empty() ? nullptr : wide.data(), dib, dib_bytes);
}

extern "C" int neo98_win_relaunch_self(const char *extra)
{
    wchar_t module[MAX_PATH];
    if (!GetModuleFileNameW(nullptr, module, MAX_PATH))
        return 0;
    std::wstring command = GetCommandLineW();
    if (extra && *extra)
    {
        command += L' ';
        for (const char *at = extra; *at; ++at)
            command += wchar_t(static_cast<unsigned char>(*at));
    }
    STARTUPINFOW startup{};
    startup.cb = sizeof startup;
    PROCESS_INFORMATION process{};
    std::wstring mutable_command = command;
    if (!CreateProcessW(module, mutable_command.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &startup, &process))
        return 0;
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return 1;
}

extern "C" int neo98_win_relaunch_game(const char *folder, const char *drive_c, const char *state)
{
    wchar_t module[MAX_PATH];
    if (!GetModuleFileNameW(nullptr, module, MAX_PATH))
        return 0;
    std::wstring command = L"\"";
    command += module;
    command += L"\" --game-machine \"";
    if (folder)
        for (const char *at = folder; *at; ++at)
            command += wchar_t(static_cast<unsigned char>(*at));
    command += L"\"";
    if (drive_c && *drive_c)
    {
        command += L" --drive-c \"";
        for (const char *at = drive_c; *at; ++at)
            command += wchar_t(static_cast<unsigned char>(*at));
        command += L"\"";
    }
    if (state && *state)
    {
        command += L" --load-state ";
        for (const char *at = state; *at; ++at)
            command += wchar_t(static_cast<unsigned char>(*at));
    }
    STARTUPINFOW startup{};
    startup.cb = sizeof startup;
    PROCESS_INFORMATION process{};
    std::wstring mutable_command = command;
    if (!CreateProcessW(module, mutable_command.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &startup, &process))
        return 0;
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return 1;
}
