// SPDX-License-Identifier: GPL-2.0-or-later
// Host selection for the existing Gpu::Backend contract.
#pragma once
#include "host_metal.h"
#include <cstdlib>
#include <cstring>
#ifdef NEO98_WITH_VULKAN
#include "host_vulkan.h"
#endif
#ifdef NEO98_WITH_GLES
#include "host_gles.h"
#endif
namespace HostGpu
{
inline Gpu::Backend *Install()
{
    const char *wanted = getenv("NEO98_GPU");
    if (wanted && !strcmp(wanted, "none")) return nullptr;
#if defined(__APPLE__)
    return HostMetal::Install();
#else
    const bool any = !wanted || !strcmp(wanted, "auto");
    Gpu::Backend *backend = nullptr;
#ifdef NEO98_WITH_VULKAN
    if (any || !strcmp(wanted, "vulkan")) backend = HostVulkan::Install();
#endif
#ifdef NEO98_WITH_GLES
    // OpenGL ES for a GPU without Vulkan. Mesa's software renderer only for
    // somebody who asks for this one.
    if (!backend && (any || !strcmp(wanted, "gles"))) backend = HostGles::Install(!any);
#endif
    (void)any;
    return backend;
#endif
}
}
