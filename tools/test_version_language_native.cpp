// SPDX-License-Identifier: GPL-2.0-or-later
// Which language of a version resource GetFileVersionInfo hands over when a
// PE file carries several (src/win98_version_info.h, PeResource). The files
// of DirectX 9 carry seventeen and list Chinese (Taiwan) first; an English
// Windows 98 shows the English one, as FindResource takes it
// (src/win98_resource_language.h), a German one the German.
#include "../src/win98_version_info.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace
{
int failures = 0;
void Check(bool ok, const char *what)
{
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++failures;
}
void Put16(std::vector<unsigned char> &b, unsigned at, unsigned v) { b[at] = v & 0xff; b[at + 1] = (v >> 8) & 0xff; }
void Put32(std::vector<unsigned char> &b, unsigned at, unsigned v) { Put16(b, at, v & 0xffff); Put16(b, at + 2, v >> 16); }

// A PE image with one section at RVA 0x1000 (file offset 0x200) that holds the
// resource directory: type 16, name 1, one data entry per language. The data
// of each language is four bytes: the language id twice.
std::vector<unsigned char> Image(const std::vector<unsigned> &languages)
{
    std::vector<unsigned char> b(0x800, 0);
    b[0] = 'M'; b[1] = 'Z';
    const unsigned pe = 0x80;
    Put32(b, 0x3c, pe);
    memcpy(&b[pe], "PE\0\0", 4);
    Put16(b, pe + 4, 0x14c);
    Put16(b, pe + 6, 1);      // one section
    Put16(b, pe + 20, 0xe0);  // the size of the optional header
    Put16(b, pe + 24, 0x10b); // PE32
    const unsigned directories = pe + 24 + 96;
    Put32(b, directories + 2 * 8, 0x1000); // the resource directory
    Put32(b, directories + 2 * 8 + 4, 0x400);
    const unsigned section = pe + 24 + 0xe0;
    memcpy(&b[section], ".rsrc", 5);
    Put32(b, section + 8, 0x400);  // VirtualSize
    Put32(b, section + 12, 0x1000); // VirtualAddress
    Put32(b, section + 16, 0x400); // SizeOfRawData
    Put32(b, section + 20, 0x200); // PointerToRawData
    const unsigned root = 0x200;
    // root: one id entry, type 16 -> directory at +0x18
    Put16(b, root + 14, 1);
    Put32(b, root + 16, 16);
    Put32(b, root + 20, 0x80000000u | 0x18);
    // names: one id entry, 1 -> directory at +0x30
    Put16(b, root + 0x18 + 14, 1);
    Put32(b, root + 0x18 + 16, 1);
    Put32(b, root + 0x18 + 20, 0x80000000u | 0x30);
    // languages: one entry each, data entries from +0x100, data from +0x200
    const unsigned table = root + 0x30;
    Put16(b, table + 14, unsigned(languages.size()));
    for (unsigned i = 0; i < languages.size(); ++i)
    {
        const unsigned entry = 0x100 + i * 16, data = 0x200 + i * 4;
        Put32(b, table + 16 + i * 8, languages[i]);
        Put32(b, table + 16 + i * 8 + 4, entry);
        Put32(b, root + entry, 0x1000 + data); // the RVA of the data
        Put32(b, root + entry + 4, 4);
        Put16(b, root + data, languages[i]);
        Put16(b, root + data + 2, languages[i]);
    }
    return b;
}

struct Source final : Win98VersionInfo::Resources
{
    std::vector<unsigned char> bytes;
    const unsigned char *Image(const char *, unsigned &size) override
    {
        size = unsigned(bytes.size());
        return bytes.data();
    }
};

// The language whose data GetFileResource copies, or ~0u.
unsigned Chosen(const std::vector<unsigned> &languages)
{
    Source source;
    source.bytes = Image(languages);
    unsigned offset = 0;
    const unsigned size = Win98VersionInfo::FileResourceSize(source, "C:\\X.DLL", 16, 1, offset);
    if (size != 4) return ~0u;
    unsigned char out[4] = {};
    Win98VersionInfo::BufferMemory memory(out, sizeof out);
    if (!Win98VersionInfo::FileResource(source, memory, "C:\\X.DLL", 16, 1, offset, 4,
                                        Win98VersionInfo::BufferMemory::Base))
        return ~0u;
    return unsigned(out[0]) | unsigned(out[1]) << 8;
}
} // namespace

int main()
{
    // The order of DirectX 9's DDRAW.DLL.
    const std::vector<unsigned> directx9 = {0x404, 0x405, 0x407, 0x409, 0x40a, 0x40c, 0x410, 0x411, 0x412,
                                            0x413, 0x415, 0x416, 0x419, 0x41d, 0x804, 0x80a, 0xc0a};
    Check(Chosen(directx9) == 0x409, "seventeen languages, Chinese first: the English one");
    Check(Chosen({0x407, 0x409, 0}) == 0, "a neutral resource comes before English");
    Check(Chosen({0x407, 0x40c}) == 0x407, "neither neutral nor English: the first language");
    Check(Chosen({0x409}) == 0x409, "one language");
    Win98ResourceLanguage::Prefer(0x407, 0xc07);
    Check(Chosen(directx9) == 0x407, "seventeen languages on a German Windows: the German one");
    Check(Chosen({0x40c, 0x409}) == 0x409, "no German one: the English one");
    if (failures) return 1;
    printf("VERSION LANGUAGE PASS\n");
    return 0;
}
