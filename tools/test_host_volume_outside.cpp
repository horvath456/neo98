// SPDX-License-Identifier: GPL-2.0-or-later
// A host folder another writer changes beside the Windows side: the DOS
// machine writes drive C: through its own host directory, so a file a DOS
// program makes appears without the provider (HostVolume::Drive). The
// provider notices such a change by the folder's change time; when it then
// writes in the folder itself (a file the guest makes, or the index of the
// folder after it read the folder again) it must not take the change time
// of its own write for the one of everything it has read: a file the other
// writer made in between was never found again.
//
// Linux stamps a folder with the clock of its timer tick, so two changes
// within 1 to 10 ms may leave the same time. Tied() makes that happen on
// every host: it gives the folder a set time after each change.
//
//     build/analysis-venv/bin/python tools/test_host_volume_outside.py
#include "host_volume.h"
#include <cstdio>
#include <fcntl.h>
#include <string>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

static unsigned checks = 0, failed = 0;
static void Check(bool condition, const char *what)
{
    ++checks;
    if (!condition)
    {
        ++failed;
        fprintf(stderr, "FAIL %s\n", what);
    }
    else
        printf("ok   %s\n", what);
}
static void Outside(const std::string &path)
{
    const int file = ::open(path.c_str(), O_CREAT | O_WRONLY | O_TRUNC, 0644);
    if (file >= 0)
    {
        (void)!write(file, "x", 1);
        close(file);
    }
}
static void Tied(const std::string &folder, const struct timespec &time)
{
    const struct timespec times[2] = {time, time};
    utimensat(AT_FDCWD, folder.c_str(), times, 0);
}
static struct timespec Ago(long long nanoseconds)
{
    struct timespec now;
    clock_gettime(CLOCK_REALTIME, &now);
    const long long all = (long long)now.tv_sec * 1000000000 + now.tv_nsec - nanoseconds;
    // Never a whole second: that is the mark of a file system with coarse times.
    return {time_t(all / 1000000000), long(all % 1000000000) | 1};
}

// Changes that leave the time of the folder as it was when it was read.
static void SameTick(const std::string &root)
{
    mkdir(root.c_str(), 0755);
    Outside(root + "/OLD.TXT");
    HostVolume::Drive drive;
    Volume::Entry entry;
    Check(drive.Open(root.c_str(), true, "Tick"), "a folder for changes within one tick");
    // The first look writes the index; the time is set after that, a little
    // ahead, so the look that follows is within the tick however slow it is.
    drive.Find("C:\\OLD.TXT", entry);
    const struct timespec tick = Ago(-15000000);
    Tied(root, tick);
    Check(drive.Find("C:\\OLD.TXT", entry) && !drive.Find("C:\\NEW.TXT", entry), "the folder is read within the tick");
    Outside(root + "/NEW.TXT");
    Tied(root, tick);
    Check(drive.Find("C:\\NEW.TXT", entry), "a file made in the same tick is found");
    rename((root + "/NEW.TXT").c_str(), (root + "/NEWER.TXT").c_str());
    // The look above wrote the index: another tick.
    const struct timespec next = Ago(-15000000);
    Tied(root, next);
    Check(drive.Find("C:\\NEWER.TXT", entry) && !drive.Find("C:\\NEW.TXT", entry), "and one renamed");

    // A settled folder is known by its time alone: a look does not read it.
    // The file it then misses shows that; no real change leaves an old time.
    const struct timespec old = Ago(3600000000000);
    Tied(root, old);
    drive.Find("C:\\OLD.TXT", entry);
    drive.Find("C:\\OLD.TXT", entry);
    Outside(root + "/UNSEEN.TXT");
    Tied(root, old);
    Check(!drive.Find("C:\\UNSEEN.TXT", entry), "a look in a settled folder does not read it again");
    // Neither does one within the tick when nothing changed: what was read
    // stays, and with it the number the store goes by.
    const std::string calm = root + "/CALM";
    mkdir(calm.c_str(), 0755);
    Outside(calm + "/A.TXT");
    drive.Find("C:\\CALM\\A.TXT", entry);
    Tied(calm, Ago(-15000000));
    const unsigned stamp = drive.Stamp("C:\\CALM");
    Check(drive.Stamp("C:\\CALM") == stamp && drive.Stamp("C:\\CALM") == stamp, "nothing changed: the folder counts as unchanged");
}

