// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
namespace Gpu { class Backend; }
namespace HostVulkan
{
// Vulkan provider for Direct3D fixed function, programmable shaders and Glide.
// Driver capabilities reflect the provider and optional runtime compiler.
Gpu::Backend *Install();
// Optional desktop presentation on the SDL X11 child. Other hosts and native
// Wayland keep their existing presentation path. Detach before destroying it.
bool AttachX11(void *display, unsigned long window);
// The same for a host that owns the screen: buffers of the screen's size, in
// one of the layouts (DRM format modifiers) its display engine shows.
struct ScreenBuffer
{
    int fd = -1;   // a dmabuf, XRGB8888; it stays the backend's
    unsigned offset = 0, stride = 0, width = 0, height = 0;
    unsigned long long modifier = 0;
};
bool AttachScreen(unsigned width, unsigned height, const unsigned long long *layouts, unsigned count);
void Detach();
bool CanPresent(const unsigned char *bits);
// The gamma of the display, on every picture Present and Draw show.
void SetGamma(float gamma);
// Another number for every picture the GPU drew at `bits`; 0 without one.
unsigned long long PictureSerial(const unsigned char *bits);
bool Present(const unsigned char *bits, int width, int height, int canvas_width = 0, int canvas_height = 0);
// The picture into the buffer the screen does not show. The guest's part of
// it starts at x, y and is width x height large. The caller shows the buffer
// before it asks for the next one.
struct ScreenArea { int x, y, width, height; };
bool Draw(const unsigned char *bits, const ScreenArea &area, int canvas_width, int canvas_height, ScreenBuffer &shown);
void ReadScanout(const unsigned char *bits);
}
