// SPDX-License-Identifier: GPL-2.0-or-later
#include "service.h"
#include "discovery.h"
#include "../host_settings.h"
#include "../host_smb.h"
#include "../host_volume.h"
#include "../../src/registry.h"
#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
namespace HostNetwork
{
using U = NetworkShares::U;
namespace
{
using Clock = std::chrono::steady_clock;
double Age(Clock::time_point since) { return std::chrono::duration<double>(Clock::now() - since).count(); }
// How long a program that names a share may stand still, and how long a
// server that did not answer is left alone.
constexpr double Patience = 4, Refused = 30, Denied = 4;
constexpr char Library[] = "C:\\WINDOWS\\SYSTEM\\NEO98NP.DLL";

std::string Key(std::string text)
{
    for (auto &c : text) if (c >= 'a' && c <= 'z') c = char(c - 32);
    return text;
}
template <size_t N> void Put(char (&out)[N], const std::string &text)
{
    const size_t n = std::min(text.size(), N - 1);
    memcpy(out, text.data(), n);
    out[n] = 0;
}
void Forget(std::string &secret) { std::fill(secret.begin(), secret.end(), '\0'); secret.clear(); }
void Forget(HostSmb::Login &login) { Forget(login.password); }

// A computer of a test (NEO98_TEST_SHARES) can be a folder: the folders in it
// are its shares, and SHARE.login beside one holds the only user and password
// that may open it.
bool Folder(const std::string &address) { return address[0] == '/'; }
U SharesOf(const std::string &address, const HostSmb::Login &login, std::vector<HostSmb::ShareInfo> &list, U seconds)
{
    if (!Folder(address)) return HostSmb::Shares(address, login, list, seconds);
    std::error_code error;
    for (const auto &one : std::filesystem::directory_iterator(address, error))
        if (one.is_directory()) { list.emplace_back(); list.back().name = one.path().filename().string(); }
    return error ? 53 : 0;
}
std::unique_ptr<Volume::Backend> OpenShare(const std::string &server, const std::string &address, const std::string &share, const HostSmb::Login &login, U &error, U seconds)
{
    if (!Folder(address)) return HostSmb::Open(server, address, share, login, error, seconds);
    std::error_code none;
    for (const auto &one : std::filesystem::directory_iterator(address, none))
        if (one.is_directory() && Key(one.path().filename().string()) == Key(share))
        {
            std::ifstream who(one.path().string() + ".login");
            HostSmb::Login only;
            if (who >> only.user >> only.password && (only.user != login.user || only.password != login.password))
            { error = login.user.empty() ? HostSmb::AccessDenied : HostSmb::LogonFailure; return nullptr; }
            auto volume = std::make_unique<HostVolume::Drive>();
            if (volume->Open(one.path().string().c_str(), true, "")) { error = 0; return volume; }
        }
    error = HostSmb::BadNetName;
    return nullptr;
}
} // namespace

// What the threads share. It outlives the service: a thread that waits for a
// server when the program ends still holds it.
struct Service::Shared
{
    std::mutex lock;
    std::condition_variable wake;
    std::function<bool()> online;
    std::map<std::string, std::string> addresses;                              // name of a computer: where it is
    std::map<std::string, HostSmb::Login> logins;                              // name of a computer: who we are there
    std::map<std::string, std::pair<U, Clock::time_point>> refused;            // a computer or a share that said no
    std::map<std::string, std::unique_ptr<Volume::Backend>> late;              // connections that came after the program went on
    std::vector<Computer> computers;
    Clock::time_point looked{};
    struct Job
    {
        NS_Request asked{};
        NS_Answer answer{};
        std::unique_ptr<Volume::Backend> volume;
        HostSmb::Login login;
        bool done = false, abandoned = false;
        Clock::time_point finished{};
    };
    std::map<U, std::shared_ptr<Job>> jobs;
    U next = 0;

