// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Andreas Horvath
// The 32-bit partner of tools/dde_win16_fixture.asm. It serves NEODDEML with
// DDEML, as Explorer serves PROGMAN, and NEORAW with a window procedure that
// speaks the bare messages, as the frame window of an MFC program does. With
// "client" on its command line it is a second process that talks to NEORAW
// with the bare messages and to all three with DDEML. Every process writes what it saw
// (tools/test_win16_dde_host.py).
typedef unsigned U;
#define USES __declspec(dllimport)
USES U __stdcall DdeInitializeA(U *, U, U, U);
USES U __stdcall DdeCreateStringHandleA(U, const char *, U);
USES U __stdcall DdeNameService(U, U, U, U);
USES U __stdcall DdeCreateDataHandle(U, const void *, U, U, U, U, U);
USES U __stdcall DdeGetData(U, void *, U, U);
USES U __stdcall DdeUninitialize(U);
USES U __stdcall DdeConnect(U, U, U, U);
USES U __stdcall DdeDisconnect(U);
USES U __stdcall DdeGetLastError(U);
USES U __stdcall DdeClientTransaction(const void *, U, U, U, U, U, U, U *);
USES U __stdcall PackDDElParam(U, U, U);
USES U __stdcall UnpackDDElParam(U, U, U *, U *);
USES U __stdcall ReuseDDElParam(U, U, U, U, U);
USES U __stdcall FreeDDElParam(U, U);
USES U __stdcall RegisterClassA(const void *);
USES U __stdcall CreateWindowExA(U, const char *, const char *, U, U, U, U, U, U, U, U, U);
USES U __stdcall DefWindowProcA(U, U, U, U);
USES U __stdcall SendMessageA(U, U, U, U);
USES U __stdcall PostMessageA(U, U, U, U);
USES int __stdcall PeekMessageA(void *, U, U, U, U);
USES U __stdcall DispatchMessageA(const void *);
USES U __stdcall MsgWaitForMultipleObjects(U, const U *, U, U, U);
USES U __stdcall GetTickCount(void);
USES U __stdcall GlobalAddAtomA(const char *);
USES U __stdcall GlobalAlloc(U, U);
USES void *__stdcall GlobalLock(U);
USES U __stdcall GlobalUnlock(U);
USES U __stdcall GlobalFree(U);
USES U __stdcall GlobalSize(U);
USES U __stdcall CreateMetaFileA(const char *);
USES U __stdcall CloseMetaFile(U);
USES U __stdcall DeleteMetaFile(U);
USES U __stdcall GetMetaFileBitsEx(U, U, void *);
USES U __stdcall Rectangle(U, U, U, U, U);
USES U __stdcall WinExec(const char *, U);
USES const char *__stdcall GetCommandLineA(void);
USES U __stdcall CreateFileA(const char *, U, U, U, U, U, U);
USES int __stdcall WriteFile(U, const void *, U, U *, U);
USES int __stdcall CloseHandle(U);
USES void __stdcall ExitProcess(U);
USES int wsprintfA(char *, const char *, ...);
USES U __stdcall lstrcpynA(char *, const char *, U);
USES U __stdcall lstrcmpA(const char *, const char *);
enum { Initiate = 0x3e0, Terminate, Advise, Unadvise, Ack, Data, Request, Poke, Execute };
static const char Command[] = "[CreateGroup(\"Neo98 Test\")]";
static U file, instance, raw_atom, window, server, raw_ended, dde_ended, acked, status, answer;
static int client;
static char text[256];
#define LINE(...) do { U written, n = wsprintfA(text, __VA_ARGS__); WriteFile(file, text, n, &written, 0); } while (0)