// The same through a write layer, below it and in its own folder.
static void SameTickLayered(const std::string &root)
{
    const std::string low = root + "/LOW", high = root + "/HIGH";
    mkdir(root.c_str(), 0755);
    mkdir(low.c_str(), 0755);
    Outside(low + "/OLD.TXT");
    HostVolume::Drive below;
    HostVolume::Layered layer;
    Volume::Entry entry, made;
    Check(below.Open(low.c_str(), false, "Low") && layer.Open(high.c_str(), &below), "a drive with a layer above it");
    Check(!layer.Create("C:\\MINE.TXT", 32, false, made), "a file in the layer");
    // Both folders are read anew with the tied time.
    const struct timespec tick = Ago(-15000000);
    Tied(low, tick);
    Tied(high, tick);
    layer.Find("C:\\NONE.TXT", entry);
    Check(!layer.Find("C:\\BELOW.TXT", entry) && !layer.Find("C:\\ABOVE.TXT", entry), "both folders are read within the tick");
    Outside(low + "/BELOW.TXT");
    Tied(low, tick);
    Check(layer.Find("C:\\BELOW.TXT", entry), "a file made below in the same tick is found");
    Outside(high + "/ABOVE.TXT");
    Tied(high, tick);
    Check(layer.Find("C:\\ABOVE.TXT", entry), "a file made in the layer's folder in the same tick is found");
    Check(layer.Find("C:\\MINE.TXT", entry) && layer.Find("C:\\OLD.TXT", entry), "and the others are still there");
}

int main(int argc, char **argv)
{
    if (argc != 2)
    {
        fprintf(stderr, "usage: test-host-volume-outside SCRATCHDIR\n");
        return 2;
    }
    const std::string root = argv[1];
    HostVolume::Drive drive;
    if (!drive.Open(root.c_str(), true, "Outside"))
    {
        fprintf(stderr, "cannot open %s\n", root.c_str());
        return 2;
    }
    Volume::Entry entry;
    Outside(root + "/FIRST.TXT");
    Check(drive.Find("C:\\FIRST.TXT", entry), "a file put in before the first look is found");

    // The other writer makes a file; the guest then makes one in the same
    // folder before it looks again. Its own write must not hide the other.
    Outside(root + "/DOSFILE.OUT");
    Volume::Entry made;
    Check(!drive.Create("C:\\GUEST.TXT", 32, false, made), "the guest makes a file in the folder");
    Check(drive.Find("C:\\GUEST.TXT", entry), "the guest's file is there");
    Check(drive.Find("C:\\DOSFILE.OUT", entry), "the other writer's file made before it is found too");

    // The same with a rename of the other writer, as a DOS program writes
    // NAME.TMP and renames it NAME.OUT when it is done.
    Outside(root + "/RESULT.TMP");
    Check(drive.Find("C:\\RESULT.TMP", entry), "the other writer's NAME.TMP is found");
    rename((root + "/RESULT.TMP").c_str(), (root + "/RESULT.OUT").c_str());
    Check(!drive.Create("C:\\GUEST2.TXT", 32, false, made), "the guest makes another file in the folder");
    Check(drive.Find("C:\\RESULT.OUT", entry), "the renamed NAME.OUT is found");
    Check(!drive.Find("C:\\RESULT.TMP", entry), "NAME.TMP is gone");

    // Every later look finds it as well.
    unsigned found = 0;
    for (unsigned i = 0; i < 3; ++i)
        found += drive.Find("C:\\RESULT.OUT", entry) ? 1 : 0;
    Check(found == 3, "and every look after it");
    SameTick(root + "/TICK");
    SameTickLayered(root + "/LAYERED");
    printf("host volume outside: %u of %u checks passed\n", checks - failed, checks);
    return failed ? 1 : 0;
}
