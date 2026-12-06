// SPDX-License-Identifier: GPL-2.0-or-later
// tools/host_modem.h as a terminal program sees it: AT commands, dialing a
// server of this host by ATD"host:port" and by twelve digits and a port,
// data both ways, +++ and ATO, ATH, BUSY for a port nobody listens on, and
// NO CARRIER when the other side hangs up.
#include "host_modem.h"
#include <cstdio>
#include <thread>

using HostEthernet::Now;

static int failures = 0;
static void Check(bool ok, const char *what, const std::string &got = "")
{
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok)
    {
        ++failures;
        std::string shown;
        for (char c : got) shown += c == '\r' ? std::string("\\r") : c == '\n' ? std::string("\\n") : std::string(1, c);
        printf("     got \"%s\"\n", shown.c_str());
    }
}

struct Terminal
{
    HostModem::Modem modem;
    std::string seen;
    void Type(const std::string &text)
    {
        modem.Write(reinterpret_cast<const unsigned char *>(text.data()), (unsigned)text.size());
    }
    // Reads until `text` has come or `ms` have passed; what came.
    std::string Wait(const std::string &text, unsigned ms = 5000)
    {
        std::string got;
        const uint64_t until = Now() + ms;
        while (Now() < until)
        {
            unsigned char b[256];
            const unsigned n = modem.Read(b, sizeof b);
            got.append(reinterpret_cast<char *>(b), n);
            if (!text.empty() && got.find(text) != std::string::npos) break;
            usleep(1000);
        }
        return got;
    }
};

static int Listen(uint16_t &port)
{
    const int fd = socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(HostEthernet::Loopback);
    bind(fd, reinterpret_cast<sockaddr *>(&a), sizeof a);
    socklen_t size = sizeof a;
    getsockname(fd, reinterpret_cast<sockaddr *>(&a), &size);
    port = ntohs(a.sin_port);
    listen(fd, 4);
    return fd;
}

int main()
{
    uint16_t port = 0;
    const int server = Listen(port);
    // The server: upper case of every line, twice (two calls), then it hangs up.
    std::thread serve([server] {
        for (int call = 0; call < 2; ++call)
        {
            const int c = accept(server, nullptr, nullptr);
            char b[256];
            std::string line;
            ssize_t n;
            bool bye = false;
            while (!bye && (n = recv(c, b, sizeof b, 0)) > 0)
            {
                line.append(b, (size_t)n);
                size_t end;
                while (!bye && (end = line.find('\n')) != std::string::npos)
                {
                    std::string out = line.substr(0, end + 1);
                    line.erase(0, end + 1);
                    for (char &ch : out) ch = (char)toupper((unsigned char)ch);
                    bye = out == "BYE\n";
                    if (!bye) send(c, out.data(), out.size(), 0);
                }
            }
            close(c);
        }
    });

    Terminal t;
    t.modem.Configure(38400);
    t.Type("ATZ\r");
    std::string got = t.Wait("OK");
    Check(got == "ATZ\r\r\nOK\r\n", "ATZ: echo and OK", got);
    t.Type("ATE0 V1 &C1 &D2\r");
    got = t.Wait("OK");
    Check(got.find("OK") != std::string::npos, "ATE0 V1 &C1 &D2: OK", got);
    Check(!(t.modem.Lines() & 0x80), "no carrier before the call");
    t.Type("AT S7=45 S7?\r");
    got = t.Wait("OK");
    Check(got.find("045") != std::string::npos, "S registers: S7=45 reads back", got);

    t.Type("ATD\"127.0.0.1:" + std::to_string(port) + "\"\r");
    got = t.Wait("CONNECT");
    Check(got.find("CONNECT 38400") != std::string::npos, "ATD\"host:port\": CONNECT 38400", got);
    Check((t.modem.Lines() & 0x80) != 0, "carrier while connected");
    t.Type("hello\n");
    got = t.Wait("HELLO\n");
    Check(got == "HELLO\n", "data both ways", got);
    // +++ with a second of quiet on either side.
    usleep(1100 * 1000);
    t.Type("+++");
    got = t.Wait("OK", 3000);
    Check(got.find("OK") != std::string::npos, "+++ returns to command mode", got);
    t.Type("ATO\r");
    got = t.Wait("CONNECT");
    Check(got.find("CONNECT") != std::string::npos, "ATO goes back online", got);
    // The pluses went to the server too, as with a real modem.
    t.Type("again\n");
    got = t.Wait("AGAIN\n");
    Check(got.find("+++AGAIN\n") != std::string::npos, "online again after ATO", got);
    usleep(1100 * 1000);
    t.Type("+++");
    t.Wait("OK", 3000);
    t.Type("ATH\r");
    got = t.Wait("OK");
    Check(got.find("OK") != std::string::npos && !(t.modem.Lines() & 0x80), "ATH hangs up", got);

    // Twelve digits and a port; the server hangs up after BYE.
    t.Type("ATDT127000000001:" + std::to_string(port) + "\r");
    got = t.Wait("CONNECT");
    Check(got.find("CONNECT") != std::string::npos, "ATDT with twelve digits and a port", got);
    t.Type("bye\n");
    got = t.Wait("NO CARRIER");
    Check(got.find("NO CARRIER") != std::string::npos && !(t.modem.Lines() & 0x80), "NO CARRIER when the other side hangs up", got);
    serve.join();
    close(server);

    // A port nobody listens on.
    uint16_t closed = 0;
    close(Listen(closed));
    t.Type("ATDT 127.0.0.1:" + std::to_string(closed) + "\r");
    got = t.Wait("BUSY");
    Check(got.find("BUSY") != std::string::npos, "BUSY for a port nobody listens on", got);
    t.Type("ATV0\r");
    got = t.Wait("0\r");
    Check(got == "0\r", "V0: digits", got);
    t.Type("ATFOO\r");
    got = t.Wait("4\r");
    Check(got == "4\r", "an unknown command: ERROR", got);
    printf("host modem: %s\n", failures ? "FAIL" : "PASS");
    return failures ? 1 : 0;
}
