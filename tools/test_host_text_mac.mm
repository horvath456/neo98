// SPDX-License-Identifier: GPL-2.0-or-later
// tools/host_text_mac.h: prints what Tr makes of each argument.
// tools/test_host_text_mac.py.
#include "host_text_mac.h"
#include <cstdio>

int main(int argc, char **argv)
{
    @autoreleasepool
    {
        for (int i = 1; i < argc; ++i) puts(HostText::Tr(std::string(argv[i])).UTF8String);
    }
    return 0;
}
