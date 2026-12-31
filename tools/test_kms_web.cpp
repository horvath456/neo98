// SPDX-License-Identifier: GPL-2.0-or-later
// The pictures for tools/test_kms_web.py: a desktop of few colours with a
// moving photo in it, shown through tools/host_kms/web.h. Keys of the browser
// choose what happens: A the photo moves, S it stands still, D a flat
// rectangle appears, F the picture goes into the file argv[1], H a tone of
// 441 Hz on the left and 882 Hz on the right begins or ends, Q the end.
#include "host_kms/web.h"
#include <chrono>
#include <cmath>
#include <thread>

int main(int argc, char **argv)
{
    constexpr unsigned Width = 800, Height = 600;
    std::vector<uint32_t> pixels(size_t(Width) * Height, 0x008080);
    auto fill = [&](unsigned x, unsigned y, unsigned w, unsigned h, auto color) {
        for (unsigned row = y; row < y + h; ++row)
            for (unsigned column = x; column < x + w; ++column) pixels[size_t(row) * Width + column] = color(column, row);
    };
    HostKms::Web web;
    std::string error;
    if (argc < 2 || !web.Start(HostKms::Web::Port(), error)) { fprintf(stderr, "%s\n", error.c_str()); return 1; }
    bool moving = false, running = true, save = false;
    unsigned time = 0, flat = 0;
    bool tone = false;
    unsigned long long played = 0;
    auto tone_start = std::chrono::steady_clock::now();
    HostKms::Sink sink;
    sink.key = [&](unsigned usage, bool down) {
        if (!down) return;
        if (usage == 0x04) moving = true;
        if (usage == 0x16) moving = false;
        if (usage == 0x07) { ++flat; fill(20 + flat * 40, 500, 30, 60, [&](unsigned, unsigned) { return 0xc0c0c0u + flat; }); }
        if (usage == 0x09) save = true;
        if (usage == 0x0b) { tone = !tone; played = 0; tone_start = std::chrono::steady_clock::now(); }
        if (usage == 0x14) running = false;
    };
    sink.wheel = [](int) {};
    const auto start = std::chrono::steady_clock::now();
    while (running && std::chrono::steady_clock::now() - start < std::chrono::seconds(60))
    {
        web.Dispatch(sink, [](int, int, unsigned) {});
        if (moving)
        {
            ++time;
            fill(150, 70, 500, 380, [&](unsigned x, unsigned y) {
                const unsigned a = x + time * 3, b = y + time;
                return ((a / 2 + b) & 255) << 16 | ((a + b / 3) & 127) << 8 | ((x * y / 700 + time) & 255);
            });
        }
        // Blocks of 1024 frames as HostAudio::Device makes them, silence too.
        for (; played < std::chrono::duration<double>(std::chrono::steady_clock::now() - tone_start).count() * 44100; played += 1024)
        {
            short block[2048] = {};
            for (unsigned i = 0; tone && i < 1024; ++i)
                for (unsigned side = 0; side < 2; ++side)
                    block[i * 2 + side] = short(std::lround(8000 * std::sin(double((played + i) * (side + 1) % 100) * 2 * 3.14159265358979 / 100)));
            web.Hear(block, 1024);
        }
        // Null: nobody keeps count of what changed, as with a GPU's picture. A
        // still photo is shown again and again, as by a game that waits.
        web.Show(pixels.data(), Width, Height, nullptr);
        if (save)
        {
            save = false;
            if (FILE *f = fopen(argv[1], "wb")) { fwrite(pixels.data(), 4, pixels.size(), f); fclose(f); }
        }
        std::this_thread::sleep_for(std::chrono::microseconds(moving ? 8000 : 300));
    }
    return 0;
}
