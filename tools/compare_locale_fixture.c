/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 Andreas Horvath
 *
 * CompareStringA in locales of a sort order of their own and of other ANSI
 * code pages (tools/test_compare_locale_host.py, docs/LOCALES.md): letters
 * a locale gives other weights, pairs and triples of letters it sorts as
 * one (Danish "aa", traditional Spanish "ch", Czech "ch", Hungarian "cs"
 * and "dzs"), with and without NORM_IGNORECASE, with counted lengths, and
 * the letters of code pages 1250, 1251, 1253, 1254 and 1257.
 *
 * One line per case: "N locale flags result error". The lines go into
 * C:\CMPLOC.TXT and, when it opens, to COM1; the last is MEASURE_DONE (the
 * same program measures the real Windows under QEMU).
 */
#include <windows.h>

static HANDLE out = INVALID_HANDLE_VALUE, serial = INVALID_HANDLE_VALUE;
static void put(const char *s)
{
    DWORD n;
    WriteFile(out, s, lstrlenA(s), &n, 0);
    if (serial != INVALID_HANDLE_VALUE)
        WriteFile(serial, s, lstrlenA(s), &n, 0);
}

/* Each case: the locale, the flags, the two strings and their counts
 * (-1: up to the zero). */
static const struct {
    DWORD lcid, flags;
    const char *a;
    int na;
    const char *b;
    int nb;
} cases[] = {
    /* Danish: "aa" is "a with ring", after "z". */
    { 0x406, 0, "aa", -1, "z", -1 },
    { 0x406, 0, "aa", -1, "\xe5", -1 },
    { 0x406, 0, "aa", -1, "ab", -1 },
    { 0x406, 0, "aab", -1, "abb", -1 },
    { 0x406, 0, "baa", -1, "bz", -1 },
    { 0x406, 0, "Aa", -1, "aa", -1 },
    { 0x406, 0, "AA", -1, "aa", -1 },
    { 0x406, 0, "aA", -1, "aa", -1 },
    { 0x406, 0, "aA", -1, "az", -1 },
    { 0x406, 0, "a", -1, "aa", -1 },
    { 0x406, 0, "aaa", -1, "\xe5" "a", -1 },
    { 0x406, 0, "xaa", -1, "xz", -1 },
    { 0x406, NORM_IGNORECASE, "AA", -1, "aa", -1 },
    { 0x406, NORM_IGNORECASE, "AA", -1, "\xe5", -1 },
    { 0x406, NORM_IGNORENONSPACE, "aa", -1, "\xe5", -1 },
    { 0x406, 0, "aab", 2, "\xe5", 1 },
    { 0x406, 0, "aab", 1, "ab", 1 },
    { 0x406, 0, "aa", 2, "z", 1 },
    { 0x406, SORT_STRINGSORT, "aa", -1, "z", -1 },
    { 0x406, 0, "\xe6", -1, "z", -1 },
    { 0x406, 0, "\xf8", -1, "\xe6", -1 },
    /* Norwegian. */
    { 0x414, 0, "aa", -1, "z", -1 },
    { 0x414, 0, "aa", -1, "\xe5", -1 },
    /* Traditional Spanish: "ch" after "c", "ll" after "l". */
    { 0x40a, 0, "ch", -1, "cz", -1 },
    { 0x40a, 0, "chico", -1, "cuna", -1 },
    { 0x40a, 0, "llama", -1, "luz", -1 },
    { 0x40a, 0, "lz", -1, "ll", -1 },
    { 0x40a, 0, "c", -1, "ch", -1 },
    { 0x40a, 0, "CH", -1, "ch", -1 },
    { 0x40a, 0, "Ch", -1, "cH", -1 },
    { 0x40a, 0, "ach", -1, "acz", -1 },
    { 0x40a, 0, "cha", -1, "chb", -1 },
    { 0x40a, NORM_IGNORECASE, "CH", -1, "ch", -1 },
    { 0x40a, 0, "\xf1", -1, "nz", -1 },
    { 0x40a, 0, "\xf1", -1, "o", -1 },
    { 0x40a, 0, "chz", 1, "cz", 1 },
    /* Modern Spanish and Mexican: no pairs. */
    { 0xc0a, 0, "ch", -1, "cz", -1 },
    { 0x80a, 0, "ch", -1, "cz", -1 },
    /* Czech (1250): "ch" after "h". */
    { 0x405, 0, "ch", -1, "h", -1 },
    { 0x405, 0, "chata", -1, "hrad", -1 },
    { 0x405, 0, "ch", -1, "i", -1 },
    { 0x405, 0, "c", -1, "\xe8", -1 },
    { 0x405, 0, "\xe8", -1, "d", -1 },
    { 0x405, 0, "r", -1, "\xf8", -1 },
    { 0x405, 0, "\xf8", -1, "s", -1 },
    /* Hungarian (1250): "cs", "dzs". */
    { 0x40e, 0, "cs", -1, "cz", -1 },
    { 0x40e, 0, "csa", -1, "cz", -1 },
    { 0x40e, 0, "dz", -1, "dzs", -1 },
    { 0x40e, 0, "dzs", -1, "dzz", -1 },
    { 0x40e, 0, "dzsa", -1, "dzz", -1 },
    { 0x40e, 0, "ccs", -1, "csc", -1 },
    { 0x40e, 0, "gy", -1, "gz", -1 },
    { 0x40e, 0, "o", -1, "\xf6", -1 },
    /* Slovak, Croatian, Polish, Romanian, Slovenian (1250). */
    { 0x41b, 0, "ch", -1, "h", -1 },
    { 0x41a, 0, "lj", -1, "lz", -1 },
    { 0x41a, 0, "nj", -1, "nz", -1 },
    { 0x415, 0, "\xb9", -1, "b", -1 },
    { 0x415, 0, "a", -1, "\xb9", -1 },
    { 0x418, 0, "\xe3", -1, "b", -1 },
    { 0x424, 0, "\xe8", -1, "d", -1 },
    /* Russian, Ukrainian (1251). */
    { 0x419, 0, "\xe0", -1, "\xe1", -1 },
    { 0x419, 0, "\xe5", -1, "\xb8", -1 },
    { 0x419, 0, "\xb8", -1, "\xe6", -1 },
    { 0x419, NORM_IGNORECASE, "\xc0\xc1", -1, "\xe0\xe1", -1 },
    { 0x419, 0, "z", -1, "\xe0", -1 },
    { 0x422, 0, "\xb3", -1, "\xe8", -1 },
    { 0x422, 0, "\xbf", -1, "\xe9", -1 },
    /* Greek (1253), Turkish (1254). */
    { 0x408, 0, "\xe1", -1, "\xe2", -1 },
    { 0x408, NORM_IGNORECASE, "\xc1", -1, "\xe1", -1 },
    { 0x408, 0, "\xdc", -1, "\xe1", -1 },
    { 0x41f, 0, "\xfd", -1, "i", -1 },
    { 0x41f, 0, "i", -1, "\xfd", -1 },
    { 0x41f, 0, "\xe7", -1, "d", -1 },
    { 0x41f, 0, "\xfe", -1, "t", -1 },
    /* Estonian, Latvian, Lithuanian (1257). */
    { 0x425, 0, "z", -1, "\xfe", -1 },
    { 0x425, 0, "\xf5", -1, "\xe4", -1 },
    { 0x426, 0, "\xe8", -1, "d", -1 },
    { 0x427, 0, "y", -1, "j", -1 },
    /* French: accents compared from the end. */
    { 0x40c, 0, "cot\xe9", -1, "c\xf4te", -1 },
    { 0x409, 0, "cot\xe9", -1, "c\xf4te", -1 },
    /* English and German (phone book) for reference. */
    { 0x409, 0, "aa", -1, "z", -1 },
    { 0x409, 0, "ch", -1, "cz", -1 },
    { 0x10407, 0, "\xe4", -1, "af", -1 },
    { 0x407, 0, "\xe4", -1, "af", -1 },
};

void mainCRTStartup(void)
{
    char line[160];
    int i;
    out = CreateFileA("C:\\CMPLOC.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    serial = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    for (i = 0; i < (int)(sizeof cases / sizeof cases[0]); i++) {
        int result;
        SetLastError(1234);
        result = CompareStringA(cases[i].lcid, cases[i].flags, cases[i].a, cases[i].na, cases[i].b, cases[i].nb);
        wsprintfA(line, "%d %04lX %lX %d %lu\r\n", i, cases[i].lcid, cases[i].flags, result,
                  result ? 0 : GetLastError());
        put(line);
    }
    put("done\r\n");
    put("MEASURE_DONE\r\n");
    CloseHandle(out);
    ExitProcess(0);
}
