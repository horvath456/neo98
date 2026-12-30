// SPDX-License-Identifier: GPL-2.0-or-later
// CreateProcessA with an lpCurrentDirectory that has no drive
// (tools/test_child_directory_host.py). Started from E:\, it starts
// \SUB\CHILD.EXE, a copy of itself, in \SUB\, in SUB and in C:SYSTEM, with
// C:\WINDOWS as its directory of drive C:; the child writes its current
// directory and the full name of C:X into C:\CHILDDIR.TXT. It then starts
// CHILD.EXE by its bare name, as the application and in the command line, with
// a copy beside itself and one in \SUB; there the child writes which of the
// two it is.
typedef unsigned U;
#define API __declspec(dllimport) __stdcall
API U CreateProcessA(const char *, char *, void *, void *, U, U, void *, const char *, U *, U *);
API U WaitForSingleObject(U, U);
API U SetCurrentDirectoryA(const char *);
API U GetCurrentDirectoryA(U, char *);
API U GetFullPathNameA(const char *, U, char *, char **);
API const char *GetCommandLineA(void);
API U GetModuleFileNameA(U, char *, U);
API U CreateFileA(const char *, U, U, void *, U, U, U);
API U SetFilePointer(U, U, U *, U);
API U WriteFile(U, const void *, U, U *, void *);
API U CloseHandle(U);
API U GetLastError(void);
API void ExitProcess(U);

static char text[300];
static void line(U size)
{
    U done;
    const U file = CreateFileA("C:\\CHILDDIR.TXT", 0x40000000, 0, 0, 4, 0, 0);
    SetFilePointer(file, 0, 0, 2);
    text[size++] = '\r';
    text[size++] = '\n';
    WriteFile(file, text, size, &done, 0);
    CloseHandle(file);
}
static void create(const char *application, const char *command, const char *directory)
{
    static U startup[17], process[4];
    char writable[40];
    U error, i = 0;
    while (command && (writable[i] = command[i]) != 0)
        ++i;
    startup[0] = sizeof startup;
    if (CreateProcessA(application, command ? writable : 0, 0, 0, 0, 0, 0, directory, startup, process))
    {
        WaitForSingleObject(process[0], 10000);
        return;
    }
    error = GetLastError();
    text[0] = '!';
    text[1] = (char)('0' + error / 100 % 10);
    text[2] = (char)('0' + error / 10 % 10);
    text[3] = (char)('0' + error % 10);
    line(4);
}
static void start(const char *directory)
{
    create("\\SUB\\CHILD.EXE", 0, directory);
}
void mainCRTStartup(void)
{
    const U size = GetModuleFileNameA(0, text, sizeof text);
    if (size > 9 && text[size - 9] == 'C') // ...\CHILD.EXE
    {
        const char *end = GetCommandLineA();
        char *name;
        while (*end)
            ++end;
        if (end[-1] == '?')
            line(size);
        else
        {
            line(GetCurrentDirectoryA(260, text));
            line(GetFullPathNameA("C:X", 260, text, &name));
        }
        ExitProcess(0);
    }
    SetCurrentDirectoryA("C:\\WINDOWS");
    SetCurrentDirectoryA("E:\\");
    start("\\SUB\\");
    start("SUB");
    start("C:SYSTEM");
    SetCurrentDirectoryA("E:\\SUB");
    create("CHILD.EXE", "CHILD.EXE ?", 0);
    create(0, "CHILD.EXE ?", 0);
    SetCurrentDirectoryA("C:\\");
    create("CHILD.EXE", "CHILD.EXE ?", 0);
    ExitProcess(0);
}