    bool Online() { return !online || online(); }
    std::string Address(const std::string &server, double seconds)
    {
        const std::string key = Key(server);
        {
            std::lock_guard<std::mutex> guard(lock);
            if (const auto known = addresses.find(key); known != addresses.end()) return known->second;
        }
        const std::string address = Resolve(HostSmb::FromGuest(server), seconds);
        if (!address.empty()) { std::lock_guard<std::mutex> guard(lock); addresses[key] = address; }
        return address;
    }
    HostSmb::Login Login(const std::string &server)
    {
        std::lock_guard<std::mutex> guard(lock);
        const auto known = logins.find(Key(server));
        return known == logins.end() ? HostSmb::Login{} : known->second;
    }
    void Remember(const std::string &server, const HostSmb::Login &login)
    {
        std::lock_guard<std::mutex> guard(lock);
        auto &known = logins[Key(server)];
        Forget(known);
        known = login;
    }
    // A share with the login that is known for its server, or the given one.
    std::unique_ptr<Volume::Backend> Open(const std::string &server, const std::string &share, const HostSmb::Login *given, U &error, double seconds)
    {
        const auto start = Clock::now();
        if (!Online()) { error = 53; return nullptr; }
        const std::string address = Address(server, seconds * 0.6);
        if (address.empty()) { error = 53; return nullptr; }
        HostSmb::Login login = given ? *given : Login(server);
        auto volume = OpenShare(server, address, HostSmb::FromGuest(share), login, error, U(std::max(1.0, seconds - Age(start))));
        if (volume && given) Remember(server, login);
        // The computer has another address now, perhaps.
        if (!volume && error == HostSmb::BadNetPath) { std::lock_guard<std::mutex> guard(lock); addresses.erase(Key(server)); }
        Forget(login);
        return volume;
    }
    void Work(Job &job)
    {
        const auto &asked = job.asked;
        auto &answer = job.answer;
        if (asked.operation == NS_SERVERS)
        {
            if (!Online()) return;
            std::vector<Computer> list;
            {
                std::lock_guard<std::mutex> guard(lock);
                if (looked != Clock::time_point{} && Age(looked) < 20) list = computers;
            }
            if (list.empty())
            {
                list = Discover(2.0);
                std::lock_guard<std::mutex> guard(lock);
                computers = list; looked = Clock::now();
                for (const auto &one : list) { addresses[Key(HostSmb::ToGuest(one.name))] = one.address; refused.erase(Key(HostSmb::ToGuest(one.name))); }
            }
            for (const auto &one : list)
            {
                if (answer.count == NS_ITEMS) break;
                auto &item = answer.item[answer.count++];
                Put(item.name, HostSmb::ToGuest(one.name)); Put(item.comment, HostSmb::ToGuest(one.comment));
            }
            return;
        }
        const std::string server = asked.server;
        HostSmb::Login login = asked.flags & NS_LOGIN ? HostSmb::Login{HostSmb::FromGuest(asked.user), HostSmb::FromGuest(asked.password)} : Login(server);
        if (asked.operation == NS_SHARES)
        {
            const std::string address = Online() ? Address(server, 5) : std::string();
            std::vector<HostSmb::ShareInfo> list;
            answer.error = address.empty() ? 53 : SharesOf(address, login, list, 8);
            if (!answer.error && asked.flags & NS_LOGIN) Remember(server, login);
            std::sort(list.begin(), list.end(), [](const auto &a, const auto &b) { return Key(a.name) < Key(b.name); });
            for (const auto &one : list)
            {
                if (one.special || one.type > 1 || answer.count == NS_ITEMS) continue;
                auto &item = answer.item[answer.count++];
                Put(item.name, HostSmb::ToGuest(one.name)); Put(item.comment, HostSmb::ToGuest(one.comment));
                item.type = one.type == 1 ? NS_PRINTER : NS_DISK;
            }
        }
        else
        {
            {
                std::lock_guard<std::mutex> guard(lock);
                refused.erase(Key(server)); refused.erase(Key(server + "\\" + asked.share));
            }
            job.volume = Open(server, asked.share, asked.flags & NS_LOGIN ? &login : nullptr, answer.error, 9);
        }
        Forget(login);
    }
};

namespace
{
// The volume of a share under a name of the program that a saved state can
// give (static storage). It takes its share from the name of its letter, so a
// loaded state connects again by itself, at the first file it wants.
class Slot final : public Volume::Backend
{
  public:
    using Share = std::shared_ptr<Volume::Backend>;
    void Set(Share share) { std::lock_guard<std::mutex> guard(lock); volume.swap(share); }
    Share Now() { std::lock_guard<std::mutex> guard(lock); return volume; }
    std::string user;
    bool taken = false;
    std::function<Share(const std::string &, const std::string &, U &)> open;
    std::function<bool()> online;

