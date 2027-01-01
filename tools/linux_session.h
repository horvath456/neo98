#ifdef NEO98_RUNTIME_CONTENT
#include "host_windows_data.h"
#include "host_windows_state_data.h"
#include "host_cjk_font.h"
#endif
// SPDX-License-Identifier: GPL-2.0-or-later
// Shared Linux launch, drive, registry, network, serial and printing providers.
#pragma once
#include "../src/x86_app.h"
#include "crash_report_files.h"
#include "host_volume.h"
#include "host_registry.h"
#include "host_keymap_machine.h"
#include "../src/win98_wininit.h"
#include "../src/profile_files.h"
#include "registry_file.h"
#include "clock_file.h"
#include "system_tree_host.h"
#include "host_comm.h"
#include "host_net.h"
#include "host_network/service.h"
#include "printer_port_host.h"
#include "host_refresh.h"
#include "host_single.h"
#ifdef NEO98_WITH_DOSBOX
#include "host_dos_vm.h"
#endif
#include <algorithm>
#include <chrono>
#include <csignal>
#include <memory>
#include <map>
#include <functional>
#include <string>
#include <sys/resource.h>
#include <vector>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

// What this host calls itself: in its title, its help and its crash reports.
#if defined(__x86_64__)
#define NEO98_LINUX_SHORT "Linux x64"
#define NEO98_LINUX_NAME "Linux x64, native x86 execution"
#define NEO98_LINUX_ENGINE "linux-x64-native"
#else
#define NEO98_LINUX_SHORT "Linux ARM64"
#define NEO98_LINUX_NAME "Linux ARM64, x86 code translated by FEX and Unicorn"
#define NEO98_LINUX_ENGINE "linux-arm64-fex"
#endif

