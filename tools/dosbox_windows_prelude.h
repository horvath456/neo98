// SPDX-License-Identifier: GPL-2.0-or-later
// POSIX names DOSBox Pure uses that MinGW does not declare.
#pragma once
#include <new>
#include <time.h>
static inline struct tm *localtime_r(const time_t *when, struct tm *out)
{
    return localtime_s(out, when) ? 0 : out;
}
static inline struct tm *gmtime_r(const time_t *when, struct tm *out)
{
    return gmtime_s(out, when) ? 0 : out;
}
