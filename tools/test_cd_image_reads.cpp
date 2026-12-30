// SPDX-License-Identifier: GPL-2.0-or-later
// See test_copy_blocks.py. The same bytes on a plain ISO and in raw sectors.
#include "host_cd_image.h"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstring>

int main(int argc, char **argv)
{
    assert(argc == 3);
    HostCdImage::Image image;
    std::string error;
    assert(image.Open(argv[1], error));
    const char *path = "D:\\WIN98\\PAYLOAD.BIN";
    constexpr unsigned length = 6 * 2048 + 17;
    Volume::Entry entry;
    assert(image.Find(path, entry) && entry.size == length);
    unsigned char bytes[length];
    unsigned done = 0;
    if (!strcmp(argv[2], "boundary"))
    {
        // The last 17 bytes are in the file on disk but on another track.
        assert(image.Read(path, 2037, bytes, length, done) == 30);
        assert(done == 6 * 2048 - 2037);
        for (unsigned i = 0; i < done; ++i) assert(bytes[i] == (2037 + i) % 251);
    }
    else
    {
        for (unsigned offset : {0u, 1u, 2037u, 2048u, length - 1, length})
            for (unsigned want : {0u, 2048u, 2049u, 4096u, length})
            {
                assert(!image.Read(path, offset, bytes, want, done));
                assert(done == std::min(want, length - offset));
                for (unsigned i = 0; i < done; ++i) assert(bytes[i] == (offset + i) % 251);
            }
    }
    puts("CD image reads PASS");
}
