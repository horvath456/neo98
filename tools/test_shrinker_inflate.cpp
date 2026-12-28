// SPDX-License-Identifier: GPL-2.0-or-later
// Runs the streams tools/test_shrinker_inflate.py writes through
// Shrinker::Inflater. A record is four numbers (packed bytes, wanted bytes,
// expected result, bytes of the plain text), the stream and the plain text.
#include "../src/shrinker_inflate.h"
#include <stdio.h>
#include <string.h>
#include <vector>

int main(int argc, char **argv)
{
    FILE *f = argc == 2 ? fopen(argv[1], "rb") : nullptr;
    if (!f) return 2;
    static Shrinker::Inflater inflater;
    unsigned head[4], records = 0, failures = 0;
    while (fread(head, 4, 4, f) == 4)
    {
        // Heap blocks of the exact size, so that AddressSanitizer sees a step
        // past either end.
        std::vector<unsigned char> packed(head[0]), plain(head[3]), out(head[1]);
        if (fread(packed.data(), 1, head[0], f) != head[0] || fread(plain.data(), 1, head[3], f) != head[3]) return 2;
        const bool ok = inflater.Run(packed.data(), head[0], out.data(), head[1]);
        if (ok != (head[2] != 0) || (ok && head[1] && memcmp(out.data(), plain.data(), head[1])))
        {
            printf("FAIL record %u: packed=%u wanted=%u expected=%u result=%d\n", records, head[0], head[1], head[2], ok);
            ++failures;
        }
        ++records;
    }
    fclose(f);
    printf("%u records, %u failures\n", records, failures);
    return !records || failures ? 1 : 0;
}
