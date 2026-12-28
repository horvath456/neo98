/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The texture matrix of a stage: which value the coordinates get that a
   vertex does not carry, and that a vertex which comes transformed keeps its
   own. Every vertex names the same texel, so the pixel says where the matrix
   put it: red counts the columns, green the rows of a 4x4 texture. On the RGB
   device all of it is Direct3D's own code, on the HAL device the geometry. */
#define COBJMACROS
#include <windows.h>
#include <ddraw.h>
#include <d3d.h>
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
static IDirectDraw7 *dd; static IDirect3D7 *d3d;
static void device(const char *name, const GUID *kind, DWORD memory)
{
    static const DWORD sizes[] = {D3DFVF_TEXCOORDSIZE1(0), D3DFVF_TEXCOORDSIZE2(0), D3DFVF_TEXCOORDSIZE3(0), D3DFVF_TEXCOORDSIZE4(0)};
    static const float corners[4][2] = {{-1, 1}, {1, 1}, {-1, -1}, {1, -1}};
    IDirectDrawSurface7 *target = 0, *map = 0; IDirect3DDevice7 *dev = 0;
    DDSURFACEDESC2 desc = {0}, locked = {0}; D3DVIEWPORT7 viewport = {0, 0, 64, 64, 0, 1}; D3DMATRIX unit = {0};
    unit._11 = unit._22 = unit._33 = unit._44 = 1;
    desc.dwSize = sizeof desc; desc.dwFlags = DDSD_WIDTH | DDSD_HEIGHT | DDSD_CAPS | DDSD_PIXELFORMAT;
    desc.dwWidth = desc.dwHeight = 64; desc.ddsCaps.dwCaps = DDSCAPS_OFFSCREENPLAIN | DDSCAPS_3DDEVICE | memory;
    desc.ddpfPixelFormat.dwSize = sizeof desc.ddpfPixelFormat; desc.ddpfPixelFormat.dwFlags = DDPF_RGB;
    desc.ddpfPixelFormat.dwRGBBitCount = 32; desc.ddpfPixelFormat.dwRBitMask = 0xff0000;
    desc.ddpfPixelFormat.dwGBitMask = 0xff00; desc.ddpfPixelFormat.dwBBitMask = 0xff;
    check(IDirectDraw7_CreateSurface(dd, &desc, &target, 0), 10);
    if (FAILED(IDirect3D7_CreateDevice(d3d, kind, target, &dev))) { line("%s none", name); IDirectDrawSurface7_Release(target); return; }
    check(IDirect3DDevice7_SetViewport(dev, &viewport), 12);
    desc.dwWidth = desc.dwHeight = 4; desc.ddsCaps.dwCaps = DDSCAPS_TEXTURE | memory;
    desc.ddpfPixelFormat.dwRGBBitCount = 16; desc.ddpfPixelFormat.dwRBitMask = 0x7c00;
    desc.ddpfPixelFormat.dwGBitMask = 0x3e0; desc.ddpfPixelFormat.dwBBitMask = 0x1f;
    check(IDirectDraw7_CreateSurface(dd, &desc, &map, 0), 13);
    locked.dwSize = sizeof locked;
    check(IDirectDrawSurface7_Lock(map, 0, &locked, DDLOCK_WAIT, 0), 14);
    for (unsigned y = 0; y < 4; ++y)
        for (unsigned x = 0; x < 4; ++x)
            ((WORD *)((BYTE *)locked.lpSurface + y * locked.lPitch))[x] = (WORD)((x * 8 + 4) << 10 | (y * 8 + 4) << 5);
    check(IDirectDrawSurface7_Unlock(map, 0), 15);
    IDirect3DDevice7_SetRenderState(dev, D3DRENDERSTATE_ZENABLE, FALSE);
    IDirect3DDevice7_SetRenderState(dev, D3DRENDERSTATE_CULLMODE, D3DCULL_NONE);
    IDirect3DDevice7_SetRenderState(dev, D3DRENDERSTATE_LIGHTING, FALSE);
    IDirect3DDevice7_SetTransform(dev, D3DTRANSFORMSTATE_WORLD, &unit);
    IDirect3DDevice7_SetTransform(dev, D3DTRANSFORMSTATE_VIEW, &unit);
    IDirect3DDevice7_SetTransform(dev, D3DTRANSFORMSTATE_PROJECTION, &unit);
    check(IDirect3DDevice7_SetTexture(dev, 0, map), 16);
    IDirect3DDevice7_SetTextureStageState(dev, 0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
    IDirect3DDevice7_SetTextureStageState(dev, 0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
    IDirect3DDevice7_SetTextureStageState(dev, 0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_COUNT2);
    for (unsigned transformed = 0; transformed < 2; ++transformed)
        for (unsigned count = 1; count <= 4; ++count)
            for (unsigned row = 1; row < 4; ++row)
            {
                float vertices[4][8], *v; D3DMATRIX moved = unit; unsigned pixel, words = (transformed ? 4 : 3) + count;
                (&moved._11)[row * 4] += .25f;   // one texel to the right, for a coordinate of 1
                (&moved._12)[row * 4] += .5f;    // and two down
                for (unsigned i = 0; i < 4; ++i)
                {
                    v = (float *)vertices + i * words;
                    v[0] = transformed ? 32 + 32 * corners[i][0] : corners[i][0];
                    v[1] = transformed ? 32 - 32 * corners[i][1] : corners[i][1];
                    v[2] = .5f; v[3] = 1;
                    v += transformed ? 4 : 3;
                    v[0] = .125f;
                    for (unsigned k = 1; k < count; ++k) v[k] = k == 1 ? .125f : 0;
                }
                IDirect3DDevice7_SetTransform(dev, D3DTRANSFORMSTATE_TEXTURE0, &moved);
                check(IDirect3DDevice7_Clear(dev, 0, 0, D3DCLEAR_TARGET, 0xff, 0, 0), 20);
                check(IDirect3DDevice7_BeginScene(dev), 21);
                check(IDirect3DDevice7_DrawPrimitive(dev, D3DPT_TRIANGLESTRIP,
                                                     (transformed ? D3DFVF_XYZRHW : D3DFVF_XYZ) | D3DFVF_TEX1 | sizes[count - 1],
                                                     vertices, 4, 0), 22);
                check(IDirect3DDevice7_EndScene(dev), 23);
                locked.dwSize = sizeof locked;
                check(IDirectDrawSurface7_Lock(target, 0, &locked, DDLOCK_WAIT, 0), 24);
                pixel = *(DWORD *)((BYTE *)locked.lpSurface + 20 * locked.lPitch + 80);
                check(IDirectDrawSurface7_Unlock(target, 0), 25);
                line("%s %s coordinates %d row %d: %s %d,%d", name, transformed ? "transformed" : "world", count, row + 1,
                     pixel & 0xff ? "nothing" : "texel", pixel >> 22 & 3, pixel >> 14 & 3);
            }
    IDirect3DDevice7_SetTexture(dev, 0, 0);
    IDirectDrawSurface7_Release(map); IDirect3DDevice7_Release(dev); IDirectDrawSurface7_Release(target);
}
void mainCRTStartup(void)
{
    report = CreateFileA("C:\\TEXMAT.TXT", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
    HRESULT (WINAPI *create)(GUID *, void **, REFIID, IUnknown *) = (void *)GetProcAddress(LoadLibraryA("DDRAW.DLL"), "DirectDrawCreateEx");
    if (!create) { line("DirectX 7 missing"); ExitProcess(3); }
    check(create(0, (void **)&dd, &IID_IDirectDraw7, 0), 1);
    check(IDirectDraw7_SetCooperativeLevel(dd, 0, DDSCL_NORMAL), 2);
    check(IDirectDraw7_QueryInterface(dd, &IID_IDirect3D7, (void **)&d3d), 4);
    device("RGB", &IID_IDirect3DRGBDevice, DDSCAPS_SYSTEMMEMORY);
    device("HAL", &IID_IDirect3DHALDevice, DDSCAPS_VIDEOMEMORY);
    device("TNL", &IID_IDirect3DTnLHalDevice, DDSCAPS_VIDEOMEMORY);
    line("end");
    CloseHandle(report); ExitProcess(0);
}
