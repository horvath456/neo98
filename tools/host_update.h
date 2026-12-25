// SPDX-License-Identifier: GPL-2.0-or-later
// Neo98 keeps itself up to date; docs/UPDATES.md.
// tools/update_app.py does the work in a process of its own: it asks GitHub,
// downloads and verifies the new package and exchanges it for this one. Here
// is what the host decides, the same on the Mac and on Linux:
// AtStart  The first thing of a start. A prepared update is put in place
//          before Windows boots, and this start goes on in the new version.
//          Every host holds a shared lock (flock) on its own package while it
//          runs; only a start that gets it alone exchanges the package, so no
//          game machine loses its files under it.
// Watch    In the main loop: runs the helper once the machine is up and a few
//          times a day after that, and serves the menu items.
// An update is put in place without a question. The exception is one that
// takes saved states of game machines away, because they hold the memory of a
// DOS or Windows machine that is laid out otherwise in the new version. Then
// the person is asked, at the start of the normal machine and never while
// something runs. The same place tells of an update this copy cannot install.
// Nothing here is active in a build from a checkout: only the packages of the
// release workflow carry the release.json this looks for.
// updates.ini in the settings folder holds what the person chose:
// automatic = 1       look for updates and install them
// accept = 0.2.40     install this version, whatever it takes away
// skip = 0.2.40       do not offer this version
// asked = 1766000000  when the last question was answered with "Later"
// For tests: NEO98_UPDATE_FEED names another server, NEO98_UPDATE_DELAY the
// seconds until the first look, and NEO98_UPDATE_ANSWER answers a question
// with the number of a button.
#pragma once
#include "host_menu.h"
#include "host_savestate.h"
#include "host_single.h"
#include <chrono>
#include <csignal>
#include <ctime>
#include <functional>
#include <map>
#include <spawn.h>
#include <string>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <utility>
#include <vector>

