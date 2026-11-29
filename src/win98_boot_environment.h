// SPDX-License-Identifier: GPL-2.0-or-later
// The environment of the session: what IO.SYS makes of CONFIG.SYS, what
// COMMAND.COM makes of AUTOEXEC.BAT, and what Windows adds when WIN.COM
// starts it (docs/ENVIRONMENT.md, measured in Windows 98 SE under QEMU with
// tools/session_environment_fixture.c). Every program without an environment
// of its parent's starts with this block, and so does every MS-DOS window.
//
// Modelled: CONFIG.SYS's SET and SHELL=, AUTOEXEC.BAT's SET, PATH and PROMPT
// with %NAME% and %% expanded, and CMDLINE=WIN. Not modelled: the lines that
// load drivers or programs (DEVICE=, INSTALL=, a program in AUTOEXEC.BAT and
// what it would change), the multi-configuration menu of CONFIG.SYS, and IF,
// GOTO, FOR and CALL of AUTOEXEC.BAT; they are passed over.
#pragma once
#include <stdio.h>
#include <string.h>
namespace Win98BootEnvironment
{
// A DOS environment holds at most 32 KB.
constexpr unsigned Capacity = 32768;
constexpr unsigned LineCapacity = 1024;
struct Block
{
    // "NAME=value" strings, each with its zero, and a zero after the last.
    char text[Capacity];
    unsigned used = 0; // the bytes of the strings, without the final zero
    void Clear() { used = 0; text[0] = text[1] = 0; }
    // The string of NAME (compared as it is spelled), or null.
    const char *Find(const char *name, unsigned length) const
    {
        for (unsigned at = 0; at < used;)
        {
            const char *entry = text + at;
            const unsigned size = (unsigned)strlen(entry);
            if (size > length && entry[length] == '=' && !memcmp(entry, name, length)) return entry;
            at += size + 1;
        }
        return nullptr;
    }
    void Remove(const char *name, unsigned length)
    {
        if (const char *entry = Find(name, length))
        {
            const unsigned at = (unsigned)(entry - text), size = (unsigned)strlen(entry) + 1;
            memmove(text + at, text + at + size, used - at - size);
            used -= size;
            text[used] = 0;
        }
    }
    // NAME=value at the end, in place of an earlier one of the same name;
    // an empty value only takes the name out.
    bool Set(const char *name, unsigned length, const char *value, unsigned value_length)
    {
        Remove(name, length);
        if (!value_length) return true;
        if (used + length + value_length + 3 > Capacity) return false;
        memcpy(text + used, name, length);
        text[used + length] = '=';
        memcpy(text + used + length + 1, value, value_length);
        used += length + value_length + 2;
        text[used - 1] = 0;
        text[used] = 0;
        return true;
    }
    bool Set(const char *name, const char *value) { return Set(name, (unsigned)strlen(name), value, (unsigned)strlen(value)); }
};

inline bool Blank(char c) { return c == ' ' || c == '\t'; }
inline char Upper(char c) { return c >= 'a' && c <= 'z' ? char(c - 32) : c; }
// The keyword at the start of `line` (case does not matter), followed by a
// blank, '=' or the end; answers where its argument starts.
inline const char *Keyword(const char *line, const char *word)
{
    unsigned i = 0;
    for (; word[i]; ++i)
        if (Upper(line[i]) != word[i]) return nullptr;
    return !line[i] || Blank(line[i]) || line[i] == '=' ? line + i : nullptr;
}

// The lines of a text file, CR LF or LF, each without its end; a line longer
// than LineCapacity is cut. Text after a Ctrl+Z is not read, as by DOS.
template <class F> void Lines(const char *bytes, unsigned size, F line)
{
    char text[LineCapacity];
    for (unsigned at = 0; at < size && bytes[at] != 0x1a;)
    {
        unsigned end = at;
        while (end < size && bytes[end] != '\r' && bytes[end] != '\n' && bytes[end] != 0x1a) ++end;
        const unsigned n = end - at < LineCapacity - 1 ? end - at : LineCapacity - 1;
        memcpy(text, bytes + at, n);
        text[n] = 0;
        line(text);
        at = end;
        if (at < size && bytes[at] == '\r') ++at;
        if (at < size && bytes[at] == '\n') ++at;
    }
}

// COMMAND.COM's expansion of a batch line: %NAME% is the value of NAME (the
// name in capitals), nothing when there is none; %% is one %; a % without a
// closing one stays.
inline void Expand(const Block &block, const char *line, char (&out)[LineCapacity])
{
    unsigned n = 0;
    for (const char *p = line; *p && n + 1 < LineCapacity;)
    {
        if (*p != '%') { out[n++] = *p++; continue; }
        if (p[1] == '%') { out[n++] = '%'; p += 2; continue; }
        const char *close = strchr(p + 1, '%');
        if (!close) { out[n++] = *p++; continue; }
        char name[LineCapacity];
        unsigned length = 0;
        for (const char *q = p + 1; q < close; ++q) name[length++] = Upper(*q);
        if (const char *entry = length ? block.Find(name, length) : nullptr)
            for (const char *v = entry + length + 1; *v && n + 1 < LineCapacity;) out[n++] = *v++;
        p = close + 1;
    }
    out[n] = 0;
}

// The block WIN.COM gets and Windows hands its programs. `windows` is the
// Windows folder ("C:\WINDOWS"); a file that does not exist is null;
// `folder` answers whether a folder exists.
template <class F>
inline void Build(const char *config, unsigned config_size, const char *autoexec, unsigned autoexec_size,
                  const char *windows, F folder, Block &block)
{
    block.Clear();
    char comspec[LineCapacity];
    snprintf(comspec, sizeof comspec, "%s\\COMMAND.COM", windows);
    // CONFIG.SYS: its SET lines come first, in their order, and SHELL= names
    // the command interpreter: COMSPEC is the folder its command line names
    // (COMMAND.COM's first argument) with COMMAND.COM, or else the program.
    if (config)
        Lines(config, config_size, [&](const char *line) {
            while (Blank(*line)) ++line;
            if (const char *rest = Keyword(line, "SET"))
            {
                while (Blank(*rest)) ++rest;
                const char *equal = strchr(rest, '=');
                if (!equal || equal == rest) return;
                char name[LineCapacity];
                unsigned length = 0;
                for (const char *q = rest; q < equal; ++q) name[length++] = Upper(*q);
                block.Set(name, length, equal + 1, (unsigned)strlen(equal + 1));
            }
            else if (const char *shell = Keyword(line, "SHELL"))
            {
                while (Blank(*shell) || *shell == '=') ++shell;
                char program[LineCapacity], folder[LineCapacity] = {};
                unsigned n = 0;
                while (*shell && !Blank(*shell)) program[n++] = *shell++;
                program[n] = 0;
                while (*shell)
                {
                    while (Blank(*shell)) ++shell;
                    char token[LineCapacity];
                    unsigned t = 0;
                    while (*shell && !Blank(*shell)) token[t++] = *shell++;
                    token[t] = 0;
                    if (t && token[0] != '/' && !folder[0])
                    {
                        snprintf(folder, sizeof folder, "%s", token);
                        break;
                    }
                }
                if (folder[0])
                {
                    const unsigned f = (unsigned)strlen(folder);
                    snprintf(comspec, sizeof comspec, "%s%sCOMMAND.COM", folder, folder[f - 1] == '\\' ? "" : "\\");
                }
                else if (n)
                    snprintf(comspec, sizeof comspec, "%s", program);
            }
        });
    // IO.SYS: the TEMP folder Setup makes, the prompt, the Windows folder and
    // its COMMAND folder on the path, and the command interpreter.
    char temp[LineCapacity], path[LineCapacity];
    snprintf(temp, sizeof temp, "%s\\TEMP", windows);
    snprintf(path, sizeof path, "%s;%s\\COMMAND", windows, windows);
    const char *const defaults[][2] = {{"TMP", temp}, {"TEMP", temp}, {"PROMPT", "$p$g"}, {"winbootdir", windows},
                                       {"PATH", path}, {"COMSPEC", comspec}};
    for (const auto &item : defaults)
        if (!block.Find(item[0], (unsigned)strlen(item[0]))) block.Set(item[0], item[1]);
    // AUTOEXEC.BAT: a SET puts its variable at the end (an empty value takes
    // it out), PATH and PROMPT are SET PATH= and SET PROMPT=; the name of a
    // SET is in capitals, its value as written, with %NAME% expanded.
    if (autoexec && autoexec_size)
    {
        Lines(autoexec, autoexec_size, [&](const char *raw) {
            char line[LineCapacity];
            Expand(block, raw, line);
            const char *p = line;
            while (Blank(*p) || *p == '@') ++p;
            if (const char *rest = Keyword(p, "SET"))
            {
                while (Blank(*rest)) ++rest;
                const char *equal = strchr(rest, '=');
                // A second = in the line is a syntax error of COMMAND.COM's
                // SET (SET A=b=c sets nothing).
                if (!equal || equal == rest || strchr(equal + 1, '=')) return;
                char name[LineCapacity];
                unsigned length = 0;
                for (const char *q = rest; q < equal; ++q) name[length++] = Upper(*q);
                block.Set(name, length, equal + 1, (unsigned)strlen(equal + 1));
                return;
            }
            static const char *const commands[] = {"PATH", "PROMPT"};
            for (const char *command : commands)
                if (const char *rest = Keyword(p, command))
                {
                    while (Blank(*rest) || *rest == '=') ++rest;
                    // PATH alone shows the path; PATH ; clears it. PATH
                    // writes its path in capitals, PROMPT as it is.
                    if (!*rest && command[1] == 'A') return;
                    char value[LineCapacity];
                    unsigned n = 0;
                    for (; rest[n] && n + 1 < LineCapacity; ++n) value[n] = command[1] == 'A' ? Upper(rest[n]) : rest[n];
                    value[n] = 0;
                    block.Set(command, *rest == ';' && command[1] == 'A' ? "" : value);
                    return;
                }
        });
        // COMMAND.COM then starts WIN.COM, and every program it starts gets
        // its command line in CMDLINE.
        block.Set("CMDLINE", "WIN");
    }
    // Windows takes a TEMP whose folder does not exist out where it stands:
    // the string becomes as many x as it has characters (TMP stays as it
    // is; measured in Windows 98 SE and 95 OSR2).
    if (const char *temp = block.Find("TEMP", 4))
        if (!folder(temp + 5))
            memset(block.text + (temp - block.text), 'x', strlen(temp));
    block.Set("windir", windows);
}
} // namespace Win98BootEnvironment
