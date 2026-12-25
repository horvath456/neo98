// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Andreas Horvath
// A 32-bit program for subsystem 3.10 that shows one message box with an
// icon. tools/test_old_program_box_host.py.
#include <windows.h>

void WINAPI mainCRTStartup(void)
{
    MessageBoxA(0, "The first line of a text that is long enough.\n\n"
                   "And one more of them, wide enough to be measured.", "OldBox", MB_OK | MB_ICONEXCLAMATION);
    ExitProcess(0);
}
