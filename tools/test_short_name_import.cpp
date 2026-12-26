// SPDX-License-Identifier: GPL-2.0-or-later
// The drive tools/test_short_name_import.py made, opened as the host opens it:
// the paths of the old PC lead to its files, and what nothing names gets the
// first free number.
#include "host_volume.h"
#include <cstdio>
#include <cstring>

static unsigned checks = 0, failed = 0;

static void Names(HostVolume::Drive &volume, const char *path, const char *name)
{
    Volume::Entry entry;
    ++checks;
    if (volume.Find(path, entry) ? name && !strcmp(entry.name, name) : !name)
        return;
    ++failed;
    fprintf(stderr, "FAIL %s is \"%s\", not \"%s\"\n", path, entry.name, name ? name : "nothing");
}

int main(int argc, char **argv)
{
    HostVolume::Drive volume;
    if (argc != 2 || !volume.Open(argv[1], true, "OLD"))
        return 2;
    // From the shortcut and the registry; the order of the alphabet had
    // Program Files first.
    Names(volume, "F:\\PROGRA~1", "Programme");
    Names(volume, "F:\\PROGRA~2", "Program Files");
    Names(volume, "F:\\PROGRA~1\\MICROS~1\\OFFICE\\WINWORD.EXE", "WINWORD.EXE");
    Names(volume, "F:\\PROGRA~1\\MICROS~3\\MOVE.EXE", "MOVE.EXE");
    Names(volume, "F:\\PROGRA~1\\MICROS~2", nullptr);
    Names(volume, "F:\\PROGRA~1\\GEMEIN~1\\VFX\\MPEGIN.DLL", "MPEGIN.DLL");
    Names(volume, "F:\\PROGRA~1\\ONLYON~4\\LIES.TXT", "LIES.TXT");
    Names(volume, "F:\\PROGRA~1\\ZUBEH\xd6~2\\H\xc4USER~1.EXE", "H\xe4user bauen.exe");
    // Without a witness.
    Names(volume, "F:\\PROGRA~1\\ZUBEH\xd6~1\\Schach.exe", "Schach.exe");
    Names(volume, "F:\\PROGRA~1\\PLAYGR~1", "Playground one");
    Names(volume, "F:\\PROGRA~1\\PLAYGR~2", "Playground two");
    Names(volume, "F:\\PROGRA~1\\NOWITN~1.TXT", "No witness a.txt");
    Names(volume, "F:\\PROGRA~1\\NOWITN~2.TXT", "No witness b.txt");
    Volume::Entry entry;
    ++checks;
    if (!volume.Find("F:\\Programme\\No witness a.txt", entry) || entry.attributes != 33 ||
        !volume.Find("F:\\Programme", entry) || entry.attributes != 16)
    {
        ++failed;
        fprintf(stderr, "FAIL attributes %u\n", entry.attributes);
    }
    printf("%u checks, %u failed\n", checks, failed);
    return failed != 0;
}
