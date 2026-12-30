// SPDX-License-Identifier: GPL-2.0-or-later
// A picture the GPU draws on and the CPU reads through its cache. The memory
// of an ordinary texture is not cached on a VideoCore IV: a picture of
// 800 x 600 takes a Raspberry Pi Zero 2 W 32 ms with glReadPixels, and 4 ms when the GPU
// copies it here first.
#pragma once
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2.h>
#include <GLES2/gl2ext.h>
#include <cstring>
#include <fcntl.h>
#include <linux/dma-buf.h>
#include <linux/dma-heap.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>
namespace HostGles
{
class SharedPicture
{
    int file = -1;
    void *memory = MAP_FAILED;
    size_t length = 0;
    EGLDisplay display = EGL_NO_DISPLAY;
    EGLImageKHR image = EGL_NO_IMAGE_KHR;

    void Sync(unsigned long long what) const
    {
        dma_buf_sync s = {};
        s.flags = what | DMA_BUF_SYNC_READ;
        ioctl(file, DMA_BUF_IOCTL_SYNC, &s);
    }

  public:
    GLuint texture = 0;
    int width = 0, height = 0, pitch = 0;
    bool narrow = false;   // 16 bits per pixel, 5-6-5; else 32, blue in the lowest byte
    unsigned long long used = 0;

    static bool Available(EGLDisplay display)
    {
        const char *extensions = eglQueryString(display, EGL_EXTENSIONS);
        return extensions && strstr(extensions, "EGL_EXT_image_dma_buf_import") && !access("/dev/dma_heap/linux,cma", R_OK | W_OK);
    }
    bool Create(EGLDisplay on, int w, int h, bool two_bytes)
    {
        width = w; height = h; narrow = two_bytes; display = on;
        // The VideoCore IV draws rows of its own length, whatever the pitch says.
        pitch = (w * (narrow ? 2 : 4) + 15) & ~15;
        const int heap = open("/dev/dma_heap/linux,cma", O_RDWR | O_CLOEXEC);
        if (heap < 0) return false;
        dma_heap_allocation_data wanted = {};
        wanted.len = length = size_t(pitch) * size_t(h);
        wanted.fd_flags = O_RDWR | O_CLOEXEC;
        const bool given = !ioctl(heap, DMA_HEAP_IOCTL_ALLOC, &wanted);
        close(heap);
        if (!given) return false;
        file = int(wanted.fd);
        memory = mmap(nullptr, length, PROT_READ | PROT_WRITE, MAP_SHARED, file, 0);
        if (memory == MAP_FAILED) return false;
        const auto create = reinterpret_cast<PFNEGLCREATEIMAGEKHRPROC>(eglGetProcAddress("eglCreateImageKHR"));
        const auto attach = reinterpret_cast<PFNGLEGLIMAGETARGETTEXTURE2DOESPROC>(eglGetProcAddress("glEGLImageTargetTexture2DOES"));
        if (!create || !attach) return false;
        const EGLint attributes[] = {EGL_WIDTH, w, EGL_HEIGHT, h, EGL_LINUX_DRM_FOURCC_EXT,
                                     narrow ? 0x36314752 /* DRM_FORMAT_RGB565 */ : 0x34325241 /* DRM_FORMAT_ARGB8888 */,
                                     EGL_DMA_BUF_PLANE0_FD_EXT, file, EGL_DMA_BUF_PLANE0_OFFSET_EXT, 0,
                                     EGL_DMA_BUF_PLANE0_PITCH_EXT, pitch, EGL_NONE};
        image = create(display, EGL_NO_CONTEXT, EGL_LINUX_DMA_BUF_EXT, nullptr, attributes);
        if (image == EGL_NO_IMAGE_KHR) return false;
        glGenTextures(1, &texture);
        glBindTexture(GL_TEXTURE_2D, texture);
        attach(GL_TEXTURE_2D, image);
        return glGetError() == GL_NO_ERROR;
    }
    ~SharedPicture()
    {
        // The texture is the renderer's to delete, with what it knows of it.
        if (image != EGL_NO_IMAGE_KHR)
            if (const auto destroy = reinterpret_cast<PFNEGLDESTROYIMAGEKHRPROC>(eglGetProcAddress("eglDestroyImageKHR"))) destroy(display, image);
        if (memory != MAP_FAILED) munmap(memory, length);
        if (file >= 0) close(file);
    }
    SharedPicture() = default;
    SharedPicture(const SharedPicture &) = delete;
    SharedPicture &operator=(const SharedPicture &) = delete;

    // Between the two the GPU must not draw on it.
    const unsigned char *BeginRead() const { Sync(DMA_BUF_SYNC_START); return static_cast<const unsigned char *>(memory); }
    void EndRead() const { Sync(DMA_BUF_SYNC_END); }
    const unsigned char *Pixels() const { return static_cast<const unsigned char *>(memory); }
};
} // namespace HostGles
