// SPDX-License-Identifier: GPL-2.0-or-later
// The bytes of a loaded DLL lie in the file of drive C: instead of in a copy
// per process (Files::Session::Image, HostVolume::Drive::View). They must
// stay what they were whatever happens to the file, and what the next start
// reads ahead (tools/linux_read_ahead.h) is what this one loaded.
//
//     build/analysis-venv/bin/python tools/test_image_in_place.py
#include "linux_read_ahead.h"
#include "../src/files.h"
#include "../src/volume.h"
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

static unsigned failed = 0;
static void Check(bool condition, const char *what)
{
    failed += !condition;
    printf("%s %s\n", condition ? "ok  " : "FAIL", what);
}
static std::vector<unsigned char> Pattern(size_t size, unsigned seed)
{
    std::vector<unsigned char> bytes(size);
    for (size_t i = 0; i < size; ++i) bytes[i] = (unsigned char)(i * 7 + i / 4096 + seed);
    return bytes;
}
static void Put(const std::string &path, const std::vector<unsigned char> &bytes)
{
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char *>(bytes.data()), std::streamsize(bytes.size()));
}
static std::string Text(const std::string &path)
{
    std::ifstream in(path);
    std::ostringstream text;
    text << in.rdbuf();
    return text.str();
}
struct Image
{
    const unsigned char *bytes = nullptr;
    unsigned size = 0, done = 0, error = 0;
};
static Image Load(Files::Session &session, const char *path)
{
    Image image;
    unsigned handle = 0, status = 0;
    image.error = session.Open(path, 1, 1, 3, 0, handle, status);
    if (image.error) return image;
    session.Size(handle, image.size);
    image.error = session.Image(handle, image.size, image.bytes, image.done);
    session.Close(handle);
    return image;
}
static bool Same(const Image &image, const std::vector<unsigned char> &bytes)
{ return image.bytes && image.done == bytes.size() && !memcmp(image.bytes, bytes.data(), bytes.size()); }

int main(int argc, char **argv)
{
    if (argc != 3) return 2;
    const std::string root = argv[1], names = argv[2];
    const auto one = Pattern(300000, 1), two = Pattern(4096, 2), three = Pattern(70001, 3), other = Pattern(9000, 9);
    Put(root + "/ONE.DLL", one);
    Put(root + "/TWO.DLL", two);
    Put(root + "/THREE.DLL", three);
    mkdir((root + "/SUB").c_str(), 0755);
    Put(root + "/SUB/FOUR.DLL", three);
    const std::string last = Text(names);
    LinuxHost::ReadAhead ahead;
    ahead.Start(names);
    HostVolume::Drive drive, second;
    if (!drive.Open(root.c_str(), true, "NEO98") || !second.Open((root + "/SUB").c_str(), true, "OTHER")) return 2;
    Volume::Clear();
    Volume::Mount('C', &drive, Volume::Fixed, true);
    Volume::Mount('D', &second, Volume::Fixed, true);
    static Files::Store store;
    Files::Session session(store), writer(store);
    const Image first = Load(session, "C:\\ONE.DLL"), again = Load(session, "C:\\ONE.DLL"), small = Load(session, "C:\\TWO.DLL"),
                deep = Load(session, "C:\\SUB\\FOUR.DLL"), elsewhere = Load(session, "D:\\FOUR.DLL");
    Check(!first.error && Same(first, one) && Same(again, one) && Same(small, two) && Same(deep, three), "the files read as they are");
    Check(Files::ImageInFile(first.bytes) && Files::ImageInFile(again.bytes) && Files::ImageInFile(small.bytes) &&
          Files::ImageInFile(deep.bytes), "drive C: shows them in place");
    Check(Same(elsewhere, three) && !Files::ImageInFile(elsewhere.bytes), "another drive gives a copy: it may be pulled out");

    // A program may write a file Windows only opened as a data file.
    unsigned handle = 0, status = 0, done = 0, position = 0;
    Check(!writer.Open("C:\\ONE.DLL", 3, 3, 3, 0, handle, status), "the file opens for writing");
    writer.Write(handle, other.data(), unsigned(other.size()), done);
    Check(done == other.size() && Same(first, one) && Same(again, one), "a write does not change the loaded bytes");
    writer.Seek(handle, 100, 0, position);
    Check(!writer.Truncate(handle) && Same(first, one) && Same(again, one), "a shorter file does not take them away");
    writer.Close(handle);
    const Image shorter = Load(session, "C:\\ONE.DLL");
    Check(shorter.done == 100 && !memcmp(shorter.bytes, other.data(), 100) && Same(first, one), "who loads it now gets the new bytes");
    Check(!store.Rename("C:\\SUB", "C:\\MOVED") && !writer.Open("C:\\MOVED\\FOUR.DLL", 3, 3, 3, 0, handle, status),
          "its folder gets another name");
    writer.Write(handle, other.data(), unsigned(other.size()), done);
    writer.Close(handle);
    Check(done == other.size() && Same(deep, three), "a write under the new name does not change the loaded bytes");
    Check(!store.Remove("C:\\TWO.DLL", false) && Same(small, two), "a removed file stays readable");
    const unsigned char *none = nullptr;
    Files::FreeImage(none);
    for (const Image *image : {&first, &again, &small, &deep, &elsewhere, &shorter}) Files::FreeImage(image->bytes);
    Check(!Files::ImageInFile(first.bytes) && !Files::ImageInFile(small.bytes), "what goes back is gone");

    // The process is quiet now, for one and a half seconds.
    for (unsigned i = 0; i < 100 && !ahead.Done(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(100));
    Check(ahead.Done() && ahead.Bytes() == 50000, "a quiet process reads ahead what the last session loaded");
    ahead.Stop();
    Check(Text(names) == root + "/ONE.DLL\n" + root + "/TWO.DLL\n" + root + "/SUB/FOUR.DLL\n" + last,
          "the next one gets the names of this session first, then the older ones");
    Volume::Clear();
    printf(failed ? "IMAGE IN PLACE FAILED\n" : "IMAGE IN PLACE PASS\n");
    return failed != 0;
}
