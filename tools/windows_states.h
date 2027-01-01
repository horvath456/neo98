// SPDX-License-Identifier: GPL-2.0-or-later
// Game-machine start and saved states for the Windows ARM64 host.
#pragma once
#include "host_game_machine.h"
#include "host_machine_state.h"
#include "host_savestate.h"
#include "host_volume.h"
#include "host_windows_state.h"
#include "linux_session.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace WindowsHost
{
inline std::vector<std::string> kept_arguments;
inline std::vector<char *> kept_pointers;
inline std::string game_folder;

inline std::string RealPath(const std::string &path)
{
    char real[PATH_MAX];
    return !path.empty() && realpath(path.c_str(), real) ? std::string(real) : path;
}

inline std::string MachineFolder(int argc, char **argv)
{
    for (int i = 1; i + 1 < argc; ++i)
        if (!strcmp(argv[i], "--machine") || !strcmp(argv[i], "--drive-c"))
            return RealPath(argv[i + 1]);
    return RealPath(HostVolume::DefaultDriveC());
}

// Commands that do not start a machine. -1 when the command line asks for none.
inline int Command(int argc, char **argv)
{
    const char *create = nullptr, *name = "";
    std::string machine = MachineFolder(argc, argv);
    for (int i = 1; i < argc; ++i)
    {
        const bool value = i + 1 < argc;
        if (!strcmp(argv[i], "--game-machine-create") && value) create = argv[++i];
        else if (!strcmp(argv[i], "--game-machine-name") && value) name = argv[++i];
        else if (!strcmp(argv[i], "--machine") && value) machine = RealPath(argv[++i]);
    }
    if (!create)
        return -1;
    if (!HostSettings::Ready(machine))
    {
        printf("NEO98 GAME MACHINE: no Windows 98 installation in machine folder %s\n", machine.c_str());
        return 15;
    }
    HostSettings::Settings source;
    HostSettings::Load(source);
    HostGameMachine::Request request;
    request.machine = machine;
    request.name = name;
    request.source = source;
    request.program = create;
    if (request.program.size() < 4 || request.program[1] != ':' || request.program[2] != '\\')
    {
        printf("NEO98 GAME MACHINE create failed: the program needs a guest path, such as C:\\WINDOWS\\NOTEPAD.EXE.\n");
        return 15;
    }
    request.program_file = HostGameMachine::HostFile(HostSettings::DriveC(machine), request.program.substr(3));
    HostGameMachine::Result result;
    if (!HostGameMachine::Create(request, HostSettings::Executable(), result))
    {
        printf("NEO98 GAME MACHINE create failed: %s\n", result.error.c_str());
        return 15;
    }
    printf("NEO98 GAME MACHINE created name=%s folder=%s\n", result.name.c_str(), result.folder.c_str());
    return 0;
}

// Turn --game-machine into the layer mounts the session already understands.
inline bool Apply(int &argc, char **&argv)
{
    const char *wanted = nullptr;
    for (int i = 1; i + 1 < argc; ++i)
        if (!strcmp(argv[i], "--game-machine"))
            wanted = argv[i + 1];
    if (!wanted)
        return true;
    const std::string machine = MachineFolder(argc, argv);
    game_folder = HostGameMachine::Resolve(wanted, machine);
    if (game_folder.empty())
    {
        fprintf(stderr, "Game machine not found: %s\n", wanted);
        return false;
    }
    HostSettings::Settings settings;
    if (!HostGameMachine::LoadSettings(game_folder, settings) || !HostSettings::Ready(settings.game_source))
    {
        fprintf(stderr, "The Windows 98 installation for this game machine is missing.\n");
        return false;
    }
    HostSettings::FileOverride() = HostGameMachine::SettingsFile(game_folder);
    for (int i = 0; i < argc; ++i)
        kept_arguments.emplace_back(argv[i]);
    kept_arguments.insert(kept_arguments.end(),
                          {"--system-tree", HostSettings::DriveC(settings.game_source), "--drive-c",
                           HostGameMachine::Layer(game_folder), "--exe", settings.game_program});
    if (!settings.game_arguments.empty())
        kept_arguments.insert(kept_arguments.end(), {"--command", "\"" + settings.game_program + "\" " + settings.game_arguments});
    for (auto &argument : kept_arguments)
        kept_pointers.push_back(argument.data());
    argc = int(kept_pointers.size());
    kept_pointers.push_back(nullptr);
    argv = kept_pointers.data();
    return true;
}

class States
{
    std::string folder, restart_id;
    std::vector<unsigned char> pending;
    HostSaveState::Entry loaded;
    bool saving = false, loading = false, rebuilt = false;
    X86::Application *app = nullptr;

    HostSaveState::Context Context() const
    {
        HostSaveState::Context context;
#if defined(_M_ARM64) || defined(__aarch64__)
        HostSaveState::ContextOf(folder, "windows-arm64", context);
#else
        HostSaveState::ContextOf(folder, "windows-x64", context);
#endif
        context.engines = HostMachineState::Engines();
        if (app)
        {
            context.game = "windows";
            std::string reason;
            HostMachineState::Windows()->Ready(reason, &context.machine);
        }
        return context;
    }

    bool Write(const std::vector<unsigned char> *bytes, std::string &id, std::string &error)
    {
        if (app)
        {
            Files::System().Flush();
            Registry::Flush();
        }
        HostSaveState::Request request;
        request.kind = "quick";
        request.name = "Quick save";
#if defined(_M_ARM64) || defined(__aarch64__)
        request.revision = "windows-arm64";
#else
        request.revision = "windows-x64";
#endif
        request.game = bytes ? "windows" : "off";
        request.engine = bytes ? HostMachineState::Windows()->Engine() : "";
        request.machine = bytes;
        if (bytes)
            request.machine_info.emplace_back("format", std::to_string(MachineState::FormatVersion));
        int width = 0, height = 0;
        User::PixelsSize(width, height);
        std::vector<unsigned> picture;
        if (bytes && width > 0 && height > 0 && User::Pixels())
        {
            const auto *pixels = reinterpret_cast<const unsigned *>(User::Pixels());
            picture.assign(pixels, pixels + size_t(width) * height);
            request.picture = picture.data();
            request.picture_width = unsigned(width);
            request.picture_height = unsigned(height);
        }
        const bool okay = HostSaveState::Save(folder, request, id, error);
        printf("NEO98 HOST state %s id=%s kind=quick game=%s machine=%zu bytes\n", okay ? "saved" : "save failed",
               id.empty() ? "-" : id.c_str(), request.game.c_str(), bytes ? bytes->size() : size_t(0));
        if (!okay)
            printf("NEO98 HOST state save failed: %s\n", error.c_str());
        fflush(stdout);
        return okay;
    }

  public:
    explicit States(std::string game) : folder(std::move(game)) {}
    const std::string &Restart() const { return restart_id; }
    bool Active() const { return !folder.empty(); }

    bool Prepare(const std::string &id)
    {
        if (folder.empty())
            return id.empty();
        HostSaveState::Recover(folder);
        if (id.empty())
            return true;
        std::string error;
        for (const auto &state : HostSaveState::List(Context()))
            if (state.id == id)
                loaded = state;
        if (loaded.id.empty())
            error = "This state is missing.";
        else if (!loaded.usable)
            error = loaded.reason;
        if (!error.empty())
        {
            printf("NEO98 HOST state load id=%s refused: %s\n", id.c_str(), error.c_str());
            fflush(stdout);
            return false;
        }
        if (loaded.game != "off")
        {
            std::string bytes;
            if (!HostSaveState::ReadFile(HostSaveState::MachineFile(loaded.folder), bytes))
                return false;
            pending.assign(bytes.begin(), bytes.end());
        }
        std::string made;
        if (!Write(nullptr, made, error) || !HostSaveState::Restore(folder, id, error))
        {
            fprintf(stderr, "State not loaded: %s\n", error.c_str());
            return false;
        }
        printf("NEO98 HOST state load id=%s game=%s machine=%zu bytes\n", id.c_str(), loaded.game.c_str(), pending.size());
        fflush(stdout);
        return true;
    }

    int BeforeStart(X86::Application &process, const unsigned short *clock)
    {
        app = &process;
        HostWindowsState::first = &process;
        HostWindowsState::pause = [](bool value, const char *) { X86::Application::PauseMachine(value); };
        HostWindowsState::paused = []() { return X86::Application::MachinePaused(); };
        if (pending.empty())
            return 0;
        bool failed = false;
        std::string error;
        HostWindowsState::Load(std::move(pending));
        pending.clear();
        if (!HostWindowsState::LoadNow(process, clock, failed, error) || failed)
        {
            fprintf(stderr, "NEO98 HOST state load failed: %s\n", error.c_str());
            return -1;
        }
        rebuilt = true;
        return 1;
    }

    bool Rebuilt() const { return rebuilt; }

    void Attach(X86::Application &process)
    {
        app = &process;
        HostWindowsState::first = &process;
        HostWindowsState::pause = [](bool value, const char *) { X86::Application::PauseMachine(value); };
        HostWindowsState::paused = []() { return X86::Application::MachinePaused(); };
        if (rebuilt)
        {
            HostWindowsState::Release();
            X86::Application::PauseMachine(false);
            printf("NEO98 HOST state loaded id=%s name=\"%s\"\n", loaded.id.c_str(), loaded.name.c_str());
            fflush(stdout);
        }
    }

    void Save()
    {
        if (folder.empty() || !app || saving || loading)
            return;
        std::string reason;
        if (!HostMachineState::Windows()->Ready(reason, nullptr))
        {
            printf("NEO98 HOST state refused: %s\n", reason.c_str());
            fflush(stdout);
            return;
        }
        saving = true;
        HostMachineState::Windows()->Save();
    }

    void LoadLast()
    {
        if (folder.empty() || saving)
            return;
        std::string newest;
        long long when = -1;
        for (const auto &state : HostSaveState::List(Context()))
            if (state.usable && state.time >= when)
            {
                newest = state.id;
                when = state.time;
            }
        if (newest.empty())
        {
            printf("NEO98 HOST state load refused: no state\n");
            fflush(stdout);
            return;
        }
        restart_id = newest;
    }

    void Poll()
    {
        if (!saving)
            return;
        std::vector<unsigned char> bytes;
        std::string error;
        const int answer = HostMachineState::Windows()->Poll(&bytes, error);
        if (!answer)
            return;
        std::string id;
        if (answer > 0)
            Write(&bytes, id, error);
        else
            printf("NEO98 HOST state save failed: %s\n", error.c_str());
        fflush(stdout);
        HostMachineState::Windows()->Release();
        saving = false;
        X86::Application::PauseMachine(false);
    }
};
}
