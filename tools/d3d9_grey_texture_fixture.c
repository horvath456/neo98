/* SPDX-License-Identifier: GPL-2.0-or-later */
/* D3DFMT_L8, D3DFMT_A8L8, D3DFMT_A8 and D3DFMT_L16 of Direct3D 9: grey is the same in the
   three colours, alpha alone is black. ZDoom keeps its picture in a dynamic
   texture of D3DFMT_L8 and ends without it. Each texture is drawn over a blue
   picture, once as it is and once blended by its alpha. All of it once with
   the vertex processing of the runtime, which hands the driver clipped
   triangle fans, and once with that of the driver. */
#define COBJMACROS
#include <windows.h>
#include <d3d9.h>
void *memset(void *p, int c, unsigned n) { for (char *q = p; n--;) *q++ = (char)c; return p; }
void *memcpy(void *p, const void *s, unsigned n) { char *q = p; const char *r = s; while (n--) *q++ = *r++; return p; }
int _fltused;
static HANDLE report;
static void line(const char *format, ...)
{
    char text[200]; DWORD n; va_list list;
    va_start(list, format); wvsprintfA(text, format, list); va_end(list);
    lstrcatA(text, "\r\n"); WriteFile(report, text, lstrlenA(text), &n, 0);
}
static void check(HRESULT hr, int step) { if (FAILED(hr)) { line("step %d failed %08x", step, hr); ExitProcess(step); } }
static DWORD pixel(IDirect3DSurface9 *copy, unsigned x)
{
    D3DLOCKED_RECT locked; DWORD value;
    check(IDirect3DSurface9_LockRect(copy, &locked, 0, D3DLOCK_READONLY), 18);
    value = ((DWORD *)((char *)locked.pBits + 32 * locked.Pitch))[x] & 0xffffff;
    IDirect3DSurface9_UnlockRect(copy);
    return value;
}
static void pictures(IDirect3DDevice9 *dev, IDirect3DSurface9 *target, IDirect3DSurface9 *copy, int hardware)
{
    const char *const processing = hardware ? "hardware" : "software";
    static const struct { D3DFORMAT format; const char *name; unsigned bytes, texel; } formats[] = {
        {D3DFMT_L8, "L8", 1, 0x80}, {D3DFMT_A8L8, "A8L8", 2, 0x40c0}, {D3DFMT_A8, "A8", 1, 0x60},
        {D3DFMT_L16, "L16", 2, 0xa0a0}};
    static const struct { float x, y, z, w, u, v; } corners[4] = {
        {0, 0, .5f, 1, 0, 0}, {64, 0, .5f, 1, 1, 0}, {0, 64, .5f, 1, 0, 1}, {64, 64, .5f, 1, 1, 1}};
    /* The left half is in front of the near plane, where nothing is shown. */
    static const struct { float x, y, z; DWORD colour; } slope[4] = {
        {-1, 1, -1, 0xff00ff00}, {1, 1, 1, 0xff00ff00}, {-1, -1, -1, 0xff00ff00}, {1, -1, 1, 0xff00ff00}};
    static const struct { float x, y, z, w; DWORD colour; float u, v; } larger[4] = {
        {0, 0, .5f, 1, 0xffff0000, 0, 0}, {64, 0, .5f, 1, 0xffff0000, 1, 0},
        {0, 64, .5f, 1, 0xffff0000, 0, 1}, {64, 64, .5f, 1, 0xffff0000, 1, 1}};
    IDirect3DDevice9_SetRenderState(dev, D3DRS_ZENABLE, FALSE);
    IDirect3DDevice9_SetRenderState(dev, D3DRS_LIGHTING, FALSE);
    IDirect3DDevice9_SetRenderState(dev, D3DRS_CULLMODE, D3DCULL_NONE);
    IDirect3DDevice9_SetRenderState(dev, D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
    IDirect3DDevice9_SetRenderState(dev, D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
    IDirect3DDevice9_SetTextureStageState(dev, 0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
    IDirect3DDevice9_SetTextureStageState(dev, 0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
    IDirect3DDevice9_SetTextureStageState(dev, 0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
    IDirect3DDevice9_SetTextureStageState(dev, 0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
    IDirect3DDevice9_SetFVF(dev, D3DFVF_XYZRHW | D3DFVF_TEX1);
    for (unsigned i = 0; i < sizeof formats / sizeof formats[0]; ++i)
        for (unsigned managed = 0; managed < 2; ++managed)
        {
            IDirect3DTexture9 *map; D3DLOCKED_RECT locked;
            const HRESULT hr = IDirect3DDevice9_CreateTexture(dev, 64, 32, 1, managed ? 0 : D3DUSAGE_DYNAMIC, formats[i].format,
                                                              managed ? D3DPOOL_MANAGED : D3DPOOL_DEFAULT, &map, 0);
            if (FAILED(hr)) { line("%s %s %s none %08x", processing, formats[i].name, managed ? "managed" : "dynamic", hr); continue; }
            check(IDirect3DTexture9_LockRect(map, 0, &locked, 0, 0), 10);
            for (unsigned y = 0; y < 32; ++y)
                for (unsigned x = 0; x < 64; ++x)
                    memcpy((char *)locked.pBits + y * locked.Pitch + x * formats[i].bytes, &formats[i].texel, formats[i].bytes);
            check(IDirect3DTexture9_UnlockRect(map, 0), 11);
            check(IDirect3DDevice9_SetTexture(dev, 0, (IDirect3DBaseTexture9 *)map), 12);
            for (unsigned blended = 0; blended < 2; ++blended)
            {
                IDirect3DDevice9_SetRenderState(dev, D3DRS_ALPHABLENDENABLE, blended);
                check(IDirect3DDevice9_Clear(dev, 0, 0, D3DCLEAR_TARGET, 0xff0000ff, 0, 0), 13);
                check(IDirect3DDevice9_BeginScene(dev), 14);
                check(IDirect3DDevice9_DrawPrimitiveUP(dev, D3DPT_TRIANGLESTRIP, 2, corners, sizeof corners[0]), 15);
                check(IDirect3DDevice9_EndScene(dev), 16);
                check(IDirect3DDevice9_GetRenderTargetData(dev, target, copy), 17);
                line("%s %s %s %s %06x", processing, formats[i].name, managed ? "managed" : "dynamic", blended ? "blended" : "opaque",
                     pixel(copy, 32));
            }
            IDirect3DDevice9_SetTexture(dev, 0, 0);
            IDirect3DTexture9_Release(map);
        }
    IDirect3DDevice9_SetRenderState(dev, D3DRS_ALPHABLENDENABLE, FALSE);
    if (hardware)
    {
        /* 3DMark03 has noise in a volume of D3DFMT_L16. The second slice is
           the bright one, and a flat picture shows the middle of it. */
        static const struct { float x, y, z, w, u, v, r; } slice[4] = {
            {0, 0, .5f, 1, 0, 0, .75f}, {64, 0, .5f, 1, 1, 0, .75f}, {0, 64, .5f, 1, 0, 1, .75f}, {64, 64, .5f, 1, 1, 1, .75f}};
        IDirect3DVolumeTexture9 *volume; D3DLOCKED_BOX box;
        const HRESULT hr = IDirect3DDevice9_CreateVolumeTexture(dev, 32, 32, 2, 1, 0, D3DFMT_L16, D3DPOOL_MANAGED, &volume, 0);
        if (FAILED(hr)) line("%s volume none %08x", processing, hr);
        else
        {
            check(IDirect3DVolumeTexture9_LockBox(volume, 0, &box, 0, 0), 30);
            for (unsigned z = 0; z < 2; ++z)
                for (unsigned y = 0; y < 32; ++y)
                    for (unsigned x = 0; x < 32; ++x)
                        *(WORD *)((char *)box.pBits + z * box.SlicePitch + y * box.RowPitch + x * 2) = z ? 0xc0c0 : 0x2020;
            check(IDirect3DVolumeTexture9_UnlockBox(volume, 0), 31);
            check(IDirect3DDevice9_SetTexture(dev, 0, (IDirect3DBaseTexture9 *)volume), 32);
            IDirect3DDevice9_SetFVF(dev, D3DFVF_XYZRHW | D3DFVF_TEX1 | D3DFVF_TEXCOORDSIZE3(0));
            check(IDirect3DDevice9_Clear(dev, 0, 0, D3DCLEAR_TARGET, 0xff0000ff, 0, 0), 33);
            check(IDirect3DDevice9_BeginScene(dev), 34);
            check(IDirect3DDevice9_DrawPrimitiveUP(dev, D3DPT_TRIANGLESTRIP, 2, slice, sizeof slice[0]), 35);
            check(IDirect3DDevice9_EndScene(dev), 36);
            check(IDirect3DDevice9_GetRenderTargetData(dev, target, copy), 37);
            line("%s volume %06x", processing, pixel(copy, 32));
            IDirect3DDevice9_SetTexture(dev, 0, 0);
            IDirect3DVolumeTexture9_Release(volume);
        }
    }
    IDirect3DDevice9_SetTextureStageState(dev, 0, D3DTSS_COLORARG1, D3DTA_DIFFUSE);
    IDirect3DDevice9_SetFVF(dev, D3DFVF_XYZ | D3DFVF_DIFFUSE);
    check(IDirect3DDevice9_Clear(dev, 0, 0, D3DCLEAR_TARGET, 0xff0000ff, 0, 0), 20);
    check(IDirect3DDevice9_BeginScene(dev), 21);
    check(IDirect3DDevice9_DrawPrimitiveUP(dev, D3DPT_TRIANGLESTRIP, 2, slope, sizeof slope[0]), 22);
    check(IDirect3DDevice9_EndScene(dev), 23);
    check(IDirect3DDevice9_GetRenderTargetData(dev, target, copy), 24);
    line("%s clipped %06x %06x", processing, pixel(copy, 16), pixel(copy, 48));
    /* Vertices of 28 bytes after some of 20. The runtime puts both in one
       buffer, so the second ones begin at no multiple of their own size. */
    IDirect3DDevice9_SetFVF(dev, D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1);
    check(IDirect3DDevice9_Clear(dev, 0, 0, D3DCLEAR_TARGET, 0xff0000ff, 0, 0), 25);
    check(IDirect3DDevice9_BeginScene(dev), 26);
    check(IDirect3DDevice9_DrawPrimitiveUP(dev, D3DPT_TRIANGLESTRIP, 2, larger, sizeof larger[0]), 27);
    check(IDirect3DDevice9_EndScene(dev), 28);
    check(IDirect3DDevice9_GetRenderTargetData(dev, target, copy), 29);
    line("%s larger %06x %06x", processing, pixel(copy, 16), pixel(copy, 48));
}
void mainCRTStartup(void)
{
    D3DPRESENT_PARAMETERS present = {0}; IDirect3D9 *d3d; IDirect3DDevice9 *dev; IDirect3DSurface9 *target, *copy;
    IDirect3D9 *(WINAPI *create)(UINT);
    const HWND window = CreateWindowExA(0, "STATIC", "grey", WS_POPUP | WS_VISIBLE, 0, 0, 64, 64, 0, 0, 0, 0);
    report = CreateFileA("C:\\GREY.TXT", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
    create = (void *)GetProcAddress(LoadLibraryA("D3D9.DLL"), "Direct3DCreate9");
    if (!create || !(d3d = create(D3D_SDK_VERSION))) { line("DirectX 9 missing"); ExitProcess(3); }
    present.Windowed = TRUE; present.SwapEffect = D3DSWAPEFFECT_DISCARD; present.BackBufferFormat = D3DFMT_UNKNOWN;
    present.BackBufferWidth = present.BackBufferHeight = 64; present.hDeviceWindow = window;
    for (unsigned hardware = 0; hardware < 2; ++hardware)
    {
        check(IDirect3D9_CreateDevice(d3d, 0, D3DDEVTYPE_HAL, window, hardware ? D3DCREATE_HARDWARE_VERTEXPROCESSING : D3DCREATE_SOFTWARE_VERTEXPROCESSING, &present, &dev), 1);
        check(IDirect3DDevice9_CreateRenderTarget(dev, 64, 64, D3DFMT_A8R8G8B8, 0, 0, FALSE, &target, 0), 2);
        check(IDirect3DDevice9_CreateOffscreenPlainSurface(dev, 64, 64, D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM, &copy, 0), 3);
        check(IDirect3DDevice9_SetRenderTarget(dev, 0, target), 4);
        pictures(dev, target, copy, hardware);
        IDirect3DSurface9_Release(copy); IDirect3DSurface9_Release(target); IDirect3DDevice9_Release(dev);
    }
    line("end");
    CloseHandle(report); ExitProcess(0);
}
