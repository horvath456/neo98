/* SPDX-License-Identifier: GPL-2.0-or-later
   The VxD of Shrinker 3.3 as the start code of a packed file uses it: the
   device is written into a temporary file of the Windows folder and opened by
   that name, and code 2 unpacks an image that is in memory already.
   tools/test_shrinker_vxd_host.py makes the files this program reads and
   compares the image it writes. */
#include <windows.h>

static HANDLE out;
static unsigned char vxd[0x400], block[0x2000];

static void say(const char *name, unsigned value)
{
    char text[80];
    DWORD done;
    wsprintfA(text, "%s=%x\r\n", name, value);
    WriteFile(out, text, lstrlenA(text), &done, 0);
}

static unsigned load(const char *name, void *to, unsigned bytes)
{
    DWORD done = 0;
    HANDLE file = CreateFileA(name, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
    if (file == INVALID_HANDLE_VALUE) return 0;
    ReadFile(file, to, bytes, &done, 0);
    CloseHandle(file);
    return done;
}

static void save(const char *name, const void *from, unsigned bytes)
{
    DWORD done;
    HANDLE file = CreateFileA(name, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
    WriteFile(file, from, bytes, &done, 0);
    CloseHandle(file);
}

/* A linear executable with nothing in it but its module name. */
static void save_vxd(const char *file, const char *module)
{
    unsigned i;
    vxd[0] = 'M'; vxd[1] = 'Z';
    *(unsigned *)(vxd + 0x3c) = 0x80;
    vxd[0x80] = 'L'; vxd[0x81] = 'E';
    *(unsigned *)(vxd + 0x80 + 0x58) = 0xb0;
    vxd[0x130] = 8;
    for (i = 0; i < 8; ++i) vxd[0x131 + i] = module[i];
    save(file, vxd, sizeof vxd);
}

static HANDLE device(const char *name)
{
    HANDLE h = CreateFileA(name, 0, 0, 0, OPEN_EXISTING, FILE_FLAG_DELETE_ON_CLOSE, 0);
    say("device", h == INVALID_HANDLE_VALUE ? GetLastError() : 0);
    return h;
}

/* The image of a packed file: sections without data, the start code of the
   packer (here a function that answers 11111111h), and the exports, which the
   packer leaves in place. */
static unsigned char *packed_image(unsigned size)
{
    unsigned char *image = VirtualAlloc(0, size, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    unsigned char *section = image + 0x80 + 24 + 0xe0;
    image[0] = 'M'; image[1] = 'Z';
    *(unsigned *)(image + 0x3c) = 0x80;
    *(unsigned *)(image + 0x80) = 0x4550;
    *(unsigned short *)(image + 0x86) = 2;
    *(unsigned short *)(image + 0x94) = 0xe0;
    lstrcpyA((char *)section, ".shrin0");
    *(unsigned *)(section + 8) = 0x9000;
    *(unsigned *)(section + 12) = 0x1000;
    section += 40;
    lstrcpyA((char *)section, ".edata");
    *(unsigned *)(section + 8) = 0x100;
    *(unsigned *)(section + 12) = 0xa000;
    lstrcpyA((char *)image + 0xa000, "KEPT IN PLACE");
    image[0x1000] = 0xb8; /* mov eax,11111111h; ret */
    *(unsigned *)(image + 0x1001) = 0x11111111;
    image[0x1005] = 0xc3;
    return image;
}

static unsigned call(unsigned char *image) { return ((unsigned(*)(void))(image + 0x1000))(); }

static void unpack(const char *what, HANDLE h, const char *file, unsigned char *image, unsigned *value, unsigned bytes)
{
    unsigned in[4];
    DWORD got = 0;
    in[0] = (unsigned)file; in[1] = 0; in[2] = (unsigned)block; in[3] = (unsigned)image;
    SetLastError(0);
    say(what, DeviceIoControl(h, 2, in, sizeof in, value, bytes, &got, 0) ? 0 : GetLastError());
}

void __stdcall mainCRTStartup(void)
{
    unsigned value[3] = {0, 0, 0}, size;
    unsigned char *image;
    DWORD got = 0;
    HANDLE h;
    out = CreateFileA("C:\\SHRVXD.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);

    device("\\\\.\\SHRINK33.LDR");
    save_vxd("C:\\WINDOWS\\SHRO.TMP", "OTHERVXD");
    device("\\\\.\\SHRO.TMP");
    save_vxd("C:\\WINDOWS\\SHRT.TMP", "SHRINK33");
    h = device("\\\\.\\SHRT.TMP");
    say("deleted", DeleteFileA("C:\\WINDOWS\\SHRT.TMP"));
    say("version", DeviceIoControl(h, 1, 0, 0, value, 4, &got, 0) ? value[0] : 0);
    say("version bytes", got);

    /* The addresses of the section and the cluster table are the program's. */
    say("block", load("C:\\BLOCK.BIN", block, sizeof block));
    *(unsigned *)(block + 0x114) = (unsigned)block + 0x134;
    *(unsigned *)(block + 0x118) = (unsigned)block + 0x400;
    size = *(unsigned *)(block + 0x4c);

    /* None of these may leave a trace in the image. */
    image = packed_image(size);
    unpack("damaged", h, "C:\\DAMAGED.BIN", image, value, 4);
    unpack("missing", h, "C:\\NOFILE.BIN", image, value, 4);
    unpack("no output", h, "C:\\PACKED.BIN", image, 0, 0);
    unpack("short output", h, "C:\\PACKED.BIN", image, value, 3);
    say("code before", call(image));

    value[0] = 0;
    unpack("unpacked", h, "C:\\PACKED.BIN", image, value, 4);
    say("names the image", value[0] == (unsigned)image);
    say("code after", call(image));
    say("base", (unsigned)image);
    save("C:\\IMAGE.BIN", image, size);

    say("ended", DeviceIoControl(h, 3, value, 4, 0, 0, &got, 0));
    say("unknown code", DeviceIoControl(h, 9, value, 4, 0, 0, &got, 0) ? 0 : GetLastError());
    say("closed", CloseHandle(h));
    CloseHandle(out);
    ExitProcess(0);
}
