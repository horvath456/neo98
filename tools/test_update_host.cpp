// SPDX-License-Identifier: GPL-2.0-or-later
// A stand-in for the host in a stand-in package: what tools/host_update.h does
// at a start and in the main loop, without a machine. tools/test_update_app.py
// builds it, puts it where the host is in a package, and reads its output.
// TEST_ENGINES  the engines of saved states, "dos=dos-3-a,windows=windows-1"
// TEST_MACHINE  the folder of the normal machine
// TEST_LOOP     seconds of main loop; without it the program ends after the start
// TEST_GAME     this is a game machine
// TEST_DO       what the person chooses in the menu: "update" (at the first
//               turn), "update-ready" (when the title names a version),
//               "automatic-off" or "automatic-on"
// Questions are answered with NEO98_UPDATE_ANSWER.
#include "host_update.h"
#include <thread>

namespace HostMenu
{
void Notice(const char *title, const char *message) { printf("NOTICE %s: %s\n", title, message); }
void Ask(const char *, const char *, const std::vector<std::string> &, const std::function<void(int)> &) { printf("UNANSWERED\n"); }
void OpenPage(const char *address) { printf("PAGE %s\n", address); }
} // namespace HostMenu

static std::string Text(const char *name)
{
    const char *value = getenv(name);
    return value ? value : "";
}
// --make-state MACHINE GAME ID KIND ENGINE: a game machine with a saved state.
static int MakeState(char **argv)
{
    const std::string folder = HostGameMachine::Directory(argv[2]) + "/" + argv[3], kind = argv[5];
    HostSettings::Settings settings;
    settings.game_program = "C:\\GAME.EXE";
    settings.game_source = argv[2];
    HostSaveState::Info info;
    info.id = info.name = argv[4];
    info.time = 1700000000;
    info.kind = "manual";
    info.game = kind;
    info.program = settings.game_program;
    info.engine = argv[6];
    info.machine_size = kind == "off" ? 0 : 4;
    const std::string state = HostSaveState::StateFolder(folder, info.id);
    return HostSettings::MakeDirectories(state) && HostGameMachine::SaveSettings(folder, settings) &&
                   HostSaveState::WriteFile(HostSaveState::MachineFile(state), std::string("DATA")) &&
                   HostSaveState::WriteFile(state + "/zustand.ini", HostSaveState::Serialize(info))
               ? 0
               : 1;
}

int main(int argc, char **argv)
{
    setvbuf(stdout, nullptr, _IOLBF, 0);
    if (argc == 7 && !strcmp(argv[1], "--make-state"))
        return MakeState(argv);
    HostUpdate::Engines engines;
    const std::string list = Text("TEST_ENGINES");
    for (size_t at = 0; at < list.size();)
    {
        const size_t end = std::min(list.find(',', at), list.size()), equals = list.find('=', at);
        engines.emplace_back(list.substr(at, equals - at), list.substr(equals + 1, end - equals - 1));
        at = end + 1;
    }
    if (const int code = HostUpdate::Command(argc, argv, engines); code >= 0)
        return code;
    HostUpdate::AtStart(argc, argv, engines, Text("TEST_MACHINE"));
    printf("RUN %s", HostUpdate::Version().c_str());
    for (int i = 1; i < argc; ++i)
        printf(" [%s]", argv[i]);
    printf("\n");
    if (Text("TEST_LOOP").empty())
        return 0;
    HostUpdate::Watch updates;
    updates.Begin(engines, Text("TEST_MACHINE"), !Text("TEST_GAME").empty());
    const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(int(1000 * atof(Text("TEST_LOOP").c_str())));
    std::string title, choice = Text("TEST_DO");
    bool automatic = false;
    for (bool first = true; std::chrono::steady_clock::now() < end && !updates.Restart(); first = false)
    {
        updates.Turn();
        HostMenu::State menu;
        updates.Fill(menu);
        if (first || menu.update != title || menu.update_automatic != automatic)
            printf("MENU %s%s automatic=%d\n", menu.update.c_str(), menu.update_busy ? " (busy)" : "", menu.update_automatic);
        title = menu.update;
        automatic = menu.update_automatic;
        if (choice == "update" || (choice == "update-ready" && title.find("Neo98 ") != std::string::npos))
        {
            choice.clear();
            updates.Chosen();
        }
        else if (!choice.compare(0, 10, "automatic-"))
        {
            updates.SetAutomatic(choice == "automatic-on");
            choice.clear();
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    if (!updates.Restart())
        return 0;
    // As the hosts start over: this program again, with the same words.
    printf("RESTART\n");
    unsetenv("TEST_DO");
    setenv("TEST_LOOP", "0", 1);
    const std::string program = HostSettings::Executable();
    execv(program.c_str(), argv);
    return 1;
}
