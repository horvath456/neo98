// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../neo98_win32.h"
#ifdef __cplusplus
extern "C" {
#endif
struct Dl_info
{
    const char *dli_fname;
    void *dli_fbase;
    const char *dli_sname;
    void *dli_saddr;
};
int dladdr(const void *address, Dl_info *info);
#ifdef __cplusplus
}
#endif
