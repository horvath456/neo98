// SPDX-License-Identifier: GPL-2.0-or-later
// The network behind the packet driver of a DOS machine
// (tools/dosbox_pure_packet.inc): a router in user mode, as the network of a
// virtual machine behind NAT. A DOS program with its own TCP/IP stack (mTCP,
// Watt-32, a game's own) sends and receives Ethernet frames; this side
// answers them with the sockets of the host, so no privileges, no tap device
// and no capture library are needed:
//   10.0.2.15  the DOS machine, given by DHCP or BOOTP (a fixed address works too)
//   10.0.2.2   the router; a connection to it reaches the host itself
//              (127.0.0.1), every other address goes out to the internet
//   10.0.2.3   the name server: A records by the host's own resolver
// ARP: every address but the machine's own answers with the router's card,
// so addresses set by hand work as well: any address for the machine, any
// router, as name server 10.0.2.x or a real one of the internet.
// TCP: the router ends the machine's connection itself and opens one of the
// host to the same address and port; the bytes go across, with its own
// sequence numbers, window, retransmission and FIN on either side.
// UDP: a socket of the host per port of the machine. ICMP echo: answered by
// the router for its own addresses, through a ping socket of the host for
// others where the host allows one.
// All calls come from the thread of the DOS machine; nothing blocks there:
// names are looked up on threads of their own, sockets do not block.
#pragma once
#include <algorithm>
#include <arpa/inet.h>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <deque>
#include <fcntl.h>
#include <memory>
#include <mutex>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <string>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>
#include <vector>

namespace HostEthernet
{
typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;

constexpr u32 Network = 0x0a000200, Mask = 0xffffff00, RouterAddress = 0x0a000202, NameAddress = 0x0a000203,
              GuestAddress = 0x0a00020f, Loopback = 0x7f000001;
constexpr u8 RouterMac[6] = {0x52, 0x55, 0x0a, 0x00, 0x02, 0x02};
constexpr unsigned FrameCapacity = 1514, Mtu = 1500;

inline u16 Get16(const u8 *p) { return (u16)(p[0] << 8 | p[1]); }
inline u32 Get32(const u8 *p) { return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3]; }
inline void Put16(u8 *p, unsigned v) { p[0] = (u8)(v >> 8); p[1] = (u8)v; }
inline void Put32(u8 *p, u32 v) { p[0] = (u8)(v >> 24); p[1] = (u8)(v >> 16); p[2] = (u8)(v >> 8); p[3] = (u8)v; }

// The ones' complement sum of RFC 1071, folded; `sum` carries a pseudo header.
inline u16 Checksum(const u8 *p, size_t n, u32 sum = 0)
{
    for (; n > 1; p += 2, n -= 2) sum += (u32)(p[0] << 8 | p[1]);
    if (n) sum += (u32)p[0] << 8;
    while (sum >> 16) sum = (sum & 0xffff) + (sum >> 16);
    return (u16)~sum;
}
inline u32 Pseudo(u32 source, u32 destination, unsigned protocol, unsigned length)
{
    return (source >> 16) + (source & 0xffff) + (destination >> 16) + (destination & 0xffff) + protocol + length;
}
inline uint64_t Now()
{
    return (uint64_t)std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::steady_clock::now().time_since_epoch()).count();
}
inline void NonBlocking(int fd)
{
    fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
#ifdef SO_NOSIGPIPE
    int one = 1;
    setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one);
#endif
}
#ifdef MSG_NOSIGNAL
constexpr int SendFlags = MSG_NOSIGNAL;
#else
constexpr int SendFlags = 0;
#endif

// An address of the machine's network as the host reaches it: the router is
// the host itself.
inline u32 Outside(u32 address) { return address == RouterAddress || address == NameAddress ? Loopback : address; }
// An address of the host as the machine sees it.
inline u32 Inside(u32 address) { return (address >> 24) == 127 ? RouterAddress : address; }

