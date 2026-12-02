/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 Andreas Horvath
 *
 * The hook DLL of tools/thread_hook_fixture.c. Its procedures write what they
 * hear into the shared memory of the fixture, as procedure(process and
 * thread,message or code); then they call the next hook, with the handle the
 * fixture put there, with 0, or not at all. */
#include <windows.h>
#include "thread_hook_fixture.h"

static struct Shared *Map(void)
{
    static struct Shared *shared;
    if (!shared)
    {
        HANDLE map = OpenFileMappingA(FILE_MAP_WRITE, FALSE, MAP_NAME);
        if (map) shared = (struct Shared *)MapViewOfFile(map, FILE_MAP_WRITE, 0, 0, 0);
    }
    return shared;
}
static LRESULT Next(struct Shared *s, int slot, int code, WPARAM wp, LPARAM lp)
{
    if (!s || s->next == NEXT_NONE) return 0;
    return CallNextHookEx(s->next == NEXT_HANDLE ? s->hook[slot] : 0, code, wp, lp);
}
static LRESULT Messages(int slot, const char *name, int code, WPARAM wp, LPARAM lp)
{
    struct Shared *s = Map();
    MSG *m = (MSG *)lp;
    if (s && code >= 0 && wp == PM_REMOVE && m->message >= WM_APP && m->message < WM_APP + 0x100)
    {
        Heard(s, name, m->message);
        if (s->rewrite) m->wParam = s->rewrite;
    }
    return Next(s, slot, code, wp, lp);
}
__declspec(dllexport) LRESULT CALLBACK MessagesA(int code, WPARAM wp, LPARAM lp) { return Messages(0, "a", code, wp, lp); }
__declspec(dllexport) LRESULT CALLBACK MessagesB(int code, WPARAM wp, LPARAM lp) { return Messages(1, "b", code, wp, lp); }
__declspec(dllexport) LRESULT CALLBACK Sent(int code, WPARAM wp, LPARAM lp)
{
    struct Shared *s = Map();
    CWPSTRUCT *c = (CWPSTRUCT *)lp;
    if (s && code >= 0 && c->message >= WM_APP && c->message < WM_APP + 0x100) Heard(s, wp ? "sent1" : "sent0", c->message);
    return Next(s, 0, code, wp, lp);
}
__declspec(dllexport) LRESULT CALLBACK Cbt(int code, WPARAM wp, LPARAM lp)
{
    struct Shared *s = Map();
    char name[32];
    if (s && (code == HCBT_CREATEWND || code == HCBT_DESTROYWND) && GetClassNameA((HWND)wp, name, sizeof name) &&
        !lstrcmpA(name, "THRCHILD"))
        Heard(s, "cbt", code);
    return Next(s, 0, code, wp, lp);
}
BOOL WINAPI DllEntry(HINSTANCE instance, DWORD reason, LPVOID reserved)
{
    (void)instance, (void)reason, (void)reserved;
    return TRUE;
}
