/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * A child process inherits a named SEC_RESERVE mapping of which the parent has
 * committed one page only (tools/test_reserved_mapping_child_host.py).
 * Office 97's Find Fast starts its second process this way.
 *
 *   parent=mapping,view,committed page  child=started,exit code
 *
 * The child answers 42 when it reads the parent's value.
 */
#include <windows.h>

void *memset(void *p, int c, unsigned n)
{
    unsigned char *q = p;
    while (n--)
        *q++ = (unsigned char)c;
    return p;
}

static HANDLE out = INVALID_HANDLE_VALUE;
static void line(const char *text)
{
    DWORD n;
    char row[200];
    lstrcpyA(row, text);
    lstrcatA(row, "\r\n");
    WriteFile(out, row, lstrlenA(row), &n, 0);
}

void mainCRTStartup(void)
{
    char text[200], path[MAX_PATH], *p = GetCommandLineA(), *mark = 0;
    SECURITY_ATTRIBUTES inherit = {sizeof inherit, 0, TRUE};
    STARTUPINFOA start;
    PROCESS_INFORMATION process;
    HANDLE mapping;
    DWORD *view, *page, code = 0;
    BOOL started;
    for (; *p; ++p)
        if (*p == '#')
            mark = p + 1;
    if (mark)
    {
        DWORD handle = 0;
        while (*mark >= '0' && *mark <= '9')
            handle = handle * 10 + (*mark++ - '0');
        view = MapViewOfFile((HANDLE)handle, FILE_MAP_WRITE, 0, 0, 0);
        ExitProcess(!view ? 1 : view[5] == 0x12345678 ? 42 : 2);
    }
    CreateDirectoryA("C:\\RESMAP", 0);
    out = CreateFileA("C:\\RESMAP\\RESULT.TXT", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
    mapping = CreateFileMappingA(INVALID_HANDLE_VALUE, &inherit, PAGE_READWRITE | SEC_RESERVE, 0, 0x340000,
                                 "Neo98ReservedMapping");
    view = mapping ? MapViewOfFile(mapping, FILE_MAP_WRITE, 0, 0, 0) : 0;
    page = view ? VirtualAlloc(view, 4096, MEM_COMMIT, PAGE_READWRITE) : 0;
    if (page)
        page[5] = 0x12345678;
    wsprintfA(text, "parent=%d,%d,%d", mapping != 0, view != 0, page != 0);
    line(text);
    GetModuleFileNameA(0, path, sizeof path);
    wsprintfA(text, "\"%s\" #%lu", path, (DWORD)mapping);
    ZeroMemory(&start, sizeof start);
    start.cb = sizeof start;
    started = CreateProcessA(path, text, 0, 0, TRUE, 0, 0, 0, &start, &process);
    if (started)
    {
        WaitForSingleObject(process.hProcess, 10000);
        GetExitCodeProcess(process.hProcess, &code);
    }
    wsprintfA(text, "child=%d,%lu", started != 0, code);
    line(text);
    CloseHandle(out);
    ExitProcess(0);
}