// A name looked up on a thread of its own; the router asks whether it is done.
struct Lookup
{
    std::mutex lock;
    bool done = false;
    std::vector<u32> addresses;
};
inline std::shared_ptr<Lookup> Resolve(const std::string &name)
{
    auto lookup = std::make_shared<Lookup>();
    std::thread([lookup, name] {
        std::vector<u32> found;
        addrinfo hints{}, *list = nullptr;
        hints.ai_family = AF_INET;
        hints.ai_socktype = SOCK_STREAM;
        if (!getaddrinfo(name.c_str(), nullptr, &hints, &list))
        {
            for (addrinfo *a = list; a && found.size() < 8; a = a->ai_next)
            {
                const u32 address = ntohl(reinterpret_cast<sockaddr_in *>(a->ai_addr)->sin_addr.s_addr);
                bool seen = false;
                for (u32 f : found) seen |= f == address;
                if (!seen) found.push_back(address);
            }
            freeaddrinfo(list);
        }
        std::lock_guard<std::mutex> guard(lookup->lock);
        lookup->addresses = found;
        lookup->done = true;
    }).detach();
    return lookup;
}

class Router
{
  public:
    explicit Router(const u8 (&guest_mac)[6]) { memcpy(mac, guest_mac, 6); }
    ~Router()
    {
        for (auto &c : tcp) if (c.fd >= 0) close(c.fd);
        for (auto &u : udp) if (u.fd >= 0) close(u.fd);
        if (ping_fd >= 0) close(ping_fd);
    }
    Router(const Router &) = delete;
    Router &operator=(const Router &) = delete;

    // A frame the machine sent.
    void Send(const u8 *frame, unsigned length)
    {
        if (length < 14 || length > FrameCapacity) return;
        // The card of the machine: the frames go back to the address it sends from.
        if (!(frame[6] & 1)) memcpy(mac, frame + 6, 6);
        const unsigned type = Get16(frame + 12);
        if (type == 0x0806) Arp(frame + 14, length - 14);
        else if (type == 0x0800) Ip(frame + 14, length - 14);
    }
    // The next frame for the machine; zero when none waits. Polls the
    // sockets at most once a millisecond.
    unsigned Receive(u8 *out, unsigned capacity)
    {
        const uint64_t now = Now();
        if (now != polled || queue.empty())
        {
            polled = now;
            Poll(now);
        }
        if (queue.empty()) return 0;
        std::vector<u8> frame = std::move(queue.front());
        queue.pop_front();
        const unsigned n = frame.size() < capacity ? (unsigned)frame.size() : capacity;
        memcpy(out, frame.data(), n);
        return n;
    }
    // The open TCP connections, for a test.
    unsigned Connections() const
    {
        unsigned n = 0;
        for (auto &c : tcp) n += c.fd >= 0;
        return n;
    }

  private:
    u8 mac[6];
    std::deque<std::vector<u8>> queue;
    uint64_t polled = 0;
    u16 ip_id = 1;
    u32 guest_ip = GuestAddress; // the address the machine sends from, once it has one

    // ---- frames to the machine -----------------------------------------
    void Ether(const u8 *destination, unsigned type, const u8 *payload, unsigned length)
    {
        if (queue.size() > 512) queue.pop_front();
        std::vector<u8> f(14 + length);
        memcpy(f.data(), destination, 6);
        memcpy(f.data() + 6, RouterMac, 6);
        Put16(f.data() + 12, type);
        memcpy(f.data() + 14, payload, length);
        // The shortest Ethernet frame is 60 bytes without its checksum.
        if (f.size() < 60) f.resize(60, 0);
        queue.push_back(std::move(f));
    }
    void IpOut(u32 source, u32 destination, unsigned protocol, const u8 *payload, unsigned length,
               const u8 *to_mac = nullptr)
    {
        u8 p[Mtu];
        if (length + 20 > sizeof p) return;
        memset(p, 0, 20);
        p[0] = 0x45;
        Put16(p + 2, 20 + length);
        Put16(p + 4, ip_id++);
        p[8] = 64;
        p[9] = (u8)protocol;
        Put32(p + 12, source);
        Put32(p + 16, destination);
        Put16(p + 10, Checksum(p, 20));
        memcpy(p + 20, payload, length);
        Ether(to_mac ? to_mac : mac, 0x0800, p, 20 + length);
    }
    void UdpOut(u32 source, unsigned source_port, u32 destination, unsigned destination_port, const u8 *data,
                unsigned length, const u8 *to_mac = nullptr)
    {
        u8 u[Mtu];
        if (length + 28 > sizeof u) return;
        Put16(u, source_port);
        Put16(u + 2, destination_port);
        Put16(u + 4, 8 + length);
        Put16(u + 6, 0);
        memcpy(u + 8, data, length);
        u16 sum = Checksum(u, 8 + length, Pseudo(source, destination, 17, 8 + length));
        Put16(u + 6, sum ? sum : 0xffff);
        IpOut(source, destination, 17, u, 8 + length, to_mac);
    }

