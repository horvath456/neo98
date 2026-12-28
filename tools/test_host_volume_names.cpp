// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Andreas Horvath
// Names on the disk that this runtime would spell otherwise
// (tools/host_volume.h ToGuest and Drive::Folder::spelled);
// tools/test_host_volume_names.py.
#include "host_volume.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_set>
#include <vector>

static unsigned checks = 0, failed = 0;
#define CHECK(condition)                                                                           \
    do                                                                                             \
    {                                                                                              \
        ++checks;                                                                                  \
        if (!(condition))                                                                          \
        {                                                                                          \
            ++failed;                                                                              \
            fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #condition);                           \
        }                                                                                          \
    } while (0)

int main(int argc, char **argv)
{
    if (argc != 2)
        return 2;
    const std::string scratch = argv[1];
    unsigned done = 0;
    // Names another program wrote: an umlaut as the letter and a combining
    // mark, as macOS spells it in a copy of an old PC's disk, and the dash
    // and the euro sign of code page 1252. The guest sees its own bytes and
    // reaches the file by them; the disk keeps its spelling until the guest
    // gives another name.
    {
        const std::string copy = scratch + "/mac-copy";
        const std::string menu = copy + "/Startmenu\xcc\x88", programs = menu + "/Programme";
        CHECK(!mkdir(copy.c_str(), 0755) && !mkdir(menu.c_str(), 0755) && !mkdir(programs.c_str(), 0755));
        const auto put = [](const std::string &path, const char *data) {
            FILE *file = fopen(path.c_str(), "w");
            if (!file)
                return false;
            fputs(data, file);
            return !fclose(file);
        };
        const auto there = [](const std::string &path) {
            struct stat info;
            return !stat(path.c_str(), &info);
        };
        CHECK(put(programs + "/Ga\xcc\x88nse.lnk", "gans"));
        CHECK(put(copy + "/A\xe2\x80\x93" "B 5\xe2\x82\xac.txt", "strich"));
        CHECK(put(copy + "/\xe6\x97\xa5.txt", "tag"));
        // The index an earlier version left, with the name it made of it.
        CHECK(put(copy + "/.neo98-index", "0\t16\t0,0,0\tSTARTM~1\tStartmenu\b\n"));
        HostVolume::Drive volume;
        CHECK(volume.Open(copy.c_str(), true, "MAC"));
        Volume::Entry entry;
        CHECK(volume.Find("F:\\Startmen\xfc", entry) && (entry.attributes & 16) && !strcmp(entry.name, "Startmen\xfc"));
        CHECK(!volume.Find("F:\\Startmenu\b", entry));
        CHECK(volume.Find("F:\\STARTMEN\xdc\\PROGRAMME\\G\xc4NSE.LNK", entry) && !strcmp(entry.name, "G\xe4nse.lnk"));
        CHECK(volume.Child("F:\\Startmen\xfc\\Programme", 0, entry) && entry.size == 4);
        char data[16] = {};
        CHECK(!volume.Read("F:\\Startmen\xfc\\Programme\\G\xe4nse.lnk", 0, data, 15, done) && !strcmp(data, "gans"));
        CHECK(there(volume.HostFile("F:\\Startmen\xfc\\Programme\\G\xe4nse.lnk")));
        CHECK(volume.HostFile("F:\\Startmen\xfc\\Programme\\Fehlt.lnk").empty());
        memset(data, 0, sizeof data);
        CHECK(!volume.Read("F:\\A\x96" "B 5\x80.txt", 0, data, 15, done) && !strcmp(data, "strich"));
        memset(data, 0, sizeof data);
        CHECK(!volume.Read("F:\\_.txt", 0, data, 15, done) && !strcmp(data, "tag"));
        CHECK(!volume.Write("F:\\Startmen\xfc\\Programme\\G\xe4nse.lnk", 0, "GANS", 4, done) && done == 4);
        // A new file beside them, a rename and a removal.
        Volume::Entry made;
        CHECK(!volume.Create("F:\\Startmen\xfc\\Programme\\Neu\xfc.lnk", 32, false, made));
        CHECK(there(programs + "/Neu\xc3\xbc.lnk"));
        CHECK(volume.Create("F:\\Startmen\xfc", 16, true, made) == 183);
        CHECK(!volume.Rename("F:\\Startmen\xfc\\Programme\\G\xe4nse.lnk", "F:\\Startmen\xfc\\Programme\\\xd6l.lnk"));
        CHECK(there(programs + "/\xc3\x96l.lnk") && !there(programs + "/Ga\xcc\x88nse.lnk"));
        CHECK(!volume.Rename("F:\\Startmen\xfc", "F:\\Men\xfc"));
        CHECK(there(copy + "/Men\xc3\xbc/Programme/\xc3\x96l.lnk") && !there(menu));
        memset(data, 0, sizeof data);
        CHECK(!volume.Read("F:\\Men\xfc\\Programme\\\xd6l.lnk", 0, data, 15, done) && !strcmp(data, "GANS"));
        CHECK(!volume.Remove("F:\\A\x96" "B 5\x80.txt", false, false) && !volume.Find("F:\\A\x96" "B 5\x80.txt", entry));
        CHECK(!there(copy + "/A\xe2\x80\x93" "B 5\xe2\x82\xac.txt"));
        // Every byte goes to the disk and back.
        for (unsigned byte = 1; byte < 256; ++byte)
        {
            const std::string name(1, char(byte));
            CHECK(HostVolume::ToGuest(HostVolume::ToHost(name)) == name);
        }
        // Not one of the code page's letters: a filler, no control character.
        CHECK(HostVolume::ToGuest("n\xcc\x8c \xc4\x9b \xf0\x9f\x98\x80 \xff") == "n_ _ _ _");
    }
    // Thousands of names with the same first letters, as in sound\\Streams of
    // Enter the Matrix (5,182 files): the first look gives each an alias of
    // its own, the ones the search from ~1 gives, and does not take minutes.
    {
        const std::string many = scratch + "/many", folder = many + "/Streams";
        CHECK(!mkdir(many.c_str(), 0755) && !mkdir(folder.c_str(), 0755));
        constexpr unsigned Files = 4000;
        std::vector<std::string> names;
        for (unsigned i = 0; i < Files; ++i)
        {
            char name[40];
            snprintf(name, sizeof name, "%s_speech_%04u.adp", i % 4 ? "dd0x" : "DD0Y", i);
            names.push_back(name);
            FILE *file = fopen((folder + "/" + name).c_str(), "w");
            CHECK(file && !fclose(file));
        }
        std::sort(names.begin(), names.end());
        std::unordered_set<std::string> taken;
        struct Environment
        {
            std::unordered_set<std::string> &taken;
            bool Taken(const char *candidate) { return taken.count(candidate) != 0; }
        } environment{taken};
        const auto start = std::chrono::steady_clock::now();
        for (const bool writable : {false, true})
        {
            taken.clear();
            HostVolume::Drive volume;
            CHECK(volume.Open(many.c_str(), writable, "MANY"));
            Volume::Entry entry;
            for (const auto &name : names)
            {
                char alias[13] = {};
                CHECK(Win98ShortAlias::Generate(environment, name.c_str(), alias));
                taken.insert(alias);
                CHECK(volume.Find(("F:\\Streams\\" + name).c_str(), entry) && !strcmp(entry.alias, alias));
            }
            CHECK(volume.Find("F:\\Streams\\DD0X_~10.ADP", entry) && names[1009] == entry.name);
            Volume::Entry made;
            // DD0~1000 is the last of the other beginning's names.
            if (writable)
                CHECK(!volume.Create("F:\\Streams\\dd0x_speech_new.adp", 128, false, made) && !strcmp(made.alias, "DD0~3002.ADP"));
        }
        const std::chrono::duration<double> took = std::chrono::steady_clock::now() - start;
        printf("%u files with two beginnings: %.1f s\n", Files, took.count());
        CHECK(took.count() < 30);
    }
    printf("host volume names: %u checks, %u failed\n", checks, failed);
    return failed ? 1 : 0;
}