namespace LinuxHost
{
struct Options
{
    std::string exe = "C:\\WINDOWS\\EXPLORER.EXE", command, font, screenshot, game_machine, load_state;
    std::string reports = "build/crash-reports", printer = "build/print-output";
    std::string open_host, program_action, net_listen = "127.0.0.1";
    // --directory PATH: the guest directory the program starts in, as on
    // macOS; without it a program starts in its own folder.
    std::string directory;
    // --state-save FILE and --state-load FILE, the test switches of a saved
    // machine (tools/host_state.h), as on macOS; only the graphical host
    // takes them.
    std::string state_save, state_load;
    // --native-module NAME: a module of the port in place of the file of the
    // drive (X86::Application::AddNativeModule), as on macOS.
    std::vector<std::string> native_modules;
    unsigned seconds = 0, scale = 1, desktop_width = 0, desktop_height = 0;
    // --soundfont FILE, tools/host_soundfont.h; empty for the built-in tones.
    std::string soundfont;
    std::string extra_soundfont; // --soundfont-extra FILE, for User Bank 1
    // --refresh-rate N|monitor, tools/host_refresh.h.
    unsigned refresh = HostRefresh::Usual;
    bool quiet = true, offline = false, fullscreen = false, help = false, wifi = false, microphone = true;
    bool seamless = false, seamless_taskbar = false, seamless_windows = true, seamless_icons = false, seamless_dock = true;
    bool pause_unfocused = false, wheel_focus = false;
    // --safe-mode: this start alone is the safe mode of Windows 98, without
    // the programs of the start and without a network, in 640 by 480.
    bool safe_mode = false;
};
inline bool Parse(int argc, char **argv, Options &out)
{
    // Retain the EXE FONT invocation used by tools/host_run.py.
    unsigned positional = 0;
    for (int i = 1; i < argc; ++i)
    {
        std::string option = argv[i];
        if (option.empty()) return false;
        auto next = [&]() -> const char * { return ++i < argc ? argv[i] : nullptr; };
        if (option == "--help" || option == "-h") out.help = true;
        else if (option == "--quiet") out.quiet = true;
        else if (option == "--verbose") out.quiet = false;
        else if (option == "--offline") out.offline = true;
        else if (option == "--online") out.offline = false;
        else if (option == "--safe-mode") out.safe_mode = true;
        else if (option == "--wifi") out.wifi = true;
        else if (option == "--no-wifi") out.wifi = false;
        else if (option == "--microphone") out.microphone = true;
        else if (option == "--no-microphone") out.microphone = false;
        else if (option == "--net-listen")
        {
            const char *value = next(); NetHost::U address;
            if (!value || !HostNet::PosixSockets::ParseListen(value, address)) return false;
            out.net_listen = value;
        }
        else if (option == "--fullscreen") out.fullscreen = true;
        else if (option == "--no-fullscreen") out.fullscreen = false;
        else if (option == "--seamless") out.seamless = true;
        else if (option == "--no-seamless") out.seamless = false;
        else if (option == "--seamless-taskbar") out.seamless_taskbar = true;
        else if (option == "--seamless-no-taskbar") out.seamless_taskbar = false;
        else if (option == "--seamless-layer") out.seamless_windows = false;
        else if (option == "--seamless-windows") out.seamless_windows = true;
        else if (option == "--seamless-icons") out.seamless_icons = true;
        else if (option == "--seamless-no-icons") out.seamless_icons = false;
        else if (option == "--seamless-no-dock") out.seamless_dock = false;
        else if (option == "--seamless-dock") out.seamless_dock = true;
        else if (option == "--pause-unfocused") out.pause_unfocused = true;
        else if (option == "--no-pause-unfocused") out.pause_unfocused = false;
        else if (option == "--wheel-focus") out.wheel_focus = true;
        else if (option == "--wheel-pointer") out.wheel_focus = false;
        else if (option == "--ram-drive" || option == "--no-registry-file" || option == "--setup-linux" || option == "--setup-qemu" || option == "--host-clock") {}
        else if (option == "--exe" || option == "--open-host" || option == "--activate-program" || option == "--quit-program" || option == "--command" || option == "--font" || option == "--time-limit" || option == "--game-machine" || option == "--load-state" ||
                 option == "--scale" || option == "--screenshot" || option == "--crash-report-dir" || option == "--printer-output" ||
                 option == "--state-save" || option == "--state-load" || option == "--native-module" || option == "--directory")
        {
            const char *value = next(); if (!value) return false;
            if (option == "--exe") out.exe = value;
            else if (option == "--open-host") out.open_host = value;
            else if (option == "--activate-program" || option == "--quit-program")
            { out.program_action = option == "--activate-program" ? "activate" : "quit"; out.open_host = value; }
            else if (option == "--game-machine") out.game_machine = value;
            else if (option == "--load-state") out.load_state = value;
            else if (option == "--command") out.command = value;
            else if (option == "--font") out.font = value;
            else if (option == "--screenshot") out.screenshot = value;
            else if (option == "--crash-report-dir") out.reports = value;
            else if (option == "--printer-output") out.printer = value;
            else if (option == "--state-save") out.state_save = value;
            else if (option == "--state-load") out.state_load = value;
            else if (option == "--native-module") out.native_modules.push_back(value);
            else if (option == "--directory") out.directory = value;
            else
            {
                char *end = nullptr; unsigned long number = strtoul(value, &end, 10);
                if (!*value || *end || number > 86400) return false;
                if (option == "--scale") { if (!number || number > 4) return false; out.scale = number; }
                else out.seconds = number;
            }
        }
        else if (option == "--soundfont")
        { const char *value = next(); if (!value) return false; out.soundfont = value; }
        else if (option == "--soundfont-extra")
        { const char *value = next(); if (!value) return false; out.extra_soundfont = value; }
        else if (option == "--refresh-rate")
        {
            const char *value = next();
            if (!value || !HostRefresh::Parse(value, out.refresh))
            { fprintf(stderr, "--refresh-rate %u to %u, or monitor\n", HostRefresh::Usual, HostRefresh::Highest); return false; }
        }
        else if (option == "--desktop")
        {
            const char *value = next(); if (!value) return false;
            unsigned width = 0, height = 0; char tail = 0;
            if (sscanf(value, "%ux%u%c", &width, &height, &tail) != 2 || width < 320 || height < 200 || width > 4096 || height > 4096) return false;
            out.desktop_width = width; out.desktop_height = height;
        }
        else if (option == "--system-tree") { if (i + 1 < argc && argv[i + 1][0] != '-') ++i; }
        else if (option == "--drive-c" || option == "--drive" || option == "--drive-readonly" || option == "--drive-below" || option == "--cdrom" || option == "--registry" || option == "--clock")
        { if (!next()) return false; }
        else if (option[0] != '-' || option == "-")
        {
            if (positional == 0) { if (option != "-") out.exe = option; }
            else if (positional == 1) out.font = option;
            else return false;
            ++positional;
        }
        else { fprintf(stderr, "Unknown option: %s\n", option.c_str()); return false; }
    }
    return true;
}
inline void Help(bool window)
{
#ifdef _WIN32
#if defined(_M_ARM64) || defined(__aarch64__)
    printf("Neo98 on Windows ARM64, FEX and Unicorn\n"
#else
    printf("Neo98 on Windows x64, Unicorn\n"
#endif
#else
    printf("Neo98 on " NEO98_LINUX_NAME "\n"
#endif
           "Usage: %s --exe 'C:\\WINDOWS\\NOTEPAD.EXE' [options]\n"
           "  --drive-c FOLDER       Drive C:; defaults to NEO98_WIN98_ROOT or build/win98-c\n"
           "  --game-machine FOLDER  Start a game machine\n"
           "  --load-state ID        Load a game-machine state (graphical host)\n"
           "  --setup-linux          Open Linux setup (graphical host)\n"
           "  --setup-qemu           Open Linux setup and install from an ISO in a QEMU machine\n"
           "  --drive D=FOLDER       Additional drives\n"
           "  --cdrom IMAGE         Mount an ISO, CUE, NRG or folder as CD-ROM\n"
           "  --command LINE        Guest command line\n"
           "  --directory PATH      Guest directory the program starts in\n"
           "  --time-limit SECONDS  Stop after this interval; otherwise wait for guest exit\n"
           "  --host-clock          Start at the host's date and time; forget what Windows set\n"
           "  --offline             Disconnect guest networking\n"
           "  --wifi                Expose host Wi-Fi in Windows\n"
           "  --no-microphone       Disable the Windows microphone\n"
           "  --soundfont FILE      SoundFont (SF2) that MIDI music plays with\n"
           "  --soundfont-extra FILE  SoundFont with extra sounds for a song (User Bank 1)\n"
           "  --net-listen ADDRESS   127.0.0.1, any or an IPv4 address for game servers\n"
           "  --desktop WIDTHxHEIGHT  Guest desktop size\n"
           "  --refresh-rate N      Refresh rate of Windows, 60 (the default) to 240, or monitor\n"
           "  --screenshot FILE    Save the screen as PNG\n"
           "  --verbose             Log API calls\n", window ? "neo98-host" : "neo98-cli");
    if (window) puts(
#ifdef _WIN32
                     "  --seamless             Show guest windows on the Windows desktop\n"
#else
                     "  --seamless             Show guest windows on the Linux desktop\n"
#endif
                     "  --no-seamless          Show the guest desktop in one window\n"
                     "  --game-machine FOLDER  Game machine with separate write layers\n"
                     "  --state-save FILE      Where the test step wstate=save writes the machine\n"
                     "  --state-load FILE      Start the machine from such a file\n"
                     "  Ctrl+Shift+M opens the machine menu; Ctrl+Shift+S toggles seamless view.\n"
                     "  F11 toggles full screen.");
}
inline bool verbose = false;
// --quiet leaves out the line of every API call, as on macOS; what the
// runtime has to say beyond those stays in the log.
inline void Log(const char *line)
{
    if (!verbose && !strncmp(line, "APP ", 4)) return;
    fprintf(stderr, "%s\n", line); fflush(stderr);
}
inline std::vector<unsigned char> ReadFile(const char *path)
{
    FILE *file = fopen(path, "rb"); if (!file) return {};
    fseek(file, 0, SEEK_END); long length = ftell(file); rewind(file);
    std::vector<unsigned char> bytes;
    if (length > 0 && static_cast<unsigned long long>(length) <= 0xffffffffu)
    { bytes.resize(length); if (fread(bytes.data(), 1, bytes.size(), file) != bytes.size()) bytes.clear(); }
    fclose(file); return bytes;
}
class Session
{
    int argc; char **argv;
    std::vector<unsigned char> exe, font;
    std::string locked_root;
  public:
    Options options;
    HostNet::PosixSockets network;
    HostNetwork::Service shares;
    HostComm::Ports serial;
    std::unique_ptr<PrinterPortHost::Directory> printer;
    std::unique_ptr<X86::Application> app;
    bool forwarded = false;
#ifdef NEO98_WITH_DOSBOX
    // The disc in each CD-ROM drive: the folder or the image file.
    std::map<char, std::string> discs;
    void RefreshDos(const std::map<char, std::string> *roots = nullptr)
    {
        std::vector<HostDosVm::Drive> dos;
        const auto mounted = HostVolume::Scan(argc, argv);
        const char *root = mounted.drive_c ? mounted.drive_c : HostVolume::DefaultDriveC();
        if (auto *layer = HostVolume::Layer('C'); layer && Volume::Mounted('C') == layer)
            dos.push_back({'C', layer->BelowRoot().c_str(), false, layer->Root().c_str(), layer->Foreign()});
        else if (SystemTree::Mounted()) dos.push_back({'C', SystemTreeHost::MountedRoot(), true, mounted.ram ? nullptr : root});
        else dos.push_back({'C', root, false, nullptr, HostVolume::DosNames('C')});
        auto add = [&](char letter, const char *path, bool readonly) {
            if (auto *layer = HostVolume::Layer(letter); layer && Volume::Mounted(letter) == layer)
                dos.push_back({letter, layer->BelowRoot().c_str(), false, layer->Root().c_str(), layer->Foreign()});
            else dos.push_back({letter, path, readonly, nullptr, HostVolume::DosNames(letter)});
        };
        if (roots)
        {
            for (const auto &entry : *roots)
                if (entry.first != 'C' && Volume::Mounted(entry.first) && Volume::Type(entry.first) != Volume::Cdrom)
                    add(entry.first, entry.second.c_str(), !Volume::Writable(entry.first));
        }
        else for (unsigned i = 0; i < mounted.count; ++i)
            if (!mounted.extra[i].cdrom)
                add(mounted.extra[i].letter, mounted.extra[i].directory, mounted.extra[i].readonly);
        for (const auto &disc : discs)
            if (Volume::Mounted(disc.first) && Volume::Type(disc.first) == Volume::Cdrom && HostVolume::DosCdrom(disc.second))
                dos.push_back({disc.first, disc.second.c_str(), false, nullptr, nullptr, true, HostVolume::DosTracks(disc.second)});
        HostDosVm::Install(Log, dos.data(), unsigned(dos.size()));
    }
#endif
    Session(int count, char **arguments, Options settings) : argc(count), argv(arguments), options(std::move(settings))
    {
        RaiseDescriptorLimit();
    }
    // Every bitmap of the session is a memory file of its own, which the
    // processes map (src/linux_shared_memory.h), and so holds a descriptor.
    // The usual limit of 1024 is soon full: after that no program starts and
    // no surface of DirectDraw is made. Nothing here uses select.
    static void RaiseDescriptorLimit()
    {
#ifndef _WIN32
        constexpr rlim_t wanted = 65536;
        struct rlimit limit;
        if (getrlimit(RLIMIT_NOFILE, &limit) || limit.rlim_cur >= wanted) return;
        limit.rlim_cur = std::min(limit.rlim_max, wanted);
        if (setrlimit(RLIMIT_NOFILE, &limit)) perror("NEO98 limit of open files");
#endif
    }
    ~Session()
    {
        Stop();
    }
    void Stop()
    {
        CdAudio::ResetAll();
        if (app)
        {
            X86::Application::TerminateChildren(0); app.reset();
            // What the drives still hold back goes to the disk while they are
            // there: the host leaves without their destructors (main).
            Files::System().Flush();
        }
#ifdef NEO98_WITH_DOSBOX
        HostDosVm::Uninstall();
#endif
        Volume::Clear();
        if (!locked_root.empty()) { HostSingle::Release(locked_root); locked_root.clear(); }
        PrinterPort::Install(nullptr); NetHost::Install(nullptr);
    }
    bool Start(bool allow_forward = false, std::function<bool()> before_mount = {}, std::function<int(X86::Application &, const unsigned short *)> before_start = {})
    {
        verbose = !options.quiet;
        auto tree = SystemTreeHost::Scan(argc, argv);
        const auto drives = HostVolume::Scan(argc, argv);
        // --system-tree without a folder is the Win98 folder of setup (or of
        // NEO98_WIN98_ROOT), as on macOS: a --drive-c beside it is the write
        // layer above that folder.
        bool tree_named = false;
        for (int i = 1; i < argc; ++i) tree_named |= !strcmp(argv[i], "--system-tree");
        const char *root = tree.root ? tree.root : tree_named ? SystemTreeHost::DefaultRoot()
                         : drives.drive_c ? drives.drive_c : HostVolume::DefaultDriveC();
        if (!drives.ram)
        {
            const char *drive = drives.drive_c ? drives.drive_c : root;
            long owner = 0;
            const auto lock = HostSingle::Acquire(drive, owner);
            if (lock != HostSingle::Result::Owner)
            {
                if (lock == HostSingle::Result::Running && allow_forward && options.command.empty())
                {
                    char executable[PATH_MAX] = {}, own[PATH_MAX] = {};
#ifdef _WIN32
                    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, DWORD(owner));
                    DWORD length = PATH_MAX;
                    const ssize_t count = process && QueryFullProcessImageNameA(process, 0, executable, &length)
                                              ? ssize_t(length) : -1;
                    if (process)
                        CloseHandle(process);
#else
                    char process[64];
                    snprintf(process, sizeof process, "/proc/%ld/exe", owner);
                    const ssize_t count = readlink(process, executable, sizeof executable - 1);
                    // A package update can replace the executable while its
                    // machine is running. procfs then appends " (deleted)" to
                    // the old image's path; it is still our handoff peer.
#endif
                    const bool resolved = count > 0 && realpath(argv[0], own);
                    if (resolved && strcmp(executable, own))
                    {
                        constexpr const char deleted[] = " (deleted)";
                        const size_t length = strlen(executable), suffix = sizeof deleted - 1;
                        if (length >= suffix && !strcmp(executable + length - suffix, deleted))
                            executable[length - suffix] = 0;
                    }
#ifdef _WIN32
                    const bool same_image = resolved && !_stricmp(executable, own);
#else
                    const bool same_image = resolved && !strcmp(executable, own);
#endif
                    if (same_image &&
                        HostSingle::Hand(drive, !options.open_host.empty() ? options.open_host :
                            !options.game_machine.empty() || !strcasecmp(options.exe.c_str(), "C:\\WINDOWS\\EXPLORER.EXE") ? "" : options.exe,
                            options.program_action.empty() ? "open" : options.program_action.c_str()))
                    { forwarded = true; return false; }
                }
                if (lock == HostSingle::Result::Running) fprintf(stderr, "Drive C: is already in use by process %ld.\n", owner);
                else fprintf(stderr, "Could not lock drive C: %s\n", drive);
                return false;
            }
            locked_root = drive;
        }
        if (before_mount && !before_mount()) return false;
        if (!SystemTreeHost::Mount(root) || !HostVolume::Mount(drives, root))
        { fprintf(stderr, "Could not open drive C: %s\n", root); return false; }
#ifdef NEO98_RUNTIME_CONTENT
        {
            Files::Session files(Files::System()); std::string error;
            if (!HostWindowsData::Load([&](const char *path, HostWindowsData::Bytes &bytes) {
                return HostRegistry::ReadGuestFile(files, path, bytes);
            }, error)) { fprintf(stderr, "Neo98: %s\n", error.c_str()); return false; }
        }
        // A saved machine names the imported tables instead of carrying
        // them, as on macOS (MachineState::ImportedRegion).
        HostWindowsData::RegisterStateData();
#endif
        RegistryFile::Attach(argc, argv, drives.drive_c ? drives.drive_c : root);
        // The date and time set in an earlier run, beside the journal.
        ClockFile::Attach(argc, argv, drives.ram ? nullptr : drives.drive_c ? drives.drive_c : root);
        if (!HostRegistry::Start(stderr)) return false;
        // What the macOS host does at the start of the machine: the end of an
        // imported setup, WININIT.EXE before the first Windows process, the
        // DirectX version of the installed files, and SYSTEM.INI and the
        // OEM files naming the port.
        FILE *status_stream = allow_forward ? stdout : stderr;
        if (HostRegistry::FinishImportedSetup(Registry::System(), drives.ram ? nullptr : drives.drive_c ? drives.drive_c : root))
            fprintf(status_stream, "NEO98 HOST imported Windows setup completed\n");
        HostRegistry::NoteCodePages(Registry::System(), drives.ram ? nullptr : drives.drive_c ? drives.drive_c : root);
#ifdef NEO98_RUNTIME_CONTENT
        {
            unsigned node = 0, acp = 0;
            bool created = false;
            const Registry::Value *value = nullptr;
            auto &store = Registry::System();
            if (!store.Open(store.roots[2], "SYSTEM\\CurrentControlSet\\Control\\Nls\\CodePage", false, node, created) &&
                !store.Query(node, "ACP", value) && value && value->type == 1 && value->size)
                for (unsigned i = 0; i < value->size && value->data[i]; ++i)
                    if (value->data[i] >= '0' && value->data[i] <= '9') acp = acp * 10 + (value->data[i] - '0');
            if (acp == 950 || acp == 936)
            {
                Files::Session files(Files::System());
                HostCjkFont::LoadFromDrive([&](const char *path, HostCjkFont::Bytes &bytes) {
                    return HostRegistry::ReadGuestFile(files, path, bytes);
                }, acp, status_stream);
                if (Win98CjkFont::page.Multibyte())
                    HostWindowsData::ReloadLocalizedMenus([&](const char *path, HostWindowsData::Bytes &bytes) {
                        return HostRegistry::ReadGuestFile(files, path, bytes);
                    });
            }
        }
#endif
        Win98Wininit::Run(Files::System(), Log);
        if (HostRegistry::SyncDirectXVersion())
            fprintf(status_stream, "NEO98 HOST DirectX version repaired from installed 9.0c runtime files\n");
        if (ProfileFiles::System().SyncHardware())
            fprintf(status_stream, "NEO98 HOST SYSTEM.INI names the display adapter of the port\n");
        if (ProfileFiles::System().SyncOemInfo())
            fprintf(status_stream, "NEO98 HOST OEMINFO.INI names NEO98 and its GitHub repository\n");
        if (ProfileFiles::System().SyncOemLogo())
            fprintf(status_stream, "NEO98 HOST OEMLOGO.BMP shows the NEO98 icon\n");
        fflush(status_stream);
#ifdef NEO98_WITH_DOSBOX
        for (unsigned i = 0; i < drives.count; ++i)
            if (drives.extra[i].cdrom && drives.extra[i].directory) discs[drives.extra[i].letter] = drives.extra[i].directory;
        RefreshDos();
#endif
        if (!network.ConfigureListen(options.net_listen))
        { fprintf(stderr, "Invalid guest-network listen address.\n"); return false; }
        network.SetOnline(!options.offline);
        // The safe mode starts without the drivers of the network.
        NetHost::Install(options.safe_mode ? nullptr : &network);
        if (options.safe_mode) User::SetSafeMode();
        else shares.Install([this] { return network.Online(); });
        serial.Install();
        printer = std::make_unique<PrinterPortHost::Directory>(options.printer); PrinterPort::Install(printer.get());
        // With its milliseconds: a clock set in Windows is kept as its
        // distance to this one (tools/clock_file.h), and whole seconds here
        // would move it by up to a second at every start.
        struct timespec exact{}; clock_gettime(CLOCK_REALTIME, &exact);
        const time_t now = exact.tv_sec; struct tm clock; localtime_r(&now, &clock);
        unsigned short fields[] = {static_cast<unsigned short>(1900 + clock.tm_year), static_cast<unsigned short>(clock.tm_mon + 1),
            static_cast<unsigned short>(clock.tm_wday), static_cast<unsigned short>(clock.tm_mday), static_cast<unsigned short>(clock.tm_hour),
            static_cast<unsigned short>(clock.tm_min), static_cast<unsigned short>(clock.tm_sec > 59 ? 59 : clock.tm_sec),
            static_cast<unsigned short>(exact.tv_nsec / 1000000)};
        X86::Application::StartGuestClock(fields);
        if (options.desktop_width) X86::Application::SetHostDisplay(options.desktop_width, options.desktop_height, false);
        app = std::make_unique<X86::Application>(Log);
        X86::Application::ReturnZeroPages(*app);
        if (const char *from = getenv("NEO98_TRACE_CALLS_FROM")) { app->trace_calls = true; app->trace_from = (unsigned)strtoul(from, nullptr, 10); }
        // The layout of the keyboard is the machine's before it runs: once
        // the processor exists, ConfigureKeyboardLayout refuses (as the Mac
        // host calls it right after making the application).
        // The map follows the keyboard of the host (tools/host_keymap_machine.h).
        // The standard output of the command-line host is the program's alone.
        HostKeymap::Machine(status_stream);
        app->ConfigureKeyboardLayout(HostKeymap::Installed().c_str());
        for (const auto &name : options.native_modules)
            if (!app->AddNativeModule(name.c_str())) { fprintf(stderr, "Cannot override %s\n", name.c_str()); return false; }
        if (before_start) { const int result = before_start(*app, fields); if (result) return result > 0; }
        if (SystemTreeHost::GuestPath(options.exe.c_str()))
        { if (!SystemTreeHost::ReadGuest(options.exe.c_str(), exe)) { fprintf(stderr,"Could not read program: %s\n",options.exe.c_str()); return false; } }
        else exe = ReadFile(options.exe.c_str());
        if (options.font.empty())
        { if (!HostSystemFont::Load("C:\\WINDOWS\\FONTS\\VGAFIX.FON", font)) return false; }
        else if (HostSystemFont::GuestPath(options.font.c_str()))
        { if (!HostSystemFont::Load(options.font.c_str(), font)) return false; }
        else font = ReadFile(options.font.c_str());
        if (exe.empty() || font.empty()) { fprintf(stderr, "Program or system font is missing.\n"); return false; }
        // A program path with a space is its own quoted command line, as on
        // macOS: an MFC program reads the rest of an unquoted one as a file.
        std::string command = options.command;
        if (command.empty() && options.exe.find(' ') != std::string::npos) command = "\"" + options.exe + "\"";
        const bool started = app->Start(exe.data(), exe.size(), font.data(), font.size(), options.exe.c_str(),
                                      command.empty() ? nullptr : command.c_str());
        if (!started) fprintf(stderr, "Guest startup failed: %s\n", app->Error());
        else
        {
            // The shell of SYSTEM.INI started without a command line is the
            // start of Windows; its logon comes first.
            if (options.command.empty() && !X86::Application::DosModeBoot()) app->LogonAtStart();
            if (!options.directory.empty() && app->files.SetDirectory(options.directory.c_str()))
                fprintf(stderr, "Could not open guest working directory: %s\n", options.directory.c_str());
        }
        return started;
    }
    bool Finished() const
    {
        return (app->Status() == X86::Application::Exited || app->Status() == X86::Application::Failed) && !X86::Application::LiveChildren();
    }
    int Result() const
    {
        if (app->Status() == X86::Application::Failed || X86::Application::FailedChildren()) return 1;
        return app->ExitCode() & 255;
    }
    void Describe() const
    {
        fprintf(stderr, "NEO98 %s state=%u calls=%u callbacks=%u windows=%u children=%u error=%s\n",
#ifdef _WIN32
                "Windows",
#else
                "Linux",
#endif
                app->Status(), app->ApiCalls(), app->Callbacks(), User::LiveWindows(), X86::Application::LiveChildren(), app->Error());
        for (unsigned i = 0; const char *failure = X86::Application::FailedChild(i); ++i)
            fprintf(stderr, "NEO98 %s child failed: %s\n",
#ifdef _WIN32
                    "Windows",
#else
                    "Linux",
#endif
                    failure);
    }
    // A successful exec keeps the descriptor. The next process reclaims it.
    void PrepareRestart()
    {
#ifdef _WIN32
        // A new process cannot take the kept descriptor of the old one.
        // Release the folder before the replacement host starts.
        if (!locked_root.empty()) { HostSingle::Release(locked_root); locked_root.clear(); }
#else
        HostSingle::KeepAcrossExec(); locked_root.clear();
#endif
    }
    bool Screenshot(const std::string &path)
    {
        if (app) app->SyncSurfaces();
        User::Render(); int width, height; User::PixelsSize(width, height);
        const auto *pixels = app ? reinterpret_cast<const unsigned char *>(app->ConsolePixels()) : nullptr;
        if (pixels) { width = 800; height = 600; } else pixels = User::Pixels();
        FILE *file = fopen(path.c_str(), "wb"); if (!file) return false;
        // A .ppm path gets binary PPM (P6), as the macOS host writes it;
        // every other path a PNG.
        if (path.size() > 4 && path.compare(path.size() - 4, 4, ".ppm") == 0)
        {
            fprintf(file, "P6\n%d %d\n255\n", width, height);
            for (size_t i = 0; i < size_t(width) * size_t(height); ++i)
            {
                const unsigned char rgb[] = {pixels[i * 4 + 2], pixels[i * 4 + 1], pixels[i * 4]};
                fwrite(rgb, 1, 3, file);
            }
            return fclose(file) == 0;
        }
        CrashFiles::FileSink sink(file);
        bool okay = CrashReport::WritePng(sink, pixels, width, height);
        fclose(file); return okay;
    }
    void Report(const char *reason) { Report(reason, *app); }
    // The report of one process: the root, or a child the fault box ended.
    void Report(const char *reason, X86::Application &process)
    {
        auto report = std::make_unique<CrashReport::Report>();
        CrashFiles::Describe(*report, reason,
#ifdef _WIN32
#if defined(_M_ARM64) || defined(__aarch64__)
                             "windows-arm64",
#else
                             "windows-x64",
#endif
#else
                             NEO98_LINUX_ENGINE,
#endif
                             argc, argv);
        process.CollectCrashReport(*report); int width, height; User::PixelsSize(width, height); char path[1024];
        CrashFiles::Write(*report, options.reports.c_str(), User::Pixels(), width, height, path, sizeof path);
    }
};
}
