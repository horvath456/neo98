/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The type texts of SHGetFileInfoA (tools/test_shell_type_name_host.py,
 * docs/WIN16-ENTRIES.md): SHGFI_TYPENAME, with and without
 * SHGFI_USEFILEATTRIBUTES, of names whose extension has a type in the
 * registry, of names whose extension has none, of a name without an
 * extension and of a folder, for a file that is there and for one that is
 * not. One line per call: the path, the attributes and flags asked, the
 * answer, the type and the display name.
 *
 * SHELL32 of Windows 98 builds the type of an extension without a type from
 * two texts ("%s File" and "File") it loads into its shared data section
 * once, when it first looks whether an extension is to be hidden (DefView,
 * the desktop's view among them) or opens the File Types page; before that
 * the type of such a name is empty in every process. Under Explorer the
 * desktop has done so before any program runs.
 *
 * C:\SHTYPE.TXT and COM1 get the lines, the last on COM1 "MEASURE_DONE"
 * (C:\SHTYPE.END says the program is through):
 * the same program measures the real Windows under QEMU.
 */
#include <windows.h>
#include <shellapi.h>

void *memset(void *p, int c, unsigned n)
{
    unsigned char *q = p;
    while (n--)
        *q++ = (unsigned char)c;
    return p;
}

static HANDLE out = INVALID_HANDLE_VALUE, serial = INVALID_HANDLE_VALUE;
static void line(const char *text)
{
    DWORD n;
    char row[600];
    lstrcpynA(row, text, sizeof row - 2);
    lstrcatA(row, "\r\n");
    if (out != INVALID_HANDLE_VALUE)
        WriteFile(out, row, lstrlenA(row), &n, 0);
    if (serial != INVALID_HANDLE_VALUE)
        WriteFile(serial, row, lstrlenA(row), &n, 0);
}

static void ask(const char *path, DWORD attributes, UINT flags)
{
    SHFILEINFOA info;
    DWORD answer;
    char text[600];
    memset(&info, 0, sizeof info);
    answer = (DWORD)SHGetFileInfoA(path, attributes, &info, sizeof info, flags);
    wsprintfA(text, "%s|%x|%x=%x,type=%s,name=%s", path, (unsigned)attributes, flags, (unsigned)answer,
              info.szTypeName, info.szDisplayName);
    line(text);
}

void mainCRTStartup(void)
{
    HANDLE file;
    out = CreateFileA("C:\\SHTYPE.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    serial = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    file = CreateFileA("C:\\SHTYPE.QQQ", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
    CloseHandle(file);
    ask("C:\\NOFILE.XYZ", FILE_ATTRIBUTE_NORMAL, SHGFI_USEFILEATTRIBUTES | SHGFI_TYPENAME);
    ask("NOFILE.XYZ", FILE_ATTRIBUTE_NORMAL, SHGFI_USEFILEATTRIBUTES | SHGFI_TYPENAME);
    ask("C:\\NOFILE.xyz", FILE_ATTRIBUTE_NORMAL, SHGFI_USEFILEATTRIBUTES | SHGFI_TYPENAME);
    ask("C:\\NOFILE", FILE_ATTRIBUTE_NORMAL, SHGFI_USEFILEATTRIBUTES | SHGFI_TYPENAME);
    ask("C:\\NOFILE.TXT", FILE_ATTRIBUTE_NORMAL, SHGFI_USEFILEATTRIBUTES | SHGFI_TYPENAME);
    ask("C:\\NODIR", FILE_ATTRIBUTE_DIRECTORY, SHGFI_USEFILEATTRIBUTES | SHGFI_TYPENAME);
    ask("C:\\NOFILE.XYZ", FILE_ATTRIBUTE_NORMAL,
        SHGFI_USEFILEATTRIBUTES | SHGFI_TYPENAME | SHGFI_DISPLAYNAME);
    ask("C:\\WINDOWS\\WIN.INI", 0, SHGFI_TYPENAME);
    ask("C:\\SHTYPE.QQQ", 0, SHGFI_TYPENAME | SHGFI_DISPLAYNAME);
    line("MEASURE_DONE");
    CloseHandle(out);
    CloseHandle(CreateFileA("C:\\SHTYPE.END", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0));
    ExitProcess(0);
}
