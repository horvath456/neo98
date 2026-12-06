// SPDX-License-Identifier: GPL-2.0-or-later
// A Hayes modem on a COM port of a DOS machine that dials the internet: the
// line of tools/dosbox_pure_serial.inc for the port the PIF's Network page
// names (src/x86_pif_options.cpp). A program talks to it as to a modem of
// the time, AT commands in command mode, and the number it dials is a host
// and a port: ATDT bbs.example.org:23, ATD"host:port" (the form of the WiFi
// modems with Zimodem), or twelve digits for an address (ATDT192168001010,
// port 23). CONNECT is a TCP connection of the host to it; the bytes go
// across as they are, without telnet translation. +++ with a second of quiet
// before and after returns to command mode, ATO goes back, ATH, a lost
// DTR (&D2) and the end of the connection hang up (NO CARRIER).
// Answers: OK, CONNECT <rate> (CONNECT alone with X0), NO CARRIER, ERROR,
// BUSY when the host refuses, NO ANSWER when nothing answers or the name is
// unknown; digits with V0, none with Q1. The input lines: CTS and DSR on,
// DCD while connected (always with &C0).
// All calls come from the thread of the DOS machine; the name is looked up
// on a thread of its own, the socket never blocks.
#pragma once
#include "host_ethernet.h"
#include <cctype>
#include <cstdlib>
#include <string>

namespace HostModem
{
using HostEthernet::Now;
typedef unsigned char u8;

class Modem
{
  public:
    Modem() { Reset(); }
    ~Modem() { Hang(); }
    Modem(const Modem &) = delete;
    Modem &operator=(const Modem &) = delete;

    // What the program sends.
    void Write(const u8 *data, unsigned count)
    {
        const uint64_t now = Now();
        for (unsigned i = 0; i < count; ++i) Byte(data[i], now);
        last_input = now;
        Send();
    }
    // What the modem has for the program.
    unsigned Read(u8 *out, unsigned capacity)
    {
        Poll();
        unsigned n = 0;
        while (n < capacity && !to_program.empty())
        {
            out[n++] = (u8)to_program.front();
            to_program.erase(to_program.begin());
        }
        return n;
    }
    // CTS, DSR, RI and DCD as src/comm_host.h numbers them.
    unsigned Lines()
    {
        Poll();
        return 0x10 | 0x20 | ((connected || !carrier_follows) ? 0x80 : 0);
    }
    void Control(bool dtr, bool, bool)
    {
        if (dtr_seen && !dtr && dtr_hangs && (connected || state == Dialing))
        {
            Hang();
            Result(3);
        }
        dtr_seen |= dtr;
    }
    void Configure(unsigned baud) { rate = baud; }

  private:
    enum State { Command, Dialing, Online };
    State state = Command;
    int fd = -1;
    bool connected = false;
    std::string line, last_line, to_program, to_remote;
    // Settings: echo, words, quiet, extended answers, the S registers, &C and &D.
    bool echo = true, words = true, quiet = false, carrier_follows = true, dtr_hangs = true, dtr_seen = false;
    unsigned extended = 4, rate = 9600;
    u8 s[64] = {};
    // +++: when the last byte came, how many pluses since a pause.
    uint64_t last_input = 0, plus_at = 0;
    unsigned pluses = 0;
    // Dialing: the name, its lookup, the port and since when.
    std::shared_ptr<HostEthernet::Lookup> lookup;
    std::vector<uint32_t> addresses;
    unsigned dial_port = 23, tried = 0;
    uint64_t dial_at = 0;

    void Reset()
    {
        Hang();
        Defaults();
    }
    void Defaults()
    {
        echo = words = carrier_follows = dtr_hangs = true;
        quiet = false;
        extended = 4;
        memset(s, 0, sizeof s);
        s[2] = '+';
        s[3] = '\r';
        s[4] = '\n';
        s[5] = 8;
        s[12] = 50;
    }
    void Hang()
    {
        if (fd >= 0) close(fd);
        fd = -1;
        connected = false;
        lookup.reset();
        state = Command;
        to_remote.clear();
        pluses = 0;
    }
    // A result code by its number: 0 OK, 1 CONNECT, 3 NO CARRIER, 4 ERROR,
    // 7 BUSY, 8 NO ANSWER.
    void Result(unsigned code)
    {
        if (quiet) return;
        static const char *const text[] = {"OK", "CONNECT", "RING", "NO CARRIER", "ERROR", "", "NO DIALTONE", "BUSY", "NO ANSWER"};
        if (!words)
        {
            to_program += (char)('0' + code);
            to_program += (char)s[3];
            return;
        }
        std::string word = text[code];
        if (code == 1 && extended) word += " " + std::to_string(rate);
        to_program += (char)s[3];
        to_program += (char)s[4];
        to_program += word;
        to_program += (char)s[3];
        to_program += (char)s[4];
    }
    void Info(const std::string &text)
    {
        to_program += (char)s[3];
        to_program += (char)s[4];
        to_program += text;
    }