    // ---- ARP ------------------------------------------------------------
    void Arp(const u8 *a, unsigned n)
    {
        if (n < 28 || Get16(a) != 1 || Get16(a + 2) != 0x0800 || Get16(a + 6) != 1) return;
        const u32 sender = Get32(a + 14), target = Get32(a + 24);
        // A probe for the machine's own address, or a request for it, is the
        // machine's business.
        if (target == sender || !target || (sender && target == guest_ip && sender != guest_ip)) return;
        u8 r[28];
        Put16(r, 1);
        Put16(r + 2, 0x0800);
        r[4] = 6;
        r[5] = 4;
        Put16(r + 6, 2);
        memcpy(r + 8, RouterMac, 6);
        Put32(r + 14, target);
        memcpy(r + 18, a + 8, 6);
        Put32(r + 24, sender);
        Ether(a + 8, 0x0806, r, 28);
    }

    // ---- IP -------------------------------------------------------------
    void Ip(const u8 *p, unsigned n)
    {
        if (n < 20 || (p[0] >> 4) != 4) return;
        const unsigned header = (p[0] & 15) * 4, total = Get16(p + 2);
        if (header < 20 || total < header || total > n) return;
        // Fragments: none of the programs this is for sends them.
        if ((Get16(p + 6) & 0x3fff) != 0) return;
        const u32 source = Get32(p + 12), destination = Get32(p + 16);
        const u8 *data = p + header;
        const unsigned length = total - header;
        if (source && source != 0xffffffff) guest_ip = source;
        switch (p[9])
        {
        case 1: Icmp(source, destination, data, length); break;
        case 6: Tcp(source, destination, data, length); break;
        case 17: Udp(source, destination, data, length); break;
        }
    }

