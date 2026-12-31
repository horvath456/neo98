// SPDX-License-Identifier: GPL-2.0-or-later
// The screen of the KMS host (tools/neo98_kms.cpp) in a web browser of the
// home network, for a computer without a monitor: NEO98_KMS_WEB=PORT. The page
// shows the guest's picture, plays its sound and sends keyboard, mouse and
// touch back over a WebSocket.
// The guest never waits for the network. A thread of its own compares,
// compresses and sends; the host hands it a picture only when the browser has
// room for one, and pictures in between are left out.
// What a program paints with few colours goes out as it is. Packing a picture
// of a game that way takes a Raspberry Pi Zero 2 W 230 ms and leaves 1 MB, as
// JPEG 16 ms and 100 KB: so tiles like a photo are JPEG while they change, and
// follow as they are once they stand still.
// Whoever knows the key in the address (NEO98_KMS_WEB_KEY, otherwise made at
// the start) sees and controls Windows. The connection is not encrypted: it
// belongs into the home network or an SSH tunnel.
#pragma once
#include "input.h"
#include <algorithm>
#include <arpa/inet.h>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <csetjmp>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <glib.h>
#include <mutex>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <string>
#include <sys/eventfd.h>
#include <sys/random.h>
#include <sys/socket.h>
#include <system_error>
#include <thread>
#include <unistd.h>
#include <vector>
#include <zlib.h>
#ifdef NEO98_WITH_JPEG
#include <jpeglib.h>
#endif
namespace HostKms
{
class Web
{
    // A connection: what came in and is not read yet, what still goes out.
    struct Peer
    {
        int fd = -1;
        std::string in, out;
        size_t out_at = 0;
        bool closing = false;
        void Close() { if (fd >= 0) close(fd); *this = Peer(); }
        bool Receive()
        {
            char bytes[4096];
            for (;;)
            {
                const ssize_t n = recv(fd, bytes, sizeof bytes, MSG_DONTWAIT);
                if (n < 0 && errno == EINTR) continue;
                if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) return true;
                if (n <= 0) return false;
                in.append(bytes, size_t(n));
                if (in.size() > 65536) return false;
            }
        }
        bool Flush()
        {
            while (out_at < out.size())
            {
                const ssize_t n = send(fd, out.data() + out_at, out.size() - out_at, MSG_NOSIGNAL | MSG_DONTWAIT);
                if (n < 0 && errno == EINTR) continue;
                if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) return true;
                if (n <= 0) return false;
                out_at += size_t(n);
            }
            out.clear(); out_at = 0;
            return !closing;
        }
        short Events() const { return short(POLLIN | (out.empty() ? 0 : POLLOUT)); }
    };
    struct Event { enum Kind { Key, Pointer, Wheel } kind; int a, b, c; };
    // Pictures on their way to the browser at a time, and one less on a slow
    // network, where each more is a picture that is seen later.
    static constexpr unsigned Credits = 3, Visitors = 8;
    static constexpr unsigned StillMs = 400, SlowMs = 150;

    int listener = -1, wake = -1;
    std::string key;
    std::thread thread;
    std::atomic<bool> stopping{false}, wants{false};
    bool missed = false;             // host thread: a picture was left out
    std::mutex lock;                 // the picture handed over, and the events
    // The whole picture: the host thread brings the changed bands up to date
    // while the browser waits for a picture (wants), the thread reads it from
    // `fresh` until it wants the next one.
    std::vector<uint32_t> handed;
    unsigned handed_w = 0, handed_h = 0;
    unsigned char handed_bands[256] = {};
    bool handed_whole = false;       // the next one brings every pixel again: `handed` may be anything until then
    bool fresh = false;
    unsigned char pending[256] = {}; // host thread: bands `handed` has not yet
    bool foreign = true;             // host thread: `handed` shows other pixels than the published ones
    std::vector<Event> events;
    // The sound for the browser, 16-bit stereo at 44,100 Hz as it is.
    static constexpr unsigned SoundRate = 44100;
    std::mutex sound_lock;
    std::vector<short> heard;
    std::atomic<bool> listening{false};
    unsigned quiet = 0;              // sound thread: frames of silence so far

    // The rest belongs to the thread.
    std::vector<uint32_t> sent;
    unsigned width = 0, height = 0, sent_w = 0, sent_h = 0, credits = 0;
    // The browser that shows Windows, and the connections that only ask for
    // the page: a browser opens some of those besides.
    Peer viewer;
    std::vector<Peer> visitors;
    bool down[256] = {};
    z_stream packer{};
    std::vector<unsigned char> raw;
    // For every tile of the picture.
    enum : unsigned char { Same, Flat, Photo };
    std::vector<unsigned char> changed, lossy;  // lossy: the browser has it as JPEG
    std::vector<unsigned> touched;              // when it was sent last, in ms
    unsigned across = 0, down_tiles = 0, lossy_tiles = 0;
    std::vector<unsigned> underway;             // when the pictures without an answer left
    unsigned last_picture = 0;                  // when something had changed, in ms
    unsigned lag = 0;                           // ms from sending a picture to the browser's answer
    int best = 85, quality = 85;                // of JPEG; 0: every pixel as it is
    std::string photos;                         // the JPEG pictures of a message
    // One core belongs to Windows.
    static constexpr unsigned MostStrips = 2, StripPixels = 100000;
    unsigned cores = std::clamp(std::thread::hardware_concurrency(), 2u, MostStrips + 1) - 1;
    static unsigned Now()
    {
        return unsigned(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
    }
#ifdef NEO98_WITH_JPEG
    struct Failure { jpeg_error_mgr manager; jmp_buf back; };
    // A part of `sent` behind the others in `out`: x y as 16-bit numbers, the
    // size as a 32-bit one, the file.
    bool Jpeg(unsigned x, unsigned y, unsigned w, unsigned h, std::string &out) const
    {
        jpeg_compress_struct c{};
        Failure failure;
        unsigned char *bytes = nullptr;
        unsigned long size = 0;
        c.err = jpeg_std_error(&failure.manager);
        failure.manager.error_exit = [](j_common_ptr info) { longjmp(reinterpret_cast<Failure *>(info->err)->back, 1); };
        if (setjmp(failure.back)) { jpeg_destroy_compress(&c); free(bytes); return false; }
        jpeg_create_compress(&c);
        jpeg_mem_dest(&c, &bytes, &size);
        c.image_width = w; c.image_height = h;
        c.input_components = 4; c.in_color_space = JCS_EXT_BGRX;
        jpeg_set_defaults(&c);
        jpeg_set_quality(&c, quality, TRUE);
        c.dct_method = JDCT_IFAST;
        jpeg_start_compress(&c, TRUE);
        while (c.next_scanline < h)
        {
            JSAMPROW rows[16];
            unsigned count = 0;
            for (; count < 16 && c.next_scanline + count < h; ++count)
                rows[count] = reinterpret_cast<JSAMPROW>(const_cast<uint32_t *>(&sent[size_t(y + c.next_scanline + count) * width + x]));
            jpeg_write_scanlines(&c, rows, count);
        }
        jpeg_finish_compress(&c);
        jpeg_destroy_compress(&c);
        for (const unsigned v : {x, y}) { out.push_back(char(v)); out.push_back(char(v >> 8)); }
        for (unsigned shift = 0; shift < 32; shift += 8) out.push_back(char(size >> shift));
        out.append(reinterpret_cast<char *>(bytes), size);
        free(bytes);
        return true;
    }
#else
    bool Jpeg(unsigned, unsigned, unsigned, unsigned, std::string &) const { return false; }
#endif

    static const char *Page();

    void Put(Event event) { std::lock_guard<std::mutex> hold(lock); events.push_back(event); }
    void Drop()
    {
        if (viewer.fd < 0) return;
        viewer.Close();
        wants = listening = false;
        // Nothing stays pressed when the browser goes away.
        for (unsigned usage = 0; usage < 256; ++usage)
            if (down[usage]) { down[usage] = false; Put({Event::Key, int(usage), 0, 0}); }
        Put({Event::Pointer, -1, -1, 0});
        credits = 0;
        sent_w = sent_h = 0;
        lossy_tiles = 0;
        underway.clear();
        quality = best;
        lag = 0;
    }
    void Frame(unsigned char kind, const void *data, size_t size)
    {
        std::string &out = viewer.out;
        out.push_back(char(0x80 | kind));
        if (size < 126) out.push_back(char(size));
        else if (size < 65536) { out.push_back(126); out.push_back(char(size >> 8)); out.push_back(char(size)); }
        else
        {
            out.push_back(127);
            for (int shift = 56; shift >= 0; shift -= 8) out.push_back(char(uint64_t(size) >> shift));
        }
        out.append(static_cast<const char *>(data), size);
    }
    static void Answer(Peer &peer, const char *status, const char *type, const std::string &body)
    {
        peer.out += std::string("HTTP/1.1 ") + status + "\r\nContent-Type: " + type + "\r\nContent-Length: " + std::to_string(body.size()) +
               "\r\nCache-Control: no-store\r\nReferrer-Policy: no-referrer\r\nConnection: close\r\n\r\n" + body;
        peer.closing = true;
    }
    static std::string Header(const std::string &text, const char *name)
    {
        const size_t length = strlen(name);
        for (size_t at = text.find("\r\n"); at != std::string::npos; at = text.find("\r\n", at + 2))
            if (!g_ascii_strncasecmp(text.c_str() + at + 2, name, length) && text[at + 2 + length] == ':')
            {
                const size_t from = text.find_first_not_of(' ', at + 3 + length), to = text.find("\r\n", from);
                return from == std::string::npos || to == std::string::npos ? std::string() : text.substr(from, to - from);
            }
        return {};
    }
    // The request of a visitor; true when it is the browser that shows Windows
    // from now on.
    bool Request(Peer &peer)
    {
        const std::string line = peer.in.substr(0, peer.in.find("\r\n"));
        if (line == "GET / HTTP/1.1") { Answer(peer, "200 OK", "text/html; charset=utf-8", Page()); return false; }
        if (line.rfind("GET /ws?", 0)) { Answer(peer, "404 Not Found", "text/plain", "not here\n"); return false; }
        const std::string accept = Header(peer.in, "Sec-WebSocket-Key");
        if (line != "GET /ws?" + key + " HTTP/1.1" || accept.empty())
        { Answer(peer, "403 Forbidden", "text/plain", "wrong key\n"); return false; }
        const std::string joined = accept + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
        guint8 digest[20]; gsize size = sizeof digest;
        GChecksum *sum = g_checksum_new(G_CHECKSUM_SHA1);
        g_checksum_update(sum, reinterpret_cast<const guchar *>(joined.data()), gssize(joined.size()));
        g_checksum_get_digest(sum, digest, &size);
        g_checksum_free(sum);
        gchar *text = g_base64_encode(digest, size);
        peer.out += std::string("HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: ") + text + "\r\n\r\n";
        g_free(text);
        peer.in.erase(0, peer.in.find("\r\n\r\n") + 4);
        return true;
    }
    // What the page sends: 1 usage down, 2 x x y y buttons, 3 notches, 4 (a
    // picture is drawn).
    void Message(const unsigned char *p, size_t n)
    {
        if (n == 3 && p[0] == 1) { down[p[1]] = p[2]; Put({Event::Key, p[1], p[2] != 0, 0}); }
        else if (n == 6 && p[0] == 2) Put({Event::Pointer, p[1] | p[2] << 8, p[3] | p[4] << 8, p[5] & 7});
        else if (n == 2 && p[0] == 3) Put({Event::Wheel, static_cast<signed char>(p[1]), 0, 0});
        else if (n == 1 && p[0] == 4 && credits < Credits)
        {
            ++credits;
            if (underway.empty()) return;
            lag = Now() - underway.front();
            underway.erase(underway.begin());
            // A network that does not keep up gets smaller pictures.
            if (lag > 120) quality = std::max(std::min(best, 40), quality - 8);
            else if (lag < 60) quality = std::min(best, quality + 2);
        }
    }
    bool Messages()
    {
        if (!viewer.Receive()) return false;
        size_t at = 0;
        while (viewer.in.size() - at >= 6)
        {
            auto *p = reinterpret_cast<unsigned char *>(&viewer.in[at]);
            const size_t n = p[1] & 0x7f;
            // The page's messages are masked, whole and short.
            if (!(p[0] & 0x80) || !(p[1] & 0x80) || n > 125) return false;
            if (viewer.in.size() - at < 6 + n) break;
            for (size_t i = 0; i < n; ++i) p[6 + i] ^= p[2 + i % 4];
            const unsigned kind = p[0] & 15;
            if (kind == 8) return false;
            if (kind == 9) Frame(10, p + 6, n);
            if (kind == 2) Message(p + 6, n);
            at += 6 + n;
        }
        viewer.in.erase(0, at);
        return true;
    }
    // Neighbours of the same colour are rare in a photo or a 3D picture.
    bool LikePhoto(unsigned x, unsigned y, unsigned w, unsigned h) const
    {
        unsigned same = 0, all = 0;
        for (unsigned row = 0; row < h; row += 2)
        {
            const uint32_t *p = &handed[size_t(y + row) * width + x];
            for (unsigned i = 1; i < w; ++i) same += !((p[i] ^ p[i - 1]) & 0xffffff);
            all += w - 1;
        }
        return same * 2 < all;
    }
    void SetLossy(size_t tile, bool on)
    {
        lossy_tiles += unsigned(on) - unsigned(lossy[tile]);
        lossy[tile] = on;
    }
    // Tiles beside each other as they are: x y width height as 16-bit
    // numbers, then the pixels as RGBA.
    void Exact(unsigned column, unsigned row, unsigned columns)
    {
        const unsigned x = column * Tile, y = row * Tile, w = std::min(columns * Tile, width - x), h = std::min(Tile, height - y);
        for (const unsigned v : {x, y, w, h}) { raw.push_back((unsigned char)v); raw.push_back((unsigned char)(v >> 8)); }
        size_t at = raw.size();
        raw.resize(at + size_t(w) * h * 4);
        for (unsigned line = y; line < y + h; ++line, at += size_t(w) * 4)
        {
            const uint32_t *from = &sent[size_t(line) * width + x];
            auto *to = reinterpret_cast<uint32_t *>(&raw[at]);
            for (unsigned i = 0; i < w; ++i) to[i] = 0xff000000u | (from[i] & 0xff00) | (from[i] >> 16 & 0xff) | (from[i] & 0xff) << 16;
        }
        for (unsigned i = 0; i < columns; ++i) SetLossy(size_t(row) * across + column + i, false);
    }
    // The JPEG pictures it took. A small processor packs the picture of a game
    // as slowly as the game draws one, and every other would be left out: a
    // large one goes to several cores in strips.
    unsigned Photograph(unsigned column, unsigned row, unsigned columns, unsigned rows, unsigned now)
    {
        const unsigned x = column * Tile, y = row * Tile, w = std::min(columns * Tile, width - x), h = std::min(rows * Tile, height - y);
        const unsigned strips = std::clamp(std::min(rows, w * h / StripPixels), 1u, cores);
        std::string parts[MostStrips];
        bool good[MostStrips] = {};
        std::thread others[MostStrips];
        auto strip = [&](unsigned i) {
            const unsigned from = rows * i / strips * Tile, to = std::min(rows * (i + 1) / strips * Tile, h);
            good[i] = Jpeg(x, y + from, w, to - from, parts[i]);
        };
        for (unsigned i = 1; i < strips; ++i)
            try { others[i] = std::thread(strip, i); }
            catch (const std::system_error &) { strip(i); }
        strip(0);
        for (auto &other : others) if (other.joinable()) other.join();
        for (unsigned i = 0; i < strips; ++i) if (!good[i]) return 0;
        for (unsigned i = 0; i < strips; ++i) photos += parts[i];
        for (unsigned r = row; r < row + rows; ++r)
            for (unsigned c = column; c < column + columns; ++c)
            {
                const size_t tile = size_t(r) * across + c;
                SetLossy(tile, true);
                changed[tile] = Same;
                touched[tile] = now;
            }
        return strips;
    }
    // Up to `most` tiles that are JPEG in the browser and stand still.
    void Sharpen(unsigned most, unsigned now)
    {
        for (unsigned row = 0; row < down_tiles; ++row)
            for (unsigned column = 0; column < across; ++column)
            {
                const size_t tile = size_t(row) * across + column;
                unsigned count = 0;
                while (count < most && column + count < across && lossy[tile + count] && now - touched[tile + count] >= StillMs) ++count;
                if (count) Exact(column, row, count);
                if (!(most -= count) || !lossy_tiles) return;
                column += count;
            }
    }
    // 0 as a 16-bit number, which no picture has for its width, the channels as
    // one, the rate as a 32-bit one, the samples.
    void SendSound()
    {
        std::string message;
        {
            std::lock_guard<std::mutex> hold(sound_lock);
            if (heard.empty()) return;
            const unsigned char head[] = {0, 0, 2, 0, SoundRate & 255, SoundRate >> 8, 0, 0};
            message.assign(reinterpret_cast<const char *>(head), sizeof head);
            message.append(reinterpret_cast<const char *>(heard.data()), heard.size() * sizeof(short));
            heard.clear();
        }
        // On a network that does not keep up sound would only come too late.
        if (viewer.out.size() - viewer.out_at < 500000) Frame(2, message.data(), message.size());
    }
    // The message for the browser: width and height, the number of JPEG
    // pictures, these, and the tiles as they are, packed.
    bool Send(unsigned pictures, unsigned now)
    {
        std::vector<unsigned char> packed(6);
        const unsigned head[] = {width, height, pictures};
        for (unsigned i = 0; i < 3; ++i) { packed[i * 2] = (unsigned char)head[i]; packed[i * 2 + 1] = (unsigned char)(head[i] >> 8); }
        packed.insert(packed.end(), photos.begin(), photos.end());
        if (!raw.empty())
        {
            const size_t start = packed.size();
            packed.resize(start + deflateBound(&packer, uLong(raw.size())));
            deflateReset(&packer);
            packer.next_out = packed.data() + start; packer.avail_out = uInt(packed.size() - start);
            // In pieces, so a click does not wait for a whole picture.
            for (size_t at = 0; at < raw.size();)
            {
                const size_t piece = std::min(raw.size() - at, size_t(256) << 10);
                packer.next_in = raw.data() + at; packer.avail_in = uInt(piece);
                at += piece;
                deflate(&packer, at == raw.size() ? Z_FINISH : Z_NO_FLUSH);
                if (at < raw.size() && !Messages()) return false;
            }
            packed.resize(size_t(packer.next_out - packed.data()));
        }
        --credits;
        underway.push_back(now);
        Frame(2, packed.data(), packed.size());
        return true;
    }
    // What differs from the picture the browser has.
    bool Picture()
    {
        const unsigned now = Now();
        const bool whole = sent_w != width || sent_h != height;
        across = (width + Tile - 1) / Tile; down_tiles = (height + Tile - 1) / Tile;
        const size_t tiles = size_t(across) * down_tiles;
        if (whole)
        {
            sent.assign(size_t(width) * height, 0); sent_w = width; sent_h = height;
            lossy.assign(tiles, 0); touched.assign(tiles, now); lossy_tiles = 0;
        }
        raw.clear();
        photos.clear();
        changed.assign(tiles, whole ? Flat : Same);
        unsigned photo = 0, left = across, right = 0, top = down_tiles, bottom = 0, any = 0;
        for (unsigned row = 0; row < down_tiles; ++row)
        {
            const unsigned y = row * Tile, rows = std::min(Tile, height - y);
            if (!whole && !handed_bands[std::min(row, 255u)]) continue;
            unsigned char *band = &changed[size_t(row) * across];
            // Row by row over the whole width, in the order of the memory:
            // the two pictures are far larger than the cache, and a tile at a
            // time took a quarter of a small processor's work.
            for (unsigned line = y; !whole && line < y + rows; ++line)
            {
                const uint32_t *a = &handed[size_t(line) * width], *b = &sent[size_t(line) * width];
                if (!memcmp(a, b, size_t(width) * 4)) continue;
                for (unsigned x = 0; x < width; x += Tile)
                    if (!band[x / Tile] && memcmp(a + x, b + x, std::min(Tile, width - x) * 4)) band[x / Tile] = Flat;
            }
            for (unsigned column = 0; column < across; ++column)
            {
                if (!band[column]) continue;
                ++any;
                touched[size_t(row) * across + column] = now;
                const unsigned x = column * Tile, w = std::min(Tile, width - x);
                if (quality <= 0 || w < 2 || !LikePhoto(x, y, w, rows)) continue;
                band[column] = Photo;
                ++photo;
                left = std::min(left, column); right = std::max(right, column + 1);
                top = std::min(top, row); bottom = std::max(bottom, row + 1);
            }
            for (unsigned line = y; !handed_whole && line < y + rows; ++line)
                for (unsigned column = 0; column < across;)
                {
                    unsigned end = column;
                    while (end < across && band[end]) ++end;
                    const size_t at = size_t(line) * width + size_t(column) * Tile;
                    if (end > column) memcpy(&sent[at], &handed[at], (std::min(end * Tile, width) - column * Tile) * size_t(4));
                    column = end + 1;
                }
        }
        // Drawn over with the same: nothing to send, the next one may come.
        if (!any) return true;
        if (handed_whole) std::swap(sent, handed);
        last_picture = now;
        unsigned pictures = 0;
        // Each JPEG costs its tables: a few tiles are quicker as they are, and
        // one picture around most of a game is quicker than many.
        if (photo >= 4 && photo * 2 >= (right - left) * (bottom - top)) pictures = Photograph(left, top, right - left, bottom - top, now);
        else if (photo >= 4)
            for (unsigned row = top; row < bottom; ++row)
                for (unsigned column = left; column < right; ++column)
                {
                    auto photos_from = [&](unsigned r) {
                        unsigned count = 0;
                        while (column + count < right && changed[size_t(r) * across + column + count] == Photo) ++count;
                        return count;
                    };
                    const unsigned columns = photos_from(row);
                    if (columns < 2) continue;
                    unsigned rows = 1;
                    while (row + rows < bottom && photos_from(row + rows) >= columns) ++rows;
                    pictures += Photograph(column, row, columns, rows, now);
                }
        for (unsigned row = 0; row < down_tiles; ++row)
            for (unsigned column = 0; column < across;)
            {
                unsigned end = column;
                while (end < across && changed[size_t(row) * across + end]) ++end;
                if (end > column) Exact(column, row, end - column);
                column = end + 1;
            }
        // A few of those that stand still beside what moves.
        Sharpen(6, now);
        return Send(pictures, now);
    }
    bool Room() const { return credits > (lag > SlowMs ? 1u : 0u) && viewer.out.empty(); }
    void Visit(short *events)
    {
        for (size_t i = 0; i < visitors.size(); ++i)
        {
            Peer &peer = visitors[i];
            bool stays = !(events[i] & (POLLIN | POLLHUP | POLLERR)) || peer.Receive();
            if (stays && !peer.closing && peer.in.find("\r\n\r\n") != std::string::npos && Request(peer))
            {
                // The last browser to come has the screen.
                Drop();
                viewer = std::move(peer);
                peer.fd = -1;
                { std::lock_guard<std::mutex> hold(sound_lock); heard.clear(); }
                listening = true;
                credits = Credits;
                stays = false;
            }
            else if (stays) stays = peer.Flush();
            if (!stays) peer.Close();
        }
        visitors.erase(std::remove_if(visitors.begin(), visitors.end(), [](const Peer &p) { return p.fd < 0; }), visitors.end());
    }
    void Run()
    {
        while (!stopping)
        {
            pollfd fds[3 + Visitors] = {{wake, POLLIN, 0}, {listener, POLLIN, 0}, {viewer.fd, viewer.Events(), 0}};
            for (size_t i = 0; i < visitors.size(); ++i) fds[3 + i] = {visitors[i].fd, visitors[i].Events(), 0};
            if (poll(fds, nfds_t(3 + visitors.size()), lossy_tiles ? 100 : -1) < 0)
            {
                if (errno == EINTR) continue;
                return;
            }
            uint64_t count;
            if (fds[0].revents && read(wake, &count, sizeof count) < 0 && errno != EAGAIN) return;
            if ((fds[2].revents & (POLLIN | POLLHUP | POLLERR)) && !Messages()) Drop();
            short events[Visitors] = {};
            for (size_t i = 0; i < visitors.size(); ++i) events[i] = fds[3 + i].revents;
            Visit(events);
            if (fds[1].revents)
            {
                Peer next;
                next.fd = accept4(listener, nullptr, nullptr, SOCK_CLOEXEC | SOCK_NONBLOCK);
                if (next.fd >= 0)
                {
                    const int on = 1;
                    setsockopt(next.fd, IPPROTO_TCP, TCP_NODELAY, &on, sizeof on);
                    if (visitors.size() == Visitors) { visitors.front().Close(); visitors.erase(visitors.begin()); }
                    visitors.push_back(std::move(next));
                }
            }
            if (viewer.fd < 0) continue;
            SendSound();
            if (!viewer.Flush()) { Drop(); continue; }
            if (Room())
            {
                bool got = false;
                {
                    std::lock_guard<std::mutex> hold(lock);
                    if (fresh) { width = handed_w; height = handed_h; fresh = false; got = true; }
                }
                if (got && !Picture()) { Drop(); continue; }
                // Nothing moves any more, though a program may still draw the
                // same again and again: what is JPEG in the browser as it is.
                if (const unsigned now = Now(); lossy_tiles && now - last_picture >= StillMs)
                {
                    raw.clear(); photos.clear();
                    Sharpen(64, now);
                    if (!raw.empty() && !Send(0, now)) { Drop(); continue; }
                }
            }
            if (!viewer.Flush()) { Drop(); continue; }
            if (Room())
            {
                std::lock_guard<std::mutex> hold(lock);
                if (!fresh) wants = true;
            }
        }
    }

  public:
    Web() = default;
    Web(const Web &) = delete;
    Web &operator=(const Web &) = delete;
    ~Web()
    {
        stopping = true;
        if (thread.joinable()) { Wake(); thread.join(); deflateEnd(&packer); }
        viewer.Close();
        for (auto &peer : visitors) peer.Close();
        for (const int fd : {listener, wake}) if (fd >= 0) close(fd);
    }
    void Wake() { const uint64_t one = 1; if (write(wake, &one, sizeof one) < 0) return; }
    static unsigned Port()
    {
        const char *chosen = getenv("NEO98_KMS_WEB");
        const long port = chosen ? strtol(chosen, nullptr, 10) : 0;
        return port > 0 && port < 65536 ? unsigned(port) : 0;
    }
    bool Start(unsigned port, std::string &error)
    {
        if (const char *given = getenv("NEO98_KMS_WEB_KEY")) key = given;
        // NEO98_KMS_WEB_QUALITY: 1 to 100 for JPEG, 0 for none.
        if (const char *given = getenv("NEO98_KMS_WEB_QUALITY")) best = std::clamp(int(strtol(given, nullptr, 10)), 0, 100);
#ifndef NEO98_WITH_JPEG
        best = 0;
#endif
        quality = best;
        if (key.empty())
        {
            unsigned char bytes[12];
            if (getrandom(bytes, sizeof bytes, 0) != ssize_t(sizeof bytes)) { error = "no random numbers"; return false; }
            char text[3];
            for (const unsigned char byte : bytes) { snprintf(text, sizeof text, "%02x", byte); key += text; }
        }
        for (const char c : key)
            if (!g_ascii_isalnum(c)) { error = "NEO98_KMS_WEB_KEY takes letters and digits only"; return false; }
        listener = socket(AF_INET6, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
        wake = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
        const int on = 1, off = 0;
        sockaddr_in6 address{};
        address.sin6_family = AF_INET6; address.sin6_port = htons(uint16_t(port)); address.sin6_addr = in6addr_any;
        if (listener >= 0)
        {
            setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &on, sizeof on);
            setsockopt(listener, IPPROTO_IPV6, IPV6_V6ONLY, &off, sizeof off);
        }
        if (listener < 0 || wake < 0 || bind(listener, reinterpret_cast<sockaddr *>(&address), sizeof address) || listen(listener, 4))
        { error = "port " + std::to_string(port) + ": " + strerror(errno); return false; }
        // The fastest level: the network of a small computer is quicker than
        // a thorough search on its processor.
        if (deflateInit2(&packer, 1, Z_DEFLATED, -15, 9, Z_DEFAULT_STRATEGY) != Z_OK) { error = "zlib"; return false; }
        thread = std::thread([this] { Run(); });
        char host[256] = "localhost";
        gethostname(host, sizeof host - 1);
        fprintf(stderr, "NEO98 KMS web http://%s:%u/#%s\n", host, port, key.c_str());
        return true;
    }
    bool On() const { return listener >= 0; }
    // The thread of the sound: 16-bit stereo at 44,100 Hz (HostAudio::Device).
    void Hear(const short *frames, unsigned count)
    {
        if (!listening) return;
        quiet = std::all_of(frames, frames + size_t(count) * 2, [](short v) { return !v; }) ? quiet + count : 0;
        // Half a second of silence, then none is sent until something plays.
        if (quiet > SoundRate / 2) return;
        {
            std::lock_guard<std::mutex> hold(sound_lock);
            if (heard.size() > SoundRate) heard.clear();
            heard.insert(heard.end(), frames, frames + size_t(count) * 2);
        }
        Wake();
    }
    // The host thread: a picture the browser has not seen waits for it.
    bool Behind() const { return missed && wants; }
    // A browser that has shown the last picture and takes the next one.
    bool Waiting() const { return wants; }
    // bands: which of the 256 bands of Tile rows changed since the last call
    // (User::TakePublishedBands), or null for pixels nobody keeps count of.
    static constexpr unsigned Tile = 32;
    void Show(const uint32_t *pixels, unsigned w, unsigned h, const unsigned char *bands)
    {
        if (!On() || !pixels || !w || !h || w > 0xffff || h > 0xffff) return;
        const bool all = !bands || foreign;
        for (unsigned i = 0; i < 256; ++i) pending[i] |= all || bands[i];
        foreign = !bands;
        if (!wants) { missed = true; return; }
        missed = false;
        {
            std::lock_guard<std::mutex> hold(lock);
            const bool resized = handed_w != w || handed_h != h;
            handed.resize(size_t(w) * h);
            for (unsigned y = 0; y < h; y += Tile)
            {
                const size_t at = size_t(y) * w;
                if (resized || pending[std::min(y / Tile, 255u)])
                    memcpy(&handed[at], pixels + at, size_t(std::min(Tile, h - y)) * w * 4);
            }
            memcpy(handed_bands, pending, sizeof pending);
            handed_whole = foreign;
            memset(pending, 0, sizeof pending);
            handed_w = w; handed_h = h;
            fresh = true;
            wants = false;
        }
        Wake();
    }
    // Keys and wheel go to the sink, the pointer as a point of the guest's
    // picture (-1: only the buttons, all released).
    template <class Pointer> void Dispatch(const Sink &sink, Pointer pointer)
    {
        if (!On()) return;
        std::vector<Event> taken;
        {
            std::lock_guard<std::mutex> hold(lock);
            taken.swap(events);
        }
        for (const auto &e : taken)
            if (e.kind == Event::Key) sink.key(unsigned(e.a), e.b != 0);
            else if (e.kind == Event::Wheel) sink.wheel(e.a);
            else pointer(e.a, e.b, unsigned(e.c));
    }
};

