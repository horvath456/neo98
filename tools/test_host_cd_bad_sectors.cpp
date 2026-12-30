// SPDX-License-Identifier: GPL-2.0-or-later
#include "host_cd_image.h"
#undef NDEBUG
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
// argv: the CUE, the folder of the files, the sector of GOOD.TXT, of BAD.TXT (wrong checksum), of
// ZERO.TXT (an image made without checksums), the CUE of the same disc without the file of SafeDisc, and
// its sectors in an ISO file.
int main(int argc, char **argv)
{
    assert(argc == 8);
    using Sector = CdAudio::Disc::Sector;
    HostCdImage::Image image;
    std::string error;
    const std::string folder = std::string("E:\\") + argv[2] + "\\";
    assert(image.Open(argv[1], error));
    const unsigned good = atoi(argv[3]), bad = atoi(argv[4]), zero = atoi(argv[5]);
    unsigned char bytes[4096], raw[2352];
    unsigned done = 0;
    assert(!image.Read((folder + "GOOD.TXT").c_str(), 0, bytes, 4, done) && done == 4 && !memcmp(bytes, "good", 4));
    assert(!image.Read((folder + "ZERO.TXT").c_str(), 0, bytes, 4, done) && done == 4 && !memcmp(bytes, "zero", 4));
    assert(image.Read((folder + "BAD.TXT").c_str(), 0, bytes, 4, done) && !done);
    assert(image.ReadSector(good, false, bytes) == Sector::Read && !memcmp(bytes, "good", 4));
    assert(image.ReadSector(good, true, raw) == Sector::Read && raw[15] == 1 && !memcmp(raw + 16, "good", 4));
    assert(image.ReadSector(zero, false, bytes) == Sector::Read);
    assert(image.ReadSector(bad, false, bytes) == Sector::Bad);
    assert(image.ReadSector(bad, true, raw) == Sector::Bad);
    assert(image.ReadSector(image.LeadOut(), false, bytes) == Sector::Missing);
    // A disc without SafeDisc stays readable, whatever its checksums say.
    HostCdImage::Image plain;
    assert(plain.Open(argv[6], error));
    assert(!plain.Read((folder + "BAD.TXT").c_str(), 0, bytes, 4, done) && done == 4 && !memcmp(bytes, "bad!", 4));
    assert(plain.ReadSector(bad, false, bytes) == Sector::Read && !memcmp(bytes, "bad!", 4));
    // The same sectors without a CUE sheet, in a file named .iso.
    HostCdImage::Image raw_iso;
    assert(raw_iso.Open(argv[7], error) && raw_iso.SectorBytes(0) == 2352);
    assert(!raw_iso.Read((folder + "GOOD.TXT").c_str(), 0, bytes, 4, done) && done == 4 && !memcmp(bytes, "good", 4));
    assert(raw_iso.ReadSector(good, true, raw) == Sector::Read && raw[15] == 1 && !memcmp(raw + 16, "good", 4));
    puts("HOST CD BAD SECTORS PASS");
}
