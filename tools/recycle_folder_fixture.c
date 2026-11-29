/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Deletes a folder and a file of D: into the Recycle Bin, lists the Recycle
   Bin through SHELL32's folder object (as Explorer's window of it does) and
   reads D:\RECYCLED\INFO2 afterwards (tools/test_recycle_folder_host.py).

   SHELL32 checks its records against the files it finds with
   FindFirstFileA("D:\RECYCLED\D*.*"); the folder it moved there is DD0
   (D, the drive, the record's index), without an extension. The line goes
   to D:\RBFOLDER.TXT as well. Prints RECYCLE FOLDER delete=... listed=...
   records=... with OutputDebugStringA. A drive letter as its argument
   ("RBFOLDER.EXE C") works on that drive instead, for Windows 98 itself. */
#define COBJMACROS
#include <windows.h>
#include <shlobj.h>

static char drive = 'D';

/* "X:\rest" on the drive of this run. */
static const char *on(const char *path)
{
    static char full[4][MAX_PATH]; static int next;
    char *out = full[next++ & 3];
    lstrcpyA(out, path);
    out[0] = drive;
    return out;
}

static void make(const char *path, const char *text)
{
    DWORD n; HANDLE h = CreateFileA(path, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
    WriteFile(h, text, lstrlenA(text), &n, 0);
    CloseHandle(h);
}

static int erase(const char *what)
{
    SHFILEOPSTRUCTA op; char from[MAX_PATH + 2];
    ZeroMemory(&op, sizeof op); ZeroMemory(from, sizeof from); lstrcpyA(from, what);
    op.wFunc = FO_DELETE; op.pFrom = from; op.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_SILENT;
    return SHFileOperationA(&op);
}

/* The items of the Recycle Bin, counted through IShellFolder::EnumObjects. */
static int listed(void)
{
    IShellFolder *desktop = 0, *bin = 0; IEnumIDList *items = 0; LPITEMIDLIST pidl = 0, item; IMalloc *malloc = 0;
    ULONG fetched; int count = -1;
    SHGetMalloc(&malloc);
    if (SHGetDesktopFolder(&desktop) || SHGetSpecialFolderLocation(0, CSIDL_BITBUCKET, &pidl)) return -2;
    if (IShellFolder_BindToObject(desktop, pidl, 0, &IID_IShellFolder, (void **)&bin)) return -3;
    if (IShellFolder_EnumObjects(bin, 0, SHCONTF_FOLDERS | SHCONTF_NONFOLDERS | SHCONTF_INCLUDEHIDDEN, &items) || !items) return -4;
    count = 0;
    while (IEnumIDList_Next(items, 1, &item, &fetched) == S_OK && fetched)
    {
        ++count;
        IMalloc_Free(malloc, item);
    }
    IEnumIDList_Release(items);
    IShellFolder_Release(bin);
    IShellFolder_Release(desktop);
    IMalloc_Free(malloc, pidl);
    return count;
}

void mainCRTStartup(void)
{
    static unsigned char info[4096]; char text[400], records[200], folder[MAX_PATH]; DWORD n = 0, i; HANDLE f; int r1, r2, before, after;
    const char *command = GetCommandLineA(), *last = command + lstrlenA(command);
    while (last > command && last[-1] == ' ') --last;
    if (last > command && last[-1] != '"' && last - 1 > command && last[-2] == ' ') drive = last[-1] & ~0x20;
    CoInitialize(0);
    CreateDirectoryA(on("D:\\BBFOLDER"), 0);
    make(on("D:\\BBFOLDER\\INNER.TXT"), "inside the folder");
    make(on("D:\\BBFILE.TXT"), "a file of its own");
    r1 = erase(on("D:\\BBFOLDER"));
    r2 = erase(on("D:\\BBFILE.TXT"));
    before = listed();
    after = listed();
    f = CreateFileA(on("D:\\RECYCLED\\INFO2"), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, 0, OPEN_EXISTING, 0, 0);
    if (f != INVALID_HANDLE_VALUE) { ReadFile(f, info, sizeof info, &n, 0); CloseHandle(f); }
    records[0] = 0;
    /* 20 bytes of header, then 280 bytes for each record; a purged record
       has 0 as the first byte of its path. */
    for (i = 20; i + 280 <= n && lstrlenA(records) < 150; i += 280)
        wsprintfA(records + lstrlenA(records), "%s%02x", i > 20 ? "," : "", info[i] == drive ? 'D' : info[i]);
    /* The folder's own name in the Recycle Bin: D, the drive, the index of
       its record. */
    wsprintfA(folder, "%c:\\RECYCLED\\D%c%u", drive, drive, n >= 300 ? *(DWORD *)(info + 20 + 260) : 0);
    wsprintfA(text, "RECYCLE FOLDER delete=%d,%d listed=%d,%d records=%s folder=%08x",
              r1, r2, before, after, records, GetFileAttributesA(folder));
    OutputDebugStringA(text);
    f = CreateFileA(on("D:\\RBFOLDER.TXT"), GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
    WriteFile(f, text, lstrlenA(text), &n, 0);
    CloseHandle(f);
    CoUninitialize();
    ExitProcess(0);
}
