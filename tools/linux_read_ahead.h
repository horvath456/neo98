// SPDX-License-Identifier: GPL-2.0-or-later
// What the first folder needs, read before anybody opens it.
//
// The desktop of a Raspberry Pi comes up from a memory card, with half a
// gigabyte of memory. The first window after the start then read some 1300
// small pieces of the card, one after another: DLLs of Internet Explorer and
// translations out of the code store (docs/LINUX-ARM64.md). This thread waits
// until the desktop is up and the machine has nothing to do, and reads both
// in one go into the page cache of the kernel. Before that it would be in
// vain: the start itself pushes the pages out again.
//
// Which DLLs: those of the last sessions, in the order they were loaded. Their
// names stand in a small file, written only when a session loads one that is
// not in it. NEO98_READ_AHEAD=0 goes without all of this.
#pragma once
#include "host_volume.h"
#include <atomic>
#include <condition_variable>
#include <ctime>
#include <dirent.h>
#include <fcntl.h>
#include <fstream>
#include <mutex>
#include <string>
#include <sys/resource.h>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>
#include <unordered_set>
#include <vector>

namespace LinuxHost
{
class ReadAhead
{
  public:
    ~ReadAhead() { Stop(); }
    // Before the session starts: it loads its first DLLs right away.
    // `names` is the file with the names; empty: beside the code store.
    void Start(std::string names = {})
    {
        const char *wish = getenv("NEO98_READ_AHEAD");
        if (thread.joinable() || (wish && !strcmp(wish, "0")))
            return;
        if (names.empty())
        {
            const char *cache = getenv("XDG_CACHE_HOME"), *home = getenv("HOME");
            if (cache && *cache) names = cache;
            else if (home && *home) names = std::string(home) + "/.cache";
            else return;
            names += "/neo98";
            mkdir(names.c_str(), 0700);
            names += "/ReadAhead";
        }
        file = std::move(names);
        std::ifstream in(file);
        for (std::string name; known.size() < Most && std::getline(in, name);)
            if (!name.empty()) known.push_back(name);
        self = this;
        HostVolume::file_viewed = [](const std::string &path) { self->Seen(path); };
        thread = std::thread([this] { Run(); });
    }
    void Stop()
    {
        if (!thread.joinable()) return;
        HostVolume::file_viewed = nullptr;
        {
            std::lock_guard<std::mutex> lock(gate);
            ending = true;
        }
        wake.notify_all();
        thread.join();
        Remember();
        self = nullptr;
    }
    // Bytes read ahead so far, and whether that is done.
    size_t Bytes() const { return bytes; }
    bool Done() const { return done; }

  private:
    static constexpr size_t Most = 160, Piece = 256 * 1024;
    static inline ReadAhead *self = nullptr;
    std::string file;
    std::vector<std::string> known, seen; // of the last sessions, of this one
    std::unordered_set<std::string> have;
    std::thread thread;
    std::mutex gate;
    std::condition_variable wake;
    bool ending = false;
    std::atomic<size_t> bytes{0};
    std::atomic<bool> done{false};

    void Seen(const std::string &path)
    {
        std::lock_guard<std::mutex> lock(gate);
        if (seen.size() < Most && have.insert(path).second) seen.push_back(path);
    }
    // True when the thread has to end.
    bool Wait(unsigned milliseconds)
    {
        std::unique_lock<std::mutex> lock(gate);
        return wake.wait_for(lock, std::chrono::milliseconds(milliseconds), [this] { return ending; });
    }
    // What the process has done so far: seconds of processor time and blocks
    // of 512 bytes from the card.
    struct Work { double seconds = 0; long blocks = 0; };
    static Work WorkSoFar()
    {
        timespec t{};
        clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &t);
        rusage usage{};
        getrusage(RUSAGE_SELF, &usage);
        return {double(t.tv_sec) + double(t.tv_nsec) / 1e9, usage.ru_inblock};
    }
    // A third of what the kernel can still give, so that nothing in use goes.
    static size_t Room()
    {
        std::ifstream in("/proc/meminfo");
        std::string name;
        for (size_t number; in >> name >> number; in.ignore(64, '\n'))
            if (name == "MemAvailable:") return number * 1024 / 3;
        return 0;
    }
    // The file the engine keeps its translations in, open in this process.
    static std::string CodeStore()
    {
        std::string found;
        DIR *folder = opendir("/proc/self/fd");
        if (!folder) return found;
        while (const dirent *entry = readdir(folder))
        {
            char target[4096];
            const std::string link = std::string("/proc/self/fd/") + entry->d_name;
            const ssize_t length = readlink(link.c_str(), target, sizeof target);
            if (length <= 0) continue;
            const std::string path(target, size_t(length));
            const size_t name = path.rfind('/');
            if (name != std::string::npos && !path.compare(name, 5, "/fex-") && path.size() > 5 &&
                !path.compare(path.size() - 5, 5, ".code")) found = path;
        }
        closedir(folder);
        return found;
    }
    // False when the thread has to end.
    bool Read(const std::string &path, size_t &room)
    {
        const int in = open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
        if (in < 0) return true;
        static char piece[Piece];
        bool going = true;
        while (going && room)
        {
            const ssize_t got = read(in, piece, room < Piece ? room : Piece);
            if (got <= 0) break;
            room -= size_t(got);
            bytes += size_t(got);
            // A pause after each piece: a click in this moment goes first.
            going = !Wait(1);
        }
        close(in);
        return going;
    }
    void Remember()
    {
        std::vector<std::string> now;
        {
            std::lock_guard<std::mutex> lock(gate);
            now = seen;
        }
        const std::unordered_set<std::string> old(known.begin(), known.end()), fresh(now.begin(), now.end());
        bool more = false;
        for (const auto &path : now) more = more || !old.count(path);
        if (!more) return;
        for (const auto &path : known)
            if (now.size() < Most && !fresh.count(path)) now.push_back(path);
        const std::string next = file + ".new";
        {
            std::ofstream out(next, std::ios::trunc);
            for (const auto &path : now)
                if (path.find('\n') == std::string::npos) out << path << '\n';
            if (!out.flush()) return;
        }
        if (!rename(next.c_str(), file.c_str())) known = std::move(now);
    }
    void Run()
    {
        // The desktop is up: for one and a half seconds the whole process
        // needs less than a third of one processor and hardly reads. A start
        // that waits for the card needs little of the processor too.
        unsigned quiet = 0;
        for (Work last = WorkSoFar(); quiet < 3;)
        {
            if (Wait(500)) return;
            const Work now = WorkSoFar();
            quiet = now.seconds - last.seconds < .17 && now.blocks - last.blocks < 256 ? quiet + 1 : 0;
            last = now;
        }
        size_t room = Room();
        fprintf(stderr, "NEO98 read ahead begins, up to %zu MiB\n", room >> 20);
        for (const auto &path : std::vector<std::string>(known))
            if (!Read(path, room)) return;
        const std::string code = CodeStore();
        if (!code.empty() && !Read(code, room)) return;
        done = true;
        fprintf(stderr, "NEO98 read ahead %zu MiB\n", bytes.load() >> 20);
        // The power goes without a word on such a machine: names are not
        // kept for the end of the session.
        while (!Wait(20000)) Remember();
    }
};
} // namespace LinuxHost