static U __stdcall Callback(U type, U format, U conversation, U topic, U item, U data, U a, U b)
{
    (void)conversation, (void)topic, (void)item, (void)a, (void)b;
    static const char reply[] = "Main from DDEML";
    char got[64];
    got[0] = 0;
    switch (type)
    {
    case 0x1062: return 1; // XTYP_CONNECT
    case 0x4050:           // XTYP_EXECUTE
        DdeGetData(data, got, sizeof got, 0);
        LINE("ddeml.execute=%s\r\n", got);
        return lstrcmpA(got, Command) ? 0 : 0x8000;
    case 0x20b0: // XTYP_REQUEST
        LINE("ddeml.request=%d\r\n", format);
        return DdeCreateDataHandle(instance, reply, sizeof reply, 0, item, format, 0);
    case 0x80c2: // XTYP_DISCONNECT
        LINE("ddeml.disconnect\r\n");
        ++dde_ended;
    }
    return 0;
}
static U Block(U format, const char *what)
{
    const U handle = GlobalAlloc(0x2042, 64);
    char *at = GlobalLock(handle);
    if (format) *(U *)at = 0x3000 | format << 16, at += 4;
    lstrcpynA(at, what, 60);
    GlobalUnlock(handle);
    return handle;
}
// DDEDATA of CF_METAFILEPICT: the handle of a METAFILEPICT with a rectangle.
static U picture_bytes;
static U Picture(void)
{
    const U handle = GlobalAlloc(0x2042, 8), named = GlobalAlloc(0x2042, 16), dc = CreateMetaFileA(0);
    U *at = GlobalLock(named);
    Rectangle(dc, 1, 2, 30, 40);
    at[0] = 8, at[1] = 1000, at[2] = 2000, at[3] = CloseMetaFile(dc);
    picture_bytes = GetMetaFileBitsEx(at[3], 0, 0);
    GlobalUnlock(named);
    at = GlobalLock(handle);
    at[0] = 0x3000 | 3 << 16, at[1] = named;
    GlobalUnlock(handle);
    return handle;
}
static U __stdcall Procedure(U hwnd, U message, U wp, U lp)
{
    const char *who = client ? "client" : "raw";
    U low = 0, high = 0;
    switch (message)
    {
    case Initiate:
        if (client || (lp & 0xffff) != raw_atom) return 0;
        SendMessageA(wp, Ack, hwnd, lp);
        return 0;
    case Execute:
    {
        UnpackDDElParam(Execute, lp, &low, &high);
        const char *at = GlobalLock(high);
        const int good = at && !lstrcmpA(at, Command);
        LINE("raw.execute=%s\r\n", at ? at : "(none)");
        GlobalUnlock(high);
        PostMessageA(wp, Ack, hwnd, ReuseDDElParam(lp, Execute, Ack, good ? 0x8000 : 0, high));
        return 0;
    }
    case Request:
        LINE("raw.request=%d\r\n", lp & 0xffff);
        PostMessageA(wp, Data, hwnd, PackDDElParam(Data, (lp & 0xffff) == 3 ? Picture() : Block(lp & 0xffff, "Main from raw"), lp >> 16));
        return 0;
    case Poke:
    {
        UnpackDDElParam(Poke, lp, &low, &high);
        FreeDDElParam(Poke, lp);
        const U *at = GlobalLock(low);
        const U named = at ? at[1] : 0;
        const U *shown = named ? GlobalLock(named) : 0;
        if (shown)
            LINE("raw.poke=%d,%d,%d,%d\r\n", shown[0], shown[1], shown[2],
                 picture_bytes && GetMetaFileBitsEx(shown[3], 0, 0) == picture_bytes);
        return 0;
    }
    case Terminate:
        LINE("%s.terminate\r\n", who);
        if (!client) PostMessageA(wp, Terminate, hwnd, 0);
        ++raw_ended;
        return 0;
    case Ack:
        if (!client) return 0;
        if (!server)
        {
            server = wp;
            return 0;
        }
        UnpackDDElParam(Ack, lp, &low, &high);
        FreeDDElParam(Ack, lp);
        status = low, answer = high, acked = 1;
        return 0;
    case Data:
    {
        UnpackDDElParam(Data, lp, &low, &high);
        FreeDDElParam(Data, lp);
        const unsigned short *at = GlobalLock(low);
        if (at) LINE("client.data=%x,%d,%s\r\n", at[0], at[1], (const char *)(at + 2));
        GlobalUnlock(low);
        GlobalFree(low);
        answer = high, acked = 1;
        return 0;
    }
    }
    return DefWindowProcA(hwnd, message, wp, lp);
}
static void Until(const U *flag, U wanted, U milliseconds)
{
    const U start = GetTickCount();
    U message[7];
    while (*flag < wanted && GetTickCount() - start < milliseconds)
    {
        while (PeekMessageA(message, 0, 0, 0, 1)) DispatchMessageA(message);
        if (*flag < wanted) MsgWaitForMultipleObjects(0, 0, 0, 50, 0xff);
    }
}
// The same exchange as a DDEML client, which waits inside its calls.
static void Converse(const char *service)
{
    char got[64];
    got[0] = 0;
    U result = 0;
    const U name = DdeCreateStringHandleA(instance, service, 1004);
    const U conversation = DdeConnect(instance, name, name, 0);
    LINE("%s.connect=%d\r\n", service, conversation != 0);
    if (!conversation) return;
    const U carried = DdeClientTransaction(Command, sizeof Command, conversation, 0, 0, 0x4050, 5000, &result);
    LINE("%s.execute=%d,%x\r\n", service, carried != 0, result);
    const U data = DdeClientTransaction(0, 0, conversation, DdeCreateStringHandleA(instance, "Groups", 1004), 1, 0x20b0,
                                        5000, 0);
    DdeGetData(data, got, sizeof got, 0);
    LINE("%s.request=%s\r\n", service, got);
    LINE("%s.disconnect=%d,%x\r\n", service, DdeDisconnect(conversation), DdeGetLastError(instance));
}
void mainCRTStartup(void)
{
    static const U zero_class[10] = {0, (U)Procedure, 0, 0, 0, 0, 0, 0, 0, (U) "Partner32"};
    for (const char *c = GetCommandLineA(); *c; ++c)
        if (!lstrcmpA(c, "client")) client = 1;
    file = CreateFileA(client ? "C:\\DDECLI.TXT" : "C:\\DDE32.TXT", 0x40000000, 1, 0, 2, 0x80, 0);
    raw_atom = GlobalAddAtomA("NEORAW");
    RegisterClassA(zero_class);
    window = CreateWindowExA(0, "Partner32", "Partner32", 0, 0, 0, 10, 10, 0, 0, 0, 0);
    if (client)
    {
        // What SHELL32 does with the "ddeexec" of a document type.
        SendMessageA(0xffffffff, Initiate, window, raw_atom | raw_atom << 16);
        LINE("client.server=%d\r\n", server != 0);
        const U commands = Block(0, Command);
        PostMessageA(server, Execute, window, PackDDElParam(Execute, 0, commands));
        Until(&acked, 1, 6000);
        LINE("client.ack=%x,%d\r\n", status, answer == commands);
        LINE("client.freed=%d\r\n", GlobalFree(commands) == 0);
        acked = 0;
        const U item = GlobalAddAtomA("Groups");
        PostMessageA(server, Request, window, 1 | item << 16);
        Until(&acked, 1, 6000);
        LINE("client.item=%d\r\n", answer == item);
        PostMessageA(server, Terminate, window, 0);
        Until(&raw_ended, 1, 6000);
        U never = 0;
        WinExec("C:\\DDE16.EXE serve", 0);
        Until(&never, 1, 2000);
        DdeInitializeA(&instance, (U)Callback, 0x10, 0); // APPCMD_CLIENTONLY
        Converse("NEODDEML");
        Converse("NEORAW");
        Converse("NEORAW16");
        Converse("NOBODY");
        DdeUninitialize(instance);
    }
    else
    {
        DdeInitializeA(&instance, (U)Callback, 0, 0);
        DdeNameService(instance, DdeCreateStringHandleA(instance, "NEODDEML", 1004), 0, 1);
        WinExec("C:\\DDE16.EXE", 0);
        Until(&raw_ended, 1, 40000);
        WinExec("C:\\DDE32.EXE client", 0);
        Until(&raw_ended, 3, 25000);
        Until(&dde_ended, 2, 1000);
        // The 16-bit program writes its file after its last conversation.
        U never = 0;
        Until(&never, 1, 4000);
        DdeUninitialize(instance);
    }
    LINE("done\r\n");
    CloseHandle(file);
    ExitProcess(0);
}
