// SPDX-License-Identifier: GPL-2.0-or-later
#include "host_vulkan.h"
#include "../src/render_profile.h"
#include "host_surface_pixels.h"
#include "vulkan_fixed.h"
#include "vulkan_program.h"
#include "vulkan_texture.h"
#include <array>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <memory>
#include <optional>
#include <vector>
#include <unordered_map>
#include <vulkan/vulkan.h>
#ifndef NEO98_VULKAN_SHADERS_HEADER
#define NEO98_VULKAN_SHADERS_HEADER "../build/generated/vulkan_shaders.h"
#endif
#include NEO98_VULKAN_SHADERS_HEADER
#include "vulkan_present.h"
namespace HostVulkan
{
namespace
{
using Vertex = Fixed::Vertex;
struct Uniforms
{
    unsigned stages[8][4] = {}, args[8][4] = {};
    Fixed::Vec bumps[8], luminance[8], factor, fog_color, fog;
    unsigned tests[4] = {}, flags[4] = {};
    Fixed::Vec w_range;
};
static_assert(sizeof(Uniforms) % 16 == 0);
struct GlideUniforms
{
    unsigned color[4] = {}, alpha[4] = {}, tmu_rgb[2][4] = {}, tmu_alpha[2][4] = {};
    Fixed::Vec tex_scale[2], detail[2], constant_color, constant_other, fog_color;
    unsigned flags[4] = {}, tests[4] = {};
    int depth[4] = {};
    float fog_table[64] = {};
};
static_assert(sizeof(GlideUniforms) == 512);
// `Transform` of linux_tnl.vert.
struct Transform
{
    enum : unsigned { Lighting = 1, ColorVertex = 2, LocalViewer = 4, Normalize = 8, Specular = 16, RangeFog = 32,
                      HasColor = 64, HasSecondary = 128, EyeDepth = 256, HasNormal = 512 };
    struct Light { Fixed::Vec position, direction, diffuse, ambient, specular, attenuation, cone; };
    static constexpr unsigned Lights = 8, Stages = 4;
    float world_view[16] = {}, normals[16] = {}, projection[16] = {}, textures[Stages][16] = {};
    Fixed::Vec diffuse, ambient, specular, emissive, global_ambient, fog, viewport;
    unsigned flags[4] = {}, stages[Stages] = {};
    Light lights[Lights];
};
static_assert(sizeof(Transform) == 1488);
struct Buffer
{
    VkBuffer buffer = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    void *mapped = nullptr;
    VkDeviceSize capacity = 0;
};
struct Image
{
    VkImage image = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
};
// What the draws of a batch hand to the GPU, one after the other in a few
// large buffers. The next batch fills them from the start again.
struct Arena
{
    std::vector<Buffer> blocks;
    size_t at = 0;                  // the block being filled
    VkDeviceSize used = 0;          // the bytes of it that are taken
    VkDeviceSize taken = 0;         // the bytes of this batch in all blocks
    VkBufferUsageFlags usage = 0;
};
struct Slice
{
    VkBuffer buffer = VK_NULL_HANDLE;
    VkDeviceSize offset = 0;
    void *mapped = nullptr;
    explicit operator bool() const { return mapped != nullptr; }
};
// The commands of one submission with everything the GPU reads while it runs
// them. There are several, so the processor records the next one while the
// GPU still draws those before it.
struct Batch
{
    VkCommandBuffer command = VK_NULL_HANDLE;
    // The texture uploads of `command`, submitted in front of it. Between its
    // draws each of them would end the render pass, and a GPU that renders in
    // tiles (V3D of the Raspberry Pi) then stores and loads the whole target.
    VkCommandBuffer uploading = VK_NULL_HANDLE;
    bool upload_open = false, pending = false;
    VkFence fence = VK_NULL_HANDLE;
    VkDescriptorPool descriptor_pool = VK_NULL_HANDLE;
    std::unordered_map<std::string, VkDescriptorSet> descriptor_sets;
    std::string descriptor_key;   // of the last draw; keeps its memory
    // One for each buffer that holds a Transform, and the last one written.
    std::map<VkBuffer, VkDescriptorSet> transform_sets;
    Slice transform_at;
    Transform transform;
    Arena draws{{}, 0, 0, 0, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT};
    Arena uploads{{}, 0, 0, 0, VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT};
    // Images a later draw replaced.
    std::vector<Image> retired;
};
class Vulkan final : public Gpu::Backend, private Batch
{
    VkInstance instance = VK_NULL_HANDLE;
    VkPhysicalDevice physical = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;
    VkPhysicalDeviceProperties properties = {};
    VkPhysicalDeviceFeatures features = {};
    VkQueue queue = VK_NULL_HANDLE;
    bool presentation_support = false, buffer_support = false, foreign_support = false;
    std::unique_ptr<Presentation::Desktop> desktop;
    std::unique_ptr<Presentation::Buffers> buffers;
    unsigned family = 0;
    VkCommandPool pool = VK_NULL_HANDLE;
    // The batches in front of the one this object is itself; the GPU gets to
    // `earlier[oldest]` first.
    Batch earlier[2];
    unsigned oldest = 0;
    VkShaderModule clip_vertex = VK_NULL_HANDLE, tnl_vertex = VK_NULL_HANDLE;
    VkShaderModule vertex = VK_NULL_HANDLE, fragment = VK_NULL_HANDLE;
    VkShaderModule glide_vertex = VK_NULL_HANDLE, glide_fragment = VK_NULL_HANDLE;
    VkShaderModule w_fragment = VK_NULL_HANDLE;
    VkShaderModule flat_vertex = VK_NULL_HANDLE, flat_fragment = VK_NULL_HANDLE,
                   flat_w_fragment = VK_NULL_HANDLE;
    std::map<std::vector<unsigned>, std::pair<VkShaderModule, unsigned>> programs;
    VkDescriptorSetLayout descriptors = VK_NULL_HANDLE, transforms = VK_NULL_HANDLE;
    VkPipelineLayout layout = VK_NULL_HANDLE;
    VkRenderPass pass = VK_NULL_HANDLE;
    VkFramebuffer framebuffer = VK_NULL_HANDLE;
    VkPipelineCache pipeline_cache = VK_NULL_HANDLE;
    Image color, depth_image;
    Buffer pixels, depth_pixels;
    struct CachedColor
    {
        Image image;
        Buffer pixels;
        VkFramebuffer framebuffer = VK_NULL_HANDLE;
        Gpu::Surface surface;
        bool invalid = true, initialized = false, dirty = false, staging_current = false;
        bool dither = false;
        unsigned long long serial = 0;
    } spare;
    // PictureSerial of the target, and the last one given.
    unsigned long long color_serial = 0, serials = 0;
    // The full colours of the 16-bit pictures DownloadColor dithered last: a
    // flip chain of three and one more. The screen shows them, and a picture
    // the CPU changed in part keeps them where it did not (RestoreFull).
    struct FullPicture
    {
        const unsigned char *bits = nullptr;
        int width = 0, height = 0, pitch = 0;
        unsigned long long serial = 0;
        std::vector<unsigned> full;
        std::vector<unsigned short> written;
    } full_pictures[4];
    unsigned long long full_serial = 0;
    static constexpr VkDeviceSize ArenaBlock = 4u << 20;     // the smallest block
    static constexpr VkDeviceSize ArenaKeep = 32u << 20;     // kept for the next batch in any case
    static constexpr VkDeviceSize BatchBytes = 128u << 20;   // a batch with more is submitted
    VkDeviceSize arena_bytes = 0, arena_peak = 0;
    static constexpr unsigned TransformSets = 64;            // buffers of a batch that hold a Transform
    static constexpr unsigned FixedConstants = 70;
    std::map<std::array<unsigned, 30 + FixedConstants>, VkPipeline> pipelines;
    std::map<std::array<unsigned, 9>, VkSampler> samplers;
    struct CachedTexture
    {
        Image image;
        Gpu::Surface surface;
        bool current = false;
        unsigned long long sampled = 0;   // the last command that samples it, by `submitted`
    };
    std::vector<std::unique_ptr<CachedTexture>> textures;
    struct TextureKey
    {
        unsigned owner, handle;
        const unsigned char *bits;
        bool operator==(const TextureKey &other) const
        { return owner == other.owner && handle == other.handle && bits == other.bits; }
    };
    struct TextureHash
    {
        size_t operator()(const TextureKey &key) const
        { return std::hash<const void *>{}(key.bits) ^ (size_t(key.owner) * size_t(0x9e3779b9u)) ^ key.handle; }
    };
    std::unordered_map<TextureKey, CachedTexture *, TextureHash> texture_lookup;
    Gpu::Surface bound[8], target, depth;
    bool textured[8] = {};
    int width = 0, height = 0;
    bool active = false, recording = false, failed = false, dirty = false, depth_dirty = false,
         has_depth = false;
    bool color_invalid = true, depth_invalid = true;
    // Drawn with D3DRENDERSTATE_DITHERENABLE. It stays until the whole picture
    // is cleared or replaced: the same picture may be read more than once.
    bool dither = false;
    // NEO98_D3D_DITHER, as on the Mac: unset follows the render state, 1
    // dithers every 16-bit target as a Voodoo did, 0 never dithers.
    static int DitherOverride()
    {
        static const int value = [] {
            const char *v = getenv("NEO98_D3D_DITHER");
            return !v || !*v ? -1 : *v == '0' ? 0 : 1;
        }();
        return value;
    }
    static bool Dithers(const Gpu::Surface &s, bool drawn)
    { return s.bit_count == 16 && (DitherOverride() < 0 ? drawn : DitherOverride() != 0); }
    // The depth buffer of an OpenGL context lives on the GPU only: its `bits`
    // are a name, not memory (gpu_only_depth). What it holds is kept here
    // while another depth buffer is attached.
    struct KeptDepth { unsigned owner = 0, handle = 0; int width = 0, height = 0; std::vector<unsigned char> values; };
    std::vector<KeptDepth> kept_depths;
    void KeepDepth(const unsigned char *values)
    {
        for (size_t i = 0; i < kept_depths.size(); ++i)
            if (kept_depths[i].owner == depth.owner && kept_depths[i].handle == depth.handle)
                kept_depths.erase(kept_depths.begin() + long(i--));
        kept_depths.push_back({depth.owner, depth.handle, width, height, {values, values + size_t(width) * height * 5}});
    }
    // Depth and stencil together: 32-bit floats where the GPU has them, else
    // 24 bits (the V3D of a Raspberry Pi has no other). Vulkan promises one
    // of the two. A copy to or from a buffer has four bytes a pixel in both,
    // of which 24-bit depth takes the lower three.
    VkFormat depth_format = VK_FORMAT_D32_SFLOAT_S8_UINT;
    void PutDepth(size_t i, double value)
    {
        if (depth_format == VK_FORMAT_D24_UNORM_S8_UINT)
            static_cast<uint32_t *>(depth_pixels.mapped)[i] = uint32_t(value * 0xffffff + 0.5);
        else
            static_cast<float *>(depth_pixels.mapped)[i] = float(value);
    }
    double DepthAt(size_t i) const
    {
        if (depth_format == VK_FORMAT_D24_UNORM_S8_UINT)
            return (static_cast<const uint32_t *>(depth_pixels.mapped)[i] & 0xffffff) / double(0xffffff);
        return std::clamp(static_cast<const float *>(depth_pixels.mapped)[i], 0.0f, 1.0f);
    }
    bool RestoreDepth(const Gpu::Surface &z, unsigned char *values)
    {
        for (const auto &kept : kept_depths)
            if (kept.owner == z.owner && kept.handle == z.handle && kept.width == width && kept.height == height)
            {
                memcpy(values, kept.values.data(), kept.values.size());
                return true;
            }
        return false;
    }
    bool color_initialized = false;
    bool staging_current = false;
    char name[320] = {};
    unsigned long long submitted = 0, draw_count = 0, pipeline_count = 0, texture_uploads = 0, readbacks = 0,
                       descriptor_count = 0;

