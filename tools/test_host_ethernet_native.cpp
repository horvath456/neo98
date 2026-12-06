// SPDX-License-Identifier: GPL-2.0-or-later
// tools/host_ethernet.h as a DOS program's TCP/IP stack sees it: frames in,
// frames out, against servers of this host. DHCP, BOOTP, ARP, ICMP echo of the
// router, a name of the host's resolver, UDP and TCP through the router to
// 127.0.0.1 (10.0.2.2 for the machine), TCP with segments the machine loses,
// and a reset for a port nobody listens on.
#include "host_ethernet.h"
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>
#include <vector>

using namespace HostEthernet;

static int failures = 0;
static void Check(bool ok, const char *what)
{
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++failures;
}

static const u8 GuestMac[6] = {0x52, 0x54, 0x00, 0x12, 0x34, 0x56};

struct Guest
{
    Router router{GuestMac};
    u32 ip = GuestAddress;
    u16 id = 1;

    void Ether(const u8 *destination, unsigned type, const std::vector<u8> &payload)
    {
        std::vector<u8> f(14);
        memcpy(f.data(), destination, 6);
        memcpy(f.data() + 6, GuestMac, 6);
        Put16(f.data() + 12, type);
        f.insert(f.end(), payload.begin(), payload.end());
        router.Send(f.data(), (unsigned)f.size());
    }
    void Ip(u32 destination, unsigned protocol, const std::vector<u8> &payload)
    {
        std::vector<u8> p(20);
        p[0] = 0x45;
        Put16(p.data() + 2, 20 + (unsigned)payload.size());
        Put16(p.data() + 4, id++);
        p[8] = 64;
        p[9] = (u8)protocol;
        Put32(p.data() + 12, ip);
        Put32(p.data() + 16, destination);
        Put16(p.data() + 10, Checksum(p.data(), 20));
        p.insert(p.end(), payload.begin(), payload.end());
        Ether(RouterMac, 0x0800, p);
    }
    void Udp(u32 destination, unsigned source_port, unsigned destination_port, const std::vector<u8> &data)
    {
        std::vector<u8> u(8);
        Put16(u.data(), source_port);
        Put16(u.data() + 2, destination_port);
        Put16(u.data() + 4, 8 + (unsigned)data.size());
        u.insert(u.end(), data.begin(), data.end());
        Put16(u.data() + 6, Checksum(u.data(), u.size(), Pseudo(ip, destination, 17, (unsigned)u.size())));
        Ip(destination, 17, u);
    }
    void Tcp(u32 destination, unsigned source_port, unsigned destination_port, u32 sequence, u32 ack, unsigned flags,
             unsigned window, const std::string &data = "", bool mss = false)
    {
        const unsigned header = mss ? 24 : 20;
        std::vector<u8> t(header);
        Put16(t.data(), source_port);
        Put16(t.data() + 2, destination_port);
        Put32(t.data() + 4, sequence);
        Put32(t.data() + 8, ack);
        t[12] = (u8)(header / 4 << 4);
        t[13] = (u8)flags;
        Put16(t.data() + 14, window);
        if (mss) { t[20] = 2; t[21] = 4; Put16(t.data() + 22, 1460); }
        t.insert(t.end(), data.begin(), data.end());
        Put16(t.data() + 16, Checksum(t.data(), t.size(), Pseudo(ip, destination, 6, (unsigned)t.size())));
        Ip(destination, 6, t);
    }
    // The next frame within `ms`, or an empty one.
    std::vector<u8> Next(unsigned ms = 3000)
    {
        const uint64_t until = Now() + ms;
        u8 b[FrameCapacity];
        while (Now() < until)
        {
            if (unsigned n = router.Receive(b, sizeof b)) return std::vector<u8>(b, b + n);
            usleep(500);
        }
        return {};
    }
};

// The IP payload of a frame of `protocol`, checked; empty otherwise.
static std::vector<u8> Payload(const std::vector<u8> &f, unsigned protocol, u32 *source = nullptr)
{
    if (f.size() < 34 || Get16(f.data() + 12) != 0x0800) return {};
    const u8 *p = f.data() + 14;
    if (p[9] != protocol || Checksum(p, 20) != 0) return {};
    const unsigned total = Get16(p + 2);
    if (source) *source = Get32(p + 12);
    std::vector<u8> out(p + 20, p + total);
    if (protocol == 6 && Checksum(out.data(), out.size(), Pseudo(Get32(p + 12), Get32(p + 16), 6, (unsigned)out.size())))
        return {};
    return out;
}

static int Listen(int type, u16 &port)
{
    const int fd = socket(AF_INET, type, 0);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(Loopback);
    bind(fd, reinterpret_cast<sockaddr *>(&a), sizeof a);
    socklen_t size = sizeof a;
    getsockname(fd, reinterpret_cast<sockaddr *>(&a), &size);
    port = ntohs(a.sin_port);
    if (type == SOCK_STREAM) listen(fd, 4);
    return fd;
}

