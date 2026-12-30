// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
namespace Gpu { class Backend; }
namespace HostGles
{
// OpenGL ES 2.0 provider for Direct3D's fixed function pipeline, OpenGL and
// Glide, for GPUs without Vulkan (the VideoCore IV of a Raspberry Pi Zero 2 W;
// docs/LINUX-ARM64.md). Direct3D sees a driver of the DirectX 7 model: no
// programmable shaders and no volume textures. It draws offscreen.
// `software`: also take a renderer that runs on the CPU (llvmpipe), which is
// slower than no GPU at all and only good for tests. Null without a GPU.
Gpu::Backend *Install(bool software);
// For a host that shows the pictures from memory: the GPU's picture for the
// guest's bytes at `bits`, 32 bits a pixel with blue in the lowest byte. The
// guest's bytes stay as they are; ReadScanout writes them (User::HostScanout).
// Null where the size or the format does not fit. The pixels are valid until
// the guest runs again, and `serial` is a new one for every new picture.
Gpu::Backend *Installed();
bool CanPresent(const unsigned char *bits);
void ReadScanout(const unsigned char *bits);
const unsigned *Picture(const unsigned char *bits, int width, int height, unsigned long long &serial);
}