    bool Good(VkResult result, const char *operation)
    {
        if (result == VK_SUCCESS)
            return true;
        fprintf(stderr, "Vulkan %s failed: %d\n", operation, result);
        failed = true;
        return false;
    }
    unsigned Memory(unsigned types, VkMemoryPropertyFlags flags)
    {
        VkPhysicalDeviceMemoryProperties p;
        vkGetPhysicalDeviceMemoryProperties(physical, &p);
        for (unsigned i = 0; i < p.memoryTypeCount; ++i)
            if ((types & (1u << i)) && (p.memoryTypes[i].propertyFlags & flags) == flags)
                return i;
        return ~0u;
    }
    void Drop(Buffer &b)
    {
        if (b.mapped)
            vkUnmapMemory(device, b.memory);
        if (b.buffer)
            vkDestroyBuffer(device, b.buffer, nullptr);
        if (b.memory)
            vkFreeMemory(device, b.memory, nullptr);
        b = {};
    }
    void Drop(Image &i)
    {
        if (i.view)
            vkDestroyImageView(device, i.view, nullptr);
        if (i.image)
            vkDestroyImage(device, i.image, nullptr);
        if (i.memory)
            vkFreeMemory(device, i.memory, nullptr);
        i = {};
    }
    bool MakeBuffer(Buffer &b, VkDeviceSize bytes, VkBufferUsageFlags usage)
    {
        if (b.capacity >= bytes)
            return true;
        Drop(b);
        b.capacity = std::max<VkDeviceSize>(bytes, 4096);
        VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        info.size = b.capacity;
        info.usage = usage;
        if (!Good(vkCreateBuffer(device, &info, nullptr, &b.buffer), "buffer"))
            return false;
        VkMemoryRequirements needs;
        vkGetBufferMemoryRequirements(device, b.buffer, &needs);
        const auto host = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
        // Readback is scanned by the CPU. Uncached coherent memory makes those
        // reads much more expensive on discrete GPUs and AMD integrated GPUs.
        unsigned type = Memory(needs.memoryTypeBits, host | VK_MEMORY_PROPERTY_HOST_CACHED_BIT);
        if (type == ~0u)
            type = Memory(needs.memoryTypeBits, host);
        if (type == ~0u)
            return false;
        VkMemoryAllocateInfo allocation{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        allocation.allocationSize = needs.size;
        allocation.memoryTypeIndex = type;
        return Good(vkAllocateMemory(device, &allocation, nullptr, &b.memory), "buffer memory") &&
               Good(vkBindBufferMemory(device, b.buffer, b.memory, 0), "buffer bind") &&
               Good(vkMapMemory(device, b.memory, 0, VK_WHOLE_SIZE, 0, &b.mapped), "buffer map");
    }
    Slice Acquire(Arena &arena, VkDeviceSize bytes)
    {
        // Enough for vertices, indices, uniform buffers and copies to images.
        const VkDeviceSize align = std::max({VkDeviceSize(16), properties.limits.minUniformBufferOffsetAlignment,
                                             properties.limits.optimalBufferCopyOffsetAlignment});
        VkDeviceSize offset = (arena.used + align - 1) / align * align;
        if (arena.at >= arena.blocks.size() || offset > arena.blocks[arena.at].capacity ||
            bytes > arena.blocks[arena.at].capacity - offset)
        {
            const size_t next = arena.blocks.empty() ? 0 : arena.at + 1;
            size_t found = next;
            while (found < arena.blocks.size() && arena.blocks[found].capacity < bytes)
                ++found;
            if (found == arena.blocks.size())
            {
                Buffer made;
                if (!MakeBuffer(made, std::max(bytes, ArenaBlock), arena.usage))
                {
                    Drop(made);
                    return {};
                }
                arena_bytes += made.capacity;
                arena_peak = std::max(arena_peak, arena_bytes);
                arena.blocks.push_back(made);
            }
            std::swap(arena.blocks[next], arena.blocks[found]);
            arena.at = next;
            offset = 0;
        }
        const Buffer &block = arena.blocks[arena.at];
        arena.used = offset + bytes;
        arena.taken += bytes;
        return {block.buffer, offset, static_cast<unsigned char *>(block.mapped) + offset};
    }
    // The GPU is done with the batch. Blocks it did not need are given back
    // beyond what is always kept: one heavy scene does not hold them forever.
    void Reset(Arena &arena)
    {
        const size_t needed = arena.taken ? arena.at + 1 : 0;
        VkDeviceSize kept = 0;
        for (size_t i = 0; i < arena.blocks.size(); ++i)
        {
            const VkDeviceSize capacity = arena.blocks[i].capacity;
            if (i >= needed && kept + capacity > ArenaKeep)
            {
                arena_bytes -= capacity;
                Drop(arena.blocks[i]);
                arena.blocks.erase(arena.blocks.begin() + long(i--));
            }
            else
                kept += capacity;
        }
        arena.at = 0;
        arena.used = arena.taken = 0;
    }
    bool MakeImage(Image &out, int w, int h, VkFormat format, VkImageUsageFlags usage,
                   VkImageAspectFlags aspect, unsigned layers = 1, unsigned levels = 1, bool array = false,
                   unsigned volume_depth = 0)
    {
        VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        info.imageType = volume_depth ? VK_IMAGE_TYPE_3D : VK_IMAGE_TYPE_2D;
        info.format = format;
        info.extent = {unsigned(w), unsigned(h), volume_depth ? volume_depth : 1};
        info.arrayLayers = layers;
        info.mipLevels = levels;
        info.samples = VK_SAMPLE_COUNT_1_BIT;
        info.tiling = VK_IMAGE_TILING_OPTIMAL;
        info.usage = usage;
        if (!Good(vkCreateImage(device, &info, nullptr, &out.image), "image"))
            return false;
        VkMemoryRequirements needs;
        vkGetImageMemoryRequirements(device, out.image, &needs);
        unsigned type = Memory(needs.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        if (type == ~0u)
            return false;
        VkMemoryAllocateInfo allocation{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        allocation.allocationSize = needs.size;
        allocation.memoryTypeIndex = type;
        if (!Good(vkAllocateMemory(device, &allocation, nullptr, &out.memory), "image memory") ||
            !Good(vkBindImageMemory(device, out.image, out.memory, 0), "image bind"))
            return false;
        VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        view.image = out.image;
        view.viewType = volume_depth ? VK_IMAGE_VIEW_TYPE_3D
                        : array      ? VK_IMAGE_VIEW_TYPE_2D_ARRAY
                                     : VK_IMAGE_VIEW_TYPE_2D;
        view.format = format;
        view.subresourceRange = {aspect, 0, levels, 0, layers};
        return Good(vkCreateImageView(device, &view, nullptr, &out.view), "image view");
    }
    void Barrier(const Image &i, VkImageLayout old, VkImageLayout next, VkImageAspectFlags aspect,
                 unsigned layers = 1, unsigned levels = 1)
    {
        VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        b.oldLayout = old;
        b.newLayout = next;
        b.srcAccessMask =
            old == VK_IMAGE_LAYOUT_UNDEFINED ? 0 : VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
        b.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
        b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.image = i.image;
        b.subresourceRange = {aspect, 0, levels, 0, layers};
        vkCmdPipelineBarrier(command, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                             0, 0, nullptr, 0, nullptr, 1, &b);
    }
    bool Done(Batch &batch)
    {
        if (!batch.pending)
            return !failed;
        RenderProfile::Scope profile(RenderProfile::GpuWait);
        const VkResult wait_result = vkWaitForFences(device, 1, &batch.fence, VK_TRUE, 5000000000ull);
        if (wait_result == VK_TIMEOUT)
        {
            char msg[128];
            snprintf(msg, sizeof msg, "fence wait timeout (5s) submitted=%llu draws=%llu", submitted, draw_count);
            LogLine(msg);
            fprintf(stderr, "NEO98 Vulkan: %s\n", msg);
            fflush(stderr);
            failed = true;
            return false;
        }
        if (!Good(wait_result, "fence wait"))
            return false;
        batch.pending = false;
        return true;
    }
    // Until the GPU has nothing left to do: the processor may then read and
    // write what the commands use, and drop it.
    bool Wait()
    {
        Submit();
        bool done = true;
        for (auto &batch : earlier)
            done = Done(batch) && done;
        return Done(*this) && done;
    }
    const FullPicture *FindFull(const unsigned char *bits, int w, int h, int pitch) const
    {
        for (const auto &f : full_pictures)
            if (bits && f.bits == bits && f.width == w && f.height == h && f.pitch == pitch) return &f;
        return nullptr;
    }
    void DropFull(const unsigned char *bits)
    {
        for (auto &f : full_pictures)
            if (f.bits == bits) f.bits = nullptr;
    }
    void KeepFull()
    {
        FullPicture *to = &full_pictures[0];
        for (auto &f : full_pictures)
        {
            if (f.bits == target.bits) { to = &f; break; }
            if (!f.bits ? to->bits != nullptr : to->bits && f.serial < to->serial) to = &f;
        }
        to->bits = target.bits;
        to->width = width; to->height = height; to->pitch = target.pitch;
        to->serial = ++full_serial;
        const size_t count = size_t(width) * height;
        to->full.resize(count); to->written.resize(count);
        memcpy(to->full.data(), pixels.mapped, count * 4);
        for (int y = 0; y < height; ++y)
            memcpy(to->written.data() + size_t(y) * width, target.bits + size_t(y) * target.pitch, size_t(width) * 2);
    }
    // The decoded guest picture in `scratch` gets back the colours that were
    // dithered away, except where the CPU wrote since. Alpha is the guest's.
    bool RestoreFull(const Gpu::Surface &s)
    {
        const auto *f = s.bit_count == 16 && !s.indexed ? FindFull(s.bits, s.width, s.height, s.pitch) : nullptr;
        if (!f || scratch.size() < f->full.size() * 4) return false;
        for (int y = 0; y < s.height; ++y)
        {
            const auto *now = reinterpret_cast<const unsigned short *>(s.bits + size_t(y) * s.pitch);
            for (int x = 0; x < s.width; ++x)
            {
                const size_t i = size_t(y) * s.width + x;
                if (now[x] == f->written[i]) memcpy(&scratch[i * 4], &f->full[i], 3);
            }
        }
        return true;
    }
    bool FullColor(const unsigned char *bits, int w, int h, int pitch, const unsigned *&full,
                   const unsigned short *&written) const override
    {
        const auto *f = FindFull(bits, w, h, pitch);
        if (!f) return false;
        full = f->full.data();
        written = f->written.data();
        return true;
    }
    std::vector<unsigned> readback_row;
    void DownloadColor()
    {
        RenderProfile::Scope profile(RenderProfile::GpuReadback);
        Submit(true);
        if (!dirty || !target.bits || !Wait())
            return;
        if (!staging_current)
        {
            if (!StartCommand()) return;
            CopyColorToHost();
            if (!FinishCommand() || !Wait()) return;
            staging_current = true;
        }
        unsigned stride = (target.bit_count + 7) / 8;
        const auto *input = static_cast<unsigned char *>(pixels.mapped);
        if (Dithers(target, dither))
        {
            HostSurfacePixels::FromBgraDithered(target, static_cast<unsigned *>(pixels.mapped), true);
            KeepFull();
            dirty = false;
            ++readbacks;
            return;
        }
        DropFull(target.bits);
        if (stride == 2 && target.b_mask == 0x1f && !target.a_mask &&
            ((target.r_mask == 0xf800 && target.g_mask == 0x7e0) ||
             (target.r_mask == 0x7c00 && target.g_mask == 0x3e0)))
        {
            if (target.r_mask == 0xf800)
                Texture::Encode16<6>(input, target);
            else
                Texture::Encode16<5>(input, target);
            dirty = false;
            ++readbacks;
            return;
        }
        if ((stride == 3 || stride == 4) && target.r_mask == 0xff0000 && target.g_mask == 0xff00 &&
            target.b_mask == 0xff && (!target.a_mask || target.a_mask == 0xff000000))
        {
            // Not every device has cached memory for the copy: on V3DV
            // (Raspberry Pi) a processor waits for each single read of it,
            // 9 ms for the bytes of 640 x 480. A whole row at a time takes
            // the widest reads there are.
            readback_row.resize(size_t(width));
            const unsigned alpha = target.a_mask ? 0xff000000u : 0;
            for (int y = 0; y < height; ++y)
            {
                const unsigned *row = readback_row.data();
                memcpy(readback_row.data(), input + size_t(y) * width * 4, size_t(width) * 4);
                auto *q = target.bits + y * target.pitch;
                if (stride == 4)
                    for (int x = 0; x < width; ++x)
                    {
                        const unsigned c = row[x];
                        const unsigned v = (c & alpha) | (c & 0xff00) | (c & 0xff) << 16 | (c >> 16 & 0xff);
                        memcpy(q + size_t(x) * 4, &v, 4);
                    }
                else
                    for (int x = 0; x < width; ++x, q += 3)
                    {
                        const unsigned c = row[x];
                        q[0] = (unsigned char)(c >> 16);
                        q[1] = (unsigned char)(c >> 8);
                        q[2] = (unsigned char)c;
                    }
            }
            dirty = false;
            ++readbacks;
            return;
        }
        auto pack = [](unsigned c, unsigned m) -> unsigned
        {
            if (!m)
                return 0;
            unsigned shift = __builtin_ctz(m), max = m >> shift;
            return unsigned((uint64_t(c) * max + 127) / 255) << shift;
        };
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x)
            {
                const auto *p = input + (size_t(y) * width + x) * 4;
                unsigned v = pack(p[0], target.r_mask) | pack(p[1], target.g_mask) |
                             pack(p[2], target.b_mask) | pack(p[3], target.a_mask);
                memcpy(target.bits + y * target.pitch + x * stride, &v, stride);
            }
        dirty = false;
        ++readbacks;
    }
    void DownloadDepth()
    {
        Submit();
        if (!depth_dirty || !depth.bits || !Wait())
            return;
        // Most frames only need color on the CPU. Keep depth tiled on the
        // GPU until a Z lock, surface change or saved state reads it.
        if (!StartCommand())
            return;
        Barrier(depth_image, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
                VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT);
        VkBufferImageCopy copy = {};
        copy.imageSubresource = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 0, 1};
        copy.imageExtent = {unsigned(width), unsigned(height), 1};
        vkCmdCopyImageToBuffer(command, depth_image.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                               depth_pixels.buffer, 1, &copy);
        copy.imageSubresource.aspectMask = VK_IMAGE_ASPECT_STENCIL_BIT;
        copy.bufferOffset = VkDeviceSize(width) * height * 4;
        vkCmdCopyImageToBuffer(command, depth_image.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                               depth_pixels.buffer, 1, &copy);
        Barrier(depth_image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
                VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT);
        HostReadBarrier();
        if (!FinishCommand() || !Wait())
            return;
        if (depth.gpu_only_depth)
        {
            KeepDepth(static_cast<unsigned char *>(depth_pixels.mapped));
            depth_dirty = false;
            return;
        }
        const unsigned zb = depth.z_bits ? depth.z_bits : depth.bit_count, bytes = (depth.bit_count + 7) / 8;
        const uint64_t mask = zb == 32 ? 0xffffffffull : (1ull << zb) - 1;
        const auto *stencil = static_cast<unsigned char *>(depth_pixels.mapped) + size_t(width) * height * 4;
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x)
            {
                unsigned value =
                    unsigned(DepthAt(size_t(y) * width + x) * double(mask) + 0.5);
                if (depth.stencil_bits)
                    value |= unsigned(stencil[size_t(y) * width + x]) << zb;
                memcpy(depth.bits + y * depth.pitch + x * bytes, &value, bytes);
            }
        depth_dirty = false;
    }
    void DropSpare()
    {
        if (spare.framebuffer)
            vkDestroyFramebuffer(device, spare.framebuffer, nullptr);
        Drop(spare.image);
        Drop(spare.pixels);
        spare = {};
    }
    void SwapColor()
    {
        std::swap(color, spare.image);
        std::swap(pixels, spare.pixels);
        std::swap(framebuffer, spare.framebuffer);
        std::swap(target, spare.surface);
        std::swap(color_invalid, spare.invalid);
        std::swap(color_initialized, spare.initialized);
        std::swap(dirty, spare.dirty);
        std::swap(dither, spare.dither);
        std::swap(color_serial, spare.serial);
        std::swap(staging_current, spare.staging_current);
    }
    bool SelectColor(const Gpu::Surface &surface)
    {
        auto same = [&](const Gpu::Surface &s) {
            return s.bits == surface.bits && s.owner == surface.owner && s.handle == surface.handle;
        };
        if (same(target))
            return true;
        // Two pictures that take turns (a flip chain) need no wait: commands
        // that draw into one stay in front of those that show it.
        Submit();
        if (!same(spare.surface))
        {
            if (!Wait())
                return false;
            // Eviction must not discard bytes that a later Lock may read.
            SwapColor();
            DownloadColor();
            SwapColor();
            DropSpare();
        }
        SwapColor();
        return color.image || MakeColor(width, height);
    }
    void DropTarget()
    {
        DownloadColor();
        SwapColor();
        DownloadColor();
        SwapColor();
        Wait();
        DropSpare();
        if (framebuffer)
            vkDestroyFramebuffer(device, framebuffer, nullptr);
        framebuffer = VK_NULL_HANDLE;
        Drop(color);
        Drop(depth_image);
        Drop(pixels);
        Drop(depth_pixels);
        width = height = 0;
        color_initialized = false;
    }
    bool MakeColor(int w, int h)
    {
        if (!MakeImage(color, w, h, VK_FORMAT_R8G8B8A8_UNORM,
                       VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                           VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                       VK_IMAGE_ASPECT_COLOR_BIT))
            return false;
        VkImageView attachments[] = {color.view, depth_image.view};
        VkFramebufferCreateInfo fb{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
        fb.renderPass = pass;
        fb.attachmentCount = 2;
        fb.pAttachments = attachments;
        fb.width = w;
        fb.height = h;
        fb.layers = 1;
        if (!Good(vkCreateFramebuffer(device, &fb, nullptr, &framebuffer), "framebuffer") ||
            !MakeBuffer(pixels, VkDeviceSize(w) * h * 4,
                        VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT))
            return false;
        color_initialized = false;
        return true;
    }
    bool MakeTarget(int w, int h)
    {
        DropTarget();
        if (!MakeImage(depth_image, w, h, depth_format,
                       VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                           VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                       VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT) ||
            !MakeColor(w, h) ||
            !MakeBuffer(depth_pixels, VkDeviceSize(w) * h * 8,
                        VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT))
            return false;
        width = w;
        height = h;
        return true;
    }
    void RenderPass()
    {
        VkRenderPassBeginInfo render{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
        render.renderPass = pass;
        render.framebuffer = framebuffer;
        render.renderArea.extent = {unsigned(width), unsigned(height)};
        vkCmdBeginRenderPass(command, &render, VK_SUBPASS_CONTENTS_INLINE);
    }
    bool StartCommand()
    {
        // The GPU still has the last batch: the oldest one is the next to use.
        if (pending)
        {
            std::swap(static_cast<Batch &>(*this), earlier[oldest]);
            oldest = (oldest + 1) % std::size(earlier);
        }
        if (!Done(*this) || !Good(vkResetCommandBuffer(command, 0), "command reset") ||
            !Good(vkResetFences(device, 1, &fence), "fence reset") ||
            !Good(vkResetDescriptorPool(device, descriptor_pool, 0), "descriptor reset"))
            return false;
        descriptor_sets.clear();
        transform_sets.clear();
        transform_at = {};
        for (auto &image : retired)
            Drop(image);
        retired.clear();
        Reset(draws);
        Reset(uploads);
        VkCommandBufferBeginInfo info{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        return Good(vkBeginCommandBuffer(command, &info), "command begin");
    }
    static VkCompareOp Compare(unsigned op)
    {
        return op >= 1 && op <= 8 ? VkCompareOp(op - 1) : VK_COMPARE_OP_ALWAYS;
    }
    static VkStencilOp Stencil(unsigned op)
    {
        static const VkStencilOp ops[] = {VK_STENCIL_OP_KEEP,
                                          VK_STENCIL_OP_KEEP,
                                          VK_STENCIL_OP_ZERO,
                                          VK_STENCIL_OP_REPLACE,
                                          VK_STENCIL_OP_INCREMENT_AND_CLAMP,
                                          VK_STENCIL_OP_DECREMENT_AND_CLAMP,
                                          VK_STENCIL_OP_INVERT,
                                          VK_STENCIL_OP_INCREMENT_AND_WRAP,
                                          VK_STENCIL_OP_DECREMENT_AND_WRAP};
        return op < 9 ? ops[op] : VK_STENCIL_OP_KEEP;
    }
    static VkBlendFactor Blend(unsigned op, bool alpha = false)
    {
        static const VkBlendFactor ops[] = {VK_BLEND_FACTOR_ONE,
                                            VK_BLEND_FACTOR_ZERO,
                                            VK_BLEND_FACTOR_ONE,
                                            VK_BLEND_FACTOR_SRC_COLOR,
                                            VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR,
                                            VK_BLEND_FACTOR_SRC_ALPHA,
                                            VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
                                            VK_BLEND_FACTOR_DST_ALPHA,
                                            VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA,
                                            VK_BLEND_FACTOR_DST_COLOR,
                                            VK_BLEND_FACTOR_ONE_MINUS_DST_COLOR,
                                            VK_BLEND_FACTOR_SRC_ALPHA_SATURATE,
                                            VK_BLEND_FACTOR_SRC_ALPHA,
                                            VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA};
        VkBlendFactor r = op < 14 ? ops[op] : VK_BLEND_FACTOR_ONE;
        if (alpha)
        {
            if (r == VK_BLEND_FACTOR_SRC_COLOR)
                r = VK_BLEND_FACTOR_SRC_ALPHA;
            if (r == VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR)
                r = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
            if (r == VK_BLEND_FACTOR_DST_COLOR)
                r = VK_BLEND_FACTOR_DST_ALPHA;
            if (r == VK_BLEND_FACTOR_ONE_MINUS_DST_COLOR)
                r = VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA;
        }
        return r;
    }
    VkShaderModule ShaderModule(const Gpu::Shader &shader, bool pixel, bool wbuffer, bool flat, unsigned &id)
    {
        id = 0;
        if (!shader.tokens || shader.count < 2 || shader.count > 65536)
            return VK_NULL_HANDLE;
        std::vector<unsigned> key(shader.tokens, shader.tokens + shader.count);
        key.push_back(pixel);
        key.push_back(wbuffer);
        key.push_back(flat);
        auto found = programs.find(key);
        if (found != programs.end())
        {
            id = found->second.second;
            return found->second.first;
        }
        std::string source, error;
        std::vector<unsigned> words;
        VkShaderModule module = VK_NULL_HANDLE;
        if (Program::Translate(shader.tokens, shader.count, pixel, wbuffer, source, error, flat) &&
            Program::Compile(source, pixel, words, error))
        {
            VkShaderModuleCreateInfo info{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
            info.codeSize = words.size() * 4;
            info.pCode = words.data();
            Good(vkCreateShaderModule(device, &info, nullptr, &module), "D3D shader module");
        }
        else
            fprintf(stderr, "Vulkan D3D shader: %s\n", error.c_str());
        id = unsigned(programs.size()) + 1;
        programs.emplace(std::move(key), std::make_pair(module, id));
        return module;
    }
    // The constants of linux_glide.frag, in its order.
    static std::array<unsigned, 28> GlideModes(const GlideUniforms &u)
    {
        const auto *c = u.color, *a = u.alpha, *r0 = u.tmu_rgb[0], *r1 = u.tmu_rgb[1], *a0 = u.tmu_alpha[0], *a1 = u.tmu_alpha[1];
        return {c[0], c[1], c[2], c[3], a[0], a[1], a[2], a[3],
                r0[0], r0[1], r0[2], r0[3], a0[0], a0[1], a0[3],
                r1[0], r1[1], r1[2], r1[3], a1[0], a1[1], a1[3],
                u.flags[0], u.flags[1], u.flags[2], u.tests[0], u.tests[2], u.tests[3]};
    }
    // packed: the vertices are those of the guest as they are, `transformed`
    // by the GPU or already.
    VkPipeline Pipeline(VkPrimitiveTopology topology, const Gpu::State &state, const GlideUniforms *glide = nullptr,
                        const Gpu::Draw *packed = nullptr, bool transformed = true)
    {
        std::array<unsigned, 30 + FixedConstants> key = {unsigned(topology), unsigned(has_depth)};
        key[24] = glide != nullptr;
        const bool flat = state.render[9] == 1;
        key[27] = flat;
        key[28 + FixedConstants] = packed ? packed->fvf : 0;
        key[29 + FixedConstants] = packed ? packed->stride : 0;
        VkShaderModule vs = glide ? glide_vertex : packed ? transformed ? clip_vertex : tnl_vertex : flat ? flat_vertex : vertex;
        VkShaderModule ps = glide                  ? glide_fragment
                            : state.render[7] == 2 ? (flat ? flat_w_fragment : w_fragment)
                                                   : (flat ? flat_fragment : fragment);
        if (!glide && state.vertex_shader.tokens)
            vs = ShaderModule(state.vertex_shader, false, false, flat, key[25]);
        if (!glide && state.pixel_shader.tokens)
            ps = ShaderModule(state.pixel_shader, true, state.render[7] == 2, flat, key[26]);
        if (!vs || !ps)
            return VK_NULL_HANDLE;
        constexpr unsigned states[] = {7,  8,  14, 19, 20, 22,  23,  27,  47,  52,  53,
                                       54, 55, 56, 58, 59, 168, 171, 206, 207, 208, 209};
        for (unsigned i = 0; i < 22; ++i)
            key[i + 2] = state.render[states[i]];
        auto *fixed = key.data() + 28;
        const bool specialize = !glide && !state.pixel_shader.tokens;
        if (specialize)
        {
            for (unsigned i = 0; i < 8 && state.stage[i][1] > 1; ++i)
            {
                ++fixed[0];
                const auto *s = state.stage[i];
                const Gpu::StageOperation color(state, i, false, textured[i]), alpha(state, i, true, textured[i]);
                fixed[1 + i * 4] = color.op; fixed[2 + i * 4] = alpha.op;
                fixed[3 + i * 4] = textured[i] ? (bound[i].slices > 0 ? 3 : bound[i].faces ? 2 : 1) : 0;
                if (textured[i] && bound[i].color_key && state.render[41]) fixed[3 + i * 4] |= 256;
                fixed[4 + i * 4] = (s[24] & 256) ? s[24] & 255 : 0;
                fixed[33 + i * 4] = color.arg1; fixed[34 + i * 4] = color.arg2;
                fixed[35 + i * 4] = alpha.arg1; fixed[36 + i * 4] = alpha.arg2;
            }
            fixed[65] = state.render[15]; fixed[66] = state.render[25];
            fixed[67] = state.render[29]; fixed[68] = state.render[28]; fixed[69] = state.render[35];
        }
        else if (glide)
        {
            const auto modes = GlideModes(*glide);
            std::copy(modes.begin(), modes.end(), fixed);
        }
        auto found = pipelines.find(key);
        if (found != pipelines.end())
            return found->second;
        VkPipelineShaderStageCreateInfo stages[2] = {};
        for (auto &s : stages)
        {
            s.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
            s.pName = "main";
        }
        stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
        stages[0].module = vs;
        stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
        stages[1].module = ps;
        VkSpecializationMapEntry constants[FixedConstants];
        for (unsigned i = 0; i < FixedConstants; ++i) constants[i] = {i, i * 4, 4};
        const unsigned constant_count = glide ? unsigned(std::tuple_size<decltype(GlideModes(*glide))>::value) : FixedConstants;
        VkSpecializationInfo specialization{constant_count, constants, constant_count * 4, fixed};
        if (specialize || glide) stages[1].pSpecializationInfo = &specialization;
        VkVertexInputBindingDescription binding{0, sizeof(Vertex), VK_VERTEX_INPUT_RATE_VERTEX};
        VkVertexInputAttributeDescription attrs[16] = {
            {0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, unsigned(offsetof(Vertex, position))},
            {1, 0, VK_FORMAT_R32G32B32A32_SFLOAT, unsigned(offsetof(Vertex, color))},
            {2, 0, VK_FORMAT_R32G32B32A32_SFLOAT, unsigned(offsetof(Vertex, specular))}};
        for (unsigned i = 0; i < 8; ++i)
            attrs[3 + i] = {3 + i, 0, VK_FORMAT_R32G32B32A32_SFLOAT,
                            unsigned(offsetof(Vertex, tex) + i * 16)};
        attrs[11] = {11, 0, VK_FORMAT_R32G32_SFLOAT, unsigned(offsetof(Vertex, depth))};
        attrs[12] = {12, 0, VK_FORMAT_R32G32B32A32_SFLOAT, unsigned(offsetof(Vertex, clip))};
        attrs[13] = {13, 0, VK_FORMAT_R32G32_SFLOAT, unsigned(offsetof(Vertex, clip) + 16)};
        const bool programmable_vertex = !glide && state.vertex_shader.tokens;
        if (programmable_vertex)
        {
            binding.stride = 256;
            for (unsigned i = 0; i < 16; ++i)
                attrs[i] = {i, 0, VK_FORMAT_R32G32B32A32_SFLOAT, i * 16};
        }
        if (packed && !transformed)
        {
            const auto f = Gpu::VertexLayout::Of(packed->fvf);
            binding.stride = packed->stride;
            // What the vertices do not carry the shader does not use.
            auto at = [](int offset) { return unsigned(std::max(offset, 0)); };
            attrs[0] = {0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0};
            attrs[1] = {1, 0, VK_FORMAT_R32G32B32_SFLOAT, at(f.normal)};
            attrs[2] = {2, 0, VK_FORMAT_R8G8B8A8_UNORM, at(f.diffuse)};
            attrs[3] = {3, 0, VK_FORMAT_R8G8B8A8_UNORM, at(f.specular)};
            static constexpr VkFormat sizes[] = {VK_FORMAT_R32_SFLOAT, VK_FORMAT_R32G32_SFLOAT,
                                                 VK_FORMAT_R32G32B32_SFLOAT, VK_FORMAT_R32G32B32A32_SFLOAT};
            for (unsigned i = 0; i < Transform::Stages; ++i)
                attrs[4 + i] = {4 + i, 0, f.texture[i] < 0 ? sizes[0] : sizes[std::clamp(f.texture_size[i], 1u, 4u) - 1],
                                at(f.texture[i])};
        }
        else if (packed)
        {
            binding.stride = 56;
            attrs[0] = {0,0,VK_FORMAT_R32G32B32A32_SFLOAT,0};
            attrs[1] = {1,0,VK_FORMAT_R8G8B8A8_UNORM,16};
            attrs[2] = {2,0,VK_FORMAT_R8G8B8A8_UNORM,20};
            attrs[3] = {3,0,VK_FORMAT_R32G32B32A32_SFLOAT,24};
            attrs[4] = {4,0,VK_FORMAT_R32G32B32A32_SFLOAT,40};
        }
        VkPipelineVertexInputStateCreateInfo input{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        input.vertexBindingDescriptionCount = 1;
        input.pVertexBindingDescriptions = &binding;
        input.vertexAttributeDescriptionCount = packed ? transformed ? 5 : 8 : programmable_vertex ? 16 : 14;
        input.pVertexAttributeDescriptions = attrs;
        VkPipelineInputAssemblyStateCreateInfo assembly{
            VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
        assembly.topology = topology;
        VkPipelineViewportStateCreateInfo viewport{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
        viewport.viewportCount = viewport.scissorCount = 1;
        VkPipelineRasterizationStateCreateInfo raster{
            VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
        raster.lineWidth = 1;
        raster.polygonMode = features.fillModeNonSolid && state.render[8] == 1   ? VK_POLYGON_MODE_POINT
                             : features.fillModeNonSolid && state.render[8] == 2 ? VK_POLYGON_MODE_LINE
                                                                                 : VK_POLYGON_MODE_FILL;
        raster.frontFace = VK_FRONT_FACE_CLOCKWISE;
        raster.cullMode = state.render[22] == 2   ? VK_CULL_MODE_FRONT_BIT
                          : state.render[22] == 3 ? VK_CULL_MODE_BACK_BIT
                                                  : VK_CULL_MODE_NONE;
        raster.depthBiasEnable = state.render[47] != 0;
        VkPipelineMultisampleStateCreateInfo samples{
            VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
        samples.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
        VkPipelineColorBlendAttachmentState attachment = {};
        attachment.colorWriteMask = state.render[168] & 15;
        attachment.blendEnable = state.render[27] != 0;
        attachment.srcColorBlendFactor = Blend(state.render[19]);
        attachment.dstColorBlendFactor = state.render[19] == 12   ? VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA
                                         : state.render[19] == 13 ? VK_BLEND_FACTOR_SRC_ALPHA
                                                                  : Blend(state.render[20]);
        attachment.srcAlphaBlendFactor =
            Blend(state.render[206] ? state.render[207] : state.render[19], true);
        attachment.dstAlphaBlendFactor =
            Blend(state.render[206] ? state.render[208] : state.render[20], true);
        if (state.render[19] == 12)
            attachment.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        if (state.render[19] == 13)
            attachment.dstAlphaBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
        auto blendop = [](unsigned v) { return v >= 1 && v <= 5 ? VkBlendOp(v - 1) : VK_BLEND_OP_ADD; };
        attachment.colorBlendOp = blendop(state.render[171]);
        attachment.alphaBlendOp = blendop(state.render[206] ? state.render[209] : state.render[171]);
        VkPipelineColorBlendStateCreateInfo blend{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
        blend.attachmentCount = 1;
        blend.pAttachments = &attachment;
        VkPipelineDepthStencilStateCreateInfo z{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
        z.depthTestEnable = has_depth && state.render[7];
        z.depthWriteEnable = has_depth && state.render[14];
        z.depthCompareOp = Compare(state.render[23]);
        z.stencilTestEnable = has_depth && depth.stencil_bits && state.render[52];
        z.front = {Stencil(state.render[53]),
                   Stencil(state.render[55]),
                   Stencil(state.render[54]),
                   Compare(state.render[56]),
                   state.render[58],
                   state.render[59],
                   0};
        z.back = z.front;
        VkDynamicState dyns[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR,
                                 VK_DYNAMIC_STATE_DEPTH_BIAS, VK_DYNAMIC_STATE_STENCIL_REFERENCE};
        VkPipelineDynamicStateCreateInfo dyn{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
        dyn.dynamicStateCount = 4;
        dyn.pDynamicStates = dyns;
        VkGraphicsPipelineCreateInfo info{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
        info.stageCount = 2;
        info.pStages = stages;
        info.pVertexInputState = &input;
        info.pInputAssemblyState = &assembly;
        info.pViewportState = &viewport;
        info.pRasterizationState = &raster;
        info.pMultisampleState = &samples;
        info.pColorBlendState = &blend;
        info.pDepthStencilState = &z;
        info.pDynamicState = &dyn;
        info.layout = layout;
        info.renderPass = pass;
        VkPipeline result = VK_NULL_HANDLE;
        if (!Good(vkCreateGraphicsPipelines(device, pipeline_cache, 1, &info, nullptr, &result), "pipeline"))
            return VK_NULL_HANDLE;
        pipelines.emplace(key, result);
        ++pipeline_count;
        return result;
    }
    VkSampler Sampler(const Gpu::State &state, unsigned stage)
    {
        const auto *s = state.stage[stage];
        std::array<unsigned, 9> key = {s[13] ? s[13] : s[12],
                                       s[14] ? s[14] : s[12],
                                       s[16],
                                       s[17],
                                       s[18],
                                       Gpu::Anisotropy(s[16], s[17], s[18], s[21]),
                                       s[25] ? s[25] : s[12],
                                       s[19],
                                       s[20]};
        auto found = samplers.find(key);
        if (found != samplers.end())
            return found->second;
        auto address = [](unsigned a)
        {
            return a == 2   ? VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT
                   : a == 3 ? VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE
                   : a == 4 ? VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER
                            : VK_SAMPLER_ADDRESS_MODE_REPEAT;
        };
        VkSamplerCreateInfo info{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        info.magFilter = key[2] >= 2 ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;
        info.minFilter = key[3] >= 2 ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;
        info.mipmapMode = key[4] == 3 ? VK_SAMPLER_MIPMAP_MODE_LINEAR : VK_SAMPLER_MIPMAP_MODE_NEAREST;
        info.maxLod = key[4] >= 2 ? 12.0f : 0.0f;
        info.addressModeU = address(key[0]);
        info.addressModeV = address(key[1]);
        info.addressModeW = address(key[6]);
        info.mipLodBias = std::clamp(Fixed::Float(key[7]), -properties.limits.maxSamplerLodBias,
                                     properties.limits.maxSamplerLodBias);
        info.minLod = std::min(float(key[8]), info.maxLod);
        info.anisotropyEnable = features.samplerAnisotropy && key[5] > 1;
        info.maxAnisotropy = std::clamp(float(key[5]), 1.0f, properties.limits.maxSamplerAnisotropy);
        VkSampler result = VK_NULL_HANDLE;
        if (!Good(vkCreateSampler(device, &info, nullptr, &result), "sampler"))
            return VK_NULL_HANDLE;
        samplers.emplace(key, result);
        return result;
    }
    CachedTexture *TextureImage(const Gpu::Surface &given)
    {
        RenderProfile::Scope profile(RenderProfile::GpuTextures);
        const bool volume = given.slices > 0;
        if (given.width <= 0 || given.height <= 0 || given.width > 4096 || given.height > 4096 ||
            given.slices < 0 ||
            (volume && (given.faces || unsigned(std::max({given.width, given.height, given.slices})) >
                                           properties.limits.maxImageDimension3D)))
            return nullptr;
        const unsigned layers = given.faces ? 6 : 1, levels = given.level_count + 1;
        unsigned maximum_levels = 1;
        for (unsigned size = unsigned(std::max({given.width, given.height, given.slices})); size > 1;
             size >>= 1)
            ++maximum_levels;
        if (levels > maximum_levels || given.level_count > Gpu::Surface::MaxLevels)
            return nullptr;
        const TextureKey key{given.owner, given.handle, given.bits};
        auto found = texture_lookup.find(key);
        CachedTexture *entry = found == texture_lookup.end() ? nullptr : found->second;
        if (!entry)
        {
            textures.push_back(std::make_unique<CachedTexture>());
            entry = textures.back().get();
            texture_lookup.emplace(key, entry);
        }
        bool fresh = !entry->image.image || entry->surface.width != given.width ||
                     entry->surface.height != given.height || entry->surface.slices != given.slices ||
                     entry->surface.level_count != given.level_count ||
                     bool(entry->surface.faces) != bool(given.faces);
        if (!fresh && entry->current && entry->surface.generation == given.generation &&
            entry->surface.color_key == given.color_key && entry->surface.key_low == given.key_low &&
            entry->surface.key_high == given.key_high)
        {
            entry->sampled = submitted + 1;
            return entry;
        }
        // The upload goes in front of every draw of this command: draws that
        // sample the old texels keep the old image.
        fresh |= entry->sampled == submitted + 1;
        std::vector<std::vector<unsigned char>> decoded(layers * levels);
        for (unsigned layer = 0; layer < layers; ++layer)
            for (unsigned level = 0; level < levels; ++level)
            {
                Gpu::Surface source = given.faces ? given.faces[layer] : given;
                if (source.level_count + 1 < levels)
                    return nullptr;
                if (level)
                {
                    const auto &l = source.levels[level - 1];
                    source.bits = l.bits;
                    source.width = l.width;
                    source.height = l.height;
                    source.pitch = l.pitch;
                    source.slices = l.slices;
                }
                if (source.width != std::max(given.width >> level, 1) ||
                    source.height != std::max(given.height >> level, 1) ||
                    (volume && source.slices != std::max(given.slices >> level, 1)) ||
                    !Texture::DecodeVolume(source, decoded[layer * levels + level]))
                    return nullptr;
            }
        if (fresh)
        {
            if (entry->image.image)
            {
                retired.push_back(entry->image);
                entry->image = {};
            }
            if (!MakeImage(entry->image, given.width, given.height, VK_FORMAT_R8G8B8A8_UNORM,
                           VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                           VK_IMAGE_ASPECT_COLOR_BIT, layers, levels, true,
                           volume ? unsigned(given.slices) : 0))
                return nullptr;
        }
        if (!upload_open)
        {
            VkCommandBufferBeginInfo info{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
            info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
            if (!Good(vkResetCommandBuffer(uploading, 0), "upload reset") ||
                !Good(vkBeginCommandBuffer(uploading, &info), "upload begin"))
                return nullptr;
            upload_open = true;
        }
        std::swap(command, uploading);
        Barrier(entry->image, fresh ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_ASPECT_COLOR_BIT, layers, levels);
        for (unsigned layer = 0; layer < layers; ++layer)
            for (unsigned level = 0; level < levels; ++level)
            {
                Gpu::Surface source = given.faces ? given.faces[layer] : given;
                if (level)
                {
                    const auto &l = source.levels[level - 1];
                    source.bits = l.bits;
                    source.width = l.width;
                    source.height = l.height;
                    source.pitch = l.pitch;
                }
                const auto &converted = decoded[layer * levels + level];
                const Slice buffer = Acquire(uploads, converted.size());
                if (!buffer)
                {
                    std::swap(command, uploading);
                    return nullptr;
                }
                memcpy(buffer.mapped, converted.data(), converted.size());
                VkBufferImageCopy copy = {};
                copy.bufferOffset = buffer.offset;
                copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, level, layer, 1};
                copy.imageExtent = {unsigned(source.width), unsigned(source.height),
                                    volume ? unsigned(std::max(given.slices >> level, 1)) : 1};
                vkCmdCopyBufferToImage(command, buffer.buffer, entry->image.image,
                                       VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
            }
        Barrier(entry->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                VK_IMAGE_ASPECT_COLOR_BIT, layers, levels);
        std::swap(command, uploading);
        entry->surface = given;
        entry->current = true;
        entry->sampled = submitted + 1;
        ++texture_uploads;
        return entry;
    }
    VkDescriptorSet BindTextures(const Gpu::State &state, const GlideUniforms *glide = nullptr)
    {
        RenderProfile::Scope profile(RenderProfile::GpuBindings);
        static unsigned white = 0xffffffff;
        Gpu::Surface blank;
        blank.bits = reinterpret_cast<unsigned char *>(&white);
        blank.width = blank.height = 1;
        blank.pitch = 4;
        blank.bit_count = 32;
        blank.r_mask = 0xff0000;
        blank.g_mask = 0xff00;
        blank.b_mask = 0xff;
        blank.a_mask = 0xff000000;
        static unsigned volume_white = 0xffffffff;
        Gpu::Surface volume_blank = blank;
        volume_blank.bits = reinterpret_cast<unsigned char *>(&volume_white);
        volume_blank.slices = 1;
        VkDescriptorImageInfo images[8] = {}, volumes[8] = {};
        Uniforms u;
        unsigned stages = 8;
        if (!glide && !state.pixel_shader.tokens)
        {
            stages = 0;
            while (stages < 8 && state.stage[stages][1] > 1) ++stages;
        }
        auto *white_texture = TextureImage(blank);
        auto *white_volume = TextureImage(volume_blank);
        const auto white_sampler = Sampler(state, 0);
        if (!white_texture || !white_volume || !white_sampler) return VK_NULL_HANDLE;
        for (unsigned i = 0; i < 8; ++i)
        {
            if (i >= stages)
            {
                images[i] = {white_sampler, white_texture->image.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
                volumes[i] = {white_sampler, white_volume->image.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
                continue;
            }
            const auto *s = state.stage[i];
            Gpu::Surface source = textured[i] ? bound[i] : blank;
            source.color_key = source.color_key && state.render[41];
            const bool volume = source.slices > 0;
            CachedTexture *texture = volume || !textured[i] ? white_texture : TextureImage(source);
            if (!texture)
                return VK_NULL_HANDLE;
            images[i] = {Sampler(state, i), texture->image.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            if (!images[i].sampler)
                return VK_NULL_HANDLE;
            CachedTexture *volume_texture = volume ? TextureImage(source) : white_volume;
            if (!volume_texture)
                return VK_NULL_HANDLE;
            volumes[i] = {images[i].sampler, volume_texture->image.view,
                          VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            const Gpu::StageOperation color(state, i, false, textured[i]), alpha(state, i, true, textured[i]);
            u.stages[i][0] = color.op;
            u.stages[i][1] = alpha.op;
            u.stages[i][2] = textured[i] ? (volume ? 3 : bound[i].faces ? 2 : 1) : 0;
            // A bump map: du and dv are signed (512); Q8W8V8U8: all four
            // channels are (1024).
            if (textured[i] && bound[i].bump)
                u.stages[i][2] |= bound[i].SignedBytes() ? 1024 | 512 : 512;
            if (textured[i] && bound[i].color_key && state.render[41])
                u.stages[i][2] |= 256;
            u.stages[i][3] = (s[24] & 256) ? s[24] & 255 : 0;
            u.args[i][0] = color.arg1;
            u.args[i][1] = color.arg2;
            u.args[i][2] = alpha.arg1;
            u.args[i][3] = alpha.arg2;
            for (unsigned j = 0; j < 4; ++j)
                u.bumps[i][j] = Fixed::Float(s[7 + j]);
            u.luminance[i][0] = Fixed::Float(s[22]);
            u.luminance[i][1] = Fixed::Float(s[23]);
        }
        u.factor = Fixed::Color(state.render[60]);
        u.fog_color = Fixed::Color(state.render[34]);
        u.fog = {{Fixed::Float(state.render[36]), Fixed::Float(state.render[37]),
                  Fixed::Float(state.render[38]), float(state.render[35])}};
        u.tests[0] = state.render[25];
        u.tests[1] = state.render[24] & 255;
        u.tests[2] = state.render[15];
        u.tests[3] = state.render[29];
        u.flags[0] = state.render[28];
        u.w_range = {{state.w_near, state.w_far > state.w_near ? state.w_far : state.w_near + 1, 0, 0}};
        const size_t uniform_size = glide ? sizeof *glide : sizeof u;
        auto &key = descriptor_key;
        key.clear();
        auto append = [&](const void *data, size_t size)
        { key.append(static_cast<const char *>(data), size); };
        const unsigned kind[] = {unsigned(glide != nullptr), unsigned(state.vertex_shader.tokens != nullptr),
                                 unsigned(state.pixel_shader.tokens != nullptr)};
        append(kind, sizeof kind);
        for (unsigned i = 0; i < 8; ++i)
        {
            append(&images[i].sampler, sizeof images[i].sampler);
            append(&images[i].imageView, sizeof images[i].imageView);
            append(&volumes[i].imageView, sizeof volumes[i].imageView);
        }
        append(glide ? static_cast<const void *>(glide) : &u, uniform_size);
        if (!glide && state.vertex_shader.tokens)
        {
            append(state.vs_constants, sizeof state.vs_constants);
            append(state.vs_integers, sizeof state.vs_integers);
            append(state.vs_booleans, sizeof state.vs_booleans);
            append(&state.viewport_width, sizeof state.viewport_width);
            append(&state.viewport_height, sizeof state.viewport_height);
        }
        if (!glide && state.pixel_shader.tokens)
        {
            append(state.ps_constants, sizeof state.ps_constants);
            append(state.ps_integers, sizeof state.ps_integers);
            append(state.ps_booleans, sizeof state.ps_booleans);
        }
        auto cached = descriptor_sets.find(key);
        if (cached != descriptor_sets.end())
            return cached->second;
        const Slice buffer = Acquire(uploads, uniform_size);
        if (!buffer)
            return VK_NULL_HANDLE;
        memcpy(buffer.mapped, glide ? static_cast<const void *>(glide) : &u, uniform_size);
        VkDescriptorSetAllocateInfo allocation{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        allocation.descriptorPool = descriptor_pool;
        allocation.descriptorSetCount = 1;
        allocation.pSetLayouts = &descriptors;
        VkDescriptorSet set;
        if (!Good(vkAllocateDescriptorSets(device, &allocation, &set), "descriptor set"))
            return VK_NULL_HANDLE;
        VkDescriptorBufferInfo uniform{buffer.buffer, buffer.offset, uniform_size};
        VkWriteDescriptorSet writes[3] = {};
        for (auto &w : writes)
        {
            w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            w.dstSet = set;
        }
        writes[0].dstBinding = 0;
        writes[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        writes[0].descriptorCount = 8;
        writes[0].pImageInfo = images;
        writes[1].dstBinding = 1;
        writes[1].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        writes[1].descriptorCount = 1;
        writes[1].pBufferInfo = &uniform;
        writes[2].dstBinding = 4;
        writes[2].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        writes[2].descriptorCount = 8;
        writes[2].pImageInfo = volumes;
        vkUpdateDescriptorSets(device, 3, writes, 0, nullptr);
        if (!glide && (state.vertex_shader.tokens || state.pixel_shader.tokens))
        {
            for (unsigned stage = 0; stage < 2; ++stage)
            {
                if (stage ? !state.pixel_shader.tokens : !state.vertex_shader.tokens)
                    continue;
                const unsigned constants = stage ? Gpu::State::PixelConstants : Gpu::State::VertexConstants;
                const size_t size = constants * 16 + 256 + 64 + (stage ? 0 : 32);
                const Slice storage = Acquire(uploads, size);
                if (!storage)
                    return VK_NULL_HANDLE;
                auto *data = static_cast<unsigned char *>(storage.mapped);
                memcpy(data, stage ? state.ps_constants : state.vs_constants, constants * 16);
                memcpy(data + constants * 16, stage ? state.ps_integers : state.vs_integers, 256);
                memcpy(data + constants * 16 + 256, stage ? state.ps_booleans : state.vs_booleans, 64);
                if (!stage)
                {
                    const float viewport[] = {float(state.viewport_width ? state.viewport_width : width),
                                              float(state.viewport_height ? state.viewport_height : height),
                                              features.largePoints ? properties.limits.pointSizeRange[0] : 1,
                                              features.largePoints ? properties.limits.pointSizeRange[1] : 1};
                    memcpy(data + size - 32, viewport, 16);
                    unsigned flags[] = {unsigned(state.render[28] && !state.render[35]), 0, 0, 0};
                    memcpy(data + size - 16, flags, 16);
                }
                VkDescriptorBufferInfo info{storage.buffer, storage.offset, size};
                VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
                write.dstSet = set;
                write.dstBinding = stage ? 3 : 2;
                write.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
                write.descriptorCount = 1;
                write.pBufferInfo = &info;
                vkUpdateDescriptorSets(device, 1, &write, 0, nullptr);
            }
        }
        descriptor_sets.emplace(key, set);
        ++descriptor_count;
        return set;
    }

  public:
    ~Vulkan() override
    {
        if (device)
        {
            Wait();
            desktop.reset();
            buffers.reset();
            DropTarget();
            for (auto &t : textures)
                Drop(t->image);
            for (Batch *batch : {static_cast<Batch *>(this), &earlier[0], &earlier[1]})
            {
                for (auto &image : batch->retired)
                    Drop(image);
                for (auto *arena : {&batch->draws, &batch->uploads})
                    for (auto &b : arena->blocks)
                        Drop(b);
                if (batch->descriptor_pool)
                    vkDestroyDescriptorPool(device, batch->descriptor_pool, nullptr);
                if (batch->fence)
                    vkDestroyFence(device, batch->fence, nullptr);
            }
            for (auto &p : pipelines)
                vkDestroyPipeline(device, p.second, nullptr);
            for (auto &s : samplers)
                vkDestroySampler(device, s.second, nullptr);
            if (framebuffer)
                vkDestroyFramebuffer(device, framebuffer, nullptr);
            if (pass)
                vkDestroyRenderPass(device, pass, nullptr);
            if (layout)
                vkDestroyPipelineLayout(device, layout, nullptr);
            if (descriptors)
                vkDestroyDescriptorSetLayout(device, descriptors, nullptr);
            if (transforms)
                vkDestroyDescriptorSetLayout(device, transforms, nullptr);
            if (clip_vertex) vkDestroyShaderModule(device, clip_vertex, nullptr);
            if (tnl_vertex) vkDestroyShaderModule(device, tnl_vertex, nullptr);
            if (vertex)
                vkDestroyShaderModule(device, vertex, nullptr);
            if (fragment)
                vkDestroyShaderModule(device, fragment, nullptr);
            if (glide_vertex)
                vkDestroyShaderModule(device, glide_vertex, nullptr);
            if (glide_fragment)
                vkDestroyShaderModule(device, glide_fragment, nullptr);
            if (w_fragment)
                vkDestroyShaderModule(device, w_fragment, nullptr);
            if (flat_vertex)
                vkDestroyShaderModule(device, flat_vertex, nullptr);
            if (flat_fragment)
                vkDestroyShaderModule(device, flat_fragment, nullptr);
            if (flat_w_fragment)
                vkDestroyShaderModule(device, flat_w_fragment, nullptr);
            for (auto &p : programs)
                if (p.second.first)
                    vkDestroyShaderModule(device, p.second.first, nullptr);
            if (pipeline_cache)
                vkDestroyPipelineCache(device, pipeline_cache, nullptr);
            if (pool)
                vkDestroyCommandPool(device, pool, nullptr);
            vkDestroyDevice(device, nullptr);
        }
        if (instance)
            vkDestroyInstance(instance, nullptr);
        if (getenv("NEO98_GPU_STATS"))
            fprintf(stderr,
                    "VULKAN STATS batches=%llu draws=%llu pipelines=%llu texture_uploads=%llu readbacks=%llu "
                    "descriptors=%llu buffers_kib=%llu\n",
                    submitted, draw_count, pipeline_count, texture_uploads, readbacks, descriptor_count,
                    (unsigned long long)(arena_peak >> 10));
    }
    bool Open()
    {
        VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
        app.pApplicationName = "NEO98";
        app.apiVersion = VK_API_VERSION_1_0;
        VkInstanceCreateInfo info{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
        info.pApplicationInfo = &app;
        unsigned extension_count = 0;
        vkEnumerateInstanceExtensionProperties(nullptr, &extension_count, nullptr);
        std::vector<VkExtensionProperties> available(extension_count);
        vkEnumerateInstanceExtensionProperties(nullptr, &extension_count, available.data());
        auto extension = [&](const char *name) { return std::any_of(available.begin(), available.end(),
            [&](auto &e) { return !strcmp(e.extensionName, name); }); };
        std::vector<const char *> extensions;
        if (extension(VK_KHR_SURFACE_EXTENSION_NAME) && extension(VK_KHR_XLIB_SURFACE_EXTENSION_NAME))
        {
            extensions = {VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_XLIB_SURFACE_EXTENSION_NAME};
            presentation_support = true;
        }
        buffer_support = std::all_of(std::begin(Presentation::Buffers::InstanceExtensions), std::end(Presentation::Buffers::InstanceExtensions), extension);
        if (buffer_support)
            extensions.insert(extensions.end(), std::begin(Presentation::Buffers::InstanceExtensions), std::end(Presentation::Buffers::InstanceExtensions));
        const char *validation = "VK_LAYER_KHRONOS_validation";
        VkValidationFeatureEnableEXT synchronization =
            VK_VALIDATION_FEATURE_ENABLE_SYNCHRONIZATION_VALIDATION_EXT;
        VkValidationFeaturesEXT checks{VK_STRUCTURE_TYPE_VALIDATION_FEATURES_EXT};
        const char *validation_extension = VK_EXT_VALIDATION_FEATURES_EXTENSION_NAME;
        if (getenv("NEO98_VULKAN_VALIDATION"))
        {
            info.enabledLayerCount = 1;
            info.ppEnabledLayerNames = &validation;
            if (!strcmp(getenv("NEO98_VULKAN_VALIDATION"), "sync"))
            {
                checks.enabledValidationFeatureCount = 1;
                checks.pEnabledValidationFeatures = &synchronization;
                info.pNext = &checks;
                extensions.push_back(validation_extension);
            }
        }
        info.enabledExtensionCount = unsigned(extensions.size());
        info.ppEnabledExtensionNames = extensions.data();
        // An empty list of drivers (VK_ICD_FILENAMES= in a shell profile)
        // makes the loader find none at all; it means the installed ones.
        for (const char *name : {"VK_ICD_FILENAMES", "VK_DRIVER_FILES"})
            if (const char *files = getenv(name); files && !*files)
                unsetenv(name);
        if (!Good(vkCreateInstance(&info, nullptr, &instance), "instance"))
            return false;
        unsigned count = 0;
        vkEnumeratePhysicalDevices(instance, &count, nullptr);
        std::vector<VkPhysicalDevice> devices(count);
        vkEnumeratePhysicalDevices(instance, &count, devices.data());
        // A renderer on the CPU (Mesa's llvmpipe) only where no GPU will do.
        std::stable_partition(devices.begin(), devices.end(), [](VkPhysicalDevice candidate) {
            VkPhysicalDeviceProperties p;
            vkGetPhysicalDeviceProperties(candidate, &p);
            return p.deviceType != VK_PHYSICAL_DEVICE_TYPE_CPU;
        });
        // NEO98_VULKAN_DEPTH=24 takes the 24-bit depth buffer everywhere.
        const char *depth_choice = getenv("NEO98_VULKAN_DEPTH");
        const bool only_24 = depth_choice && !strcmp(depth_choice, "24");
        for (auto candidate : devices)
        {
            VkPhysicalDeviceFeatures f;
            vkGetPhysicalDeviceFeatures(candidate, &f);
            if (!f.shaderClipDistance)
                continue;
            auto draws_depth = [&](VkFormat format) {
                VkFormatProperties p;
                vkGetPhysicalDeviceFormatProperties(candidate, format, &p);
                return (p.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT) != 0;
            };
            if (!only_24 && draws_depth(VK_FORMAT_D32_SFLOAT_S8_UINT))
                depth_format = VK_FORMAT_D32_SFLOAT_S8_UINT;
            else if (draws_depth(VK_FORMAT_D24_UNORM_S8_UINT))
                depth_format = VK_FORMAT_D24_UNORM_S8_UINT;
            else
                continue;
            unsigned queues = 0;
            vkGetPhysicalDeviceQueueFamilyProperties(candidate, &queues, nullptr);
            std::vector<VkQueueFamilyProperties> families(queues);
            vkGetPhysicalDeviceQueueFamilyProperties(candidate, &queues, families.data());
            for (unsigned i = 0; i < queues && !physical; ++i)
                if (families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT)
                {
                    physical = candidate;
                    family = i;
                    features.shaderClipDistance = VK_TRUE;
                    features.fillModeNonSolid = f.fillModeNonSolid;
                    features.largePoints = f.largePoints;
                    features.samplerAnisotropy = f.samplerAnisotropy;
                }
            if (physical)
                break;
        }
        if (!physical)
            return false;
        float priority = 1;
        VkDeviceQueueCreateInfo qi{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
        qi.queueFamilyIndex = family;
        qi.queueCount = 1;
        qi.pQueuePriorities = &priority;
        VkDeviceCreateInfo di{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
        di.queueCreateInfoCount = 1;
        di.pQueueCreateInfos = &qi;
        di.pEnabledFeatures = &features;
        vkEnumerateDeviceExtensionProperties(physical, nullptr, &extension_count, nullptr);
        available.resize(extension_count);
        vkEnumerateDeviceExtensionProperties(physical, nullptr, &extension_count, available.data());
        presentation_support &= extension(VK_KHR_SWAPCHAIN_EXTENSION_NAME);
        extensions.clear();
        if (presentation_support) extensions.push_back(VK_KHR_SWAPCHAIN_EXTENSION_NAME);
        buffer_support &= std::all_of(std::begin(Presentation::Buffers::DeviceExtensions), std::end(Presentation::Buffers::DeviceExtensions), extension);
        foreign_support = buffer_support && extension(VK_EXT_QUEUE_FAMILY_FOREIGN_EXTENSION_NAME);
        if (buffer_support)
            extensions.insert(extensions.end(), std::begin(Presentation::Buffers::DeviceExtensions), std::end(Presentation::Buffers::DeviceExtensions));
        if (foreign_support) extensions.push_back(VK_EXT_QUEUE_FAMILY_FOREIGN_EXTENSION_NAME);
        di.enabledExtensionCount = unsigned(extensions.size());
        di.ppEnabledExtensionNames = extensions.data();
        if (!Good(vkCreateDevice(physical, &di, nullptr, &device), "device"))
            return false;
        vkGetDeviceQueue(device, family, 0, &queue);
        vkGetPhysicalDeviceProperties(physical, &properties);
        snprintf(name, sizeof name, "Vulkan: %s", properties.deviceName);
        VkCommandPoolCreateInfo pi{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        pi.queueFamilyIndex = family;
        pi.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        if (!Good(vkCreateCommandPool(device, &pi, nullptr, &pool), "command pool"))
            return false;
        VkCommandBufferAllocateInfo ci{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        ci.commandPool = pool;
        ci.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        ci.commandBufferCount = 1;
        VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        VkDescriptorPoolSize sizes[] = {{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 16384},
                                        {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 3072},
                                        {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, TransformSets}};
        VkDescriptorPoolCreateInfo dpi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        dpi.maxSets = 1024 + TransformSets;
        dpi.poolSizeCount = 3;
        dpi.pPoolSizes = sizes;
        for (Batch *batch : {static_cast<Batch *>(this), &earlier[0], &earlier[1]})
            if (!Good(vkAllocateCommandBuffers(device, &ci, &batch->command), "command buffer") ||
                !Good(vkAllocateCommandBuffers(device, &ci, &batch->uploading), "upload command buffer") ||
                !Good(vkCreateFence(device, &fi, nullptr, &batch->fence), "fence") ||
                !Good(vkCreateDescriptorPool(device, &dpi, nullptr, &batch->descriptor_pool), "descriptor pool"))
                return false;
        VkPipelineCacheCreateInfo pci{VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO};
        if (!Good(vkCreatePipelineCache(device, &pci, nullptr, &pipeline_cache), "pipeline cache"))
            return false;
        VkShaderModuleCreateInfo si{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        si.codeSize = sizeof Vulkan_clip_vert;
        si.pCode = Vulkan_clip_vert;
        if (!Good(vkCreateShaderModule(device, &si, nullptr, &clip_vertex), "clip vertex shader")) return false;
        si.codeSize = sizeof Vulkan_tnl_vert;
        si.pCode = Vulkan_tnl_vert;
        if (!Good(vkCreateShaderModule(device, &si, nullptr, &tnl_vertex), "transform shader")) return false;
        si.codeSize = sizeof Vulkan_vert;
        si.pCode = Vulkan_vert;
        if (!Good(vkCreateShaderModule(device, &si, nullptr, &vertex), "vertex shader"))
            return false;
        si.codeSize = sizeof Vulkan_frag;
        si.pCode = Vulkan_frag;
        if (!Good(vkCreateShaderModule(device, &si, nullptr, &fragment), "fragment shader"))
            return false;
        si.codeSize = sizeof Vulkan_w_frag;
        si.pCode = Vulkan_w_frag;
        if (!Good(vkCreateShaderModule(device, &si, nullptr, &w_fragment), "W-buffer shader"))
            return false;
        si.codeSize = sizeof Vulkan_flat_vert;
        si.pCode = Vulkan_flat_vert;
        if (!Good(vkCreateShaderModule(device, &si, nullptr, &flat_vertex), "flat vertex shader"))
            return false;
        si.codeSize = sizeof Vulkan_flat_frag;
        si.pCode = Vulkan_flat_frag;
        if (!Good(vkCreateShaderModule(device, &si, nullptr, &flat_fragment), "flat fragment shader"))
            return false;
        si.codeSize = sizeof Vulkan_flat_w_frag;
        si.pCode = Vulkan_flat_w_frag;
        if (!Good(vkCreateShaderModule(device, &si, nullptr, &flat_w_fragment), "flat W-buffer shader"))
            return false;
        si.codeSize = sizeof Vulkan_glide_vert;
        si.pCode = Vulkan_glide_vert;
        if (!Good(vkCreateShaderModule(device, &si, nullptr, &glide_vertex), "Glide vertex shader"))
            return false;
        si.codeSize = sizeof Vulkan_glide_frag;
        si.pCode = Vulkan_glide_frag;
        if (!Good(vkCreateShaderModule(device, &si, nullptr, &glide_fragment), "Glide fragment shader"))
            return false;
        VkDescriptorSetLayoutBinding bindings[] = {
            {0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 8, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
            {1, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
            {2, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT, nullptr},
            {3, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
            {4, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 8, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr}};
        VkDescriptorSetLayoutCreateInfo dli{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        dli.bindingCount = 5;
        dli.pBindings = bindings;
        if (!Good(vkCreateDescriptorSetLayout(device, &dli, nullptr, &descriptors), "descriptor layout"))
            return false;
        const VkDescriptorSetLayoutBinding transform_binding{0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1,
                                                             VK_SHADER_STAGE_VERTEX_BIT, nullptr};
        dli.bindingCount = 1;
        dli.pBindings = &transform_binding;
        if (!Good(vkCreateDescriptorSetLayout(device, &dli, nullptr, &transforms), "transform layout"))
            return false;
        VkPipelineLayoutCreateInfo li{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        const VkDescriptorSetLayout sets[] = {descriptors, transforms};
        li.setLayoutCount = 2;
        li.pSetLayouts = sets;
        if (!Good(vkCreatePipelineLayout(device, &li, nullptr, &layout), "pipeline layout"))
            return false;
        VkAttachmentDescription attachments[2] = {};
        for (auto &a : attachments)
        {
            a.samples = VK_SAMPLE_COUNT_1_BIT;
            a.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
            a.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        }
        attachments[0].format = VK_FORMAT_R8G8B8A8_UNORM;
        attachments[0].initialLayout = attachments[0].finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        attachments[1].format = depth_format;
        attachments[1].initialLayout = attachments[1].finalLayout =
            VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        attachments[1].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
        attachments[1].stencilStoreOp = VK_ATTACHMENT_STORE_OP_STORE;
        VkAttachmentReference cr{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL},
            zr{1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
        VkSubpassDescription sub = {};
        sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        sub.colorAttachmentCount = 1;
        sub.pColorAttachments = &cr;
        sub.pDepthStencilAttachment = &zr;
        VkRenderPassCreateInfo ri{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
        ri.attachmentCount = 2;
        ri.pAttachments = attachments;
        ri.subpassCount = 1;
        ri.pSubpasses = &sub;
        return Good(vkCreateRenderPass(device, &ri, nullptr, &pass), "render pass");
    }
    const char *Name() const override { return name; }
    unsigned Limit(Capability kind, unsigned value) const override
    {
        if (kind == Capability::Filter && !features.samplerAnisotropy)
            return value & ~(0x400u | 0x4000000u);
        if (kind == Capability::Anisotropy)
            return features.samplerAnisotropy
                       ? std::min(value, unsigned(properties.limits.maxSamplerAnisotropy))
                       : 1;
        return value;
    }
    bool CompressedTextures() const override { return true; }
    // Q8W8V8U8 decodes to four biased bytes (Texture::Decode), and the
    // programmable sampling makes them signed again.
    bool SignedByteTextures() const override { return true; }
    bool TransformAndLight() const override { return true; }
    bool DriverModel8() const override { return !getenv("NEO98_D3D_DX7_DRIVER"); }
    bool DriverModel9() const override { return DriverModel8() && !getenv("NEO98_D3D_DX8_DRIVER"); }
    bool PixelShaders() const override
    {
        return !Gpu::preferences.fixed_function && !getenv("NEO98_D3D_NO_PIXEL_SHADERS") && Program::Available();
    }
    bool VertexShaders() const override
    {
        return !Gpu::preferences.fixed_function && !getenv("NEO98_D3D_NO_VERTEX_SHADERS") && Program::Available();
    }
    bool Glide() const override { return !getenv("NEO98_NO_GLIDE"); }
    bool Begin(const Gpu::Surface &surface, const Gpu::Surface *z) override
    {
        if (active || failed || !surface.bits || surface.width <= 0 || surface.height <= 0 ||
            surface.width > 4096 || surface.height > 4096 ||
            (surface.bit_count != 16 && surface.bit_count != 24 && surface.bit_count != 32) ||
            surface.pitch < surface.width * int((surface.bit_count + 7) / 8) || !surface.r_mask ||
            !surface.g_mask || !surface.b_mask)
            return false;
        // The depth buffer may be larger than the target: Direct3D asks only
        // that it covers it, and a program that renders into a texture keeps
        // the depth buffer of the screen attached (Giants). The target then
        // uses its upper left part, row by row through the pitch.
        if (z && (!z->bits || z->width < surface.width || z->height < surface.height || !z->bit_count ||
                  z->bit_count > 32 || z->pitch < z->width * int((z->bit_count + 7) / 8) ||
                  (z->z_bits && (z->z_bits > z->bit_count || z->z_bits + z->stencil_bits > z->bit_count)) ||
                  z->stencil_bits > 8 || (z->stencil_bits && !z->z_bits)))
            return false;
        if (width == surface.width && height == surface.height && !SelectColor(surface))
            return false;
        const bool keep_color = !color_invalid && width == surface.width && height == surface.height &&
                                target.bits == surface.bits && target.owner == surface.owner &&
                                target.handle == surface.handle && target.generation == surface.generation &&
                                target.bit_count == surface.bit_count && target.pitch == surface.pitch &&
                                target.r_mask == surface.r_mask && target.g_mask == surface.g_mask &&
                                target.b_mask == surface.b_mask && target.a_mask == surface.a_mask;
        const bool keep_depth = !depth_invalid && width == surface.width && height == surface.height &&
                                (z ? depth.bits == z->bits && depth.generation == z->generation : !has_depth);
        // DP2 command buffers often continue drawing the same unchanged
        // attachments. Keep their commands together until a CPU access,
        // attachment change or descriptor limit requires a submission.
        if (recording && keep_color && keep_depth)
        {
            for (bool &b : textured)
                b = false;
            active = true;
            color_serial = ++serials;
            return true;
        }
        if (!keep_color)
            DownloadColor();
        if (!keep_depth)
            DownloadDepth();
        const bool fresh = width != surface.width || height != surface.height;
        // The guest's bytes go through a buffer an earlier batch may still use.
        Submit();
        if ((!keep_color || !keep_depth || fresh) && !Wait())
            return false;
        if (fresh && !MakeTarget(surface.width, surface.height))
            return false;
        if (!keep_color) dither = false;
        target = surface;
        depth = z ? *z : Gpu::Surface{};
        has_depth = z != nullptr;
        if (!keep_color && !Texture::Decode(surface, scratch))
            return false;
        if (!keep_color)
        {
            dither = RestoreFull(surface);
            memcpy(pixels.mapped, scratch.data(), scratch.size());
        }
        auto *stencil = static_cast<unsigned char *>(depth_pixels.mapped) + size_t(width) * height * 4;
        unsigned zb = depth.z_bits ? depth.z_bits : depth.bit_count, bytes = (depth.bit_count + 7) / 8;
        uint64_t mask = zb == 32 ? 0xffffffffull : zb ? (1ull << zb) - 1 : 0;
        const bool memory_depth = z && !z->gpu_only_depth;
        if (!keep_depth && !(z && z->gpu_only_depth && RestoreDepth(*z, static_cast<unsigned char *>(depth_pixels.mapped))))
            for (int y = 0; y < height; ++y)
                for (int x = 0; x < width; ++x)
                {
                    unsigned value = 0;
                    if (memory_depth)
                        memcpy(&value, z->bits + y * z->pitch + x * bytes, bytes);
                    PutDepth(size_t(y) * width + x, memory_depth ? double(value & mask) / double(mask) : 1);
                    stencil[size_t(y) * width + x] =
                        memory_depth && z->stencil_bits ? static_cast<unsigned char>(value >> zb) : 0;
                }
        if (!StartCommand())
            return false;
        for (bool &b : textured)
            b = false;
        Barrier(color, color_initialized ? VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED,
                keep_color ? VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL : VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                VK_IMAGE_ASPECT_COLOR_BIT);
        Barrier(depth_image, fresh ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
                keep_depth ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL
                           : VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT);
        VkBufferImageCopy copy = {};
        copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        copy.imageExtent = {unsigned(width), unsigned(height), 1};
        if (!keep_color)
            vkCmdCopyBufferToImage(command, pixels.buffer, color.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                   1, &copy);
        copy.imageSubresource.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
        if (!keep_depth)
            vkCmdCopyBufferToImage(command, depth_pixels.buffer, depth_image.image,
                                   VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
        copy.imageSubresource.aspectMask = VK_IMAGE_ASPECT_STENCIL_BIT;
        copy.bufferOffset = VkDeviceSize(width) * height * 4;
        if (!keep_depth)
            vkCmdCopyBufferToImage(command, depth_pixels.buffer, depth_image.image,
                                   VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
        if (!keep_color)
            Barrier(color, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                    VK_IMAGE_ASPECT_COLOR_BIT);
        if (!keep_depth)
            Barrier(depth_image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                    VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
                    VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT);
        RenderPass();
        color_initialized = true;
        color_invalid = depth_invalid = false;
        recording = active = true;
        color_serial = ++serials;
        return true;
    }
    void Clear(unsigned flags, unsigned c, float z, unsigned stencil, const int *rects, unsigned count,
               const Gpu::State &state) override
    {
        if (!active)
            return;
        VkClearAttachment attachments[2] = {};
        unsigned n = 0;
        if (flags & 1)
        {
            auto &a = attachments[n++];
            a.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            auto color = Fixed::Color(c);
            memcpy(a.clearValue.color.float32, color.v, 16);
        }
        if (flags & 6)
        {
            auto &a = attachments[n++];
            a.aspectMask = ((flags & 2) ? VK_IMAGE_ASPECT_DEPTH_BIT : 0) |
                           ((flags & 4) ? VK_IMAGE_ASPECT_STENCIL_BIT : 0);
            a.clearValue.depthStencil = {std::clamp(z, 0.0f, 1.0f), stencil & 255};
        }
        if (!n)
            return;
        for (unsigned i = 0; i < (count ? count : 1); ++i)
        {
            int x = count && rects ? rects[i * 4] : state.viewport_x,
                y = count && rects ? rects[i * 4 + 1] : state.viewport_y;
            int right = count && rects ? rects[i * 4 + 2]
                                       : x + (state.viewport_width ? state.viewport_width : width),
                bottom = count && rects ? rects[i * 4 + 3]
                                        : y + (state.viewport_height ? state.viewport_height : height);
            x = std::clamp(x, 0, width);
            y = std::clamp(y, 0, height);
            right = std::clamp(right, x, width);
            bottom = std::clamp(bottom, y, height);
            if ((flags & 1) && !x && !y && right == width && bottom == height) dither = false;
            if (x < right && y < bottom)
            {
                VkClearRect r{{{x, y}, {unsigned(right - x), unsigned(bottom - y)}}, 0, 1};
                vkCmdClearAttachments(command, n, attachments, 1, &r);
            }
        }
    }
    void SetTexture(unsigned stage, const Gpu::Surface *s) override
    {
        bool read_target = false, read_spare = false;
        auto inspect = [&](const unsigned char *bits) {
            read_target |= bits && bits == target.bits && (dirty || recording);
            read_spare |= bits && bits == spare.surface.bits && spare.dirty;
        };
        if (s) for (unsigned face = 0; face < (s->faces ? 6u : 1u); ++face)
        {
            const auto &image = s->faces ? s->faces[face] : *s;
            inspect(image.bits);
            for (unsigned level = 0; level < std::min(image.level_count, Gpu::Surface::MaxLevels); ++level)
                inspect(image.levels[level].bits);
        }
        if (read_target || read_spare)
        {
            const auto saved_target = target, saved_depth = depth;
            const bool resume = active, saved_has_depth = has_depth;
            Gpu::Surface saved_bound[8]; bool saved_textured[8];
            memcpy(saved_bound, bound, sizeof bound); memcpy(saved_textured, textured, sizeof textured);
            if (read_target) Sync(saved_target, false);
            if (read_spare) Sync(spare.surface, false);
            if (resume) Begin(saved_target, saved_has_depth ? &saved_depth : nullptr);
            memcpy(bound, saved_bound, sizeof bound); memcpy(textured, saved_textured, sizeof textured);
        }
        if (stage < 8)
        {
            textured[stage] = s != nullptr;
            if (s)
                bound[stage] = *s;
        }
    }
    void Draw(const Gpu::Draw &draw, const Gpu::State &state) override
    {
        RenderProfile::Scope profile(RenderProfile::GpuDraw);
        auto f = Gpu::VertexLayout::Of(draw.fvf);
        const bool programmable_vertex = state.vertex_shader.tokens != nullptr;
        if (!active || failed || !draw.vertices ||
            (programmable_vertex
                 ? !draw.shader_inputs || draw.stride < 16 || draw.stride > 256 || draw.stride % 16
                 : draw.stride < f.stride))
            return;
        if (!ContinueBatch())
            return;
        unsigned count = draw.index_count;
        if (!draw.indices)
        {
            if (!draw.primitive_count || draw.first_vertex >= draw.vertex_count)
                return;
            uint64_t requested = draw.primitive_count;
            switch (draw.primitive)
            {
            case Gpu::PointList: break;
            case Gpu::LineList: requested *= 2; break;
            case Gpu::LineStrip: requested += 1; break;
            case Gpu::TriangleList: requested *= 3; break;
            case Gpu::TriangleStrip:
            case Gpu::TriangleFan: requested += 2; break;
            default: return;
            }
            // DP2 draws share a vertex buffer and each names only its own primitives.
            count = unsigned(std::min<uint64_t>(requested, draw.vertex_count - draw.first_vertex));
        }
        if (!count || count > 1000000)
            return;
        VkPrimitiveTopology topology;
        switch (draw.primitive)
        {
        case Gpu::PointList:
            topology = VK_PRIMITIVE_TOPOLOGY_POINT_LIST;
            break;
        case Gpu::LineList:
            topology = VK_PRIMITIVE_TOPOLOGY_LINE_LIST;
            break;
        case Gpu::LineStrip:
            topology = VK_PRIMITIVE_TOPOLOGY_LINE_STRIP;
            break;
        case Gpu::TriangleList:
            topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
            break;
        case Gpu::TriangleStrip:
            topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP;
            break;
        case Gpu::TriangleFan:
            topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_FAN;
            break;
        default:
            return;
        }
        const bool packed = draw.fvf == (0x4002 | 0x40 | 0x80 | 0x200 | (2u << 16) | (2u << 18)) &&
                            draw.stride == 56 && draw.vertex_count <= 1000000 && draw.vertex_count <= count * 4 &&
                            !programmable_vertex && !state.pixel_shader.tokens && state.render[9] != 1 &&
                            state.render[7] != 2 && !state.render[136] &&
                            state.stage[2][1] <= 1 && state.stage[0][11] == 0 &&
                            (state.stage[1][1] <= 1 || state.stage[1][11] == 1);
        bool packed_matrices = packed;
        if (packed)
            for (unsigned unit = 0; unit < 2; ++unit)
                if (state.stage[unit][24] & 255)
                    for (unsigned i = 0; i < 16; ++i)
                        if (state.texture[unit][i] != (i % 5 == 0 ? 1.0f : 0.0f)) packed_matrices = false;
        if (packed_matrices)
        {
            for (unsigned i = 0; draw.indices && i < count; ++i)
                if (uint64_t(draw.indices[i]) + draw.base_vertex >= draw.vertex_count) return;
            RenderVertices(topology, state, draw.indices != nullptr, false, nullptr, &draw, count);
            return;
        }
        if (Transform values; !programmable_vertex && !state.pixel_shader.tokens && draw.primitive != Gpu::PointList &&
            draw.vertex_count <= 1000000 && draw.stride % 4 == 0 && draw.stride <= 2048 && GpuTransforms() &&
            FillTransform(f, state, values))
        {
            DrawOnGpu(topology, draw, count, state, values);
            return;
        }
        converted.clear();
        converted.reserve(count);
        shader_vertices.clear();
        if (programmable_vertex)
            shader_vertices.reserve(count);
        index_data.clear();
        const bool indexed = draw.indices && (programmable_vertex || state.render[9] != 1);
        if (draw.vertex_count > 1000000)
            return;
        if (indexed)
        {
            NewRemap(draw.vertex_count);
            index_data.reserve(count);
        }
        std::optional<Fixed::Prepared> prepared;
        if (!programmable_vertex && !f.transformed && !f.clip_space)
            prepared.emplace(state, Fixed::Blended(f, state) + 1);
        unsigned texture_stages = 8, texture_transforms = 0;
        if (!state.pixel_shader.tokens)
        {
            texture_stages = 0;
            while (texture_stages < 8 && state.stage[texture_stages][1] > 1) ++texture_stages;
        }
        // Vertices that come transformed carry their texture coordinates as
        // they are, whatever matrix the stage still has set (the Touhou games
        // draw their sprites so, right after a scene of their own).
        for (unsigned stage = 0; stage < texture_stages && (!f.transformed || f.clip_space); ++stage)
            if (state.stage[stage][24] & 255)
                for (unsigned i = 0; i < 16; ++i)
                    if (state.texture[stage][i] != (i % 5 == 0 ? 1.0f : 0.0f))
                    { texture_transforms |= 1u << stage; break; }
        for (unsigned i = 0; i < count; ++i)
        {
            const uint64_t raw_index =
                draw.indices ? uint64_t(draw.indices[i]) + draw.base_vertex : uint64_t(i) + draw.first_vertex;
            if (raw_index >= draw.vertex_count)
                return;
            const unsigned index = unsigned(raw_index);
            if (indexed)
            {
                if (vertex_epoch[index] == epoch)
                {
                    index_data.push_back(vertex_remap[index]);
                    continue;
                }
                vertex_epoch[index] = epoch;
                vertex_remap[index] = unsigned(converted.size());
                index_data.push_back(unsigned(converted.size()));
            }
            if (programmable_vertex)
            {
                ShaderVertex v;
                for (auto &r : v.inputs)
                    r = {{0, 0, 0, 1}};
                memcpy(v.inputs, draw.vertices + size_t(index) * draw.stride, draw.stride);
                shader_vertices.push_back(v);
                converted.emplace_back();
                continue;
            }
            auto v = Fixed::Convert(draw.vertices + size_t(index) * draw.stride, f, state, width, height,
                                    prepared ? &*prepared : nullptr, texture_stages, texture_transforms);
            v.point_size = features.largePoints
                               ? std::clamp(v.point_size, properties.limits.pointSizeRange[0],
                                            properties.limits.pointSizeRange[1])
                               : 1;
            converted.push_back(v);
        }
        if (state.render[9] == 1 && !programmable_vertex)
        {
            flat_vertices.clear();
            auto emit = [&](unsigned first, unsigned second, unsigned third, bool triangle)
            {
                const unsigned indices[] = {first, second, third};
                for (unsigned j = 0; j < (triangle ? 3u : 2u); ++j)
                {
                    auto v = converted[indices[j]];
                    v.color = converted[first].color;
                    v.specular = converted[first].specular;
                    flat_vertices.push_back(v);
                }
            };
            if (draw.primitive == Gpu::TriangleList)
                for (unsigned i = 0; i + 2 < count; i += 3)
                    emit(i, i + 1, i + 2, true);
            else if (draw.primitive == Gpu::TriangleFan)
                for (unsigned i = 1; i + 1 < count; ++i)
                    emit(0, i, i + 1, true);
            else if (draw.primitive == Gpu::TriangleStrip)
                for (unsigned i = 0; i + 2 < count; ++i)
                {
                    const size_t start = flat_vertices.size();
                    emit(i, i + 1, i + 2, true);
                    if (i & 1)
                        std::swap(flat_vertices[start + 1], flat_vertices[start + 2]);
                }
            else if (draw.primitive == Gpu::LineList)
                for (unsigned i = 0; i + 1 < count; i += 2)
                    emit(i, i + 1, 0, false);
            else if (draw.primitive == Gpu::LineStrip)
                for (unsigned i = 0; i + 1 < count; ++i)
                    emit(i, i + 1, 0, false);
            if (draw.primitive != Gpu::PointList)
            {
                converted.swap(flat_vertices);
                topology = draw.primitive <= Gpu::LineStrip ? VK_PRIMITIVE_TOPOLOGY_LINE_LIST
                                                            : VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
            }
        }
        if (converted.empty())
            return;
        RenderVertices(topology, state, indexed);
    }
    // Whether the GPU does the fixed vertex functions (linux_tnl.vert).
    // NEO98_GPU_TNL=0 leaves them all to the processor; 1 gives them to a
    // renderer that runs on the processor itself, too.
    bool GpuTransforms() const
    {
        static const int choice = [] {
            const char *v = getenv("NEO98_GPU_TNL");
            return !v || !*v ? -1 : int(*v != '0');
        }();
        return choice < 0 ? properties.deviceType != VK_PHYSICAL_DEVICE_TYPE_CPU : choice != 0;
    }
    // False for what the shader does not do: Fixed::Convert then does it all.
    bool FillTransform(const Gpu::VertexLayout &f, const Gpu::State &state, Transform &t) const
    {
        const auto *r = state.render;
        if (f.transformed || f.clip_space || r[9] == 1 || (r[151] && r[151] <= 3 && f.weights) ||
            (r[136] && (r[152] & 63)))
            return false;
        unsigned stages = 0;
        for (; stages < 8 && state.stage[stages][1] > 1; ++stages)
        {
            if (stages == Transform::Stages)
                return false;
            const unsigned index = state.stage[stages][11], from = index >> 16, set = index & 7;
            const bool carried = f.texture[set] >= 0;
            if ((from < 1 || from > 3) && carried && set >= Transform::Stages)
                return false;
            t.stages[stages] = (from >= 1 && from <= 3 ? from : 0) | (set & 3) << 8 |
                               (carried ? std::clamp(f.texture_size[set], 1u, 4u) : 0) << 12;
            memcpy(t.textures[stages], state.texture[stages], sizeof t.textures[stages]);
            if (state.stage[stages][24] & 255)
                for (unsigned i = 0; i < 16; ++i)
                    if (state.texture[stages][i] != (i % 5 == 0 ? 1.0f : 0.0f)) t.stages[stages] |= 65536;
        }
        // Without lighting there are no lights in it.
        const Fixed::Prepared prepared(state, 1);
        if (prepared.light_count > Transform::Lights)
            return false;
        memcpy(t.world_view, prepared.worldview[0], sizeof t.world_view);
        memcpy(t.normals, prepared.normals[0], sizeof t.normals);
        for (unsigned i = 0; i < prepared.light_count; ++i)
        {
            const unsigned from = prepared.light_indices[i];
            const auto &l = state.lights[from];
            auto &to = t.lights[i];
            to.position = prepared.light_position[from];
            to.position[3] = float(l.type);
            to.direction = prepared.light_direction[from];
            to.direction[3] = l.range;
            to.diffuse = Fixed::Load(l.diffuse);
            to.ambient = Fixed::Load(l.ambient);
            to.specular = Fixed::Load(l.specular);
            to.attenuation = {{l.attenuation[0], l.attenuation[1], l.attenuation[2], l.falloff}};
            to.cone = {{prepared.cone[from][0], prepared.cone[from][1], 0, 0}};
        }
        t.flags[1] = prepared.light_count;
        memcpy(t.projection, state.projection, sizeof t.projection);
        t.diffuse = Fixed::Load(state.material.diffuse);
        t.ambient = Fixed::Load(state.material.ambient);
        t.specular = Fixed::Load(state.material.specular);
        t.emissive = Fixed::Load(state.material.emissive);
        t.emissive[3] = state.material.power;
        t.global_ambient = Fixed::Color(r[139]);
        t.fog = {{Fixed::Float(r[36]), Fixed::Float(r[37]), Fixed::Float(r[38]), 0}};
        t.viewport = {{float(state.viewport_width ? state.viewport_width : width),
                       float(state.viewport_height ? state.viewport_height : height), 0, 0}};
        t.flags[0] = (r[137] ? Transform::Lighting : 0) | (r[141] ? Transform::ColorVertex : 0) |
                     (r[142] ? Transform::LocalViewer : 0) | (r[143] ? Transform::Normalize : 0) |
                     (r[29] ? Transform::Specular : 0) | (r[48] ? Transform::RangeFog : 0) |
                     (f.normal >= 0 ? Transform::HasNormal : 0) | (f.diffuse >= 0 ? Transform::HasColor : 0) |
                     (f.specular >= 0 ? Transform::HasSecondary : 0) |
                     (state.projection[15] == 0 && state.projection[11] != 0 ? Transform::EyeDepth : 0);
        auto source = [](unsigned value) { return value <= 2 ? value : 0; };
        t.flags[2] = source(r[145]) | source(r[147]) << 4 | source(r[146]) << 8 | source(r[148]) << 12;
        t.flags[3] = r[28] && !r[35] ? r[140] : 0;
        return true;
    }
    // The Transform goes into a buffer of its own: a scene has hundreds of
    // them, and the descriptor sets of the textures stay the same.
    VkDescriptorSet BindTransform(const Transform &values)
    {
        if (!transform_at || memcmp(&values, &transform, sizeof values))
        {
            const Slice slice = Acquire(uploads, sizeof values);
            if (!slice)
                return VK_NULL_HANDLE;
            memcpy(slice.mapped, &values, sizeof values);
            transform = values;
            transform_at = slice;
        }
        auto &set = transform_sets[transform_at.buffer];
        if (!set)
        {
            VkDescriptorSetAllocateInfo allocation{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
            allocation.descriptorPool = descriptor_pool;
            allocation.descriptorSetCount = 1;
            allocation.pSetLayouts = &transforms;
            if (!Good(vkAllocateDescriptorSets(device, &allocation, &set), "transform set"))
                return VK_NULL_HANDLE;
            const VkDescriptorBufferInfo info{transform_at.buffer, 0, sizeof values};
            VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
            write.dstSet = set;
            write.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
            write.descriptorCount = 1;
            write.pBufferInfo = &info;
            vkUpdateDescriptorSets(device, 1, &write, 0, nullptr);
        }
        return set;
    }
    // Hands the GPU the vertices as the guest has them, those the draw uses:
    // many draws share one vertex buffer.
    void DrawOnGpu(VkPrimitiveTopology topology, Gpu::Draw draw, unsigned count, const Gpu::State &state,
                   const Transform &values)
    {
        if (!draw.indices)
        {
            draw.vertices += size_t(draw.first_vertex) * draw.stride;
            draw.vertex_count = count;
            draw.first_vertex = 0;
            RenderVertices(topology, state, false, false, nullptr, &draw, count, &values);
            return;
        }
        unsigned first = ~0u, last = 0;
        for (unsigned i = 0; i < count; ++i)
        {
            const uint64_t index = uint64_t(draw.indices[i]) + draw.base_vertex;
            if (index >= draw.vertex_count)
                return;
            first = std::min(first, unsigned(index));
            last = std::max(last, unsigned(index));
        }
        const unsigned range = last - first + 1;
        if (range / 2 <= count)
        {
            draw.vertices += size_t(first) * draw.stride;
            draw.vertex_count = range;
            draw.base_vertex -= first;
        }
        else
        {
            NewRemap(draw.vertex_count);
            sparse_vertices.clear();
            sparse_indices.clear();
            for (unsigned i = 0; i < count; ++i)
            {
                const unsigned index = draw.indices[i] + draw.base_vertex;
                if (vertex_epoch[index] != epoch)
                {
                    vertex_epoch[index] = epoch;
                    vertex_remap[index] = unsigned(sparse_vertices.size() / draw.stride);
                    const auto *vertex = draw.vertices + size_t(index) * draw.stride;
                    sparse_vertices.insert(sparse_vertices.end(), vertex, vertex + draw.stride);
                }
                sparse_indices.push_back(static_cast<unsigned short>(vertex_remap[index]));
            }
            draw.vertices = sparse_vertices.data();
            draw.vertex_count = unsigned(sparse_vertices.size() / draw.stride);
            draw.indices = sparse_indices.data();
            draw.base_vertex = 0;
        }
        RenderVertices(topology, state, true, false, nullptr, &draw, count, &values);
    }
    // vertex_remap[i] holds where the GPU has vertex i while
    // vertex_epoch[i] == epoch: nothing is to be cleared for the next draw.
    void NewRemap(unsigned vertices)
    {
        if (vertex_remap.size() < vertices)
        {
            vertex_remap.resize(vertices);
            vertex_epoch.resize(vertices);
        }
        if (!++epoch)
        {
            std::fill(vertex_epoch.begin(), vertex_epoch.end(), 0);
            epoch = 1;
        }
    }
    void RenderVertices(VkPrimitiveTopology topology, const Gpu::State &state, bool indexed = false,
                        bool glide = false, const GlideUniforms *uniforms = nullptr,
                        const Gpu::Draw *packed = nullptr, unsigned packed_count = 0,
                        const Transform *values = nullptr)
    {
        // Lavapipe can discard clipped triangle-list primitives and corrupt
        // their interpolants. Clip fixed-function lists on the CPU on that
        // driver; Metal and hardware Vulkan keep their native clipping path.
        if (!glide && !packed && !state.vertex_shader.tokens &&
            properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU &&
            strstr(properties.deviceName, "llvmpipe") &&
            topology == VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST &&
            std::any_of(converted.begin(), converted.end(), [](const Vertex &v) {
                const auto &p = v.position;
                return p[0] < -p[3] || p[0] > p[3] || p[1] < -p[3] || p[1] > p[3] ||
                       p[2] < 0 || p[2] > p[3];
            }))
        {
            std::vector<Vertex> clipped;
            const unsigned count = indexed ? unsigned(index_data.size()) : unsigned(converted.size());
            auto distance = [](const Vertex &v, unsigned plane) -> double {
                const auto &p = v.position;
                switch (plane) {
                case 0: return p[2]; case 1: return double(p[3]) - p[2];
                case 2: return double(p[3]) + p[0]; case 3: return double(p[3]) - p[0];
                case 4: return double(p[3]) + p[1]; default: return double(p[3]) - p[1];
                }
            };
            for (unsigned i = 0; i + 2 < count; i += 3)
            {
                std::vector<Vertex> polygon;
                for (unsigned j = 0; j < 3; ++j)
                    polygon.push_back(converted[indexed ? index_data[i+j] : i+j]);
                for (unsigned plane = 0; plane < 6 && !polygon.empty(); ++plane)
                {
                    std::vector<Vertex> next;
                    Vertex a = polygon.back(); double da = distance(a, plane);
                    for (const auto &b : polygon)
                    {
                        const double db = distance(b, plane);
                        if ((da < 0) != (db < 0))
                        {
                            const double t = da / (da - db);
                            Vertex v;
                            auto mix = [](float a, float b, double t) { return float(a + (double(b)-a)*t); };
                            for (unsigned k=0; k<4; ++k) v.position[k] = mix(a.position[k], b.position[k], t);
                            // Colours are affine in screen space; UVs and the
                            // fog/W varyings use homogeneous interpolation.
                            const double screen_t = v.position[3] != 0 ? t*b.position[3]/v.position[3] : t;
                            for (unsigned k=0; k<4; ++k) {
                                v.color[k] = mix(a.color[k], b.color[k], screen_t);
                                v.specular[k] = mix(a.specular[k], b.specular[k], screen_t);
                                for (unsigned unit=0; unit<8; ++unit)
                                    v.tex[unit][k] = mix(a.tex[unit][k], b.tex[unit][k], t);
                            }
                            v.depth = mix(a.depth,b.depth,t); v.point_size = mix(a.point_size,b.point_size,t);
                            for (unsigned k=0; k<6; ++k) v.clip[k] = mix(a.clip[k],b.clip[k],t);
                            if (plane == 0) v.position[2] = 0;
                            else if (plane == 1) v.position[2] = v.position[3];
                            else v.position[(plane-2)/2] = (plane & 1) ? v.position[3] : -v.position[3];
                            next.push_back(v);
                        }
                        if (db >= 0) next.push_back(b);
                        a = b; da = db;
                    }
                    polygon.swap(next);
                }
                for (unsigned j=1; j+1<polygon.size(); ++j) {
                    clipped.push_back(polygon[0]); clipped.push_back(polygon[j]); clipped.push_back(polygon[j+1]);
                }
            }
            converted.swap(clipped);
            indexed = false;
            if (converted.empty()) return;
        }
        VkPipeline pipeline = Pipeline(topology, state, glide ? uniforms : nullptr, packed, !values);
        if (!pipeline)
            return;
        VkDescriptorSet set = BindTextures(state, uniforms);
        if (!set)
            return;
        const VkDescriptorSet transform_set = values ? BindTransform(*values) : VK_NULL_HANDLE;
        if (values && !transform_set)
            return;
        const bool shader_input = !glide && state.vertex_shader.tokens;
        const size_t vertex_bytes = packed ? size_t(packed->vertex_count) * packed->stride
                                  : converted.size() * (shader_input ? sizeof(ShaderVertex) : sizeof(Vertex));
        const Slice buffer = Acquire(draws, vertex_bytes);
        if (!buffer)
            return;
        memcpy(buffer.mapped,
               packed ? static_cast<const void *>(packed->vertices)
                      : shader_input ? static_cast<const void *>(shader_vertices.data()) : converted.data(),
               vertex_bytes);
        Slice indices;
        if (indexed)
        {
            indices = Acquire(draws, packed ? packed->index_count * 2 : index_data.size() * 4);
            if (!indices)
                return;
            memcpy(indices.mapped, packed ? static_cast<const void *>(packed->indices) : index_data.data(),
                   packed ? packed->index_count * 2 : index_data.size() * 4);
        }
        vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
        vkCmdBindDescriptorSets(command, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 0, 1, &set, 0, nullptr);
        if (values)
        {
            const uint32_t offset = uint32_t(transform_at.offset);
            vkCmdBindDescriptorSets(command, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 1, 1, &transform_set, 1, &offset);
        }
        vkCmdBindVertexBuffers(command, 0, 1, &buffer.buffer, &buffer.offset);
        if (indexed)
            vkCmdBindIndexBuffer(command, indices.buffer, indices.offset, packed ? VK_INDEX_TYPE_UINT16 : VK_INDEX_TYPE_UINT32);
        VkViewport viewport{float(state.viewport_x),
                            float(state.viewport_y),
                            float(state.viewport_width ? state.viewport_width : width),
                            float(state.viewport_height ? state.viewport_height : height),
                            state.z_min,
                            state.z_max};
        vkCmdSetViewport(command, 0, 1, &viewport);
        int left = std::clamp(state.viewport_x, 0, width), top = std::clamp(state.viewport_y, 0, height),
            right = std::clamp(state.viewport_x + int(viewport.width), left, width),
            bottom = std::clamp(state.viewport_y + int(viewport.height), top, height);
        if (state.render[174])
        {
            left = std::clamp(state.scissor[0], left, right);
            top = std::clamp(state.scissor[1], top, bottom);
            right = std::clamp(state.scissor[2], left, right);
            bottom = std::clamp(state.scissor[3], top, bottom);
        }
        VkRect2D scissor{{left, top}, {unsigned(right - left), unsigned(bottom - top)}};
        vkCmdSetScissor(command, 0, 1, &scissor);
        vkCmdSetDepthBias(command, -float(int(state.render[47])), 0, 0);
        vkCmdSetStencilReference(command, VK_STENCIL_FACE_FRONT_AND_BACK, state.render[57] & 255);
        if (indexed)
            vkCmdDrawIndexed(command, packed ? packed->index_count : unsigned(index_data.size()), 1, 0, packed ? packed->base_vertex : 0, 0);
        else
            vkCmdDraw(command, packed ? packed_count : unsigned(converted.size()), 1, packed ? packed->first_vertex : 0, 0);
        if (state.render[26]) dither = true;
        ++draw_count;
    }
    bool ContinueBatch()
    {
        if (descriptor_sets.size() < 1024 && transform_sets.size() < TransformSets && draws.taken + uploads.taken < BatchBytes)
            return true;
        const auto saved_target = target, saved_depth = depth;
        Gpu::Surface saved_textures[8];
        bool saved_bound[8];
        memcpy(saved_textures, bound, sizeof bound);
        memcpy(saved_bound, textured, sizeof textured);
        const bool depth_present = has_depth;
        End();
        Submit();
        if (!Begin(saved_target, depth_present ? &saved_depth : nullptr))
            return false;
        for (unsigned i = 0; i < 8; ++i)
            SetTexture(i, saved_bound[i] ? &saved_textures[i] : nullptr);
        return true;
    }
    void End() override
    {
        active = false;
    }
  private:
    void CopyColorToHost()
    {
        VkBufferImageCopy copy = {};
        copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        copy.imageExtent = {unsigned(width), unsigned(height), 1};
        vkCmdCopyImageToBuffer(command, color.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, pixels.buffer, 1, &copy);
        HostReadBarrier();
    }
    // The picture of the commands being recorded is finished; more commands may
    // follow before FinishCommand. False: nothing is being recorded.
    bool CloseBatch()
    {
        if (!recording) return false;
        recording = active = false;
        vkCmdEndRenderPass(command);
        Barrier(color, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                VK_IMAGE_ASPECT_COLOR_BIT);
        staging_current = false;
        MarkRendered();
        return true;
    }
    void Submit(bool readback = false)
    {
        if (!CloseBatch()) return;
        if (readback) CopyColorToHost();
        staging_current = readback;
        FinishCommand();
    }
    void MarkRendered()
    {
        dirty = true;
        depth_dirty = has_depth;
        for (auto &t : textures)
            if (t->surface.bits == target.bits) t->current = false;
    }
    void HostReadBarrier()
    {
        VkMemoryBarrier barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
        vkCmdPipelineBarrier(command, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1,
                             &barrier, 0, nullptr, 0, nullptr);
    }
    bool FinishCommand(VkSemaphore available = VK_NULL_HANDLE, VkSemaphore finished = VK_NULL_HANDLE)
    {
        if (!Good(vkEndCommandBuffer(command), "command end"))
            return false;
        VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        const VkCommandBuffer both[] = {uploading, command};
        if (upload_open && !Good(vkEndCommandBuffer(uploading), "upload end"))
            return false;
        submit.commandBufferCount = upload_open ? 2 : 1;
        submit.pCommandBuffers = upload_open ? both : &command;
        upload_open = false;
        VkPipelineStageFlags stage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        if (available) { submit.waitSemaphoreCount = 1; submit.pWaitSemaphores = &available; submit.pWaitDstStageMask = &stage; }
        if (finished) { submit.signalSemaphoreCount = 1; submit.pSignalSemaphores = &finished; }
        if (!Good(vkQueueSubmit(queue, 1, &submit, fence), "submit"))
            return false;
        pending = true;
        ++submitted;
        return true;
    }
  public:
    bool AttachX11(void *display, unsigned long window)
    {
        if (!presentation_support || failed) return false;
        auto made = std::make_unique<Presentation::Desktop>();
        if (!made->Open(instance, physical, device, queue, family, display, window)) return false;
        desktop = std::move(made);
        return true;
    }
    bool AttachScreen(unsigned w, unsigned h, const std::vector<uint64_t> &layouts)
    {
        // No display engine shows the memory of a software renderer.
        if (!buffer_support || failed || properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU) return false;
        auto made = std::make_unique<Presentation::Buffers>();
        if (!made->Open(instance, physical, device, queue, family, w, h, layouts, foreign_support)) return false;
        buffers = std::move(made);
        return true;
    }
    void Detach() { Wait(); desktop.reset(); buffers.reset(); }
    // The screen another picture stands for (ShowAs).
    struct Stand
    {
        const unsigned char *screen = nullptr, *picture = nullptr;
        float gamma = 1;
        void (*read)(void *) = nullptr;
        void *context = nullptr;
    } stand;
    const unsigned char *Shown(const unsigned char *bits) const { return bits && bits == stand.screen ? stand.picture : bits; }
    bool ShowAs(const unsigned char *screen, const Gpu::Surface *picture, float gamma, void (*read)(void *), void *context) override
    {
        if (!picture)
        {
            if (stand.screen == screen) stand = {};
            return false;
        }
        // Another gamma is another picture.
        if (stand.screen == screen && stand.gamma != gamma)
            color_serial = ++serials, spare.serial = ++serials;
        stand = {screen, picture->bits, gamma, read, context};
        if (CanScanout(screen)) return true;
        stand = {};
        return false;
    }
    float screen_gamma = 1;
    void SetGamma(float gamma)
    {
        if (screen_gamma == gamma) return;
        // Another gamma is another picture.
        screen_gamma = gamma;
        color_serial = ++serials, spare.serial = ++serials;
    }
    unsigned long long PictureSerial(const unsigned char *bits) const
    {
        bits = Shown(bits);
        return !bits ? 0 : bits == target.bits ? color_serial : bits == spare.surface.bits ? spare.serial : 0;
    }
    void ReadScreen(const unsigned char *bits)
    {
        if (bits && bits == stand.screen) { stand.read(stand.context); return; }
        Gpu::Surface s;
        s.bits = const_cast<unsigned char *>(bits);
        Sync(s, false);
    }
    bool CanScanout(const unsigned char *bits) const override
    {
        bits = Shown(bits);
        auto usable = [&](const Gpu::Surface &s, bool invalid, bool initialized) {
            return s.bits && s.bits == bits && !invalid && initialized &&
                ((s.bit_count == 16 && s.r_mask == 0x7c00 && s.g_mask == 0x3e0 && s.b_mask == 0x1f) ||
                 (s.bit_count == 32 && s.r_mask == 0xff0000 && s.g_mask == 0xff00 && s.b_mask == 0xff));
        };
        return (desktop || buffers) && !failed && (usable(target, color_invalid, color_initialized) ||
            usable(spare.surface, spare.invalid, spare.initialized));
    }
    // Draws the picture at `bits` with `record`, behind the commands that are
    // still being recorded, and submits both.
    template <class Record>
    bool Show(const unsigned char *bits, bool append, int canvas_width, int canvas_height, Record &&record,
              VkSemaphore available, VkSemaphore finished)
    {
        const float gamma = screen_gamma * (bits && bits == stand.screen ? stand.gamma : 1);
        bits = Shown(bits);
        if (append) CloseBatch();
        else if (!StartCommand()) return false;
        const bool cached = bits == spare.surface.bits;
        const auto &s = cached ? spare.surface : target;
        auto &image = cached ? spare.image : color;
        Barrier(image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_ASPECT_COLOR_BIT);
        unsigned maximum[] = {255, 255, 255, 0, unsigned(canvas_width ? canvas_width : s.width),
                              unsigned(canvas_height ? canvas_height : s.height), 0, 0};
        // A dithered picture shows the colours the dither stands for, as the
        // CPU image does (FullColor); others the steps of the guest's pixels.
        if (s.bit_count == 16 && !Dithers(s, cached ? spare.dither : dither)) maximum[0] = maximum[1] = maximum[2] = 31;
        if (gamma != 1 && gamma > 0)
        {
            const float power = 1 / gamma;
            memcpy(&maximum[3], &power, 4);
        }
        record(image.view, maximum);
        Barrier(image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_ASPECT_COLOR_BIT);
        return FinishCommand(available, finished);
    }
    // A picture goes to the screen while the front end may be in the middle of
    // the next one (Glide keeps its batch open across calls): what it draws
    // after that belongs to the same batch.
    struct BatchKeeper
    {
        Vulkan &gpu;
        const bool open = gpu.active, with_depth = gpu.has_depth;
        const Gpu::Surface target = gpu.target, depth = gpu.depth;
        Gpu::Surface textures[8];
        bool used[8];
        explicit BatchKeeper(Vulkan &gpu) : gpu(gpu)
        {
            std::copy(std::begin(gpu.bound), std::end(gpu.bound), textures);
            std::copy(std::begin(gpu.textured), std::end(gpu.textured), used);
        }
        ~BatchKeeper()
        {
            if (!open || gpu.active || !gpu.Begin(target, with_depth ? &depth : nullptr)) return;
            for (unsigned i = 0; i < 8; ++i) gpu.SetTexture(i, used[i] ? &textures[i] : nullptr);
        }
    };
    bool Present(const unsigned char *bits, int w, int h, int canvas_width, int canvas_height)
    {
        const BatchKeeper keeper(*this);
        if (!desktop || !CanScanout(bits)) return false;
        // Commands that are being recorded take the desktop pass along, so
        // presentation needs no submission of its own.
        const bool append = recording;
        if (!desktop->Acquire(w, h)) return false;
        return Show(bits, append, canvas_width, canvas_height, [&](VkImageView view, unsigned *maximum) {
                   desktop->Record(command, view, int(maximum[4]), int(maximum[5]), maximum);
               }, desktop->Available(), desktop->Finished()) && desktop->Present();
    }
    bool Draw(const unsigned char *bits, const ScreenArea &area, int canvas_width, int canvas_height, ScreenBuffer &shown)
    {
        const BatchKeeper keeper(*this);
        if (!buffers || !CanScanout(bits) || area.width <= 0 || area.height <= 0) return false;
        const bool append = recording;
        if (!append && !Wait()) return false;
        buffers->Next();
        bool fenced = false;
        if (!Show(bits, append, canvas_width, canvas_height, [&](VkImageView view, unsigned *maximum) {
                maximum[6] = unsigned(area.width); maximum[7] = unsigned(area.height);
                buffers->Record(command, view, {float(area.x), float(area.y), float(area.width), float(area.height), 0, 1}, maximum);
            }, VK_NULL_HANDLE, buffers->Finished()) || !buffers->Take(shown, fenced)) return false;
        return fenced || Wait();
    }
    void Sync(const Gpu::Surface &surface, bool will_write) override
    {
        Submit(surface.bits == target.bits);
        if (surface.bits == target.bits)
        {
            DownloadColor();
            if (will_write)
                color_invalid = true;
        }
        if (surface.bits && surface.bits == spare.surface.bits)
        {
            Wait(); SwapColor(); DownloadColor();
            if (will_write) color_invalid = true;
            SwapColor();
        }
        if (surface.bits == depth.bits)
        {
            DownloadDepth();
            if (will_write)
                depth_invalid = true;
        }
        if (will_write)
            for (auto &t : textures)
                if (t->surface.bits == surface.bits)
                    t->current = false;
    }
    // The copy becomes the other picture of the pair (SwapColor), as the next
    // one of a flip chain would.
    bool CopyColor(const Gpu::Surface &from, const Gpu::Surface &to) override
    {
        if (failed || !from.bits || !to.bits || from.bits == to.bits || from.bits != target.bits ||
            from.owner != target.owner || from.handle != target.handle || color_invalid || !color_initialized ||
            from.bit_count != 32 || to.bit_count != 32 || to.width != width || to.height != height ||
            to.r_mask != from.r_mask || to.g_mask != from.g_mask || to.b_mask != from.b_mask || to.a_mask != from.a_mask)
            return false;
        if (spare.surface.bits != to.bits || spare.surface.owner != to.owner || spare.surface.handle != to.handle || !spare.image.image)
        {
            Submit();
            if (!Wait()) return false;
            SwapColor();
            DownloadColor();
            SwapColor();
            DropSpare();
            SwapColor();
            const bool made = MakeColor(width, height);
            SwapColor();
            if (!made) return false;
        }
        if (!CloseBatch() && !StartCommand()) return false;
        Barrier(spare.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_ASPECT_COLOR_BIT);
        VkImageCopy copy = {};
        copy.srcSubresource = copy.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        copy.extent = {unsigned(width), unsigned(height), 1};
        vkCmdCopyImage(command, color.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, spare.image.image,
                       VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
        Barrier(spare.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_ASPECT_COLOR_BIT);
        spare.surface = to;
        spare.invalid = spare.staging_current = false;
        spare.initialized = spare.dirty = true;
        spare.dither = dither;
        spare.serial = ++serials;
        for (auto &t : textures)
            if (t->surface.bits == to.bits) t->current = false;
        return FinishCommand();
    }
    void CpuAccess(const unsigned char *bits, bool write) override
    {
        if (!bits || (bits != target.bits && bits != spare.surface.bits && bits != depth.bits)) return;
        Gpu::Surface surface; surface.bits = const_cast<unsigned char *>(bits);
        Sync(surface, write);
    }
    void SyncDepth(const Gpu::Surface &s) override
    {
        Submit();
        if (s.bits == depth.bits)
        {
            DownloadDepth();
            depth_invalid = true;
        }
    }
    void Forget(unsigned owner, unsigned handle) override
    {
        if (active)
            End();
        Wait();
        for (auto &t : textures)
            if (t->surface.owner == owner && t->surface.handle == handle)
            {
                Drop(t->image);
                t->current = false;
            }
        if (target.owner == owner && target.handle == handle)
        {
            dirty = false;
            target.bits = nullptr;
            color_invalid = true;
        }
        if (depth.owner == owner && depth.handle == handle)
        {
            depth_dirty = false;
            depth_invalid = true;
        }
        for (size_t i = 0; i < kept_depths.size(); ++i)
            if (kept_depths[i].owner == owner && kept_depths[i].handle == handle)
                kept_depths.erase(kept_depths.begin() + long(i--));
        if (spare.surface.owner == owner && spare.surface.handle == handle)
            DropSpare();
    }
    void Release(const unsigned char *bits, unsigned long bytes) override
    {
        if (active)
            End();
        Wait();
        auto contains = [&](const unsigned char *p)
        { return uintptr_t(p) >= uintptr_t(bits) && uintptr_t(p) - uintptr_t(bits) < bytes; };
        for (auto &f : full_pictures)
            if (contains(f.bits)) f.bits = nullptr;
        if (contains(stand.picture)) stand = {};
        if (contains(target.bits))
        {
            dirty = false;
            target.bits = nullptr;
            color_invalid = true;
        }
        if (contains(depth.bits))
        {
            depth_dirty = false;
            depth_invalid = true;
        }
        if (contains(spare.surface.bits))
            DropSpare();
        for (auto &t : textures)
            if (contains(t->surface.bits))
            {
                Drop(t->image);
                t->current = false;
            }
    }
    void FillDepth(const Gpu::Surface &s, const int *rect, float value) override
    {
        SyncDepth(s);
        if (!s.bits || !s.bit_count || s.bit_count > 32)
            return;
        unsigned bits = s.z_bits ? s.z_bits : s.bit_count;
        if (bits > 32)
            return;
        uint64_t mask = bits == 32 ? 0xffffffffull : (1ull << bits) - 1;
        unsigned packed = unsigned(std::clamp(value, 0.0f, 1.0f) * double(mask) + 0.5),
                 stride = (s.bit_count + 7) / 8;
        int left = rect ? std::clamp(rect[0], 0, s.width) : 0,
            top = rect ? std::clamp(rect[1], 0, s.height) : 0,
            right = rect ? std::clamp(rect[2], left, s.width) : s.width,
            bottom = rect ? std::clamp(rect[3], top, s.height) : s.height;
        for (int y = top; y < bottom; ++y)
            for (int x = left; x < right; ++x)
            {
                auto *p = s.bits + y * s.pitch + x * stride;
                unsigned old = 0;
                memcpy(&old, p, stride);
                unsigned v = (old & ~unsigned(mask)) | packed;
                memcpy(p, &v, stride);
            }
    }
    void DrawGlide(unsigned primitive, const Gpu::GlideVertex *vertices, unsigned count,
                   const Gpu::GlideState &g) override
    {
        if (!active || failed || !Glide() || !vertices || !count || count > 1000000)
            return;
        if (!ContinueBatch())
            return;
        VkPrimitiveTopology topology;
        switch (primitive)
        {
        case Gpu::PointList:
            topology = VK_PRIMITIVE_TOPOLOGY_POINT_LIST;
            break;
        case Gpu::LineList:
            topology = VK_PRIMITIVE_TOPOLOGY_LINE_LIST;
            break;
        case Gpu::TriangleList:
            topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
            break;
        default:
            return;
        }
        Gpu::State state;
        state.viewport_width = width;
        state.viewport_height = height;
        state.render[7] = g.depth_mode != 0;
        state.render[14] = g.depth_mask;
        state.render[23] = (g.depth_function & 7) + 1;
        state.render[22] = 1;
        state.render[168] = (g.rgb_mask ? 7 : 0) | (g.alpha_mask ? 8 : 0);
        state.render[174] = 1;
        memcpy(state.scissor, g.clip, sizeof state.scissor);
        auto blend = [](unsigned v, bool destination)
        {
            // GR_BLEND_ to D3DBLEND_, with separate color/alpha factors.
            static const unsigned factors[] = {1, 5, 9, 7, 2, 6, 10, 8};
            if (v == 2)
                return destination ? 3u : 9u;
            if (v == 6)
                return destination ? 4u : 10u;
            if (v == 15)
                return destination ? 3u : 11u;
            return v < 8 ? factors[v] : 1u;
        };
        state.render[27] =
            !(g.rgb_source == 4 && g.rgb_destination == 0 && g.alpha_source == 4 && g.alpha_destination == 0);
        state.render[19] = blend(g.rgb_source, false);
        state.render[20] = blend(g.rgb_destination, true);
        state.render[206] = 1;
        state.render[207] = blend(g.alpha_source, false);
        state.render[208] = blend(g.alpha_destination, true);
        GlideUniforms u;
        const unsigned color[] = {g.color_function, g.color_factor, g.color_local, g.color_other};
        const unsigned alpha[] = {g.alpha_function, g.alpha_factor, g.alpha_local, g.alpha_other};
        memcpy(u.color, color, sizeof color);
        memcpy(u.alpha, alpha, sizeof alpha);
        for (unsigned i = 0; i < 2; ++i)
        {
            const auto &t = g.tmu[i];
            u.tmu_rgb[i][0] = t.rgb_function;
            u.tmu_rgb[i][1] = t.rgb_factor;
            u.tmu_rgb[i][2] = unsigned(t.rgb_invert) | (unsigned(t.alpha_invert) << 1);
            u.tmu_rgb[i][3] = t.textured && textured[i];
            u.tmu_alpha[i][0] = t.alpha_function;
            u.tmu_alpha[i][1] = t.alpha_factor;
            u.tmu_alpha[i][3] = t.mipmap != 0;
            const float w = float(std::max(t.width, 1)), h = float(std::max(t.height, 1));
            u.tex_scale[i] = {{(w >= h ? 1 : h / w) / 256, (h >= w ? 1 : w / h) / 256, t.lod_bias,
                               g.scale > 1 ? std::log2(g.scale) : 0}};
            u.detail[i] = {{float(t.detail_bias), float(t.detail_scale), t.detail_max, 0}};
            state.stage[i][13] = t.clamp_s ? 3 : 1;
            state.stage[i][14] = t.clamp_t ? 3 : 1;
            state.stage[i][16] = t.mag_bilinear ? 2 : 1;
            state.stage[i][17] = t.min_bilinear ? 2 : 1;
            state.stage[i][18] = t.mipmap ? 2 : 1;
        }
        u.constant_color = Fixed::Color(g.constant_color);
        u.constant_other = Fixed::Color(g.constant_split ? g.constant_other : g.constant_color);
        u.fog_color = Fixed::Color(g.fog_color);
        u.flags[0] = g.color_invert;
        u.flags[1] = g.alpha_invert;
        u.flags[2] = unsigned(g.chroma_key) | (unsigned(g.alpha_bit_test) << 1);
        u.flags[3] = g.chroma_value & 0xffffff;
        u.tests[0] = g.alpha_test & 7;
        u.tests[1] = g.alpha_reference & 255;
        u.tests[2] = g.fog_mode;
        u.tests[3] = g.depth_mode;
        u.depth[0] = g.depth_bias;
        for (unsigned i = 0; i < 64; ++i)
            u.fog_table[i] = float(g.fog_table[i]);
        converted.clear();
        converted.reserve(count);
        for (unsigned i = 0; i < count; ++i)
        {
            const auto &v = vertices[i];
            Vertex out;
            out.position = {{v.x * g.scale * 2 / width - 1, v.y * g.scale * 2 / height - 1, .5f, 1}};
            out.color = {{v.r, v.g, v.b, v.a}};
            out.specular[0] = v.oow;
            out.depth = v.ooz;
            out.point_size = features.largePoints ? std::clamp(g.scale, properties.limits.pointSizeRange[0],
                                                               properties.limits.pointSizeRange[1])
                                                  : 1;
            out.tex[0] = {{v.s0, v.t0, v.q0, 1}};
            out.tex[1] = {{v.s1, v.t1, v.q1, 1}};
            converted.push_back(out);
        }
        RenderVertices(topology, state, false, true, &u);
    }

  private:
    struct ShaderVertex
    {
        Fixed::Vec inputs[16];
    };
    std::vector<ShaderVertex> shader_vertices;
    std::vector<unsigned char> scratch;
    std::vector<Vertex> converted;
    std::vector<Vertex> flat_vertices;
    std::vector<unsigned> vertex_remap, vertex_epoch, index_data;
    unsigned epoch = 0;
    std::vector<unsigned char> sparse_vertices;
    std::vector<unsigned short> sparse_indices;
};
Vulkan *installed = nullptr;
} // namespace
Gpu::Backend *Install()
{
    // Register our destructor after the loader/layers initialized their globals.
    // Otherwise RADV's mapping support can shut down before vkUnmapMemory.
    static std::unique_ptr<Vulkan> backend = []
    {
        auto value = std::make_unique<Vulkan>();
        if (!value->Open())
            value.reset();
        return value;
    }();
    installed = backend.get();
    return installed;
}
bool AttachX11(void *display, unsigned long window)
{
    auto *backend = static_cast<Vulkan *>(Install());
    return backend && backend->AttachX11(display, window);
}
bool AttachScreen(unsigned width, unsigned height, const unsigned long long *layouts, unsigned count)
{
    auto *backend = static_cast<Vulkan *>(Install());
    return backend && backend->AttachScreen(width, height, {layouts, layouts + count});
}
void Detach() { if (installed) installed->Detach(); }
bool CanPresent(const unsigned char *bits)
{
    return installed && installed->CanScanout(bits);
}
void SetGamma(float gamma)
{
    if (installed) installed->SetGamma(gamma);
}
bool Present(const unsigned char *bits, int width, int height, int canvas_width, int canvas_height)
{
    return installed && installed->Present(bits, width, height, canvas_width, canvas_height);
}
bool Draw(const unsigned char *bits, const ScreenArea &area, int canvas_width, int canvas_height, ScreenBuffer &shown)
{
    return installed && installed->Draw(bits, area, canvas_width, canvas_height, shown);
}
unsigned long long PictureSerial(const unsigned char *bits) { return installed ? installed->PictureSerial(bits) : 0; }
void ReadScanout(const unsigned char *bits)
{
    if (installed) installed->ReadScreen(bits);
}
} // namespace HostVulkan
