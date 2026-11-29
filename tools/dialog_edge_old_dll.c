/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * DLGOLD.DLL: a library that expects Windows 3.10, whose instance
 * tools/dialog_edge_fixture.c gives its dialogs and windows.
 */
#include <windows.h>

BOOL WINAPI DllMainCRTStartup(HINSTANCE instance, DWORD reason, void *reserved)
{
    (void)instance, (void)reason, (void)reserved;
    return TRUE;
}
