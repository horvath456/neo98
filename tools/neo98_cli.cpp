// SPDX-License-Identifier: GPL-2.0-or-later
// The host adapter reaches the runtime's host service methods (the guest
// directory of --directory), as tools/neo98_linux.cpp does.
#define private public
#include "../src/x86_app.h"
#undef private
#include "linux_session.h"
#include "../src/win98_creg.h"
#include <iconv.h>
#include <poll.h>
#include <thread>
namespace
{
volatile sig_atomic_t interrupted = 0;
void Signal(int) { interrupted = 1; }
void Output(const unsigned char *bytes, unsigned count, bool error, unsigned page)
{
    // The native console uses the Win98 OEM page, independently of LC_CTYPE.
    char text[4096]; char *source = reinterpret_cast<char *>(const_cast<unsigned char *>(bytes));
    size_t input = count;
    FILE *stream = error ? stderr : stdout;
    const std::string encoding = "CP" + std::to_string(page);
    iconv_t converter = iconv_open("UTF-8", encoding.c_str());
    if (converter != reinterpret_cast<iconv_t>(-1))
    {
        while (input)
        {
            char *destination = text; size_t capacity = sizeof text;
            const auto result = iconv(converter, &source, &input, &destination, &capacity);
            fwrite(text, 1, destination - text, stream);
            if (result == static_cast<size_t>(-1) && errno != E2BIG) break;
        }
        iconv_close(converter);
    }
    else fwrite(bytes, 1, count, stream);
    fflush(stream);
}
class Input
{
    std::string utf8, ready;
    iconv_t converter;
    bool open = true, ended = false, previous_cr = false;
  public:
    explicit Input(unsigned page)
    { const auto encoding = "CP" + std::to_string(page); converter = iconv_open(encoding.c_str(), "UTF-8"); }
    ~Input() { if (converter != reinterpret_cast<iconv_t>(-1)) iconv_close(converter); }
    void Pump(X86::Application &app)
    {
        if (open && ready.empty() && app.ConsoleInputSpace() >= 2)
        {
            pollfd input{STDIN_FILENO, POLLIN, 0};
            if (poll(&input, 1, 0) > 0 && (input.revents & (POLLIN | POLLHUP | POLLERR | POLLNVAL)))
            {
                char data[256]; const auto count = read(STDIN_FILENO, data, sizeof data);
                if (count == 0 || (count < 0 && errno != EINTR && errno != EAGAIN)) open = false;
                else if (count > 0) utf8.append(data, count);
            }
        }
        if (converter == reinterpret_cast<iconv_t>(-1)) ready += utf8, utf8.clear();
        else while (!utf8.empty())
        {
            char data[256], *destination = data, *source = utf8.data();
            size_t bytes = utf8.size(), capacity = sizeof data;
            const auto result = iconv(converter, &source, &bytes, &destination, &capacity);
            ready.append(data, destination - data); utf8.erase(0, utf8.size() - bytes);
            if (result != static_cast<size_t>(-1)) break;
            if (errno == EINVAL && open) break;
            if (errno == E2BIG) continue;
            // An unavailable character becomes '?'. Keep an incomplete UTF-8
            // character for the next read, including one split across writes.
            ready += '?';
            size_t skip = 1;
            while (skip < utf8.size() && (static_cast<unsigned char>(utf8[skip]) & 0xc0) == 0x80) ++skip;
            utf8.erase(0, skip);
        }
        size_t consumed = 0;
        while (consumed < ready.size() && app.ConsoleInputSpace() >= 2)
        {
            unsigned character = static_cast<unsigned char>(ready[consumed++]);
            if (character == '\n' && previous_cr) { previous_cr = false; continue; }
            previous_cr = character == '\r';
            if (character == '\n') character = 13;
            app.RawKey(character, character, true); app.RawKey(character, 0, false);
        }
        ready.erase(0, consumed);
        if (!open && ready.empty() && utf8.empty() && !ended) { app.EndConsoleInput(); ended = true; }
    }
};
// neo98-cli --write-hive FILE: a registry hive of Windows 98 (src/win98_creg.h) from the records on standard input,
// for the setup that installs without QEMU (tools/direct_setup). "K depth name" opens a key below the last key of
// depth - 1, "V type name data" is a value of the last key; names and data in hex, "-" for nothing. No records: the
// root key alone.
int WriteHive(const char *path)
{
    const auto bytes = [](const std::string &hex) {
        std::string out;
        for (size_t i = 0; hex != "-" && i + 1 < hex.size(); i += 2) out.push_back(char(strtoul(hex.substr(i, 2).c_str(), nullptr, 16)));
        return out; };
    Win98Creg::Writer writer;
    std::vector<unsigned> stack{writer.Key(~0u, "", 0)};
    std::string line;
    for (bool more = !isatty(0); more;)
    {
        const int c = getchar();
        more = c != EOF;   // the last line may end without a newline
        if (more && c != '\n') { line.push_back(char(c)); continue; }
        char kind = 0, number[16] = {}; std::string name, data = "-";
        const size_t first = line.find(' '), second = line.find(' ', first + 1), third = line.find(' ', second + 1);
        if (first == 1 && second != std::string::npos && second - first - 1 < sizeof number)
        {
            kind = line[0]; memcpy(number, line.data() + first + 1, second - first - 1);
            name = bytes(line.substr(second + 1, third == std::string::npos ? std::string::npos : third - second - 1));
            if (third != std::string::npos) data = line.substr(third + 1);
        }
        if (kind == 'K' && unsigned(atoi(number)) >= 1 && unsigned(atoi(number)) <= stack.size())
        { stack.resize(unsigned(atoi(number))); stack.push_back(writer.Key(stack.back(), name.data(), unsigned(name.size()))); }
        else if (kind == 'V')
        { const std::string value = bytes(data); if (!writer.Value(stack.back(), name.data(), unsigned(name.size()), unsigned(atoi(number)), value.data(), unsigned(value.size())))
          { fprintf(stderr, "The hive cannot hold the value %s (%zu bytes)\n", name.c_str(), value.size()); return 1; } }
        line.clear();
    }
    unsigned size = 0; unsigned char *hive = writer.Finish(1, size);
    // Read back before it is written: the values of one key together can be more than a block of the hive holds.
    struct Any : Win98Creg::Sink
    {
        unsigned Key(unsigned, const char *, unsigned) override { return 0; }
        bool Value(unsigned, const char *, unsigned, unsigned, const unsigned char *, unsigned) override { return true; }
    } any;
    unsigned unused = 0;
    if (hive && Win98Creg::Read(hive, size, any, unused)) { fprintf(stderr, "The registry does not fit a hive: %s\n", path); return 1; }
    FILE *file = fopen(path, "wb");
    if (!file || !hive || fwrite(hive, 1, size, file) != size || fclose(file)) { fprintf(stderr, "Cannot write the hive %s\n", path); return 1; }
    printf("%s: %u bytes\n", path, size); return 0;
}
}
int main(int argc, char **argv)
{
    if (argc == 3 && !strcmp(argv[1], "--write-hive")) return WriteHive(argv[2]);
    LinuxHost::Options options;
    if (!LinuxHost::Parse(argc, argv, options)) { LinuxHost::Help(false); return 2; }
    if (!options.state_save.empty() || !options.state_load.empty())
    { fprintf(stderr, "--state-save and --state-load are available in neo98-host only.\n"); return 2; }
    if (options.help) { LinuxHost::Help(false); return 0; }
    if (!options.load_state.empty()) { fprintf(stderr, "Saved states require the graphical host.\n"); return 2; }
    for (int i = 1; i < argc; ++i) if (!strcmp(argv[i], "--setup-linux") || !strcmp(argv[i], "--setup-qemu")) { fprintf(stderr, "Setup requires the graphical host.\n"); return 2; }
    signal(SIGINT, Signal); signal(SIGTERM, Signal);
    LinuxHost::Session session(argc, argv, options);
    X86::Application::SetConsoleOutput(Output);
    if (!session.Start()) return 1;
    Input input(session.app->ConsoleCodePage());
    const auto start = std::chrono::steady_clock::now();
    bool expired = false;
    while (!interrupted && !session.Finished())
    {
        const auto turns = X86::Application::turns_total;
        session.app->Pump(8);
        input.Pump(*session.app);
        // NEO98_CLI_IDLE_SKIP_MS=n: a round in which no thread of any process could run puts the machine's clock n ms
        // forward, so a program that sleeps or waits for a timer does not cost that time (an unattended installation).
        static const unsigned long long skip = getenv("NEO98_CLI_IDLE_SKIP_MS") ? strtoull(getenv("NEO98_CLI_IDLE_SKIP_MS"), nullptr, 10) : 0;
        if (skip && turns == X86::Application::turns_total) X86::Application::AdvanceClock(skip * 1000);
        if (options.seconds && std::chrono::steady_clock::now() - start >= std::chrono::seconds(options.seconds))
        { expired = true; break; }
        if (X86::Application::SessionWaitingForInput()) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    if (expired || !options.quiet) session.Describe();
    if (!options.screenshot.empty() && !session.Screenshot(options.screenshot)) return 1;
    if (session.app->Status() == X86::Application::Failed)
    { fprintf(stderr, "%s\n", session.app->Error()); session.Report("guest-failed"); }
    if (interrupted) return 130;
    if (expired) return 124;
    return session.Result();
}
