// SPDX-License-Identifier: GPL-2.0-or-later
// APPS.INF, the list of MS-DOS programs PIFMGR knows without a PIF.
//
// Windows 95 and 98 keep it in WINDOWS\INF\APPS.INF. Its [PIF95] section has
// a line per program file:
//
//     EDIT.COM=%EDIT.COM%,pifmgr.dll,12,1,EDIT.COM,ATTRIB.EXE,1
//
// the title (a %key% of [Strings]), the icon file and its index, a flag, the
// section with the program's settings, a file that lies beside the program
// when this line is the right one (a name can have several lines, one per
// program of that name), and one more flag. PIFMGR opens the properties of a
// program that has no PIF from such a line: the title and the icon are the
// line's (PROGMAN.EXE when the line names no file), the other file is kept,
// the working folder is the program's unless the flag is 1, and the record
// says the settings came from APPS.INF (PRGINIT_INFSETTINGS). Measured in
// Windows 95 OSR2 and 98 SE with tools/dos_title_fixture.c: EDIT.COM is
// "MS-DOS Editor" with pifmgr.dll,12, ATTRIB.EXE and no working folder;
// BASIC.COM is "Microsoft Basic" with PROGMAN.EXE,6 and its own folder;
// neither has "Close on exit".
#pragma once

namespace Win98AppsInf
{
struct Entry
{
    char title[64];
    char icon_file[80];
    unsigned icon_index;
    // The fourth field: 1 leaves the working folder empty; otherwise it is
    // the program's own folder.
    bool no_folder;
    char section[64];
    char other_file[80];
};

namespace Detail
{
inline char Fold(char c) { return c >= 'a' && c <= 'z' ? (char)(c - 32) : c; }
inline bool Same(const char *a, unsigned an, const char *b, unsigned bn)
{
    if (an != bn) return false;
    for (unsigned i = 0; i < an; ++i)
        if (Fold(a[i]) != Fold(b[i])) return false;
    return true;
}
inline unsigned Length(const char *s) { unsigned n = 0; while (s[n]) ++n; return n; }
inline bool Space(char c) { return c == ' ' || c == '\t'; }

// The lines of a section: calls `line(key, key_length, value, value_length)`
// for every "key=value" between "[name]" and the next section, until it
// answers false. A semicolon outside of quotes begins a comment: the Spanish
// APPS.INF has COMMAND.COM = "MS-DOS" ; Keep like this.
template <typename Line>
inline void Lines(const char *text, unsigned size, const char *name, Line line)
{
    bool inside = false;
    const unsigned name_length = Length(name);
    for (unsigned at = 0; at < size;)
    {
        unsigned end = at;
        while (end < size && text[end] != '\n' && text[end] != '\r') ++end;
        unsigned a = at, b = end;
        at = end;
        while (at < size && (text[at] == '\n' || text[at] == '\r')) ++at;
        while (a < b && Space(text[a])) ++a;
        while (b > a && Space(text[b - 1])) --b;
        if (a == b || text[a] == ';') continue;
        if (text[a] == '[')
        {
            unsigned close = a + 1;
            while (close < b && text[close] != ']') ++close;
            inside = Same(text + a + 1, close - a - 1, name, name_length);
            continue;
        }
        if (!inside) continue;
        unsigned equal = a;
        while (equal < b && text[equal] != '=') ++equal;
        if (equal == b) continue;
        unsigned key_end = equal;
        while (key_end > a && Space(text[key_end - 1])) --key_end;
        unsigned value = equal + 1;
        while (value < b && Space(text[value])) ++value;
        bool quoted = false;
        for (unsigned i = value; i < b; ++i)
        {
            if (text[i] == '"') quoted = !quoted;
            if (text[i] == ';' && !quoted) b = i;
        }
        while (b > value && Space(text[b - 1])) --b;
        if (!line(text + a, key_end - a, text + value, b - value)) return;
    }
}

// The field `index` (from 0) of a comma separated value, without blanks
// and quotes.
inline void Field(const char *value, unsigned length, unsigned index, char *out, unsigned capacity)
{
    unsigned at = 0;
    for (unsigned i = 0; i < index && at <= length; ++i)
    {
        while (at < length && value[at] != ',') ++at;
        ++at;
    }
    unsigned n = 0;
    if (at <= length)
    {
        unsigned end = at;
        while (end < length && value[end] != ',') ++end;
        while (at < end && Space(value[at])) ++at;
        while (end > at && Space(value[end - 1])) --end;
        if (end - at >= 2 && value[at] == '"' && value[end - 1] == '"') { ++at; --end; }
        for (; at < end && n + 1 < capacity; ++at) out[n++] = value[at];
    }
    if (capacity) out[n] = 0;
}
} // namespace Detail

// The line of [PIF95] for the program file `name` (no folder) whose other
// file, if it names one, exists (`exists` answers for a file name beside the
// program). The title is resolved through [Strings].
template <typename Exists>
inline bool Find(const char *text, unsigned size, const char *name, Exists exists, Entry &out)
{
    using namespace Detail;
    bool found = false;
    const unsigned name_length = Length(name);
    char key[64] = {};
    Lines(text, size, "PIF95", [&](const char *k, unsigned kn, const char *v, unsigned vn) {
        if (!Same(k, kn, name, name_length)) return true;
        Entry e = {};
        Field(v, vn, 5, e.other_file, sizeof e.other_file);
        if (e.other_file[0] && !exists(e.other_file)) return true;
        Field(v, vn, 0, key, sizeof key);
        Field(v, vn, 1, e.icon_file, sizeof e.icon_file);
        char index[16];
        Field(v, vn, 2, index, sizeof index);
        for (const char *p = index; *p >= '0' && *p <= '9'; ++p) e.icon_index = e.icon_index * 10 + (unsigned)(*p - '0');
        char flag[8];
        Field(v, vn, 3, flag, sizeof flag);
        e.no_folder = flag[0] == '1' && !flag[1];
        Field(v, vn, 4, e.section, sizeof e.section);
        out = e;
        found = true;
        return false;
    });
    if (!found) return false;
    // %KEY% names a line of [Strings]; anything else is the title itself.
    const unsigned key_length = Length(key);
    if (key_length >= 2 && key[0] == '%' && key[key_length - 1] == '%')
    {
        out.title[0] = 0;
        Lines(text, size, "Strings", [&](const char *k, unsigned kn, const char *v, unsigned vn) {
            if (!Same(k, kn, key + 1, key_length - 2)) return true;
            // The whole value: a title may have a comma inside its quotes.
            if (vn >= 2 && v[0] == '"' && v[vn - 1] == '"') { ++v; vn -= 2; }
            unsigned n = 0;
            for (; n < vn && n + 1 < sizeof out.title; ++n) out.title[n] = v[n];
            out.title[n] = 0;
            return false;
        });
    }
    else
    {
        unsigned n = 0;
        for (; key[n] && n + 1 < sizeof out.title; ++n) out.title[n] = key[n];
        out.title[n] = 0;
    }
    return true;
}
} // namespace Win98AppsInf
