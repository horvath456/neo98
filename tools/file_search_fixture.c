/* SPDX-License-Identifier: GPL-2.0-or-later */
/* FindFirstFileA and FindNextFileA with search patterns on a folder of
   known names; the answers are those of Windows 98 SE, measured with the
   same program (tools/test_file_search_host.py, docs/FILE-SEARCH.md).
   Prints FILE SEARCH PASS, or one FILE SEARCH FAIL line for every pattern
   whose list differs, with OutputDebugStringA. */
#include <windows.h>

static const struct { const char *pattern, *expected; } cases[] = {
    {"DC0.*", "DC0/"},
    {"????.*", "a.b.c/"},
    {"DC0.???", ""},
    {"D?0.*", "DC0/"},
    {"D?0", "DC0/"},
    {"DC0?", "DC0/"},
    {"DC0??", ""},
    {"DC0.", "DC0/"},
    {"*.", "./../DC0/NOEXT/Long Name/x/"},
    {"*", "./../DC0/DC1.TXT/NOEXT/Long Name/Long Name.text/a.b.c/ABCDEFGH.TXT/x/"},
    {"*.*", "./../DC0/DC1.TXT/NOEXT/Long Name/Long Name.text/a.b.c/ABCDEFGH.TXT/x/"},
    {"*.???", "DC1.TXT/Long Name.text/a.b.c/ABCDEFGH.TXT/"},
    {"?????.*", "NOEXT/"},
    {"NOEXT.*", "NOEXT/"},
    {"NOEXT.", "NOEXT/"},
    {"NOEXT", "NOEXT/"},
    {"NOEXT?", "NOEXT/"},
    {"NOEXT.?", ""},
    {"Long*.*", "Long Name/Long Name.text/"},
    {"Long Name.*", "Long Name/Long Name.text/"},
    {"Long Name.", "Long Name/"},
    {"Long Name?", "Long Name/"},
    {"*.tex", "Long Name.text/"},
    {"*.text", "Long Name.text/"},
    {"*.te?", "Long Name.text/"},
    {"*.t*", "DC1.TXT/Long Name.text/ABCDEFGH.TXT/"},
    {"a.*", "a.b.c/"},
    {"a.b.*", "a.b.c/"},
    {"*.c", "a.b.c/"},
    {"a.b", ""},
    {"a.b.?", "a.b.c/"},
    {"*.b", ""},
    {"*.b.*", "a.b.c/"},
    {"x.*", "x/"},
    {"x?", "x/"},
    {"x??", ""},
    {"?", "./x/"},
    {"??", "../x/"},
    {"LONGNA~1.*", "Long Name/Long Name.text/"},
    {"LONGNA~1", "Long Name/"},
    {"LONGNA~2.*", ""},
    {"*~*", "Long Name/Long Name.text/a.b.c/"},
    {"DC1.T", ""},
    {"DC1.T*", "DC1.TXT/"},
    {"DC1.T?", ""},
    {"DC1.TX?", "DC1.TXT/"},
    {"DC1.TXT?", ""},
    {"DC1.TXT*", "DC1.TXT/"},
    {"DC1.TXT.", "DC1.TXT/"},
    {"DC1.TXT.*", ""},
    {"*X*", "DC1.TXT/NOEXT/Long Name.text/ABCDEFGH.TXT/x/"},
    {"*T", "DC1.TXT/NOEXT/Long Name.text/ABCDEFGH.TXT/"},
    {"*.TXT", "DC1.TXT/ABCDEFGH.TXT/"},
    {"D*1", ""},
    {"*1", "Long Name/"},
    {"*0", "DC0/"},
    {"ABCDEFGH.*", "ABCDEFGH.TXT/"},
    {"ABCDEFGH?.*", ""},
    {"ABCDEFG?.*", "ABCDEFGH.TXT/"},
    {"ABCDEFGH.???", "ABCDEFGH.TXT/"},
    {"ABCDEFGHI.*", ""},
    {"????????.*", "Long Name/Long Name.text/ABCDEFGH.TXT/"},
    {"?????????.*", "Long Name/Long Name.text/"},
    {"*.?", "../a.b.c/"},
    {"*.??", ""},
    {"*.????", "Long Name.text/"},
    {"*.*.*", "../a.b.c/"},
    {"*..*", "../"},
    {".*", "./../"},
    {"*.TXT.", ""},
    {"DC1*.*", "DC1.TXT/"},
    {"D*.*", "DC0/DC1.TXT/"},
    {"D*", "DC0/DC1.TXT/"},
    {"*.T", ""},
    {"*.TX", ""},
    {"x.", "x/"},
    {"x", "x/"},
    {"*x", "Long Name.text/x/"},
    {"?x", ""},
    {"x*", "x/"},
    {"**", "./../DC0/DC1.TXT/NOEXT/Long Name/Long Name.text/a.b.c/ABCDEFGH.TXT/x/"},
    {"*?", "./../DC0/DC1.TXT/NOEXT/Long Name/Long Name.text/a.b.c/ABCDEFGH.TXT/x/"},
    {"?*", "./../DC0/DC1.TXT/NOEXT/Long Name/Long Name.text/a.b.c/ABCDEFGH.TXT/x/"},
    {"*.*?", "../DC1.TXT/Long Name.text/a.b.c/ABCDEFGH.TXT/"},
    {"DC1.TXT ", "DC1.TXT/"},
    {" DC1.TXT", ""},
    {"DC1 .TXT", ""},
    {"DC1.TXT   ", "DC1.TXT/"},
    {"*. ", "./../DC0/NOEXT/Long Name/x/"},
    {"NOEXT. ", "NOEXT/"}
};

static void make(const char *name, BOOL folder)
{
    char path[300];
    lstrcpyA(path, "C:\\FSEARCH\\"); lstrcatA(path, name);
    if (folder) CreateDirectoryA(path, 0);
    else CloseHandle(CreateFileA(path, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0));
}

void mainCRTStartup(void)
{
    unsigned i, failed = 0;
    CreateDirectoryA("C:\\FSEARCH", 0);
    make("DC0", TRUE); make("DC1.TXT", FALSE); make("NOEXT", FALSE); make("Long Name", FALSE);
    make("Long Name.text", FALSE); make("a.b.c", FALSE); make("ABCDEFGH.TXT", FALSE); make("x", FALSE);
    for (i = 0; i < sizeof cases / sizeof *cases; ++i)
    {
        WIN32_FIND_DATAA d; char path[300], found[600], line[900]; HANDLE h;
        lstrcpyA(path, "C:\\FSEARCH\\"); lstrcatA(path, cases[i].pattern);
        found[0] = 0;
        h = FindFirstFileA(path, &d);
        if (h != INVALID_HANDLE_VALUE)
        {
            do if (lstrlenA(found) < 500) { lstrcatA(found, d.cFileName); lstrcatA(found, "/"); }
            while (FindNextFileA(h, &d));
            FindClose(h);
        }
        if (lstrcmpA(found, cases[i].expected))
        {
            ++failed;
            wsprintfA(line, "FILE SEARCH FAIL [%s] found=%s windows98=%s", cases[i].pattern, found, cases[i].expected);
            OutputDebugStringA(line);
        }
    }
    if (!failed) OutputDebugStringA("FILE SEARCH PASS");
    ExitProcess(failed);
}