inline const char *Web::Page()
{
    return R"page(<!DOCTYPE html>
<html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Neo98</title>
<style>
html,body{margin:0;height:100%;background:#000;color:#ccc;font:14px system-ui,sans-serif;overflow:hidden}
body{display:grid;place-items:center}
canvas{cursor:none;touch-action:none;outline:0;display:none}
</style>
<p id="note">Connecting to Neo98 …</p><canvas id="screen" tabindex="0"></canvas>
<script>
const canvas=document.getElementById('screen'),note=document.getElementById('note'),paint=canvas.getContext('2d',{alpha:false});
const usage={Enter:0x28,Escape:0x29,Backspace:0x2a,Tab:0x2b,Space:0x2c,Minus:0x2d,Equal:0x2e,BracketLeft:0x2f,BracketRight:0x30,
Backslash:0x31,Semicolon:0x33,Quote:0x34,Backquote:0x35,Comma:0x36,Period:0x37,Slash:0x38,CapsLock:0x39,PrintScreen:0x46,ScrollLock:0x47,
Pause:0x48,Insert:0x49,Home:0x4a,PageUp:0x4b,Delete:0x4c,End:0x4d,PageDown:0x4e,ArrowRight:0x4f,ArrowLeft:0x50,ArrowDown:0x51,ArrowUp:0x52,
NumLock:0x53,NumpadDivide:0x54,NumpadMultiply:0x55,NumpadSubtract:0x56,NumpadAdd:0x57,NumpadEnter:0x58,Numpad0:0x62,NumpadDecimal:0x63,
IntlBackslash:0x64,ContextMenu:0x65,ControlLeft:0xe0,ShiftLeft:0xe1,AltLeft:0xe2,ControlRight:0xe4,ShiftRight:0xe5,AltRight:0xe6,Digit0:0x27};
for(let i=0;i<26;++i)usage['Key'+String.fromCharCode(65+i)]=4+i;
for(let i=1;i<10;++i){usage['Digit'+i]=0x1d+i;usage['Numpad'+i]=0x58+i}
for(let i=1;i<13;++i)usage['F'+i]=0x39+i;
const socket=new WebSocket(location.origin.replace('http','ws')+'/ws?'+location.hash.slice(1));
socket.binaryType='arraybuffer';
const send=(...bytes)=>{if(socket.readyState===1)socket.send(new Uint8Array(bytes))};
socket.onclose=()=>{canvas.style.display='none';note.style.display='';note.textContent=
 'No connection to Neo98. It may have ended, another browser may show it now, or the key in the address is missing. Reload to try again.'};
function fit(){
 const w=canvas.width,h=canvas.height,s=Math.min(innerWidth/w,innerHeight/h),dpr=devicePixelRatio;
 let scale=s*dpr;if(scale>=1&&scale-Math.floor(scale)<.34)scale=Math.floor(scale);
 canvas.style.width=w*scale/dpr+'px';canvas.style.height=h*scale/dpr+'px';
 canvas.style.imageRendering=Number.isInteger(scale)?'pixelated':'auto';
}
addEventListener('resize',fit);
let chain=Promise.resolve();
async function unpack(buffer){
 const head=new DataView(buffer),w=head.getUint16(0,true),h=head.getUint16(2,true),photos=[];
 let at=6;
 for(let i=head.getUint16(4,true);i;--i){
  const x=head.getUint16(at,true),y=head.getUint16(at+2,true),size=head.getUint32(at+4,true);
  photos.push(createImageBitmap(new Blob([new Uint8Array(buffer,at+8,size)],{type:'image/jpeg'})).then(image=>({x,y,image})));
  at+=8+size}
 const plain=at<buffer.byteLength?await new Response(new Blob([new Uint8Array(buffer,at)]).stream().pipeThrough(new DecompressionStream('deflate-raw'))).arrayBuffer():new ArrayBuffer(0);
 return{w,h,plain,photos:await Promise.all(photos)};
}
function draw({w,h,plain,photos}){
 if(canvas.width!==w||canvas.height!==h||canvas.style.display!=='block'){
  canvas.width=w;canvas.height=h;canvas.style.display='block';note.style.display='none';fit();canvas.focus()}
 for(const{x,y,image}of photos){paint.drawImage(image,x,y);image.close()}
 const view=new DataView(plain);
 for(let at=0;at<plain.byteLength;){
  const x=view.getUint16(at,true),y=view.getUint16(at+2,true),tw=view.getUint16(at+4,true),th=view.getUint16(at+6,true);
  paint.putImageData(new ImageData(new Uint8ClampedArray(plain,at+8,tw*th*4),tw,th),x,y);
  at+=8+tw*th*4}
 send(4);
}
// Sound may start only after a click or a key. Each piece is planned right
// behind the one before, so a busy page does not interrupt it, about 0.12 s
// ahead. The clocks of the two computers differ a little: up to 2 % faster or
// slower keeps that distance, and `part` and `last` carry over from piece to
// piece, without a click between them. More than 0.3 s ahead, after a hitch of
// the network or while the browser's sound starts, pieces are left out.
let audio=null,rate=44100,next=0,part=0,last=[0,0],late=false;
function listen(){
 try{if(!audio&&window.AudioContext)audio=new AudioContext({sampleRate:rate,latencyHint:'interactive'})}catch{}
 if(audio&&audio.state!=='running')audio.resume().catch(()=>{});
}
for(const kind of['keydown','pointerdown','pointerup','click'])addEventListener(kind,listen,true);
function hear(buffer){
 if(!audio||audio.state!=='running')return;
 const from=new Int16Array(buffer,8),frames=from.length/2,now=audio.currentTime*rate;
 if(next<now+rate*.01){next=Math.ceil(now+rate*.12);part=0;last=[0,0]}
 const ahead=(next-now)/rate;
 if(ahead>.3)late=true;
 if(late&&ahead>.15)return;
 late=false;
 const step=1+Math.max(-.02,Math.min(.02,(ahead-.12)*.2)),count=Math.ceil((frames-part)/step);
 const piece=audio.createBuffer(2,count,rate);
 for(const c of[0,1]){
  const out=piece.getChannelData(c);
  for(let i=0,at=part;i<count;++i,at+=step){
   const k=Math.min(frames-1,Math.floor(at)),before=k?from[2*k-2+c]:last[c];
   out[i]=(before+(from[2*k+c]-before)*(at-k))/32768}}
 part+=count*step-frames;last=[from[2*frames-2],from[2*frames-1]];
 const source=audio.createBufferSource();
 source.buffer=piece;source.connect(audio.destination);source.start(next/rate);next+=count;
}
// Unpacked side by side, drawn one after another.
socket.onmessage=e=>{if(!new DataView(e.data).getUint16(0,true)){hear(e.data);return}
 const ready=unpack(e.data);ready.catch(()=>{});
 chain=chain.then(()=>ready).then(draw).catch(error=>{note.textContent=String(error);socket.close()})};
const held=new Set();
function key(e,down){
 const code=usage[e.code];
 if(!code||e.metaKey&&down)return;
 e.preventDefault();
 if(down===held.has(code))return;
 if(down)held.add(code);else held.delete(code);
 send(1,code,down?1:0);
}
addEventListener('keydown',e=>key(e,true));
addEventListener('keyup',e=>{if(e.key==='Meta')release();else key(e,false)});
let buttons=0,x=0,y=0,moved=false;
const pointer=()=>{moved=false;send(2,x&255,x>>8,y&255,y>>8,buttons)};
function release(){for(const code of held)send(1,code,0);held.clear();if(buttons){buttons=0;pointer()}}
addEventListener('blur',release);
function place(e){
 const r=canvas.getBoundingClientRect(),in_=(v,n)=>Math.max(0,Math.min(n-1,Math.floor(v)));
 x=in_((e.clientX-r.left)*canvas.width/r.width,canvas.width);y=in_((e.clientY-r.top)*canvas.height/r.height,canvas.height)}
canvas.addEventListener('pointermove',e=>{place(e);if(!moved){moved=true;requestAnimationFrame(()=>{if(moved)pointer()})}});
const press=e=>{e.preventDefault();canvas.focus();place(e);buttons=e.pointerType==='mouse'?e.buttons&7:e.type==='pointerdown'?1:0;
 if(e.type==='pointerdown')canvas.setPointerCapture(e.pointerId);pointer()};
canvas.addEventListener('pointerdown',press);canvas.addEventListener('pointerup',press);canvas.addEventListener('pointercancel',press);
// A second button while one is held arrives as a move.
canvas.addEventListener('pointermove',e=>{if(e.pointerType==='mouse'&&(e.buttons&7)!==buttons){buttons=e.buttons&7;pointer()}});
canvas.addEventListener('contextmenu',e=>e.preventDefault());
let turned=0;
canvas.addEventListener('wheel',e=>{e.preventDefault();turned-=e.deltaMode?e.deltaY/3:e.deltaY/60;
 const n=Math.max(-10,Math.min(10,Math.trunc(turned)));if(n){turned-=n;send(3,n&255)}},{passive:false});
</script></html>
)page";
}
}