    // A DOS program asks from the thread of its machine: the share it got
    // stays for the call, also when Windows disconnects it meanwhile.
    Share Live(U &error)
    {
        if (online && !online()) { error = 64; return nullptr; }
        std::lock_guard<std::mutex> guard(lock);
        if (volume) return volume;
        // Not for every file a program asks for.
        if (away && Age(failed) < 8) { error = 64; return nullptr; }
        const std::string name = Volume::Remote(Volume::LetterOf(this));
        const size_t middle = name.size() > 2 ? name.find('\\', 2) : std::string::npos;
        if (!open || middle == std::string::npos) { error = 64; return nullptr; }
        volume = open(name.substr(2, middle - 2), name.substr(middle + 1), error);
        away = !volume; failed = Clock::now();
        return volume;
    }
    // The provider sees the share as a drive, whatever name led here.
    static std::string Local(const char *path)
    {
        const char *rest = path + (path[0] == '\\' ? Volume::ShareLength(path) : 2);
        return std::string("S:") + (*rest ? rest : "\\");
    }
    template <class Call> U Do(Call call) { U error = 0; auto live = Live(error); return live ? call(*live) : error; }
    bool Find(const char *path, Volume::Entry &out) override
    {
        const char *rest = path + (path[0] == '\\' ? Volume::ShareLength(path) : 2);
        if (!*rest || !rest[1]) { out = {}; out.attributes = 16; return true; }
        U error = 0; auto live = Live(error); return live && live->Find(Local(path).c_str(), out);
    }
    bool Child(const char *folder, U index, Volume::Entry &out) override { U error = 0; auto live = Live(error); return live && live->Child(Local(folder).c_str(), index, out); }
    U Read(const char *path, U offset, void *buffer, U size, U &done) override { done = 0; return Do([&](auto &v) { return v.Read(Local(path).c_str(), offset, buffer, size, done); }); }
    U Write(const char *path, U offset, const void *buffer, U size, U &done) override { done = 0; return Do([&](auto &v) { return v.Write(Local(path).c_str(), offset, buffer, size, done); }); }
    U Resize(const char *path, U size) override { return Do([&](auto &v) { return v.Resize(Local(path).c_str(), size); }); }
    U Create(const char *path, U attributes, bool folder, Volume::Entry &out) override { return Do([&](auto &v) { return v.Create(Local(path).c_str(), attributes, folder, out); }); }
    U Remove(const char *path, bool folder, bool tombstone) override { return Do([&](auto &v) { return v.Remove(Local(path).c_str(), folder, tombstone); }); }
    U Rename(const char *from, const char *to) override { return Do([&](auto &v) { return v.Rename(Local(from).c_str(), Local(to).c_str()); }); }
    bool Import(const char *path) override { U error = 0; auto live = Live(error); return live && live->Import(Local(path).c_str()); }
    bool Volatile() override { return true; }
    U Stamp(const char *folder) override { U error = 0; auto live = Live(error); return live ? live->Stamp(Local(folder).c_str()) : 0; }
    U Refusal(const char *folder) override { return Do([&](auto &v) { return v.Refusal(Local(folder).c_str()); }); }
    void Retain(const char *path) override { if (auto share = Now()) share->Retain(Local(path).c_str()); }
    void Release(const char *path) override { if (auto share = Now()) share->Release(Local(path).c_str()); }
    U SetAttributes(const char *path, U attributes) override { return Do([&](auto &v) { return v.SetAttributes(Local(path).c_str(), attributes); }); }
    U SetTimes(const char *path, const Files::TimeStamp *times) override { return Do([&](auto &v) { return v.SetTimes(Local(path).c_str(), times); }); }
    void Space(unsigned long long &total, unsigned long long &available) override { total = available = 0; U error = 0; if (auto live = Live(error)) live->Space(total, available); }
    const char *Label() override
    {
        const char *name = Volume::Remote(Volume::LetterOf(this)), *share = strrchr(name, '\\');
        snprintf(label, sizeof label, "%s", share ? share + 1 : "");
        return label;
    }
    bool SetLabel(const char *) override { return false; }
    U Serial() override { U error = 0; auto live = Live(error); return live ? live->Serial() : 0; }
    void Flush() override { if (auto share = Now()) share->Flush(); }
    const char *Description() const override { return "a shared folder"; }