namespace HostUpdate
{
using Engines = std::vector<std::pair<std::string, std::string>>;
using Values = std::map<std::string, std::string>;

// --- The package that runs ----------------------------------------------------
// The folder with release.json, the toolkit's Python and the helper.
inline std::string Prefix() { return HostSettings::Parent(HostSettings::Parent(HostSettings::Executable())); }
inline std::string ReleaseFile()
{
#ifdef __APPLE__
    const std::string contents = HostSettings::BundleContents();
    return contents.empty() ? std::string() : contents + "/Resources/release.json";
#else
    return Prefix() + "/share/neo98/release.json";
#endif
}
inline std::string Python()
{
#ifdef __APPLE__
    return HostSettings::BundleContents() + "/Resources/toolkit/python/bin/python3";
#else
    return Prefix() + "/lib/neo98/toolkit/python/bin/python3";
#endif
}
inline std::string Script() { return HostSettings::Parent(ReleaseFile()) + "/setup/tools/update_app.py"; }
// What a new version takes the place of: Neo98.app, the AppImage file, or the
// folder of the Linux archive, which the helper leaves alone.
inline std::string Package()
{
#ifdef __APPLE__
    return HostSettings::Parent(HostSettings::BundleContents());
#else
    // Of the AppImage this program was started from, and of no other: a
    // terminal that is an AppImage hands its own variables on.
    const std::string folder = HostSettings::Parent(Prefix());
    const char *image = getenv("APPIMAGE"), *mount = getenv("APPDIR");
    char real[PATH_MAX];
    if (image && *image && mount && realpath(mount, real) && folder == real && realpath(image, real))
        return real;
    return folder;
#endif
}
// The version in release.json, empty for a build that is no release.
inline const std::string &Version()
{
    static const std::string version = [] {
        std::string text;
        if (ReleaseFile().empty() || !HostSaveState::ReadFile(ReleaseFile(), text))
            return std::string();
        auto at = text.find("\"version\"");
        for (int quotes = 0; quotes < 1 && at != std::string::npos; ++quotes)
            at = text.find('"', text.find(':', at));
        if (at == std::string::npos)
            return std::string();
        const auto end = text.find('"', at + 1);
        return end == std::string::npos ? std::string() : text.substr(at + 1, end - at - 1);
    }();
    return version;
}
inline bool Supported()
{
    static const bool supported = !Version().empty() && !access(Python().c_str(), X_OK) && !access(Script().c_str(), R_OK);
    return supported;
}

// --- What is known and what was chosen ------------------------------------------
inline std::string Work()
{
#ifndef __APPLE__
    const char *other = getenv("NEO98_SETTINGS_DIR");
    if (!other || !*other)
    {
        const char *cache = getenv("XDG_CACHE_HOME");
        return (cache && *cache ? std::string(cache) : HostSettings::Home() + "/.cache") + "/neo98/Updates";
    }
#endif
    return HostSettings::Directory() + "/Updates";
}
inline std::string ChoicesFile() { return HostSettings::Directory() + "/updates.ini"; }
inline Values Read(const std::string &path)
{
    Values values;
    std::string text;
    if (!HostSaveState::ReadFile(path, text))
        return values;
    for (size_t at = 0; at < text.size();)
    {
        auto end = text.find('\n', at);
        if (end == std::string::npos)
            end = text.size();
        const std::string line = text.substr(at, end - at);
        at = end + 1;
        const auto equals = line.find('=');
        if (equals != std::string::npos && line[0] != '#')
            values[HostSettings::Trim(line.substr(0, equals))] = HostSettings::Trim(line.substr(equals + 1));
    }
    return values;
}
inline std::string Value(const Values &values, const std::string &name)
{
    const auto found = values.find(name);
    return found == values.end() ? std::string() : found->second;
}
struct Choices
{
    bool automatic = true;
    std::string accept, skip;
    long long asked = 0;
};
inline Choices LoadChoices()
{
    const Values values = Read(ChoicesFile());
    Choices choices;
    choices.automatic = Value(values, "automatic") != "0";
    choices.accept = Value(values, "accept");
    choices.skip = Value(values, "skip");
    choices.asked = atoll(Value(values, "asked").c_str());
    return choices;
}
inline bool SaveChoices(const Choices &choices)
{
    if (!HostSettings::MakeDirectories(HostSettings::Directory()))
        return false;
    std::string text = "# Neo98 updates\nautomatic = " + std::string(choices.automatic ? "1" : "0") + "\n";
    if (!choices.accept.empty()) text += "accept = " + choices.accept + "\n";
    if (!choices.skip.empty()) text += "skip = " + choices.skip + "\n";
    if (choices.asked) text += "asked = " + std::to_string(choices.asked) + "\n";
    const std::string temporary = ChoicesFile() + ".new";
    return HostSaveState::WriteFile(temporary, text) && !rename(temporary.c_str(), ChoicesFile().c_str());
}
// 0.2.10 is newer than 0.2.9.
inline bool Newer(const std::string &version, const std::string &than)
{
    const char *a = version.c_str(), *b = than.c_str();
    while (*a || *b)
    {
        char *a_end = nullptr, *b_end = nullptr;
        const long x = strtol(a, &a_end, 10), y = strtol(b, &b_end, 10);
        if (x != y) return x > y;
        if (a_end == a && b_end == b) return false;
        a = *a_end == '.' ? a_end + 1 : a_end;
        b = *b_end == '.' ? b_end + 1 : b_end;
    }
    return false;
}
// What the helper wrote, without what a newer Neo98 has overtaken.
struct Status
{
    bool ready = false, available = false;
    std::string version, page, reason, error, previous;
    Values engines; // of the new version, by the kind of state
};
inline Status LoadStatus()
{
    const Values values = Read(Work() + "/status");
    Status status;
    status.error = Value(values, "error");
    status.previous = Value(values, "previous");
    status.version = Value(values, "version");
    if (status.version.empty() || !Newer(status.version, Version()))
        return status;
    status.ready = Value(values, "state") == "ready";
    status.available = Value(values, "state") == "available";
    status.page = Value(values, "page");
    status.reason = Value(values, "reason");
    for (const auto &[name, value] : values)
        if (!name.compare(0, 7, "states."))
            status.engines[name.substr(7)] = value;
    return status;
}
// The saved states that load now and would not in the new version, by the same
// rules a load goes by (HostSaveState::Check).
inline unsigned Affected(const Status &status, const Engines &engines, const std::string &machine)
{
    bool same = true;
    for (const auto &[kind, engine] : engines)
        same = same && Value(status.engines, kind) == engine;
    unsigned count = 0;
    if (same || machine.empty())
        return count;
    for (const auto &game : HostGameMachine::List(machine))
    {
        HostSaveState::Context now;
        if (!HostSaveState::ContextOf(game.folder, std::string(), now))
            continue;
        HostSaveState::Context then = now;
        now.engines = engines;
        then.engines.assign(status.engines.begin(), status.engines.end());
        for (auto &state : HostSaveState::List(now))
        {
            if (!state.usable)
                continue;
            HostSaveState::Check(state, then);
            count += !state.usable;
        }
    }
    return count;
}
inline bool Approved(const Status &status, const Choices &choices, unsigned affected)
{
    return status.ready && (choices.accept == status.version ||
                            (choices.automatic && !affected && choices.skip != status.version));
}

// --- The helper -----------------------------------------------------------------
// Its lines go where those of this host go. 0 when it could not start.
inline pid_t Spawn(const char *command, const std::vector<std::string> &options = {})
{
    std::vector<std::string> line = {Python(), "-I", "-B", Script(), command, "--app", Package(),
                                     "--release", ReleaseFile(), "--work", Work()};
    if (const char *feed = getenv("NEO98_UPDATE_FEED"); feed && *feed)
        line.insert(line.end(), {"--feed", feed});
    line.insert(line.end(), options.begin(), options.end());
    std::vector<char *> arguments;
    for (auto &word : line)
        arguments.push_back(word.data());
    arguments.push_back(nullptr);
    fflush(stdout);
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_addopen(&actions, 0, "/dev/null", O_RDONLY, 0);
    posix_spawnattr_t attributes;
    posix_spawnattr_init(&attributes);
    sigset_t none;
    sigemptyset(&none);
    posix_spawnattr_setsigmask(&attributes, &none);
    short flags = POSIX_SPAWN_SETSIGMASK;
#ifdef __APPLE__
    // Nothing of the host's files but its output.
    flags |= POSIX_SPAWN_CLOEXEC_DEFAULT;
    posix_spawn_file_actions_addinherit_np(&actions, 1);
    posix_spawn_file_actions_addinherit_np(&actions, 2);
#endif
    posix_spawnattr_setflags(&attributes, flags);
    pid_t child = 0;
    if (posix_spawn(&child, arguments[0], &actions, &attributes, arguments.data(), environ))
        child = 0;
    posix_spawn_file_actions_destroy(&actions);
    posix_spawnattr_destroy(&attributes);
    return child;
}
inline int Wait(pid_t child)
{
    int status = 0;
    while (child > 0 && waitpid(child, &status, 0) < 0)
        if (errno != EINTR)
            return -1;
    return child > 0 && WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

// --- The lock on the package ------------------------------------------------------
inline int &InUse()
{
    static int descriptor = -1;
    return descriptor;
}
// A file every version of the package has, new with each of them.
inline std::string LockFile()
{
#ifdef __APPLE__
    return Package() + "/Contents/Info.plist";
#else
    return HostSettings::IsDirectory(Package()) ? ReleaseFile() : Package();
#endif
}
// Whether no other host runs from this package. This one holds the lock alone
// for the moment, or for good with `keep`.
inline bool Alone(bool keep = false)
{
    if (InUse() < 0)
        return true;
    const bool alone = !flock(InUse(), LOCK_EX | LOCK_NB) || errno != EWOULDBLOCK;
    if (!alone || !keep)
        flock(InUse(), LOCK_SH);
    return alone;
}

// This process goes on as the package that is in place now.
inline void Continue(int argc, char **argv)
{
    std::string program;
#ifdef __APPLE__
    // Not resolved: a game machine is the program of its launcher bundle.
    char raw[PATH_MAX];
    uint32_t size = sizeof raw;
    program = _NSGetExecutablePath(raw, &size) ? HostSettings::Executable() : raw;
#else
    program = Package();
    if (HostSettings::IsDirectory(program))
        program += "/AppRun";
    // The mount of the old AppImage ends with the last file open from it. The
    // lock of drive C: a restart hands over closes with them.
    for (int descriptor = 3; descriptor < 1024; ++descriptor)
        if (const int flags = fcntl(descriptor, F_GETFD); flags != -1)
            fcntl(descriptor, F_SETFD, flags | FD_CLOEXEC);
    unsetenv(HostSingle::KeptEnv);
#endif
    std::vector<char *> arguments = {program.data()};
#ifndef __APPLE__
    // AppRun picks the host without a desktop by this word and takes it away.
    std::string console = "--kms";
    const std::string running = HostSettings::Executable();
    if (running.size() > 4 && !running.compare(running.size() - 4, 4, "-kms"))
        arguments.push_back(console.data());
#endif
    for (int i = 1; i < argc; ++i)
        arguments.push_back(argv[i]);
    arguments.push_back(nullptr);
    fflush(stdout);
    fflush(stderr);
    execv(program.c_str(), arguments.data());
    fprintf(stderr, "cannot start the new version %s: %s\n", program.c_str(), strerror(errno));
    _exit(11);
}
// The first thing of a start of the app. `machine` is the folder of the normal
// machine, whose game machines have the saved states. Does not return when
// this start goes on in another version.
inline void AtStart(int argc, char **argv, const Engines &engines, const std::string &machine)
{
    if (!Supported())
        return;
    const char *from = getenv("NEO98_UPDATED_FROM");
    const bool updated = from && *from, wanted = getenv("NEO98_UPDATE_NOW"), restart = getenv("NEO98_HOST_SESSION");
    if (updated)
        printf("NEO98 HOST updated from=%s to=%s\n", from, Version().c_str());
    unsetenv("NEO98_UPDATED_FROM");
    unsetenv("NEO98_UPDATE_NOW");
    // A restart of the machine keeps the environment and is no new start.
    setenv("NEO98_HOST_SESSION", "1", 1);
    if (InUse() < 0)
        InUse() = open(LockFile().c_str(), O_RDONLY | O_CLOEXEC);
    const Status status = LoadStatus();
    if (!updated && (wanted || !restart) && status.ready &&
        Approved(status, LoadChoices(), Affected(status, engines, machine)))
    {
        if (!Alone(true))
            printf("NEO98 HOST update %s waits: another Neo98 runs\n", status.version.c_str());
        else if (const int code = Wait(Spawn("install")); code == 3)
            printf("NEO98 HOST update %s waits: another Neo98 looks for updates\n", status.version.c_str());
        else if (!code)
        {
            setenv("NEO98_UPDATED_FROM", Version().c_str(), 1);
            Continue(argc, argv);
        }
        else
            printf("NEO98 HOST update %s failed: %s\n", status.version.c_str(), LoadStatus().error.c_str());
    }
    fflush(stdout);
    if (InUse() < 0)
        return;
    // Waits while another start exchanges the package. Then this image is the
    // old one, and its file is gone from the place. Once: a file system that
    // numbers its files anew each time must not start this over for ever.
    flock(InUse(), LOCK_SH);
    const bool again = getenv("NEO98_UPDATE_AGAIN");
    unsetenv("NEO98_UPDATE_AGAIN");
    struct stat mine, there;
    if (!again && !fstat(InUse(), &mine) && !stat(LockFile().c_str(), &there) && (mine.st_ino != there.st_ino || mine.st_dev != there.st_dev))
    {
        setenv("NEO98_UPDATE_AGAIN", "1", 1);
        Continue(argc, argv);
    }
}
// --version and --state-engines, which tools/make_release_assets.py reads. The
// exit code, or -1 when the command line asks for neither.
inline int Command(int argc, char **argv, const Engines &engines)
{
    if (argc != 2)
        return -1;
    if (!strcmp(argv[1], "--version"))
    {
        printf("Neo98 %s\n", Version().empty() ? "development build" : Version().c_str());
        return 0;
    }
    if (strcmp(argv[1], "--state-engines"))
        return -1;
    for (const auto &engine : engines)
        printf("%s = %s\n", engine.first.c_str(), engine.second.c_str());
    return 0;
}

// --- In the main loop ---------------------------------------------------------------
class Watch
{
    using Clock = std::chrono::steady_clock;
    Engines engines;
    std::string machine;
    bool active = false, game = false, manual = false, forced = false, restart = false, question = false;
    unsigned affected = 0;
    pid_t child = 0;
    Clock::time_point next_turn, next_check, question_at;
    Status status;
    Choices choices;

    void Load()
    {
        status = LoadStatus();
        choices = LoadChoices();
        affected = status.ready ? Affected(status, engines, machine) : 0;
    }
    void Choose(const std::function<void(Choices &)> &change)
    {
        choices = LoadChoices();
        change(choices);
        if (!SaveChoices(choices))
            fprintf(stderr, "NEO98 HOST update: cannot write %s\n", ChoicesFile().c_str());
    }
    static void Ask(const std::string &title, const std::string &text, const std::vector<std::string> &buttons,
                    const std::function<void(int)> &answer)
    {
        printf("NEO98 HOST ask %s: %s", title.c_str(), text.c_str());
        for (const auto &button : buttons)
            printf(" [%s]", button.c_str());
        printf("\n");
        fflush(stdout);
        if (const char *given = getenv("NEO98_UPDATE_ANSWER"); given && *given)
            answer(atoi(given));
        else
            HostMenu::Ask(title.c_str(), text.c_str(), buttons, answer);
    }
    std::string Losses() const
    {
        if (!affected)
            return std::string();
        return (affected == 1 ? std::string("One saved state of a game machine does")
                              : std::to_string(affected) + " saved states of game machines do") +
               " not load in the new version any more. The games stay, and so does everything they saved themselves.";
    }
    void Install(const std::string &version, bool now)
    {
        Choose([&](Choices &c) { c.accept = version; c.skip.clear(); });
        if (!now)
            return;
        if (!Alone())
        {
            HostMenu::Notice("Another Neo98 is running",
                             "Close the other game machines first. The update is installed when Neo98 next starts.");
            return;
        }
        setenv("NEO98_UPDATE_NOW", "1", 1);
        restart = true;
    }
    // The person asked for it in the menu.
    void OfferInstall()
    {
        const std::string version = status.version, losses = Losses();
        Ask("Neo98 " + version + " is ready",
            "Windows closes and starts again in the new version. Save your work first." + (losses.empty() ? "" : "\n\n" + losses),
            {"Restart and install", "Install at the next start", "Cancel"}, [this, version](int button) {
                if (button == 0 || button == 1)
                    Install(version, button == 0);
            });
    }
    void OfferPage(bool asked)
    {
        const std::string page = status.page, version = status.version;
        std::vector<std::string> buttons = {"Open the download page", asked ? "Cancel" : "Later"};
        if (!asked)
            buttons.push_back("Skip this version");
        Ask("Neo98 " + version + " is available", status.reason, buttons, [this, page, version, asked](int button) {
            if (button == 0)
                HostMenu::OpenPage(page.c_str());
            if (!asked)
                Choose([&](Choices &c) { button == 2 ? (void)(c.skip = version) : (void)(c.asked = time(nullptr)); });
        });
    }
    // Once per start of the normal machine, and "Later" holds for a week.
    void Question()
    {
        const long long since = (long long)time(nullptr) - choices.asked;
        if (choices.skip == status.version || (since >= 0 && since < 7 * 24 * 3600))
            return;
        if (status.available && choices.automatic)
            OfferPage(false);
        else if (status.ready && !Approved(status, choices, affected))
        {
            const std::string version = status.version;
            Ask("Neo98 " + version + " is ready", affected ? Losses() : "It was not installed yet.",
                {"Restart and install", "Later", "Skip this version"}, [this, version](int button) {
                    if (button == 0)
                        Install(version, true);
                    else
                        Choose([&](Choices &c) { button == 2 ? (void)(c.skip = version) : (void)(c.asked = time(nullptr)); });
                });
        }
    }
    void Look(bool asked)
    {
        manual = forced = asked;
        std::vector<std::string> options;
        if (asked)
            options.push_back("--force");
        if (!choices.skip.empty())
            options.insert(options.end(), {"--skip", choices.skip});
        child = Spawn("check", options);
        if (!child && asked)
            HostMenu::Notice("Updates", "The update helper of Neo98 did not start.");
    }
    void Looked(int code)
    {
        Load();
        if (!manual || restart)
            return;
        // The person chose the item while a look of the host's own ran, which
        // does not ask GitHub more than once a day.
        if (!forced && !status.ready)
            return Look(true);
        manual = false;
        if (code == 3)
            HostMenu::Notice("Updates", "Another Neo98 is downloading an update right now.");
        else if (status.ready)
            OfferInstall();
        else if (status.available)
            OfferPage(true);
        else if (!status.error.empty())
            HostMenu::Notice("No update was installed", status.error.c_str());
        else
            HostMenu::Notice("Neo98 is up to date", ("Version " + Version() + " is the newest one.").c_str());
    }

  public:
    // The main loop starts. `is_game` for a game machine, which asks nothing.
    void Begin(const Engines &of, const std::string &normal_machine, bool is_game)
    {
        active = Supported();
        if (!active)
            return;
        engines = of;
        machine = normal_machine;
        game = is_game;
        Load();
        const char *delay = getenv("NEO98_UPDATE_DELAY");
        next_turn = Clock::now();
        next_check = next_turn + std::chrono::seconds(delay && *delay ? atoi(delay) : 20);
        question = !game;
        question_at = std::min(next_check, next_turn + std::chrono::seconds(3));
    }
    // Every turn of the loop.
    void Turn()
    {
        const auto now = Clock::now();
        if (!active || now < next_turn)
            return;
        next_turn = now + std::chrono::milliseconds(250);
        if (child)
        {
            int result = 0;
            const pid_t ended = waitpid(child, &result, WNOHANG);
            if (!ended)
                return;
            child = 0;
            Looked(ended > 0 && WIFEXITED(result) ? WEXITSTATUS(result) : -1);
        }
        else if (now >= next_check && !restart)
        {
            next_check = now + std::chrono::hours(6);
            if (choices.automatic)
                Look(false);
            else if (!status.previous.empty())
                child = Spawn("clean");
        }
        if (question && now >= question_at)
        {
            question = false;
            Question();
        }
    }
    void Fill(HostMenu::State &menu) const
    {
        menu.update_automatic = choices.automatic;
        menu.update_busy = manual;
        menu.update = !active             ? std::string()
                      : manual            ? std::string("Checking for updates …")
                      : status.ready      ? "Install Neo98 " + status.version + " …"
                      : status.available  ? "Download Neo98 " + status.version + " …"
                                          : std::string("Check for updates …");
    }
    // The menu item: what its title says.
    void Chosen()
    {
        if (!active || manual)
            return;
        if (status.ready)
            OfferInstall();
        else if (status.available)
            OfferPage(true);
        else if (child)
            manual = true; // Looked goes on with it
        else
            Look(true);
    }
    void SetAutomatic(bool on)
    {
        if (!active)
            return;
        Choose([&](Choices &c) { c.automatic = on; });
        printf("NEO98 HOST update automatic=%d\n", on ? 1 : 0);
        fflush(stdout);
        if (on)
            next_check = Clock::now();
    }
    // The host ends the machine and starts over (NEO98_UPDATE_NOW is set). Not
    // while the helper still looks: it has the folder the install needs.
    bool Restart() const { return restart && !child; }
};
} // namespace HostUpdate
