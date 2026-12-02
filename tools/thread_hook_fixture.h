/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 Andreas Horvath
 *
 * What tools/thread_hook_fixture.c and its DLL share. */
#define MAP_NAME "THRHOOKMAP"
enum { NEXT_HANDLE, NEXT_ZERO, NEXT_NONE };
struct Shared
{
    DWORD thread[4]; /* of S, the fixture, and of the two threads of the second process */
    HWND window[4];
    HHOOK hook[4];
    DWORD next, rewrite;
    LONG length;
    char text[4000];
};
static void Add(struct Shared *s, const char *text)
{
    while (*text && s->length < (LONG)sizeof s->text - 1) s->text[s->length++] = *text++;
    s->text[s->length] = 0;
}
static const char *Who(struct Shared *s)
{
    const DWORD thread = GetCurrentThreadId();
    return thread == s->thread[0] ? "S" : thread == s->thread[1] ? "R1" : thread == s->thread[2] ? "R2" : "?";
}
static void Heard(struct Shared *s, const char *name, unsigned number)
{
    char line[64];
    wsprintfA(line, " %s(%s,%x)", name, Who(s), number);
    Add(s, line);
}
