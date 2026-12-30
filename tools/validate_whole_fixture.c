/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Guest side of tools/test_validate_whole_host.py: windows that answer
   WM_PAINT with ValidateRect(window, NULL) and nothing else, made smaller and
   without their frame while they are invalid. C:\VALIDATE.TXT gets
   "case=WM_PAINTs WM_NCPAINTs GetUpdateRect". */
#include <windows.h>

static HANDLE file;
static int paints, frames;
static BOOL partial;

static LRESULT CALLBACK procedure(HWND window, UINT message, WPARAM wp, LPARAM lp)
{
    if (message == WM_PAINT) {
        RECT half;
        ++paints;
        if (partial) {
            GetClientRect(window, &half);
            half.bottom /= 2;
            ValidateRect(window, &half);
            partial = FALSE;
        } else
            ValidateRect(window, 0);
        return 0;
    }
    if (message == WM_NCPAINT) ++frames;
    return DefWindowProcA(window, message, wp, lp);
}
static void messages(void)
{
    MSG message;
    int i;
    for (i = 0; i < 400 && PeekMessageA(&message, 0, 0, 0, PM_REMOVE); ++i) {
        TranslateMessage(&message);
        DispatchMessageA(&message);
    }
}
static void answer(const char *name, HWND window)
{
    char line[80];
    DWORD done;
    paints = frames = 0;
    messages();
    WriteFile(file, line, wsprintfA(line, "%s=%d %d %d\r\n", name, paints, frames, GetUpdateRect(window, 0, FALSE)), &done, 0);
}
void mainCRTStartup(void)
{
    WNDCLASSA class = {0};
    HWND window;
    DWORD done;
    file = CreateFileA("C:\\VALIDATE.TXT", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
    if (file == INVALID_HANDLE_VALUE) ExitProcess(3);
    class.lpfnWndProc = procedure;
    class.hInstance = GetModuleHandleA(0);
    class.lpszClassName = "ValidateWhole";
    RegisterClassA(&class);
    window = CreateWindowExA(WS_EX_TOPMOST, "ValidateWhole", "Validate", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 40, 40, 400, 300, 0, 0, class.hInstance, 0);
    answer("shown", window);
    InvalidateRect(window, 0, FALSE);
    answer("client", window);
    InvalidateRect(window, 0, FALSE);
    SetWindowPos(window, 0, 0, 0, 300, 200, SWP_NOMOVE | SWP_NOZORDER);
    answer("smaller", window);
    InvalidateRect(window, 0, FALSE);
    SetWindowLongA(window, GWL_STYLE, WS_POPUP | WS_VISIBLE | WS_SYSMENU);
    answer("style", window);
    InvalidateRect(window, 0, FALSE);
    SetWindowPos(window, 0, 0, 0, 280, 180, SWP_NOMOVE | SWP_NOZORDER | SWP_FRAMECHANGED);
    answer("no_frame", window);
    RedrawWindow(window, 0, 0, RDW_INVALIDATE | RDW_FRAME);
    answer("frame", window);
    partial = TRUE;
    InvalidateRect(window, 0, FALSE);
    answer("half", window);
    WriteFile(file, "done=1\r\n", 8, &done, 0);
    CloseHandle(file);
    ExitProcess(0);
}
