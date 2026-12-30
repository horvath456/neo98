/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What the HAL device says about bump mapping, before the first use of
   DirectDraw in the session as HKLM\Software\NEO98\BumpMapping has it: the
   operations of the device description and the texture formats. A program
   whose name begins with N writes "0" there first. */
#define COBJMACROS
#include <windows.h>
#include <ddraw.h>
#include <d3d.h>
void *memset(void *p, int c, unsigned n) { for (char *q = p; n--;) *q++ = (char)c; return p; }
void *memcpy(void *p, const void *s, unsigned n) { char *q = p; const char *r = s; while (n--) *q++ = *r++; return p; }
static HANDLE report;
static void line(const char *format, ...)
{
    char text[200]; DWORD n; va_list list;
    va_start(list, format); wvsprintfA(text, format, list); va_end(list);
    lstrcatA(text, "\r\n"); WriteFile(report, text, lstrlenA(text), &n, 0);
}
static void check(HRESULT hr, int step) { if (FAILED(hr)) { line("step %d failed %08x", step, hr); ExitProcess(step); } }
static unsigned formats, bumps;
static HRESULT CALLBACK format(DDPIXELFORMAT *f, void *context)
{
    (void)context; ++formats;
    if (f->dwFlags & DDPF_BUMPDUDV) ++bumps;
    return D3DENUMRET_OK;
}
void mainCRTStartup(void)
{
    char name[MAX_PATH], *leaf = name;
    IDirectDraw *base; IDirectDraw4 *dd; IDirect3D3 *d3d; IDirect3DDevice3 *dev; IDirectDrawSurface4 *target;
    DDSURFACEDESC2 desc = {0}; D3DDEVICEDESC hal = {0}, hel = {0};
    GetModuleFileNameA(0, name, sizeof name);
    for (char *p = name; *p; ++p) if (*p == '\\') leaf = p + 1;
    report = CreateFileA("C:\\BUMP.TXT", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
    if (*leaf == 'N')
    {
        HKEY key;
        check(RegCreateKeyA(HKEY_LOCAL_MACHINE, "Software\\NEO98", &key) ? E_FAIL : S_OK, 1);
        check(RegSetValueExA(key, "BumpMapping", 0, REG_SZ, (const BYTE *)"0", 2) ? E_FAIL : S_OK, 2);
        RegCloseKey(key);
    }
    check(DirectDrawCreate(0, &base, 0), 3);
    check(IDirectDraw_QueryInterface(base, &IID_IDirectDraw4, (void **)&dd), 4);
    check(IDirectDraw4_SetCooperativeLevel(dd, 0, DDSCL_NORMAL), 5);
    check(IDirectDraw4_QueryInterface(dd, &IID_IDirect3D3, (void **)&d3d), 6);
    desc.dwSize = sizeof desc; desc.dwFlags = DDSD_WIDTH | DDSD_HEIGHT | DDSD_CAPS;
    desc.dwWidth = desc.dwHeight = 64;
    desc.ddsCaps.dwCaps = DDSCAPS_OFFSCREENPLAIN | DDSCAPS_3DDEVICE | DDSCAPS_VIDEOMEMORY;
    check(IDirectDraw4_CreateSurface(dd, &desc, &target, 0), 7);
    check(IDirect3D3_CreateDevice(d3d, &IID_IDirect3DHALDevice, target, &dev, 0), 8);
    hal.dwSize = hel.dwSize = sizeof hal;
    check(IDirect3DDevice3_GetCaps(dev, &hal, &hel), 9);
    check(IDirect3DDevice3_EnumTextureFormats(dev, format, 0), 10);
    line("operations %08x formats %d bump %d", hal.dwTextureOpCaps, formats, bumps);
    line("end");
    CloseHandle(report); ExitProcess(0);
}