    void Byte(u8 c, uint64_t now)
    {
        if (state == Online)
        {
            // +++ after a pause of the guard time; the pause after it is
            // waited for in Poll.
            const uint64_t guard = s[12] * 20ull;
            if (c == s[2] && s[2] < 128 && (pluses ? now - plus_at < guard + 50 : now - last_input >= guard))
            {
                ++pluses;
                plus_at = now;
            }
            else pluses = 0;
            to_remote += (char)c;
            return;
        }
        if (state == Dialing)
        {
            // A key while it dials gives up.
            Hang();
            Result(3);
            return;
        }
        if (echo) to_program += (char)c;
        if (c == s[3])
        {
            std::string command = line;
            line.clear();
            Execute(command);
            return;
        }
        if (c == s[5] || c == 127)
        {
            if (!line.empty()) line.pop_back();
            return;
        }
        if (c == '\n' || c < 32) return;
        line += (char)c;
        // A/ repeats the last command at once.
        if (line.size() >= 2 && toupper((u8)line[line.size() - 2]) == 'A' && line.back() == '/')
        {
            line.clear();
            if (echo) to_program += (char)s[3];
            Execute(last_line);
        }
    }

    static unsigned Number(const std::string &t, size_t &at)
    {
        unsigned n = 0;
        while (at < t.size() && isdigit((u8)t[at])) n = n * 10 + (unsigned)(t[at++] - '0');
        return n;
    }
    void Execute(const std::string &raw)
    {
        // Whatever comes before AT is noise of the line.
        size_t start = 0;
        while (start + 1 < raw.size() && !(toupper((u8)raw[start]) == 'A' && toupper((u8)raw[start + 1]) == 'T')) ++start;
        if (start + 1 >= raw.size()) return;
        last_line = raw.substr(start);
        std::string t;
        for (size_t i = start + 2; i < raw.size(); ++i)
        {
            // The number of ATD keeps its spelling: a host name is not upper
            // case. &D is a setting.
            if (toupper((u8)raw[i]) == 'D' && (t.empty() || t.back() != '&'))
            {
                t += 'D';
                t.append(raw, i + 1, std::string::npos);
                break;
            }
            if (raw[i] != ' ') t += (char)toupper((u8)raw[i]);
        }
        size_t at = 0;
        while (at < t.size())
        {
            const char c = t[at++];
            switch (c)
            {
            case 'Z': Reset(); Number(t, at); break;
            case 'E': echo = Number(t, at) != 0; break;
            case 'V': words = Number(t, at) != 0; break;
            case 'Q': quiet = Number(t, at) != 0; break;
            case 'X': extended = Number(t, at); break;
            case 'L': case 'M': case 'B': case 'N': case 'Y': case 'P': case 'T': Number(t, at); break;
            case 'H':
                Number(t, at);
                Hang();
                break;
            case 'I':
            {
                const unsigned n = Number(t, at);
                Info(n == 0 ? "Neo98" : "Neo98 modem: ATDT host:port dials the internet");
                break;
            }
            case 'O':
                Number(t, at);
                if (!connected) { Result(4); return; }
                state = Online;
                pluses = 0;
                Result(1);
                return;
            case 'A':
                // Calls do not come in.
                Result(3);
                return;
            case 'D': Dial(t.substr(at)); return;
            case 'S':
            {
                const unsigned r = Number(t, at);
                if (at < t.size() && t[at] == '=')
                {
                    ++at;
                    const unsigned v = Number(t, at);
                    if (r < sizeof s) s[r] = (u8)v;
                }
                else if (at < t.size() && t[at] == '?')
                {
                    ++at;
                    char v[8];
                    snprintf(v, sizeof v, "%03u", r < sizeof s ? s[r] : 0u);
                    Info(v);
                }
                break;
            }
            case '&':
            {
                if (at >= t.size()) { Result(4); return; }
                const char k = t[at++];
                const unsigned n = Number(t, at);
                if (k == 'C') carrier_follows = n != 0;
                else if (k == 'D') dtr_hangs = n == 2 || n == 3;
                else if (k == 'F') Defaults();
                else if (k == 'V') Info("Neo98 modem");
                break;
            }
            case '\\': case '%':
                if (at < t.size()) ++at;
                Number(t, at);
                break;
            case '+': case '*': case '#':
                // Extended commands of later modems: taken as they are.
                at = t.size();
                break;
            default: Result(4); return;
            }
        }
        Result(0);
    }

