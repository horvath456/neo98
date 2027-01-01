// SPDX-License-Identifier: GPL-2.0-or-later
// Included by host_vulkan.cpp. Where the picture of the guest goes without a
// readback: an X11 window (Desktop) or buffers the screen shows as they are
// (Buffers, neo98-kms). Both share the renderer's queue and command fence. A
// semaphore per swapchain image stays alive until reacquire.
#pragma once
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <vulkan/vulkan_win32.h>
#else
#include <X11/Xlib.h>
#include <linux/dma-buf.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <vulkan/vulkan_xlib.h>
#endif
#undef None
#undef Status
namespace HostVulkan::Presentation
{
// The pass that draws the guest's picture into an image of the screen.
class Painter
{
  protected:
    VkInstance instance = VK_NULL_HANDLE;
    VkPhysicalDevice physical = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;
    VkQueue queue = VK_NULL_HANDLE;
    unsigned family = 0;
    VkRenderPass pass = VK_NULL_HANDLE;
    VkPipeline pipeline = VK_NULL_HANDLE;
    VkPipelineLayout layout = VK_NULL_HANDLE;
    VkDescriptorSetLayout descriptors = VK_NULL_HANDLE;
    VkDescriptorPool pool = VK_NULL_HANDLE;
    // What a pass changes while the GPU may still run those before it. The
    // renderer has three batches at most; one more, because the image of the
    // screen is asked for before the oldest of them is waited for.
    static constexpr unsigned Turns = 4;
    VkDescriptorSet sets[Turns] = {};
    unsigned turn = 0;
    VkSampler sampler = VK_NULL_HANDLE;
    std::vector<VkImageView> views;
    std::vector<VkFramebuffer> frames;
    VkExtent2D extent{};
    unsigned index = 0;
    bool Good(VkResult result, const char *operation)
    {
        if (result == VK_SUCCESS) return true;
        fprintf(stderr, "Vulkan presentation %s: %d\n", operation, result);
        return false;
    }
    void DropFrames()
    {
        for (auto f : frames) vkDestroyFramebuffer(device, f, nullptr);
        for (auto v : views) vkDestroyImageView(device, v, nullptr);
        frames.clear(); views.clear();
        if (pipeline) vkDestroyPipeline(device, pipeline, nullptr);
        if (pass) vkDestroyRenderPass(device, pass, nullptr);
        pipeline = VK_NULL_HANDLE; pass = VK_NULL_HANDLE;
    }
    bool MakePass(VkFormat format, VkImageLayout final_layout)
    {
        VkAttachmentDescription attachment{};
        attachment.format = format; attachment.samples = VK_SAMPLE_COUNT_1_BIT;
        attachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR; attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        attachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        attachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        attachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED; attachment.finalLayout = final_layout;
        VkAttachmentReference reference{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
        VkSubpassDescription sub{}; sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        sub.colorAttachmentCount = 1; sub.pColorAttachments = &reference;
        VkSubpassDependency dependency{};
        dependency.srcSubpass = VK_SUBPASS_EXTERNAL; dependency.dstSubpass = 0;
        dependency.srcStageMask = dependency.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        dependency.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        VkRenderPassCreateInfo rp{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
        rp.attachmentCount = 1; rp.pAttachments = &attachment; rp.subpassCount = 1; rp.pSubpasses = &sub;
        rp.dependencyCount = 1; rp.pDependencies = &dependency;
        if (!Good(vkCreateRenderPass(device, &rp, nullptr, &pass), "render pass")) return false;
        VkShaderModule shaders[2]{};
        VkShaderModuleCreateInfo sm{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        sm.codeSize = sizeof Vulkan_present_vert; sm.pCode = Vulkan_present_vert;
        if (!Good(vkCreateShaderModule(device, &sm, nullptr, &shaders[0]), "vertex shader")) return false;
        sm.codeSize = sizeof Vulkan_present_frag; sm.pCode = Vulkan_present_frag;
        if (!Good(vkCreateShaderModule(device, &sm, nullptr, &shaders[1]), "fragment shader"))
        { vkDestroyShaderModule(device, shaders[0], nullptr); return false; }
        VkPipelineShaderStageCreateInfo stages[2]{};
        for (unsigned i = 0; i < 2; ++i) {
            stages[i].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
            stages[i].stage = i ? VK_SHADER_STAGE_FRAGMENT_BIT : VK_SHADER_STAGE_VERTEX_BIT;
            stages[i].module = shaders[i]; stages[i].pName = "main";
        }
        VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
        ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
        vp.viewportCount = vp.scissorCount = 1;
        VkPipelineRasterizationStateCreateInfo raster{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
        raster.polygonMode = VK_POLYGON_MODE_FILL; raster.lineWidth = 1;
        VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
        ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
        VkPipelineColorBlendAttachmentState blend{}; blend.colorWriteMask = 15;
        VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
        cb.attachmentCount = 1; cb.pAttachments = &blend;
        VkDynamicState values[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
        VkPipelineDynamicStateCreateInfo dy{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
        dy.dynamicStateCount = 2; dy.pDynamicStates = values;
        VkGraphicsPipelineCreateInfo pi{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
        pi.stageCount = 2; pi.pStages = stages; pi.pVertexInputState = &vi; pi.pInputAssemblyState = &ia;
        pi.pViewportState = &vp; pi.pRasterizationState = &raster; pi.pMultisampleState = &ms;
        pi.pColorBlendState = &cb; pi.pDynamicState = &dy; pi.layout = layout; pi.renderPass = pass;
        const bool made = Good(vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &pi, nullptr, &pipeline), "pipeline");
        for (auto shader : shaders) vkDestroyShaderModule(device, shader, nullptr);
        return made;
    }
    bool AddFrame(VkImage image, VkFormat format)
    {
        VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        view.image = image; view.viewType = VK_IMAGE_VIEW_TYPE_2D; view.format = format;
        view.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        views.push_back(VK_NULL_HANDLE);
        if (!Good(vkCreateImageView(device, &view, nullptr, &views.back()), "image view")) return false;
        VkFramebufferCreateInfo fb{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
        fb.renderPass = pass; fb.attachmentCount = 1; fb.pAttachments = &views.back();
        fb.width = extent.width; fb.height = extent.height; fb.layers = 1;
        frames.push_back(VK_NULL_HANDLE);
        return Good(vkCreateFramebuffer(device, &fb, nullptr, &frames.back()), "framebuffer");
    }
    bool MakeLayout()
    {
        VkDescriptorSetLayoutBinding binding{0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
        VkDescriptorSetLayoutCreateInfo dl{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        dl.bindingCount = 1; dl.pBindings = &binding;
        if (!Good(vkCreateDescriptorSetLayout(device, &dl, nullptr, &descriptors), "descriptor layout")) return false;
        VkPushConstantRange constants{VK_SHADER_STAGE_FRAGMENT_BIT, 0, 32};
        VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        pl.setLayoutCount = 1; pl.pSetLayouts = &descriptors; pl.pushConstantRangeCount = 1; pl.pPushConstantRanges = &constants;
        if (!Good(vkCreatePipelineLayout(device, &pl, nullptr, &layout), "pipeline layout")) return false;
        VkDescriptorPoolSize size{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, Turns};
        VkDescriptorPoolCreateInfo dp{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        dp.maxSets = Turns; dp.poolSizeCount = 1; dp.pPoolSizes = &size;
        if (!Good(vkCreateDescriptorPool(device, &dp, nullptr, &pool), "descriptor pool")) return false;
        VkDescriptorSetAllocateInfo ds{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        VkDescriptorSetLayout layouts[Turns];
        std::fill(std::begin(layouts), std::end(layouts), descriptors);
        ds.descriptorPool = pool; ds.descriptorSetCount = Turns; ds.pSetLayouts = layouts;
        if (!Good(vkAllocateDescriptorSets(device, &ds, sets), "descriptor set")) return false;
        VkSamplerCreateInfo sp{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        sp.magFilter = sp.minFilter = VK_FILTER_NEAREST;
        sp.addressModeU = sp.addressModeV = sp.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        return Good(vkCreateSampler(device, &sp, nullptr, &sampler), "sampler");
    }
    void Paint(VkCommandBuffer command, VkImageView source, const VkViewport &viewport, const unsigned *maximum)
    {
        const VkDescriptorSet set = sets[turn];
        VkDescriptorImageInfo image{sampler, source, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        write.dstSet = set; write.descriptorCount = 1; write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        write.pImageInfo = &image;
        vkUpdateDescriptorSets(device, 1, &write, 0, nullptr);
        VkClearValue clear{}; clear.color.float32[3] = 1;
        VkRenderPassBeginInfo rp{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
        rp.renderPass = pass; rp.framebuffer = frames[index]; rp.renderArea.extent = extent;
        rp.clearValueCount = 1; rp.pClearValues = &clear;
        vkCmdBeginRenderPass(command, &rp, VK_SUBPASS_CONTENTS_INLINE);
        VkRect2D scissor{{0, 0}, extent};
        vkCmdSetViewport(command, 0, 1, &viewport); vkCmdSetScissor(command, 0, 1, &scissor);
        vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
        vkCmdBindDescriptorSets(command, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 0, 1, &set, 0, nullptr);
        vkCmdPushConstants(command, layout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, 32, maximum);
        vkCmdDraw(command, 3, 1, 0, 0);
        vkCmdEndRenderPass(command);
    }
  public:
    virtual ~Painter()
    {
        if (!device) return;
        DropFrames();
        if (sampler) vkDestroySampler(device, sampler, nullptr);
        if (pool) vkDestroyDescriptorPool(device, pool, nullptr);
        if (layout) vkDestroyPipelineLayout(device, layout, nullptr);
        if (descriptors) vkDestroyDescriptorSetLayout(device, descriptors, nullptr);
    }
};
class Desktop final : public Painter
{
    VkSurfaceKHR surface = VK_NULL_HANDLE;
    VkSwapchainKHR swapchain = VK_NULL_HANDLE;
    VkSemaphore acquired[Turns] = {};
    std::vector<VkSemaphore> finished;
    void DropSwapchain()
    {
        if (!device) return;
        vkQueueWaitIdle(queue);
        DropFrames();
        for (auto s : finished) vkDestroySemaphore(device, s, nullptr);
        finished.clear();
        if (swapchain) vkDestroySwapchainKHR(device, swapchain, nullptr);
        swapchain = VK_NULL_HANDLE;
    }
    bool MakeSwapchain(int w, int h)
    {
        DropSwapchain();
        VkSurfaceCapabilitiesKHR caps{};
        if (!Good(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(physical, surface, &caps), "capabilities")) return false;
        extent = caps.currentExtent;
        if (extent.width == UINT32_MAX)
            extent = {std::clamp(unsigned(w), caps.minImageExtent.width, caps.maxImageExtent.width),
                      std::clamp(unsigned(h), caps.minImageExtent.height, caps.maxImageExtent.height)};
        if (!extent.width || !extent.height) return false;
        unsigned count = 0;
        vkGetPhysicalDeviceSurfaceFormatsKHR(physical, surface, &count, nullptr);
        std::vector<VkSurfaceFormatKHR> formats(count);
        vkGetPhysicalDeviceSurfaceFormatsKHR(physical, surface, &count, formats.data());
        auto format = std::find_if(formats.begin(), formats.end(), [](auto f) {
            return (f.format == VK_FORMAT_B8G8R8A8_UNORM || f.format == VK_FORMAT_R8G8B8A8_UNORM) &&
                    f.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
        });
        if (format == formats.end() || !(caps.supportedUsageFlags & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT)) return false;
        vkGetPhysicalDeviceSurfacePresentModesKHR(physical, surface, &count, nullptr);
        std::vector<VkPresentModeKHR> modes(count);
        vkGetPhysicalDeviceSurfacePresentModesKHR(physical, surface, &count, modes.data());
        VkPresentModeKHR mode = VK_PRESENT_MODE_FIFO_KHR;
        for (auto preferred : {VK_PRESENT_MODE_MAILBOX_KHR, VK_PRESENT_MODE_IMMEDIATE_KHR})
            if (std::find(modes.begin(), modes.end(), preferred) != modes.end()) mode = preferred;
        VkSwapchainCreateInfoKHR info{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
        info.surface = surface;
        info.minImageCount = std::max(3u, caps.minImageCount);
        if (caps.maxImageCount) info.minImageCount = std::min(info.minImageCount, caps.maxImageCount);
        info.imageFormat = format->format; info.imageColorSpace = format->colorSpace;
        info.imageExtent = extent; info.imageArrayLayers = 1;
        info.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
        info.preTransform = caps.currentTransform;
        info.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
        if (!(caps.supportedCompositeAlpha & info.compositeAlpha))
            info.compositeAlpha = VkCompositeAlphaFlagBitsKHR(caps.supportedCompositeAlpha & -caps.supportedCompositeAlpha);
        info.presentMode = mode; info.clipped = VK_TRUE;
        if (!Good(vkCreateSwapchainKHR(device, &info, nullptr, &swapchain), "swapchain")) return false;
        if (!MakePass(format->format, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR)) return false;
        vkGetSwapchainImagesKHR(device, swapchain, &count, nullptr);
        std::vector<VkImage> images(count);
        vkGetSwapchainImagesKHR(device, swapchain, &count, images.data());
        finished.resize(count);
        for (unsigned i = 0; i < count; ++i) {
            if (!AddFrame(images[i], format->format)) return false;
            VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
            if (!Good(vkCreateSemaphore(device, &si, nullptr, &finished[i]), "semaphore")) return false;
        }
        fprintf(stderr, "NEO98 Vulkan direct presentation %ux%u mode=%u\n", extent.width, extent.height, mode);
        return true;
    }
  public:
#ifdef _WIN32
    HWND hwnd = nullptr;
    bool Open(VkInstance, VkPhysicalDevice, VkDevice, VkQueue, unsigned, void *, unsigned long)
    {
        return false;
    }
#else
    bool Open(VkInstance inst, VkPhysicalDevice phys, VkDevice dev, VkQueue q, unsigned fam, void *display, unsigned long window)
    {
        instance = inst; physical = phys; device = dev; queue = q; family = fam;
        VkXlibSurfaceCreateInfoKHR info{VK_STRUCTURE_TYPE_XLIB_SURFACE_CREATE_INFO_KHR};
        info.dpy = static_cast<Display *>(display); info.window = window;
        if (!Good(vkCreateXlibSurfaceKHR(instance, &info, nullptr, &surface), "surface")) return false;
        VkBool32 supported = VK_FALSE;
        if (!Good(vkGetPhysicalDeviceSurfaceSupportKHR(physical, family, surface, &supported), "queue") || !supported) return false;
        if (!MakeLayout()) return false;
        VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        for (auto &semaphore : acquired)
            if (!Good(vkCreateSemaphore(device, &si, nullptr, &semaphore), "acquire semaphore")) return false;
        return true;
    }
#endif
    ~Desktop()
    {
        DropSwapchain();
        for (auto semaphore : acquired)
            if (device && semaphore) vkDestroySemaphore(device, semaphore, nullptr);
        if (surface) vkDestroySurfaceKHR(instance, surface, nullptr);
    }
    bool Acquire(int w, int h)
    {
#ifdef _WIN32
        if (hwnd)
        {
            RECT rc{};
            if (!GetClientRect(hwnd, &rc) || rc.right <= rc.left || rc.bottom <= rc.top)
                return false;
            w = int(rc.right - rc.left);
            h = int(rc.bottom - rc.top);
        }
#endif
        if (w <= 0 || h <= 0) return false;
        if ((!swapchain || extent.width != unsigned(w) || extent.height != unsigned(h)) && !MakeSwapchain(w, h)) return false;
        const unsigned next = (turn + 1) % Turns;
        auto result = vkAcquireNextImageKHR(device, swapchain, UINT64_MAX, acquired[next], VK_NULL_HANDLE, &index);
        if (result == VK_ERROR_OUT_OF_DATE_KHR) {
            if (!MakeSwapchain(w, h)) return false;
            result = vkAcquireNextImageKHR(device, swapchain, UINT64_MAX, acquired[next], VK_NULL_HANDLE, &index);
        }
        if (result != VK_SUBOPTIMAL_KHR && !Good(result, "acquire")) return false;
        turn = next;
        return true;
    }
    void Record(VkCommandBuffer command, VkImageView source, int w, int h, const unsigned *maximum)
    {
        const float scale = std::min(float(extent.width) / w, float(extent.height) / h);
        Paint(command, source, {std::floor((extent.width - w * scale) / 2),
                                std::floor((extent.height - h * scale) / 2), w * scale, h * scale, 0, 1}, maximum);
    }
    VkSemaphore Available() const { return acquired[turn]; }
    VkSemaphore Finished() const { return finished[index]; }
    bool Present()
    {
        auto semaphore = Finished();
        VkPresentInfoKHR info{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
        info.waitSemaphoreCount = 1; info.pWaitSemaphores = &semaphore;
        info.swapchainCount = 1; info.pSwapchains = &swapchain; info.pImageIndices = &index;
        const auto result = vkQueuePresentKHR(queue, &info);
        if (result == VK_ERROR_OUT_OF_DATE_KHR || result == VK_SUBOPTIMAL_KHR) { DropSwapchain(); return true; }
        return Good(result, "present");
    }
};
// Two pictures of the screen's size in memory the display engine reads: the
// one it shows and the one that is drawn. They leave as dmabufs (XRGB8888);
// the fence of the drawing goes into the buffer, so the flip waits for the
// GPU and nobody else does.
#ifdef _WIN32
class Buffers final : public Painter
{
  public:
    static constexpr const char *InstanceExtensions[] = {"__neo98_no_dmabuf__"};
    static constexpr const char *DeviceExtensions[] = {"__neo98_no_dmabuf__"};
    bool Open(VkInstance, VkPhysicalDevice, VkDevice, VkQueue, unsigned, unsigned, unsigned,
              const std::vector<uint64_t> &, bool) { return false; }
    void Next() {}
    void Record(VkCommandBuffer, VkImageView, const VkViewport &, const unsigned *) {}
    VkSemaphore Finished() const { return VK_NULL_HANDLE; }
    bool Take(ScreenBuffer &, bool &) { return false; }
};
#else
class Buffers final : public Painter
{
    struct Picture
    {
        VkImage image = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        VkSemaphore drawn = VK_NULL_HANDLE;
        ScreenBuffer buffer;
    };
    static constexpr VkFormat Format = VK_FORMAT_B8G8R8A8_UNORM;
    Picture pictures[2];
    PFN_vkGetMemoryFdKHR get_memory = nullptr;
    PFN_vkGetSemaphoreFdKHR get_semaphore = nullptr;
    PFN_vkGetImageDrmFormatModifierPropertiesEXT get_modifier = nullptr;
    uint32_t outside = VK_QUEUE_FAMILY_EXTERNAL;

    // Of the layouts the screen shows, those this GPU draws into and hands
    // out in one piece.
    std::vector<uint64_t> Usable(const std::vector<uint64_t> &shown) const
    {
        const auto formats = PFN_vkGetPhysicalDeviceFormatProperties2KHR(vkGetInstanceProcAddr(instance, "vkGetPhysicalDeviceFormatProperties2KHR"));
        const auto images = PFN_vkGetPhysicalDeviceImageFormatProperties2KHR(vkGetInstanceProcAddr(instance, "vkGetPhysicalDeviceImageFormatProperties2KHR"));
        if (!formats || !images) return {};
        VkDrmFormatModifierPropertiesListEXT list{VK_STRUCTURE_TYPE_DRM_FORMAT_MODIFIER_PROPERTIES_LIST_EXT};
        VkFormatProperties2 properties{VK_STRUCTURE_TYPE_FORMAT_PROPERTIES_2, &list};
        formats(physical, Format, &properties);
        std::vector<VkDrmFormatModifierPropertiesEXT> known(list.drmFormatModifierCount);
        list.pDrmFormatModifierProperties = known.data();
        formats(physical, Format, &properties);
        std::vector<uint64_t> usable;
        for (const auto &k : known)
        {
            if (k.drmFormatModifierPlaneCount != 1 || !(k.drmFormatModifierTilingFeatures & VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT) ||
                std::find(shown.begin(), shown.end(), k.drmFormatModifier) == shown.end()) continue;
            VkPhysicalDeviceImageDrmFormatModifierInfoEXT layout{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_IMAGE_DRM_FORMAT_MODIFIER_INFO_EXT};
            layout.drmFormatModifier = k.drmFormatModifier; layout.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
            VkPhysicalDeviceExternalImageFormatInfo external{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_IMAGE_FORMAT_INFO, &layout,
                                                             VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT};
            VkPhysicalDeviceImageFormatInfo2 info{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_IMAGE_FORMAT_INFO_2, &external};
            info.format = Format; info.type = VK_IMAGE_TYPE_2D; info.tiling = VK_IMAGE_TILING_DRM_FORMAT_MODIFIER_EXT;
            info.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
            VkExternalImageFormatProperties handed{VK_STRUCTURE_TYPE_EXTERNAL_IMAGE_FORMAT_PROPERTIES};
            VkImageFormatProperties2 limits{VK_STRUCTURE_TYPE_IMAGE_FORMAT_PROPERTIES_2, &handed};
            if (images(physical, &info, &limits) == VK_SUCCESS && limits.imageFormatProperties.maxExtent.width >= extent.width &&
                limits.imageFormatProperties.maxExtent.height >= extent.height &&
                (handed.externalMemoryProperties.externalMemoryFeatures & VK_EXTERNAL_MEMORY_FEATURE_EXPORTABLE_BIT))
                usable.push_back(k.drmFormatModifier);
        }
        return usable;
    }
    bool Make(Picture &p, const std::vector<uint64_t> &layouts)
    {
        VkImageDrmFormatModifierListCreateInfoEXT list{VK_STRUCTURE_TYPE_IMAGE_DRM_FORMAT_MODIFIER_LIST_CREATE_INFO_EXT};
        list.drmFormatModifierCount = unsigned(layouts.size()); list.pDrmFormatModifiers = layouts.data();
        VkExternalMemoryImageCreateInfo external{VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO, &list,
                                                 VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT};
        VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, &external};
        info.imageType = VK_IMAGE_TYPE_2D; info.format = Format; info.extent = {extent.width, extent.height, 1};
        info.mipLevels = info.arrayLayers = 1; info.samples = VK_SAMPLE_COUNT_1_BIT;
        info.tiling = VK_IMAGE_TILING_DRM_FORMAT_MODIFIER_EXT; info.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
        if (!Good(vkCreateImage(device, &info, nullptr, &p.image), "screen image")) return false;
        VkMemoryRequirements needs;
        vkGetImageMemoryRequirements(device, p.image, &needs);
        VkPhysicalDeviceMemoryProperties memory;
        vkGetPhysicalDeviceMemoryProperties(physical, &memory);
        unsigned type = 0;
        while (type < memory.memoryTypeCount && !((needs.memoryTypeBits >> type & 1) &&
               (memory.memoryTypes[type].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT))) ++type;
        if (type == memory.memoryTypeCount) return false;
        VkMemoryDedicatedAllocateInfo dedicated{VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO, nullptr, p.image};
        VkExportMemoryAllocateInfo exported{VK_STRUCTURE_TYPE_EXPORT_MEMORY_ALLOCATE_INFO, &dedicated,
                                            VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT};
        VkMemoryAllocateInfo allocation{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, &exported, needs.size, type};
        if (!Good(vkAllocateMemory(device, &allocation, nullptr, &p.memory), "screen memory") ||
            !Good(vkBindImageMemory(device, p.image, p.memory, 0), "screen memory")) return false;
        VkMemoryGetFdInfoKHR get{VK_STRUCTURE_TYPE_MEMORY_GET_FD_INFO_KHR, nullptr, p.memory, VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT};
        if (!Good(get_memory(device, &get, &p.buffer.fd), "screen buffer")) return false;
        VkImageDrmFormatModifierPropertiesEXT chosen{VK_STRUCTURE_TYPE_IMAGE_DRM_FORMAT_MODIFIER_PROPERTIES_EXT};
        if (!Good(get_modifier(device, p.image, &chosen), "screen layout")) return false;
        const VkImageSubresource plane{VK_IMAGE_ASPECT_MEMORY_PLANE_0_BIT_EXT, 0, 0};
        VkSubresourceLayout rows;
        vkGetImageSubresourceLayout(device, p.image, &plane, &rows);
        p.buffer.offset = unsigned(rows.offset); p.buffer.stride = unsigned(rows.rowPitch);
        p.buffer.width = extent.width; p.buffer.height = extent.height;
        p.buffer.modifier = chosen.drmFormatModifier;
        VkExportSemaphoreCreateInfo fence{VK_STRUCTURE_TYPE_EXPORT_SEMAPHORE_CREATE_INFO, nullptr, VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_SYNC_FD_BIT};
        VkSemaphoreCreateInfo semaphore{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO, &fence};
        return Good(vkCreateSemaphore(device, &semaphore, nullptr, &p.drawn), "screen semaphore") && AddFrame(p.image, Format);
    }

  public:
    // What Open needs beyond Vulkan 1.0.
    static constexpr const char *InstanceExtensions[] = {
        VK_KHR_GET_PHYSICAL_DEVICE_PROPERTIES_2_EXTENSION_NAME, VK_KHR_EXTERNAL_MEMORY_CAPABILITIES_EXTENSION_NAME,
        VK_KHR_EXTERNAL_SEMAPHORE_CAPABILITIES_EXTENSION_NAME};
    static constexpr const char *DeviceExtensions[] = {
        VK_KHR_EXTERNAL_MEMORY_EXTENSION_NAME, VK_KHR_EXTERNAL_MEMORY_FD_EXTENSION_NAME, VK_EXT_EXTERNAL_MEMORY_DMA_BUF_EXTENSION_NAME,
        VK_EXT_IMAGE_DRM_FORMAT_MODIFIER_EXTENSION_NAME, VK_KHR_IMAGE_FORMAT_LIST_EXTENSION_NAME, VK_KHR_BIND_MEMORY_2_EXTENSION_NAME,
        VK_KHR_SAMPLER_YCBCR_CONVERSION_EXTENSION_NAME, VK_KHR_MAINTENANCE_1_EXTENSION_NAME, VK_KHR_GET_MEMORY_REQUIREMENTS_2_EXTENSION_NAME,
        VK_KHR_DEDICATED_ALLOCATION_EXTENSION_NAME, VK_KHR_EXTERNAL_SEMAPHORE_EXTENSION_NAME, VK_KHR_EXTERNAL_SEMAPHORE_FD_EXTENSION_NAME};

    bool Open(VkInstance inst, VkPhysicalDevice phys, VkDevice dev, VkQueue q, unsigned fam, unsigned w, unsigned h,
              const std::vector<uint64_t> &shown, bool foreign)
    {
        instance = inst; physical = phys; device = dev; queue = q; family = fam;
        extent = {w, h};
        if (foreign) outside = VK_QUEUE_FAMILY_FOREIGN_EXT;
        get_memory = PFN_vkGetMemoryFdKHR(vkGetDeviceProcAddr(device, "vkGetMemoryFdKHR"));
        get_semaphore = PFN_vkGetSemaphoreFdKHR(vkGetDeviceProcAddr(device, "vkGetSemaphoreFdKHR"));
        get_modifier = PFN_vkGetImageDrmFormatModifierPropertiesEXT(vkGetDeviceProcAddr(device, "vkGetImageDrmFormatModifierPropertiesEXT"));
        if (!get_memory || !get_semaphore || !get_modifier) return false;
        VkPhysicalDeviceExternalSemaphoreInfo kind{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_SEMAPHORE_INFO, nullptr, VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_SYNC_FD_BIT};
        VkExternalSemaphoreProperties fences{VK_STRUCTURE_TYPE_EXTERNAL_SEMAPHORE_PROPERTIES};
        const auto semaphores = PFN_vkGetPhysicalDeviceExternalSemaphorePropertiesKHR(
            vkGetInstanceProcAddr(instance, "vkGetPhysicalDeviceExternalSemaphorePropertiesKHR"));
        if (semaphores) semaphores(physical, &kind, &fences);
        if (!(fences.externalSemaphoreFeatures & VK_EXTERNAL_SEMAPHORE_FEATURE_EXPORTABLE_BIT)) return false;
        const auto layouts = Usable(shown);
        if (layouts.empty())
        {
            fprintf(stderr, "Vulkan presentation: the GPU draws into none of the screen's %zu layouts\n", shown.size());
            return false;
        }
        if (!MakeLayout() || !MakePass(Format, VK_IMAGE_LAYOUT_GENERAL)) return false;
        for (auto &p : pictures) if (!Make(p, layouts)) return false;
        fprintf(stderr, "NEO98 Vulkan direct presentation %ux%u layout=%llx\n", w, h, pictures[0].buffer.modifier);
        return true;
    }
    ~Buffers() override
    {
        if (!device) return;
        vkQueueWaitIdle(queue);
        DropFrames();
        for (auto &p : pictures)
        {
            if (p.drawn) vkDestroySemaphore(device, p.drawn, nullptr);
            if (p.image) vkDestroyImage(device, p.image, nullptr);
            if (p.memory) vkFreeMemory(device, p.memory, nullptr);
            if (p.buffer.fd >= 0) close(p.buffer.fd);
        }
    }
    // The picture the screen does not show is the next one to draw.
    void Next() { index ^= 1; turn = (turn + 1) % Turns; }
    // Draws it anew: `area` of it is the
    // guest's, the rest black.
    void Record(VkCommandBuffer command, VkImageView source, const VkViewport &area, const unsigned *maximum)
    {
        Paint(command, source, area, maximum);
        VkImageMemoryBarrier out{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        out.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        out.oldLayout = out.newLayout = VK_IMAGE_LAYOUT_GENERAL;
        out.srcQueueFamilyIndex = family; out.dstQueueFamilyIndex = outside;
        out.image = pictures[index].image; out.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vkCmdPipelineBarrier(command, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0,
                             0, nullptr, 0, nullptr, 1, &out);
    }
    VkSemaphore Finished() const { return pictures[index].drawn; }
    // After the submission. fenced: the buffer itself knows when it is
    // drawn; otherwise the caller waits before it shows it.
    bool Take(ScreenBuffer &shown, bool &fenced)
    {
        auto &p = pictures[index];
        VkSemaphoreGetFdInfoKHR get{VK_STRUCTURE_TYPE_SEMAPHORE_GET_FD_INFO_KHR, nullptr, p.drawn, VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_SYNC_FD_BIT};
        int fence = -1;
        if (!Good(get_semaphore(device, &get, &fence), "screen fence")) return false;
        // -1: drawn already.
        fenced = fence < 0;
        if (fence >= 0)
        {
            struct { uint32_t flags; int32_t fd; } sync{DMA_BUF_SYNC_WRITE, fence};
            fenced = !ioctl(p.buffer.fd, _IOW(DMA_BUF_BASE, 3, sync), &sync);   // DMA_BUF_IOCTL_IMPORT_SYNC_FILE, Linux 6.0
            close(fence);
        }
        shown = p.buffer;
        return true;
    }
};
#endif
}
