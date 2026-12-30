// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
namespace Gpu { class Backend; }
namespace HostGles
{
// OpenGL ES 2.0 provider for Direct3D's fixed function pipeline, OpenGL and
// Glide, for GPUs without Vulkan (the VideoCore IV of a Raspberry Pi Zero 2 W;
// docs/LINUX-ARM64.md). Direct3D sees a driver of the DirectX 7 model: no
// programmable shaders and no volume textures. It draws offscreen and hands
// its pictures over in the guest's bytes.
// `software`: also take a renderer that runs on the CPU (llvmpipe), which is
// slower than no GPU at all and only good for tests. Null without a GPU.
Gpu::Backend *Install(bool software);
}
