/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Direct3D 9 vertex shaders that bring constants along (def, defi, defb)
   before, between and after the declarations of their inputs (dcl). Each draws
   a white square over a blue picture and multiplies its colour by a constant;
   without its inputs there is no square. */
#define COBJMACROS
#include <windows.h>
#include <d3d9.h>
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
/* From shader model 2 on an instruction says how many tokens follow it. */
#define OP(code, length) (two ? (code) | (length) << 24 : (code))
static unsigned constants(DWORD *at, BOOL two)
{
    unsigned n = 0;
    at[n++] = OP(81, 5); at[n++] = 0xa00f0000;          /* def c0, 1, 0.5, 0, 1 */
    at[n++] = 0x3f800000; at[n++] = 0x3f000000; at[n++] = 0; at[n++] = 0x3f800000;
    if (!two) return n;
    at[n++] = OP(48, 5); at[n++] = 0xf00f0000;          /* defi i0, 31, 31, 31, 0: values that look like a dcl */
    at[n++] = 31; at[n++] = 31; at[n++] = 31; at[n++] = 0;
    at[n++] = OP(47, 2); at[n++] = 0xe00f0800; at[n++] = 1;   /* defb b0, true */
    return n;
}
static void shader(DWORD *at, BOOL two, unsigned place)
{
    *at++ = two ? 0xfffe0200 : 0xfffe0101;
    if (place == 0) at += constants(at, two);
    *at++ = OP(31, 2); *at++ = 0x80000000; *at++ = 0x900f0000;   /* dcl_position v0 */
    if (place == 1) at += constants(at, two);
    *at++ = OP(31, 2); *at++ = 0x8000000a; *at++ = 0x900f0001;   /* dcl_color v1 */
    if (place == 2) at += constants(at, two);
    *at++ = OP(1, 2); *at++ = 0xc00f0000; *at++ = 0x90e40000;    /* mov oPos, v0 */
    *at++ = OP(5, 3); *at++ = 0xd00f0000; *at++ = 0x90e40001; *at++ = 0xa0e40000;   /* mul oD0, v1, c0 */
    *at = 0xffff;
}
void mainCRTStartup(void)
{
    static const char *const places[3] = {"before", "between", "after"};
    static const struct { float x, y, z; DWORD colour; } square[4] = {
        {-.5f, .5f, .5f, 0xffffffff}, {.5f, .5f, .5f, 0xffffffff}, {-.5f, -.5f, .5f, 0xffffffff}, {.5f, -.5f, .5f, 0xffffffff}};
    static const D3DVERTEXELEMENT9 elements[] = {{0, 0, D3DDECLTYPE_FLOAT3, 0, D3DDECLUSAGE_POSITION, 0},
                                                 {0, 12, D3DDECLTYPE_D3DCOLOR, 0, D3DDECLUSAGE_COLOR, 0}, D3DDECL_END()};
    D3DPRESENT_PARAMETERS present = {0}; IDirect3D9 *d3d; IDirect3DDevice9 *dev; IDirect3DSurface9 *target, *copy;
    IDirect3DVertexDeclaration9 *declaration; D3DLOCKED_RECT locked; DWORD tokens[64];
    IDirect3D9 *(WINAPI *create)(UINT);
    const HWND window = CreateWindowExA(0, "STATIC", "constants", WS_POPUP | WS_VISIBLE, 0, 0, 64, 64, 0, 0, 0, 0);
    report = CreateFileA("C:\\CONSTANT.TXT", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
    create = (void *)GetProcAddress(LoadLibraryA("D3D9.DLL"), "Direct3DCreate9");
    if (!create || !(d3d = create(D3D_SDK_VERSION))) { line("DirectX 9 missing"); ExitProcess(3); }
    present.Windowed = TRUE; present.SwapEffect = D3DSWAPEFFECT_DISCARD; present.BackBufferFormat = D3DFMT_UNKNOWN;
    present.BackBufferWidth = present.BackBufferHeight = 64; present.hDeviceWindow = window;
    check(IDirect3D9_CreateDevice(d3d, 0, D3DDEVTYPE_HAL, window, D3DCREATE_HARDWARE_VERTEXPROCESSING, &present, &dev), 1);
    check(IDirect3DDevice9_CreateRenderTarget(dev, 64, 64, D3DFMT_A8R8G8B8, 0, 0, FALSE, &target, 0), 2);
    check(IDirect3DDevice9_CreateOffscreenPlainSurface(dev, 64, 64, D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM, &copy, 0), 4);
    check(IDirect3DDevice9_SetRenderTarget(dev, 0, target), 5);
    check(IDirect3DDevice9_CreateVertexDeclaration(dev, elements, &declaration), 6);
    IDirect3DDevice9_SetRenderState(dev, D3DRS_ZENABLE, FALSE);
    IDirect3DDevice9_SetRenderState(dev, D3DRS_CULLMODE, D3DCULL_NONE);
    IDirect3DDevice9_SetTextureStageState(dev, 0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
    IDirect3DDevice9_SetTextureStageState(dev, 0, D3DTSS_COLORARG1, D3DTA_DIFFUSE);
    for (unsigned two = 0; two < 2; ++two)
        for (unsigned place = 0; place < 3; ++place)
        {
            IDirect3DVertexShader9 *program;
            shader(tokens, two, place);
            check(IDirect3DDevice9_CreateVertexShader(dev, tokens, &program), 10);
            check(IDirect3DDevice9_SetVertexDeclaration(dev, declaration), 11);
            check(IDirect3DDevice9_SetVertexShader(dev, program), 12);
            check(IDirect3DDevice9_Clear(dev, 0, 0, D3DCLEAR_TARGET, 0xff0000ff, 0, 0), 13);
            check(IDirect3DDevice9_BeginScene(dev), 14);
            check(IDirect3DDevice9_DrawPrimitiveUP(dev, D3DPT_TRIANGLESTRIP, 2, square, sizeof square[0]), 15);
            check(IDirect3DDevice9_EndScene(dev), 16);
            check(IDirect3DDevice9_GetRenderTargetData(dev, target, copy), 17);
            check(IDirect3DSurface9_LockRect(copy, &locked, 0, D3DLOCK_READONLY), 18);
            line("%s %s %06x %06x", two ? "vs_2_0" : "vs_1_1", places[place],
                 *(DWORD *)((char *)locked.pBits + 32 * locked.Pitch + 32 * 4) & 0xffffff,
                 *(DWORD *)((char *)locked.pBits + 4 * locked.Pitch + 4 * 4) & 0xffffff);
            IDirect3DSurface9_UnlockRect(copy);
            IDirect3DDevice9_SetVertexShader(dev, 0);
            IDirect3DVertexShader9_Release(program);
        }
    line("end");
    CloseHandle(report); ExitProcess(0);
}
