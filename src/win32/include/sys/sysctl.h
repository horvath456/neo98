// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <stddef.h>
int sysctlbyname(const char *name, void *oldp, size_t *oldlenp, void *newp, size_t newlen);
