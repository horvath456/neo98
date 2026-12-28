/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Texture stages whose operation names a texture while none is set, on the
   HAL device and on Direct3D's own RGB device. The RGB device only answers
   for the operations it validates; the same draw with a texture shows that
   it computes them at all. The colour is read as it is drawn, the alpha as
   what blending leaves of a white triangle on black. */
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
static IDirectDraw *base; static IDirectDraw4 *dd; static IDirect3D3 *d3d;
static IDirect3DDevice3 *dev; static IDirectDrawSurface4 *target;
struct stage { DWORD op, arg1, arg2, alpha_op, alpha_arg1, alpha_arg2; };
static const struct stage off = {D3DTOP_DISABLE, D3DTA_TEXTURE, D3DTA_CURRENT, D3DTOP_DISABLE, D3DTA_TEXTURE, D3DTA_CURRENT};
static void set(DWORD number, const struct stage *s)
{
    for (unsigned i = 0; i < 6; ++i) IDirect3DDevice3_SetTextureStageState(dev, number, D3DTSS_COLOROP + i, (&s->op)[i]);
}
static unsigned draw(DWORD color, IDirect3DTexture2 *texture, const struct stage *first, const struct stage *second, int blend)
{
    DDSURFACEDESC2 locked = {0}; DDBLTFX fx = {0}; unsigned pixel;
    D3DTLVERTEX v[3] = {{.sx = 0, .sy = 0, .sz = .5f, .rhw = 1, .color = color},
                        {.sx = 64, .sy = 0, .sz = .5f, .rhw = 1, .color = color},
                        {.sx = 0, .sy = 64, .sz = .5f, .rhw = 1, .color = color}};
    fx.dwSize = sizeof fx;
    check(IDirectDrawSurface4_Blt(target, 0, 0, 0, DDBLT_COLORFILL | DDBLT_WAIT, &fx), 20);
    check(IDirect3DDevice3_SetTexture(dev, 0, texture), 21);
    set(0, first); set(1, second); set(2, &off);
    IDirect3DDevice3_SetRenderState(dev, D3DRENDERSTATE_ALPHABLENDENABLE, blend);
    check(IDirect3DDevice3_BeginScene(dev), 22);
    check(IDirect3DDevice3_DrawPrimitive(dev, D3DPT_TRIANGLELIST, D3DFVF_TLVERTEX, v, 3, 0), 23);
    check(IDirect3DDevice3_EndScene(dev), 24);
    locked.dwSize = sizeof locked;
    check(IDirectDrawSurface4_Lock(target, 0, &locked, DDLOCK_WAIT, 0), 25);
    pixel = *(DWORD *)((BYTE *)locked.lpSurface + 10 * locked.lPitch + 40);
    check(IDirectDrawSurface4_Unlock(target, 0), 26);
    return pixel & 0xffffff;
}
static void device(const char *name, const GUID *kind, DWORD memory)
{
    static const BYTE ops[] = {D3DTOP_SELECTARG1, D3DTOP_SELECTARG2, D3DTOP_MODULATE, D3DTOP_MODULATE2X, D3DTOP_ADD,
                               D3DTOP_ADDSIGNED, D3DTOP_BLENDDIFFUSEALPHA, D3DTOP_BLENDTEXTUREALPHA};
    static const BYTE alphas[] = {D3DTOP_DISABLE, D3DTOP_SELECTARG1, D3DTOP_SELECTARG2, D3DTOP_MODULATE};
    IDirect3DViewport3 *viewport = 0; IDirectDrawSurface4 *map = 0; IDirect3DTexture2 *texture = 0;
    DDSURFACEDESC2 desc = {0}; D3DVIEWPORT2 vp = {0}; DDBLTFX grey = {0}; DWORD passes;
    target = 0; dev = 0;
    desc.dwSize = sizeof desc; desc.dwFlags = DDSD_WIDTH | DDSD_HEIGHT | DDSD_CAPS | DDSD_PIXELFORMAT;
    desc.dwWidth = desc.dwHeight = 64; desc.ddsCaps.dwCaps = DDSCAPS_OFFSCREENPLAIN | DDSCAPS_3DDEVICE | memory;
    desc.ddpfPixelFormat.dwSize = sizeof desc.ddpfPixelFormat; desc.ddpfPixelFormat.dwFlags = DDPF_RGB;
    desc.ddpfPixelFormat.dwRGBBitCount = 32; desc.ddpfPixelFormat.dwRBitMask = 0xff0000;
    desc.ddpfPixelFormat.dwGBitMask = 0xff00; desc.ddpfPixelFormat.dwBBitMask = 0xff;
    check(IDirectDraw4_CreateSurface(dd, &desc, &target, 0), 10);
    check(IDirect3D3_CreateDevice(d3d, kind, target, &dev, 0), 11);
    check(IDirect3D3_CreateViewport(d3d, &viewport, 0), 12);
    check(IDirect3DDevice3_AddViewport(dev, viewport), 13);
    vp.dwSize = sizeof vp; vp.dwWidth = vp.dwHeight = 64; vp.dvClipX = -1; vp.dvClipY = 1;
    vp.dvClipWidth = vp.dvClipHeight = 2; vp.dvMaxZ = 1;
    check(IDirect3DViewport3_SetViewport2(viewport, &vp), 14);
    check(IDirect3DDevice3_SetCurrentViewport(dev, viewport), 15);
    desc.dwWidth = desc.dwHeight = 8; desc.ddsCaps.dwCaps = DDSCAPS_TEXTURE | memory;
    desc.ddpfPixelFormat.dwRGBBitCount = 16; desc.ddpfPixelFormat.dwRBitMask = 0x7c00;
    desc.ddpfPixelFormat.dwGBitMask = 0x3e0; desc.ddpfPixelFormat.dwBBitMask = 0x1f;
    check(IDirectDraw4_CreateSurface(dd, &desc, &map, 0), 16);
    grey.dwSize = sizeof grey; grey.dwFillColor = 0x4210;
    check(IDirectDrawSurface4_Blt(map, 0, 0, 0, DDBLT_COLORFILL | DDBLT_WAIT, &grey), 17);
    check(IDirectDrawSurface4_QueryInterface(map, &IID_IDirect3DTexture2, (void **)&texture), 18);
    IDirect3DDevice3_SetRenderState(dev, D3DRENDERSTATE_ZENABLE, FALSE);
    IDirect3DDevice3_SetRenderState(dev, D3DRENDERSTATE_CULLMODE, D3DCULL_NONE);
    IDirect3DDevice3_SetRenderState(dev, D3DRENDERSTATE_SHADEMODE, D3DSHADE_GOURAUD);
    IDirect3DDevice3_SetRenderState(dev, D3DRENDERSTATE_SRCBLEND, D3DBLEND_SRCALPHA);
    IDirect3DDevice3_SetRenderState(dev, D3DRENDERSTATE_DESTBLEND, D3DBLEND_INVSRCALPHA);
    IDirect3DDevice3_SetRenderState(dev, D3DRENDERSTATE_TEXTUREFACTOR, 0x80ff8000);
    for (unsigned i = 0; i < sizeof ops; ++i)
        for (unsigned k = 0; k < sizeof alphas; ++k)
        {
            const struct stage s = {ops[i], D3DTA_TEXTURE, D3DTA_DIFFUSE, alphas[k], D3DTA_TEXTURE, D3DTA_DIFFUSE};
            const unsigned colour = draw(0x40204060, texture, &s, &off, 0), alpha = draw(0x40ffffff, texture, &s, &off, 1);
            if (FAILED(IDirect3DDevice3_ValidateDevice(dev, &passes))) continue;
            line("%s %d %d textured %06x %06x without %06x %06x", name, ops[i], alphas[k], colour, alpha,
                 draw(0x40204060, 0, &s, &off, 0), draw(0x40ffffff, 0, &s, &off, 1));
        }
    // What the RGB device has no answer for: the value of the first stage goes on.
    if (memory == DDSCAPS_VIDEOMEMORY)
    {
        static const struct stage texture_factor = {D3DTOP_MODULATE, D3DTA_TEXTURE, D3DTA_TFACTOR, D3DTOP_DISABLE};
        static const struct stage weight = {D3DTOP_BLENDTEXTUREALPHA, D3DTA_TFACTOR, D3DTA_DIFFUSE, D3DTOP_DISABLE};
        static const struct stage factor = {D3DTOP_SELECTARG1, D3DTA_TFACTOR, D3DTA_DIFFUSE, D3DTOP_DISABLE};
        static const struct stage add = {D3DTOP_ADD, D3DTA_CURRENT, D3DTA_TFACTOR, D3DTOP_DISABLE};
        static const struct stage late = {D3DTOP_MODULATE, D3DTA_TEXTURE, D3DTA_DIFFUSE, D3DTOP_DISABLE};
        line("stages weight %06x first %06x second %06x both %06x", draw(0x40204060, 0, &weight, &off, 0),
             draw(0x40204060, 0, &texture_factor, &add, 0), draw(0x40204060, 0, &factor, &late, 0),
             draw(0x40204060, 0, &texture_factor, &late, 0));
    }
    IDirect3DDevice3_SetTexture(dev, 0, 0);
    IDirect3DTexture2_Release(texture); IDirectDrawSurface4_Release(map);
    IDirect3DDevice3_Release(dev); IDirect3DViewport3_Release(viewport); IDirectDrawSurface4_Release(target);
}
void mainCRTStartup(void)
{
    report = CreateFileA("C:\\NOTEX.TXT", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
    check(DirectDrawCreate(0, &base, 0), 1);
    check(IDirectDraw_QueryInterface(base, &IID_IDirectDraw4, (void **)&dd), 2);
    check(IDirectDraw4_SetCooperativeLevel(dd, 0, DDSCL_NORMAL), 3);
    check(IDirectDraw4_QueryInterface(dd, &IID_IDirect3D3, (void **)&d3d), 5);
    device("HAL", &IID_IDirect3DHALDevice, DDSCAPS_VIDEOMEMORY);
    device("RGB", &IID_IDirect3DRGBDevice, DDSCAPS_SYSTEMMEMORY);
    line("end");
    CloseHandle(report); ExitProcess(0);
}
