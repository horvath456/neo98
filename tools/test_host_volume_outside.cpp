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
//     build/analysis-venv/bin/python tools/test_host_volume_outside.py
#include "host_volume.h"
#include <cstdio>
#include <fcntl.h>
#include <string>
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
    printf("host volume outside: %u of %u checks passed\n", checks - failed, checks);
    return failed ? 1 : 0;
}