  private:
    std::mutex lock;
    Share volume;
    char label[12] = {};
    bool away = false;
    Clock::time_point failed{};
};
Slot slots[26];
Slot *Take()
{
    // A state that was loaded holds slots this process never gave away.
    for (auto &slot : slots)
        if (!slot.taken && !Volume::LetterOf(&slot))
        {
            slot.taken = true;
            return &slot;
        }
    return nullptr;
}
} // namespace

Service::Service() : shared(std::make_shared<Shared>()) {}
Service::~Service()
{
    if (NetworkShares::Current() == this) NetworkShares::Install(nullptr);
    std::lock_guard<std::mutex> guard(shared->lock);
    shared->online = [] { return false; };
}
Volume::Backend *Service::Connect(const char *server, const char *share, U &error)
{
    const std::string place = Key(server), key = place + "\\" + Key(share);
    std::shared_ptr<Volume::Backend> volume;
    {
        std::lock_guard<std::mutex> guard(shared->lock);
        if (const auto late = shared->late.find(key); late != shared->late.end()) { volume = std::move(late->second); shared->late.erase(late); }
        for (const auto &name : {place, key})
            if (const auto no = shared->refused.find(name); !volume && no != shared->refused.end())
            {
                if (Age(no->second.second) < (no->second.first == 53 ? Refused : Denied)) { error = no->second.first; return nullptr; }
                shared->refused.erase(no);
            }
    }
    if (!volume)
    {
        struct Wait { std::mutex lock; std::condition_variable wake; bool done = false, late = false; std::unique_ptr<Volume::Backend> volume; U error = 53; };
        auto wait = std::make_shared<Wait>();
        std::thread([wait, state = shared, server = std::string(server), share = std::string(share), key] {
            U failure = 0;
            auto made = state->Open(server, share, nullptr, failure, 10);
            std::lock_guard<std::mutex> guard(wait->lock);
            wait->done = true; wait->error = failure;
            if (wait->late && made) { std::lock_guard<std::mutex> inner(state->lock); state->late[key] = std::move(made); state->refused.erase(Key(server)); }
            else wait->volume = std::move(made);
            wait->wake.notify_all();
        }).detach();
        std::unique_lock<std::mutex> guard(wait->lock);
        wait->wake.wait_for(guard, std::chrono::milliseconds(int(Patience * 1000)), [&] { return wait->done; });
        wait->late = !wait->done;
        volume = std::move(wait->volume);
        if (!volume)
        {
            error = wait->error ? wait->error : 53;
            std::lock_guard<std::mutex> inner(shared->lock);
            shared->refused[error == 53 ? place : key] = {error, Clock::now()};
            return nullptr;
        }
    }
    auto *slot = Take();
    if (!slot) { error = 8; return nullptr; }
    slot->Set(std::move(volume));
    slot->user = shared->Login(server).user;
    error = 0;
    return slot;
}
void Service::Release(Volume::Backend *volume)
{
    for (auto &slot : slots)
        if (&slot == volume) { slot.Set(nullptr); slot.user.clear(); slot.taken = false; }
}
void Service::User(const Volume::Backend *volume, char (&out)[128])
{
    out[0] = 0;
    for (const auto &slot : slots) if (&slot == volume) Put(out, HostSmb::ToGuest(slot.user));
}
U Service::Begin(const NS_Request &request)
{
    auto job = std::make_shared<Shared::Job>();
    job->asked = request;
    U ticket;
    {
        std::lock_guard<std::mutex> guard(shared->lock);
        // Answers nobody fetched, as of a program that ended.
        for (auto i = shared->jobs.begin(); i != shared->jobs.end();)
            i = i->second->done && Age(i->second->finished) > 60 ? shared->jobs.erase(i) : std::next(i);
        if (shared->jobs.size() >= 16) return 0;
        do ticket = ++shared->next & 0x7fffffff; while (!ticket || shared->jobs.count(ticket));
        shared->jobs[ticket] = job;
    }
    std::thread([state = shared, job] {
        state->Work(*job);
        std::fill(std::begin(job->asked.password), std::end(job->asked.password), 0);
        std::lock_guard<std::mutex> guard(state->lock);
        job->done = true; job->finished = Clock::now();
    }).detach();
    return ticket;
}
U Service::Result(U ticket, NS_Answer &answer, NS_Request &asked, Volume::Backend *&volume)
{
    std::shared_ptr<Shared::Job> job;
    {
        std::lock_guard<std::mutex> guard(shared->lock);
        const auto found = shared->jobs.find(ticket);
        if (found == shared->jobs.end()) return 87;
        if (!found->second->done) return NS_PENDING;
        job = found->second;
        shared->jobs.erase(found);
    }
    answer = job->answer;
    asked = job->asked;
    if (!job->volume) return 0;
    auto *slot = Take();
    if (!slot) { answer.error = 8; return 0; }
    slot->Set(std::move(job->volume));
    slot->user = asked.flags & NS_LOGIN ? HostSmb::FromGuest(asked.user) : shared->Login(asked.server).user;
    volume = slot;
    return 0;
}
namespace
{
// NEO98NP.DLL as the package brings it (tools/build_host_devices.py), on C:.
bool Seed()
{
    const auto exe = std::filesystem::path(HostSettings::Executable()).parent_path();
    for (const auto &folder : {exe / "../share/neo98", exe / "../Resources", exe / "../host-devices"})
    {
        std::ifstream input(folder / "NEO98NP.DLL", std::ios::binary);
        if (!input) continue;
        const std::vector<unsigned char> bytes{std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
        auto &store = Files::System();
        U node = 0;
        if (!store.Lookup(Library, node) && store.Get(node)->size == bytes.size())
            if (const auto *there = store.Bytes(node); there && !memcmp(there, bytes.data(), bytes.size())) return true;
        return !store.Seed(Library, bytes.data(), U(bytes.size()));
    }
    return false;
}
// The provider in the registry, made anew at every start and never kept: a
// drive that goes to a Neo98 without it, or to a real computer, has no trace
// of it there.
bool Register()
{
    auto &registry = Registry::System();
    const Registry::Unrecorded quiet;
    const auto key = [&](const char *path, U &node) { bool made = false; return !registry.Open(registry.roots[2], path, true, node, made); };
    const auto text = [&](U node, const char *name, const char *value) { return !registry.Set(node, name, 1, value, U(strlen(value)) + 1); };
    U node = 0;
    const unsigned char order[4] = {0, 0, 0, 0x40}, network[4] = {0, 0, 2, 0};
    return key("System\\CurrentControlSet\\Services\\NEO98NP\\NetworkProvider", node) && text(node, "Name", "Microsoft Network") &&
           text(node, "ProviderPath", Library) && text(node, "Description", "Microsoft Network") && text(node, "RealDriver", "NEO98NP") &&
           !registry.Set(node, "CallOrder", 3, order, 4) && !registry.Set(node, "NetID", 3, network, 4) &&
           key("System\\CurrentControlSet\\Control\\NetworkProvider\\Order", node) && text(node, "NEO98NP", "");
}
} // namespace
void Service::Install(std::function<bool()> online)
{
    if (!Seed() || !Register())
    {
        printf("NEO98 HOST network: the shared folders are not available, NEO98NP.DLL could not be installed\n");
        return;
    }
    shared->online = online;
    for (auto &slot : slots)
    {
        slot.online = online;
        slot.open = [state = shared](const std::string &server, const std::string &share, U &error) {
            return std::shared_ptr<Volume::Backend>(state->Open(server, share, nullptr, error, 5));
        };
    }
    NetworkShares::Install(this);
}
} // namespace HostNetwork