    // ---- ICMP echo ------------------------------------------------------
    int ping_fd = -2; // -2: not tried yet, -1: the host refuses one
    struct PingWait
    {
        u16 id, sequence;
        u32 guest, destination;
        uint64_t at;
    };
    std::deque<PingWait> pings;
    void Icmp(u32 source, u32 destination, const u8 *d, unsigned n)
    {
        if (n < 8 || d[0] != 8) return;
        if ((destination & Mask) == Network)
        {
            if (destination != RouterAddress && destination != NameAddress) return;
            std::vector<u8> r(d, d + n);
            r[0] = 0;
            Put16(r.data() + 2, 0);
            Put16(r.data() + 2, Checksum(r.data(), n));
            IpOut(destination, source, 1, r.data(), n);
            return;
        }
        if (ping_fd == -2)
        {
            ping_fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_ICMP);
            if (ping_fd >= 0) NonBlocking(ping_fd);
        }
        if (ping_fd < 0) return;
        sockaddr_in to{};
        to.sin_family = AF_INET;
        to.sin_addr.s_addr = htonl(destination);
        if (sendto(ping_fd, d, n, SendFlags, reinterpret_cast<sockaddr *>(&to), sizeof to) < 0) return;
        if (pings.size() > 32) pings.pop_front();
        pings.push_back({Get16(d + 4), Get16(d + 6), source, destination, Now()});
    }
    void PollPing(uint64_t now)
    {
        while (!pings.empty() && now - pings.front().at > 10000) pings.pop_front();
        if (ping_fd < 0) return;
        u8 b[Mtu];
        sockaddr_in from{};
        socklen_t from_length = sizeof from;
        ssize_t got;
        while ((got = recvfrom(ping_fd, b, sizeof b, 0, reinterpret_cast<sockaddr *>(&from), &from_length)) > 0)
        {
            u8 *icmp = b;
            size_t n = (size_t)got;
            // macOS hands the IP header with it, Linux does not.
            if (n >= 20 && (b[0] >> 4) == 4) { const size_t h = (b[0] & 15) * 4; icmp += h; n -= h; }
            if (n < 8 || icmp[0] != 0) continue;
            const u32 who = ntohl(from.sin_addr.s_addr);
            const u16 sequence = Get16(icmp + 6);
            for (auto it = pings.begin(); it != pings.end(); ++it)
            {
                if (it->destination != who || it->sequence != sequence) continue;
                // The host may have put its own identifier in.
                Put16(icmp + 4, it->id);
                Put16(icmp + 2, 0);
                Put16(icmp + 2, Checksum(icmp, n));
                IpOut(who, it->guest, 1, icmp, (unsigned)n);
                pings.erase(it);
                break;
            }
            from_length = sizeof from;
        }
    }

    // ---- UDP, DHCP, DNS ---------------------------------------------------
    struct UdpFlow
    {
        int fd = -1;
        u16 port = 0; // of the machine
        uint64_t used = 0;
    };
    std::vector<UdpFlow> udp;
    struct DnsWait
    {
        std::shared_ptr<Lookup> lookup;
        std::vector<u8> query; // the question as it came, header included
        unsigned question_end = 0;
        u32 guest, server;
        u16 port;
        uint64_t at;
    };
    std::deque<DnsWait> dns;

    void Udp(u32 source, u32 destination, const u8 *u, unsigned n)
    {
        if (n < 8) return;
        const unsigned source_port = Get16(u), destination_port = Get16(u + 2), length = Get16(u + 4);
        if (length < 8 || length > n) return;
        const u8 *data = u + 8;
        const unsigned size = length - 8;
        if (destination_port == 67) { Dhcp(data, size); return; }
        // A name server of the machine's own network, whichever address of it
        // a program was given by hand, is the router's.
        if (destination_port == 53 && (destination & Mask) == Network && destination != guest_ip)
        {
            Dns(source, destination, source_port, data, size);
            return;
        }
        if ((destination & Mask) == Network && destination != RouterAddress) return;
        if (destination == 0xffffffff) return;
        UdpFlow *flow = nullptr;
        for (auto &f : udp) if (f.fd >= 0 && f.port == source_port) flow = &f;
        if (!flow)
        {
            UdpFlow f;
            f.fd = socket(AF_INET, SOCK_DGRAM, 0);
            if (f.fd < 0) return;
            NonBlocking(f.fd);
            f.port = (u16)source_port;
            if (udp.size() >= 64)
            {
                // The oldest goes.
                auto oldest = udp.begin();
                for (auto it = udp.begin(); it != udp.end(); ++it) if (it->used < oldest->used) oldest = it;
                close(oldest->fd);
                udp.erase(oldest);
            }
            udp.push_back(f);
            flow = &udp.back();
        }
        flow->used = Now();
        sockaddr_in to{};
        to.sin_family = AF_INET;
        to.sin_port = htons((u16)destination_port);
        to.sin_addr.s_addr = htonl(Outside(destination));
        sendto(flow->fd, data, size, SendFlags, reinterpret_cast<sockaddr *>(&to), sizeof to);
    }
    void PollUdp(uint64_t now)
    {
        for (size_t i = 0; i < udp.size();)
        {
            UdpFlow &f = udp[i];
            u8 b[Mtu - 28];
            sockaddr_in from{};
            socklen_t from_length = sizeof from;
            ssize_t got;
            while ((got = recvfrom(f.fd, b, sizeof b, 0, reinterpret_cast<sockaddr *>(&from), &from_length)) >= 0)
            {
                f.used = now;
                UdpOut(Inside(ntohl(from.sin_addr.s_addr)), ntohs(from.sin_port), guest_ip, f.port, b, (unsigned)got);
                from_length = sizeof from;
            }
            if (now - f.used > 120000)
            {
                close(f.fd);
                udp.erase(udp.begin() + (long)i);
                continue;
            }
            ++i;
        }
    }

    void Dhcp(const u8 *d, unsigned n)
    {
        if (n < 236 || d[0] != 1) return;
        const bool vendor = n >= 240 && Get32(d + 236) == 0x63825363;
        unsigned type = 0;
        for (unsigned at = 240; vendor && at < n && d[at] != 255;)
        {
            if (d[at] == 0) { ++at; continue; }
            if (at + 1 >= n || at + 2 + d[at + 1] > n) break;
            if (d[at] == 53 && d[at + 1] >= 1) type = d[at + 2];
            at += 2 + d[at + 1];
        }
        // DISCOVER gets an OFFER, REQUEST and INFORM an ACK. A request
        // without a message type is BOOTP, as the WATTCP of Arachne and
        // other programs of the time asks, and its reply has none either.
        // The address is always the same one.
        unsigned answer = type == 1 ? 2 : (type == 3 || type == 8) ? 5 : 0;
        if (type && !answer) return;
        u8 r[300] = {};
        r[0] = 2;
        r[1] = 1;
        r[2] = 6;
        memcpy(r + 4, d + 4, 4);   // xid
        memcpy(r + 10, d + 10, 2); // flags
        if (type != 8) Put32(r + 16, GuestAddress);
        else memcpy(r + 12, d + 12, 4);
        Put32(r + 20, RouterAddress);
        memcpy(r + 28, d + 28, 16); // chaddr
        Put32(r + 236, 0x63825363);
        unsigned at = 240;
        auto option = [&](unsigned code, unsigned length, const u8 *value) {
            r[at++] = (u8)code;
            r[at++] = (u8)length;
            memcpy(r + at, value, length);
            at += length;
        };
        u8 v[4];
        if (answer)
        {
            v[0] = (u8)answer;
            option(53, 1, v);
            Put32(v, RouterAddress);
            option(54, 4, v);
            if (type != 8)
            {
                Put32(v, 86400);
                option(51, 4, v);
            }
        }
        Put32(v, Mask);
        option(1, 4, v);
        Put32(v, RouterAddress);
        option(3, 4, v);
        Put32(v, NameAddress);
        option(6, 4, v);
        r[at++] = 255;
        static const u8 broadcast[6] = {0xff, 0xff, 0xff, 0xff, 0xff, 0xff};
        // To the card that asked, the address for all: the machine has none yet.
        UdpOut(RouterAddress, 67, 0xffffffff, 68, r, sizeof r, (d[10] & 0x80) ? broadcast : d + 28);
        if (type != 8) guest_ip = GuestAddress;
    }

    void Dns(u32 guest, u32 server, unsigned port, const u8 *q, unsigned n)
    {
        if (n < 12 || n > 512 || (q[2] & 0x80) || Get16(q + 4) != 1) return;
        // The name of the one question.
        std::string name;
        unsigned at = 12;
        while (at < n && q[at])
        {
            const unsigned label = q[at];
            if (label > 63 || at + 1 + label > n) return;
            if (!name.empty()) name += '.';
            name.append(reinterpret_cast<const char *>(q + at + 1), label);
            at += 1 + label;
        }
        if (at + 5 > n) return;
        const unsigned type = Get16(q + at + 1), klass = Get16(q + at + 3);
        DnsWait w;
        w.query.assign(q, q + at + 5);
        w.question_end = at + 5;
        w.guest = guest;
        w.server = server;
        w.port = (u16)port;
        w.at = Now();
        // An address record of the internet class is looked up; any other
        // question has no answer here.
        if (type == 1 && klass == 1 && !name.empty()) w.lookup = Resolve(name);
        if (dns.size() > 32) dns.pop_front();
        dns.push_back(std::move(w));
    }
    void PollDns(uint64_t now)
    {
        for (auto it = dns.begin(); it != dns.end();)
        {
            bool done = !it->lookup;
            std::vector<u32> addresses;
            if (it->lookup)
            {
                std::lock_guard<std::mutex> guard(it->lookup->lock);
                done = it->lookup->done;
                addresses = it->lookup->addresses;
            }
            const bool late = now - it->at > 15000;
            if (!done && !late) { ++it; continue; }
            std::vector<u8> r(it->query);
            r[2] = (u8)(0x80 | (r[2] & 0x01)); // QR, RD as asked
            r[3] = 0x80;                       // RA
            if (it->lookup && (late || addresses.empty())) r[3] |= late ? 2 : 3; // SERVFAIL, NXDOMAIN
            Put16(r.data() + 6, done && !late ? (unsigned)addresses.size() : 0u);
            Put16(r.data() + 8, 0);
            Put16(r.data() + 10, 0);
            r.resize(it->question_end);
            if (done && !late)
                for (u32 address : addresses)
                {
                    const u8 answer[16] = {0xc0, 0x0c, 0, 1, 0, 1, 0, 0, 0, 60, 0, 4};
                    r.insert(r.end(), answer, answer + 12);
                    u8 a[4];
                    Put32(a, Inside(address));
                    r.insert(r.end(), a, a + 4);
                }
            UdpOut(it->server, 53, it->guest, it->port, r.data(), (unsigned)r.size());
            it = dns.erase(it);
        }
    }

    // ---- TCP --------------------------------------------------------------
    enum : u8 { Fin = 1, Syn = 2, Rst = 4, Psh = 8, Ack = 16 };
    enum State { Connecting, SynSent, Open, Closed };
    struct Connection
    {
        int fd = -1;
        State state = Connecting;
        u32 guest = 0, remote = 0;
        u16 guest_port = 0, remote_port = 0;
        u32 snd_una = 0, snd_nxt = 0; // ours, in the machine's view
        u32 rcv_nxt = 0;              // the next byte of the machine
        unsigned window = 0;          // the machine's window
        unsigned mss = 536;
        std::deque<u8> to_guest;      // from snd_una on, sent or not
        std::vector<u8> to_host;      // the machine's bytes the host socket has not taken
        bool host_eof = false, fin_sent = false, guest_fin = false, host_shut = false;
        uint64_t sent_at = 0, touched = 0;
        unsigned rto = 400;
    };
    std::vector<Connection> tcp;
    static constexpr unsigned HostBuffer = 32768, GuestBuffer = 65535;

    void Segment(Connection &c, u32 sequence, unsigned flags, const u8 *data, unsigned length)
    {
        u8 t[Mtu];
        const unsigned header = (flags & Syn) ? 24 : 20;
        if (header + length + 20 > sizeof t) return;
        Put16(t, c.remote_port);
        Put16(t + 2, c.guest_port);
        Put32(t + 4, sequence);
        Put32(t + 8, (flags & Ack) ? c.rcv_nxt : 0);
        t[12] = (u8)(header / 4 << 4);
        t[13] = (u8)flags;
        const size_t room = HostBuffer - std::min<size_t>(c.to_host.size(), HostBuffer);
        Put16(t + 14, (unsigned)std::min<size_t>(room, 65535));
        Put16(t + 16, 0);
        Put16(t + 18, 0);
        if (flags & Syn)
        {
            t[20] = 2;
            t[21] = 4;
            Put16(t + 22, Mtu - 40);
        }
        if (length) memcpy(t + header, data, length);
        Put16(t + 16, Checksum(t, header + length, Pseudo(c.remote, c.guest, 6, header + length)));
        IpOut(c.remote, c.guest, 6, t, header + length);
    }
    void Reset(u32 source, u32 destination, unsigned source_port, unsigned destination_port, u32 sequence, u32 ack,
               bool with_ack)
    {
        Connection c;
        c.remote = source;
        c.guest = destination;
        c.remote_port = (u16)source_port;
        c.guest_port = (u16)destination_port;
        c.rcv_nxt = ack;
        Segment(c, sequence, Rst | (with_ack ? Ack : 0), nullptr, 0);
    }
    Connection *Find(u32 guest, unsigned guest_port, u32 remote, unsigned remote_port)
    {
        for (auto &c : tcp)
            if (c.fd >= 0 && c.guest == guest && c.guest_port == guest_port && c.remote == remote &&
                c.remote_port == remote_port)
                return &c;
        return nullptr;
    }
    void Drop(Connection &c)
    {
        if (c.fd >= 0) close(c.fd);
        c.fd = -1;
        c.state = Closed;
    }
    void Tcp(u32 source, u32 destination, const u8 *t, unsigned n)
    {
        if (n < 20) return;
        const unsigned header = (t[12] >> 4) * 4;
        if (header < 20 || header > n) return;
        const unsigned source_port = Get16(t), destination_port = Get16(t + 2), flags = t[13];
        const u32 sequence = Get32(t + 4), ack = Get32(t + 8);
        const unsigned window = Get16(t + 14);
        const u8 *data = t + header;
        unsigned length = n - header;
        Connection *c = Find(source, source_port, destination, destination_port);
        if (flags & Rst)
        {
            if (c) Drop(*c);
            return;
        }
        if (!c)
        {
            if ((flags & (Syn | Ack)) != Syn)
            {
                // Nothing of ours: tell the machine so.
                const unsigned used = length + ((flags & Syn) ? 1 : 0) + ((flags & Fin) ? 1 : 0);
                if (flags & Ack) Reset(destination, source, destination_port, source_port, ack, 0, false);
                else Reset(destination, source, destination_port, source_port, 0, sequence + used, true);
                return;
            }
            if ((destination & Mask) == Network && destination != RouterAddress)
            {
                Reset(destination, source, destination_port, source_port, 0, sequence + 1, true);
                return;
            }
            Connection fresh;
            fresh.guest = source;
            fresh.remote = destination;
            fresh.guest_port = (u16)source_port;
            fresh.remote_port = (u16)destination_port;
            fresh.rcv_nxt = sequence + 1;
            fresh.snd_una = fresh.snd_nxt = (u32)(Now() * 2654435761u) ^ (u32)(source_port << 16 | destination_port);
            fresh.window = window;
            fresh.touched = Now();
            for (unsigned at = 20; at + 1 < header;)
            {
                const unsigned kind = t[at];
                if (kind == 0) break;
                if (kind == 1) { ++at; continue; }
                const unsigned size = t[at + 1];
                if (size < 2 || at + size > header) break;
                if (kind == 2 && size == 4) fresh.mss = std::max(64u, std::min<unsigned>(Get16(t + at + 2), Mtu - 40));
                at += size;
            }
            fresh.fd = socket(AF_INET, SOCK_STREAM, 0);
            if (fresh.fd < 0)
            {
                Reset(destination, source, destination_port, source_port, 0, sequence + 1, true);
                return;
            }
            NonBlocking(fresh.fd);
            int one = 1;
            setsockopt(fresh.fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
            sockaddr_in to{};
            to.sin_family = AF_INET;
            to.sin_port = htons((u16)destination_port);
            to.sin_addr.s_addr = htonl(Outside(destination));
            if (connect(fresh.fd, reinterpret_cast<sockaddr *>(&to), sizeof to) < 0 && errno != EINPROGRESS)
            {
                close(fresh.fd);
                Reset(destination, source, destination_port, source_port, 0, sequence + 1, true);
                return;
            }
            // Room for it: a closed entry, or a new one up to 64.
            for (auto &old : tcp)
                if (old.fd < 0) { old = std::move(fresh); return; }
            if (tcp.size() >= 64)
            {
                close(fresh.fd);
                Reset(destination, source, destination_port, source_port, 0, sequence + 1, true);
                return;
            }
            tcp.push_back(std::move(fresh));
            return;
        }
        c->touched = Now();
        if (flags & Syn)
        {
            // The machine asks again: answer again once the host is through.
            if (c->state == SynSent) Segment(*c, c->snd_una, Syn | Ack, nullptr, 0);
            return;
        }
        if (!(flags & Ack)) return;
        c->window = window;
        // What the machine has of ours.
        const u32 acked = ack - c->snd_una, flight = c->snd_nxt - c->snd_una;
        if (acked && acked <= flight)
        {
            if (c->state == SynSent)
            {
                c->state = Open;
                c->snd_una += 1;
            }
            else
            {
                const u32 bytes = std::min<u32>(acked, (u32)c->to_guest.size());
                c->to_guest.erase(c->to_guest.begin(), c->to_guest.begin() + bytes);
                c->snd_una += acked;
            }
            c->rto = 400;
            c->sent_at = Now();
        }
        if (c->state == SynSent) return;
        // The machine's bytes, in order.
        bool answer = false;
        if (length || (flags & Fin))
        {
            if (sequence != c->rcv_nxt || c->guest_fin)
            {
                // A repeat or a gap: say where we are.
                Segment(*c, c->snd_nxt, Ack, nullptr, 0);
                return;
            }
            const size_t room = HostBuffer - std::min<size_t>(c->to_host.size(), HostBuffer);
            const unsigned take = (unsigned)std::min<size_t>(length, room);
            c->to_host.insert(c->to_host.end(), data, data + take);
            c->rcv_nxt += take;
            if (take == length && (flags & Fin))
            {
                c->guest_fin = true;
                c->rcv_nxt += 1;
            }
            answer = true;
        }
        Flush(*c);
        if (answer) Segment(*c, c->snd_nxt, Ack, nullptr, 0);
        Output(*c, Now());
    }
    // The machine's bytes to the host.
    void Flush(Connection &c)
    {
        while (!c.to_host.empty() && c.fd >= 0 && c.state == Open)
        {
            const ssize_t put = send(c.fd, c.to_host.data(), c.to_host.size(), SendFlags);
            if (put <= 0)
            {
                if (put < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) break;
                Reset(c.remote, c.guest, c.remote_port, c.guest_port, c.snd_nxt, c.rcv_nxt, true);
                Drop(c);
                return;
            }
            c.to_host.erase(c.to_host.begin(), c.to_host.begin() + put);
        }
        if (c.to_host.empty() && c.guest_fin && !c.host_shut && c.fd >= 0)
        {
            shutdown(c.fd, SHUT_WR);
            c.host_shut = true;
        }
    }
    // The host's bytes to the machine, as far as its window goes.
    void Output(Connection &c, uint64_t now)
    {
        if (c.state != Open) return;
        unsigned frames = 0;
        for (;;)
        {
            const u32 flight = c.snd_nxt - c.snd_una;
            const size_t data = c.to_guest.size();
            if (flight < data)
            {
                const u32 room = c.window > flight ? c.window - flight : 0;
                const unsigned length = (unsigned)std::min<size_t>(std::min<size_t>(data - flight, c.mss), room);
                if (!length || frames >= 8) break;
                u8 b[Mtu];
                std::copy(c.to_guest.begin() + flight, c.to_guest.begin() + flight + length, b);
                Segment(c, c.snd_nxt, Ack | Psh, b, length);
                if (c.snd_una == c.snd_nxt) c.sent_at = now;
                c.snd_nxt += length;
                ++frames;
                continue;
            }
            if (c.host_eof && !c.fin_sent && flight == data)
            {
                Segment(c, c.snd_nxt, Fin | Ack, nullptr, 0);
                if (c.snd_una == c.snd_nxt) c.sent_at = now;
                c.snd_nxt += 1;
                c.fin_sent = true;
            }
            break;
        }
    }
    void PollTcp(uint64_t now)
    {
        for (auto &c : tcp)
        {
            if (c.fd < 0) continue;
            if (c.state == Connecting)
            {
                pollfd p{c.fd, POLLOUT, 0};
                if (poll(&p, 1, 0) <= 0)
                {
                    if (now - c.touched > 20000)
                    {
                        Reset(c.remote, c.guest, c.remote_port, c.guest_port, 0, c.rcv_nxt, true);
                        Drop(c);
                    }
                    continue;
                }
                int error = 0;
                socklen_t size = sizeof error;
                getsockopt(c.fd, SOL_SOCKET, SO_ERROR, &error, &size);
                if (error)
                {
                    Reset(c.remote, c.guest, c.remote_port, c.guest_port, 0, c.rcv_nxt, true);
                    Drop(c);
                    continue;
                }
                c.state = SynSent;
                Segment(c, c.snd_una, Syn | Ack, nullptr, 0);
                c.snd_nxt = c.snd_una + 1;
                c.sent_at = now;
                continue;
            }
            if (c.state == SynSent)
            {
                if (now - c.sent_at > c.rto)
                {
                    if (c.rto > 8000) { Drop(c); continue; }
                    Segment(c, c.snd_una, Syn | Ack, nullptr, 0);
                    c.sent_at = now;
                    c.rto *= 2;
                }
                continue;
            }
            Flush(c);
            if (c.fd < 0) continue;
            // From the host, while there is room for it.
            while (!c.host_eof && c.to_guest.size() < GuestBuffer)
            {
                u8 b[8192];
                const size_t want = std::min<size_t>(sizeof b, GuestBuffer - c.to_guest.size());
                const ssize_t got = recv(c.fd, b, want, 0);
                if (got > 0) { c.to_guest.insert(c.to_guest.end(), b, b + got); c.touched = now; continue; }
                if (got == 0) c.host_eof = true;
                else if (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)
                {
                    Reset(c.remote, c.guest, c.remote_port, c.guest_port, c.snd_nxt, c.rcv_nxt, true);
                    Drop(c);
                }
                break;
            }
            if (c.fd < 0) continue;
            // Not acknowledged in time: from the first byte the machine lacks.
            if (c.snd_nxt != c.snd_una && now - c.sent_at > c.rto)
            {
                c.snd_nxt = c.snd_una;
                if (c.fin_sent) c.fin_sent = false;
                c.rto = std::min(c.rto * 2, 6400u);
                c.sent_at = now;
            }
            Output(c, now);
            // A window of nothing: ask now and then whether it has opened.
            if (!c.window && c.to_guest.size() > c.snd_nxt - c.snd_una && now - c.sent_at > 1000)
            {
                Segment(c, c.snd_nxt, Ack, nullptr, 0);
                c.sent_at = now;
            }
            // Both sides have ended and all is acknowledged.
            const bool ours_done = c.fin_sent && c.snd_una == c.snd_nxt;
            if ((ours_done && c.guest_fin) || now - c.touched > 600000) Drop(c);
        }
    }

    void Poll(uint64_t now)
    {
        PollTcp(now);
        PollUdp(now);
        PollDns(now);
        PollPing(now);
    }
};
} // namespace HostEthernet
