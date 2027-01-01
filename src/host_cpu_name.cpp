// SPDX-License-Identifier: GPL-2.0-or-later
#include "host_cpu_name.h"
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include "win32/neo98_win32.h"
#elif defined(__APPLE__)
#include <sys/sysctl.h>
#endif

static void TrimCopy(char *out, unsigned size, const char *text)
{
    while (*text == ' ' || *text == '\t')
        ++text;
    unsigned n = 0;
    while (text[n] && n + 1 < size)
    {
        out[n] = text[n];
        ++n;
    }
    while (n && (out[n - 1] == ' ' || out[n - 1] == '\t' || out[n - 1] == '\n' || out[n - 1] == '\r'))
        --n;
    out[n] = 0;
}

extern "C" bool neo98_cpu_brand(char *out, unsigned size)
{
    if (!out || size < 2)
        return false;
    out[0] = 0;
    char raw[256] = {};
#ifdef _WIN32
    if (!neo98_host_cpu_brand(raw, sizeof raw))
        return false;
#elif defined(__APPLE__)
    size_t length = sizeof raw;
    if (sysctlbyname("machdep.cpu.brand_string", raw, &length, nullptr, 0) != 0 || !raw[0])
    {
        length = sizeof raw;
        if (sysctlbyname("hw.model", raw, &length, nullptr, 0) != 0 || !raw[0])
            return false;
    }
#else
    FILE *info = fopen("/proc/cpuinfo", "r");
    if (!info)
        return false;
    char line[256];
    while (fgets(line, sizeof line, info))
    {
        if (strncmp(line, "model name", 10) != 0 && strncmp(line, "Model", 5) != 0 &&
            strncmp(line, "Hardware", 8) != 0)
            continue;
        const char *colon = strchr(line, ':');
        if (!colon)
            continue;
        TrimCopy(raw, sizeof raw, colon + 1);
        if (raw[0])
            break;
    }
    fclose(info);
    if (!raw[0])
        return false;
#endif
    TrimCopy(out, size, raw);
    return out[0] != 0;
}

extern "C" bool neo98_cpu_vendor(char *out, unsigned size)
{
    if (!out || size < 2)
        return false;
    out[0] = 0;
    char raw[256] = {};
#ifdef _WIN32
    if (!neo98_host_cpu_vendor(raw, sizeof raw))
        return false;
#elif defined(__APPLE__)
    size_t length = sizeof raw;
    if (sysctlbyname("machdep.cpu.vendor", raw, &length, nullptr, 0) != 0 || !raw[0])
        return false;
#else
    FILE *info = fopen("/proc/cpuinfo", "r");
    if (!info)
        return false;
    char line[256];
    while (fgets(line, sizeof line, info))
    {
        if (strncmp(line, "vendor_id", 9) != 0)
            continue;
        const char *colon = strchr(line, ':');
        if (!colon)
            continue;
        TrimCopy(raw, sizeof raw, colon + 1);
        if (raw[0])
            break;
    }
    fclose(info);
    if (!raw[0])
        return false;
#endif
    TrimCopy(out, size, raw);
    return out[0] != 0;
}