    void Dial(std::string number)
    {
        while (!number.empty() && (number.back() == ' ' || number.back() == ';')) number.pop_back();
        size_t at = 0;
        while (at < number.size() && (number[at] == ' ' || toupper((u8)number[at]) == 'T' || toupper((u8)number[at]) == 'P'))
            ++at;
        number = number.substr(at);
        if (!number.empty() && number[0] == '"')
        {
            const size_t end = number.find('"', 1);
            number = number.substr(1, end == std::string::npos ? std::string::npos : end - 1);
        }
        while (!number.empty() && number.back() == ' ') number.pop_back();
        // Host and port: host:port, or "host port".
        std::string host = number;
        dial_port = 23;
        const size_t colon = number.rfind(':'), space = number.rfind(' ');
        const size_t cut = colon != std::string::npos ? colon : space;
        if (cut != std::string::npos && cut + 1 < number.size())
        {
            host = number.substr(0, cut);
            dial_port = (unsigned)atoi(number.c_str() + cut + 1);
        }
        while (!host.empty() && host.back() == ' ') host.pop_back();
        // Twelve digits: an address, three digits each.
        bool digits = host.size() == 12;
        for (char c : host) digits &= isdigit((u8)c) != 0;
        if (digits)
            host = std::to_string(atoi(host.substr(0, 3).c_str())) + "." + std::to_string(atoi(host.substr(3, 3).c_str())) +
                   "." + std::to_string(atoi(host.substr(6, 3).c_str())) + "." + std::to_string(atoi(host.substr(9, 3).c_str()));
        if (host.empty() || !dial_port || dial_port > 65535)
        {
            Result(4);
            return;
        }
        Hang();
        lookup = HostEthernet::Resolve(host);
        addresses.clear();
        tried = 0;
        dial_at = Now();
        state = Dialing;
    }
    // Dialing, the connection and the pause after +++.
    void Poll()
    {
        const uint64_t now = Now();
        if (state == Dialing) PollDial(now);
        if (state == Online && pluses == 3 && now - plus_at >= s[12] * 20ull)
        {
            pluses = 0;
            state = Command;
            Result(0);
        }
        Send();
        if (connected && fd >= 0)
        {
            // What the other side sends waits while the modem is in command mode.
            while (state == Online && to_program.size() < 4096)
            {
                char b[1024];
                const ssize_t got = recv(fd, b, sizeof b, 0);
                if (got > 0) { to_program.append(b, (size_t)got); continue; }
                if (got == 0 || (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR))
                {
                    Hang();
                    Result(3);
                }
                break;
            }
            if (state == Command && fd >= 0)
            {
                char b;
                const ssize_t peek = recv(fd, &b, 1, MSG_PEEK);
                if (peek == 0)
                {
                    Hang();
                    Result(3);
                }
            }
        }
    }
    void PollDial(uint64_t now)
    {
        if (now - dial_at > 30000)
        {
            Hang();
            Result(8);
            return;
        }
        if (lookup)
        {
            {
                std::lock_guard<std::mutex> guard(lookup->lock);
                if (!lookup->done) return;
                addresses = lookup->addresses;
            }
            lookup.reset();
            if (addresses.empty())
            {
                Hang();
                Result(8);
                return;
            }
        }
        if (fd < 0)
        {
            if (tried >= addresses.size())
            {
                Hang();
                Result(7);
                return;
            }
            fd = socket(AF_INET, SOCK_STREAM, 0);
            if (fd < 0) { Hang(); Result(3); return; }
            HostEthernet::NonBlocking(fd);
            int one = 1;
            setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
            sockaddr_in to{};
            to.sin_family = AF_INET;
            to.sin_port = htons((uint16_t)dial_port);
            to.sin_addr.s_addr = htonl(addresses[tried++]);
            if (connect(fd, reinterpret_cast<sockaddr *>(&to), sizeof to) < 0 && errno != EINPROGRESS)
            {
                close(fd);
                fd = -1;
            }
            return;
        }
        pollfd p{fd, POLLOUT, 0};
        if (poll(&p, 1, 0) <= 0) return;
        int error = 0;
        socklen_t size = sizeof error;
        getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &size);
        if (error)
        {
            // The next address, or BUSY once none is left.
            close(fd);
            fd = -1;
            return;
        }
        connected = true;
        state = Online;
        pluses = 0;
        Result(1);
    }
    void Send()
    {
        if (!connected || fd < 0 || to_remote.empty()) return;
        const ssize_t put = send(fd, to_remote.data(), to_remote.size(), HostEthernet::SendFlags);
        if (put > 0) to_remote.erase(0, (size_t)put);
        else if (put < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)
        {
            Hang();
            Result(3);
        }
    }
};
} // namespace HostModem