int main()
{
    Guest g;
    // DHCP: DISCOVER, the OFFER of 10.0.2.15 with router and name server.
    {
        std::vector<u8> d(300, 0);
        d[0] = 1; d[1] = 1; d[2] = 6;
        Put32(d.data() + 4, 0x12345678);
        memcpy(d.data() + 28, GuestMac, 6);
        Put32(d.data() + 236, 0x63825363);
        d[240] = 53; d[241] = 1; d[242] = 1; d[243] = 255;
        g.ip = 0;
        g.Udp(0xffffffff, 68, 67, d);
        const auto f = g.Next();
        const auto u = Payload(f, 17);
        bool offer = u.size() > 248 && Get16(u.data()) == 67 && Get16(u.data() + 2) == 68 &&
                     Get32(u.data() + 8 + 4) == 0x12345678 && Get32(u.data() + 8 + 16) == GuestAddress &&
                     !memcmp(f.data(), GuestMac, 6);
        bool router = false, dns = false;
        for (size_t at = 8 + 240; offer && at + 1 < u.size() && u[at] != 255; at += 2 + u[at + 1])
        {
            if (u[at] == 3) router = Get32(u.data() + at + 2) == RouterAddress;
            if (u[at] == 6) dns = Get32(u.data() + at + 2) == NameAddress;
        }
        Check(offer && router && dns, "DHCP: an offer of 10.0.2.15, router 10.0.2.2, name server 10.0.2.3");
        g.ip = GuestAddress;
    }
    // BOOTP: a request without a DHCP message type, as WATTCP asks.
    {
        std::vector<u8> d(300, 0);
        d[0] = 1; d[1] = 1; d[2] = 6;
        Put32(d.data() + 4, 0x2468ace0);
        memcpy(d.data() + 28, GuestMac, 6);
        Put32(d.data() + 236, 0x63825363);
        d[240] = 255;
        g.ip = 0;
        g.Udp(0xffffffff, 68, 67, d);
        const auto u = Payload(g.Next(), 17);
        bool reply = u.size() > 248 && Get16(u.data() + 2) == 68 && u[8] == 2 &&
                     Get32(u.data() + 8 + 4) == 0x2468ace0 && Get32(u.data() + 8 + 16) == GuestAddress;
        bool mask = false, router = false, dns = false, type = false;
        for (size_t at = 8 + 240; reply && at + 1 < u.size() && u[at] != 255; at += 2 + u[at + 1])
        {
            if (u[at] == 1) mask = Get32(u.data() + at + 2) == 0xffffff00;
            if (u[at] == 3) router = Get32(u.data() + at + 2) == RouterAddress;
            if (u[at] == 6) dns = Get32(u.data() + at + 2) == NameAddress;
            if (u[at] == 53) type = true;
        }
        Check(reply && mask && router && dns && !type,
              "BOOTP: a reply of 10.0.2.15 with mask, router and name server, without a DHCP type");
        g.ip = GuestAddress;
    }
    // ARP for the router.
    {
        std::vector<u8> a(28, 0);
        Put16(a.data(), 1); Put16(a.data() + 2, 0x0800); a[4] = 6; a[5] = 4; Put16(a.data() + 6, 1);
        memcpy(a.data() + 8, GuestMac, 6);
        Put32(a.data() + 14, GuestAddress);
        Put32(a.data() + 24, RouterAddress);
        static const u8 all[6] = {0xff, 0xff, 0xff, 0xff, 0xff, 0xff};
        g.Ether(all, 0x0806, a);
        const auto f = g.Next();
        Check(f.size() >= 42 && Get16(f.data() + 12) == 0x0806 && Get16(f.data() + 20) == 2 &&
                  !memcmp(f.data() + 22, RouterMac, 6) && Get32(f.data() + 28) == RouterAddress,
              "ARP: the router answers with its card");
    }
    // ICMP echo of the router.
    {
        std::vector<u8> e = {8, 0, 0, 0, 0x12, 0x34, 0, 1, 'p', 'i', 'n', 'g'};
        Put16(e.data() + 2, Checksum(e.data(), e.size()));
        g.Ip(RouterAddress, 1, e);
        const auto r = Payload(g.Next(), 1);
        Check(r.size() == e.size() && r[0] == 0 && Get16(r.data() + 4) == 0x1234 && Checksum(r.data(), r.size()) == 0,
              "ICMP: the router answers an echo");
    }
    // DNS: localhost is the router for the machine.
    {
        std::vector<u8> q = {0xab, 0xcd, 1, 0, 0, 1, 0, 0, 0, 0, 0, 0, 9, 'l', 'o', 'c', 'a', 'l', 'h', 'o', 's', 't', 0, 0, 1, 0, 1};
        g.Udp(NameAddress, 1053, 53, q);
        const auto u = Payload(g.Next(5000), 17);
        bool answered = u.size() >= 8 + q.size() + 16 && Get16(u.data() + 8) == 0xabcd && (u[10] & 0x80) &&
                        (u[11] & 15) == 0 && Get16(u.data() + 14) >= 1;
        bool router = answered && Get32(u.data() + 8 + q.size() + 12) == RouterAddress;
        Check(answered && router, "DNS: localhost answers 10.0.2.2");
    }
    // UDP to a server of the host.
    {
        u16 port = 0;
        const int server = Listen(SOCK_DGRAM, port);
        std::thread echo([server] {
            u8 b[512];
            sockaddr_in from{};
            socklen_t size = sizeof from;
            const ssize_t n = recvfrom(server, b, sizeof b, 0, reinterpret_cast<sockaddr *>(&from), &size);
            for (ssize_t i = 0; i < n; ++i) b[i] = (u8)toupper(b[i]);
            if (n > 0) sendto(server, b, (size_t)n, 0, reinterpret_cast<sockaddr *>(&from), size);
        });
        g.Udp(RouterAddress, 2000, port, {'u', 'd', 'p'});
        u32 source = 0;
        std::vector<u8> u;
        for (int i = 0; i < 5 && u.empty(); ++i) u = Payload(g.Next(), 17, &source);
        echo.join();
        close(server);
        Check(u.size() == 11 && Get16(u.data()) == port && Get16(u.data() + 2) == 2000 && !memcmp(u.data() + 8, "UDP", 3) &&
                  source == RouterAddress,
              "UDP: through the router to the host and back");
    }
    // TCP: a server of the host that answers a line with 200000 bytes and closes.
    {
        u16 port = 0;
        const int server = Listen(SOCK_STREAM, port);
        std::string expected = "HELLO\r\n";
        for (unsigned i = 0; expected.size() < 200000; ++i) expected += (char)('a' + i % 26);
        std::thread serve([server, expected] {
            const int c = accept(server, nullptr, nullptr);
            char b[16] = {};
            size_t got = 0;
            while (got < 7) { const ssize_t n = recv(c, b + got, 7 - got, 0); if (n <= 0) break; got += (size_t)n; }
            if (!strcmp(b, "hello\r\n")) send(c, expected.data(), expected.size(), 0);
            close(c);
        });
        const unsigned local = 3000;
        u32 seq = 1000, theirs = 0;
        g.Tcp(RouterAddress, local, port, seq, 0, 2, 4096, "", true);
        std::vector<u8> t;
        for (int i = 0; i < 5 && t.empty(); ++i) t = Payload(g.Next(), 6);
        const bool synack = t.size() >= 20 && (t[13] & 0x12) == 0x12 && Get32(t.data() + 8) == seq + 1;
        Check(synack, "TCP: SYN-ACK once the host has connected");
        theirs = Get32(t.data() + 4) + 1;
        seq += 1;
        g.Tcp(RouterAddress, local, port, seq, theirs, 0x10, 4096);
        g.Tcp(RouterAddress, local, port, seq, theirs, 0x18, 4096, "hello\r\n");
        seq += 7;
        std::string received;
        bool fin = false;
        unsigned lost = 0, segments = 0;
        const uint64_t until = Now() + 30000;
        while (!fin && Now() < until)
        {
            const auto s = Payload(g.Next(1000), 6);
            if (s.size() < 20) continue;
            const unsigned header = (s[12] >> 4) * 4;
            const u32 sequence = Get32(s.data() + 4);
            const std::string data(s.begin() + header, s.end());
            // Every seventh segment of data is lost on the way in.
            if (!data.empty() && ++segments % 7 == 0) { ++lost; continue; }
            if (sequence == theirs)
            {
                received += data;
                theirs += (u32)data.size();
                if (s[13] & 1) { theirs += 1; fin = true; }
            }
            g.Tcp(RouterAddress, local, port, seq, theirs, 0x10, 4096);
        }
        Check(received == expected, "TCP: 200000 bytes in order, with every seventh segment lost and sent again");
        Check(fin && lost > 0, "TCP: the host's end comes as FIN");
        g.Tcp(RouterAddress, local, port, seq, theirs, 0x11, 4096);
        bool closed = false;
        for (int i = 0; i < 40 && !closed; ++i)
        {
            g.Next(50);
            closed = g.router.Connections() == 0;
        }
        Check(closed, "TCP: the connection goes once both ends are acknowledged");
        serve.join();
        close(server);
    }
    // TCP to a port nobody listens on: RST.
    {
        u16 port = 0;
        const int gone = Listen(SOCK_STREAM, port);
        close(gone);
        g.Tcp(RouterAddress, 3001, port, 5000, 0, 2, 4096, "", true);
        std::vector<u8> t;
        for (int i = 0; i < 5 && t.empty(); ++i) t = Payload(g.Next(), 6);
        Check(t.size() >= 20 && (t[13] & 4) && Get32(t.data() + 8) == 5001, "TCP: a closed port answers RST");
    }
    printf("host ethernet: %s\n", failures ? "FAIL" : "PASS");
    return failures ? 1 : 0;
}
