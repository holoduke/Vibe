// Reflections in a pass of their own (2026-12-26; docs/systems/rendering.md "Reflections in a pass of their own").
// The lighting pass leaves a record per pixel that mirrors something (shaders/refl_common.glsl); after it, by compute:
//   refl_list.comp     those pixels as one tight list
//   refl_trace.comp    a ray for each and the light of what it meets into the picture (binding 48), 64 a work group: no idle
//                      threads, and none of the lighting pass's registers
// Bindings 49 (the record) and 54 (the list) of the lighting pass's set. The filter of the path without Ray Reconstruction
// (refl_denoise.cpp) reads the same record afterwards.
#include "engine/vk_engine/render/refl_trace.h"
#include "engine/vk_pipelines.h"
#include "engine/vk_initializers.h"
#include "engine/log.h"

#include <array>
#include <chrono>
#include <future>
#include <string>

namespace vibe {

namespace {

struct ReflTrace {
    VkDevice dev = VK_NULL_HANDLE;
    std::array<VkPipeline, 2> pipe{};
    std::future<std::array<VkPipeline, 2>> job;
    bool failed = false;
    VkImage rec = VK_NULL_HANDLE, dummy = VK_NULL_HANDLE;
    VmaAllocation rec_alloc = nullptr, dummy_alloc = nullptr, rays_alloc = nullptr, dummy_buf_alloc = nullptr;
    VkImageView rec_view = VK_NULL_HANDLE, dummy_view = VK_NULL_HANDLE;
    VkBuffer rays = VK_NULL_HANDLE, dummy_buf = VK_NULL_HANDLE;
    VkExtent2D ext{ 0, 0 };
};
ReflTrace g;

// (the programs are there: taken over from the build that ran beside the start-up)
bool ready() {
    if (g.job.valid() && g.job.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        g.pipe = g.job.get();
        for (VkPipeline p : g.pipe) g.failed = g.failed || !p;
        if (g.failed) log::info("[refl] the reflections' programs could not be made: the sky's gradient only");
    }
    return !g.failed && g.pipe[0] && g.pipe[1];
}

VkPipeline build(VkDevice dev, VkPipelineCache cache, VkPipelineLayout layout, const char* file) {
    VkShaderModule m = vkpipe::load_shader_module(dev, std::string(VIBE_SHADER_DIR) + "/" + file);
    if (!m) return VK_NULL_HANDLE;
    VkComputePipelineCreateInfo cci{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
    cci.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    cci.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    cci.stage.module = m;
    cci.stage.pName = "main";
    cci.layout = layout;
    VkPipeline p = VK_NULL_HANDLE;
    if (vkCreateComputePipelines(dev, cache, 1, &cci, nullptr, &p) != VK_SUCCESS) p = VK_NULL_HANDLE;
    vkDestroyShaderModule(dev, m, nullptr);
    return p;
}

bool make_image(VmaAllocator al, VkCommandBuffer cb, VkExtent2D e, VkImage& image, VmaAllocation& alloc, VkImageView& view) {
    VkImageCreateInfo ici{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ici.imageType = VK_IMAGE_TYPE_2D;
    ici.format = VK_FORMAT_R32G32B32A32_UINT;
    ici.extent = { e.width, e.height, 1 };
    ici.mipLevels = 1; ici.arrayLayers = 1;
    ici.samples = VK_SAMPLE_COUNT_1_BIT;
    ici.tiling = VK_IMAGE_TILING_OPTIMAL;
    ici.usage = VK_IMAGE_USAGE_STORAGE_BIT;
    VmaAllocationCreateInfo aci{};
    aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    if (vmaCreateImage(al, &ici, &aci, &image, &alloc, nullptr) != VK_SUCCESS) { image = VK_NULL_HANDLE; alloc = nullptr; return false; }
    VkImageViewCreateInfo vci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vci.image = image; vci.viewType = VK_IMAGE_VIEW_TYPE_2D; vci.format = ici.format;
    vci.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    if (vkCreateImageView(g.dev, &vci, nullptr, &view) != VK_SUCCESS) { view = VK_NULL_HANDLE; return false; }
    vkinit::transition_image(cb, image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL);
    return true;
}
bool make_buffer(VmaAllocator al, VkDeviceSize size, VkBuffer& b, VmaAllocation& a) {
    VkBufferCreateInfo bci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bci.size = size;
    bci.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    VmaAllocationCreateInfo aci{};
    aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    if (vmaCreateBuffer(al, &bci, &aci, &b, &a, nullptr) == VK_SUCCESS) return true;
    b = VK_NULL_HANDLE; a = nullptr;
    return false;
}
void free_sized(VmaAllocator al) {
    if (g.rec_view) vkDestroyImageView(g.dev, g.rec_view, nullptr);
    if (g.rec) vmaDestroyImage(al, g.rec, g.rec_alloc);
    if (g.rays) vmaDestroyBuffer(al, g.rays, g.rays_alloc);
    g.rec_view = VK_NULL_HANDLE; g.rec = VK_NULL_HANDLE; g.rec_alloc = nullptr;
    g.rays = VK_NULL_HANDLE; g.rays_alloc = nullptr;
    g.ext = { 0, 0 };
}

} // namespace

void refl_tr_start(VkDevice dev, VkPipelineCache cache, VkPipelineLayout layout, bool position_fetch) {
    if (g.job.valid() || g.pipe[0]) return;
    g.dev = dev;
    g.failed = false;
    g.job = std::async(std::launch::async, [=] {
        return std::array<VkPipeline, 2>{ build(dev, cache, layout, "refl_list.comp.spv"),
                                          build(dev, cache, layout, position_fetch ? "refl_trace_pf.comp.spv" : "refl_trace.comp.spv") };
    });
}

bool refl_tr_stale(VkExtent2D ext, bool enabled) {
    if (!g.dummy_view) return true;
    if (!enabled || !ready()) return g.rec != VK_NULL_HANDLE;
    return g.ext.width != ext.width || g.ext.height != ext.height;
}

void refl_tr_prepare(VmaAllocator al, VkDevice dev, VkCommandBuffer cb, VkExtent2D ext, bool enabled) {
    g.dev = dev;
    if (!g.dummy_view) {
        make_image(al, cb, { 8, 8 }, g.dummy, g.dummy_alloc, g.dummy_view);
        make_buffer(al, 64, g.dummy_buf, g.dummy_buf_alloc);
    }
    if (enabled && ready() && g.ext.width == ext.width && g.ext.height == ext.height) return;
    free_sized(al);
    if (!enabled || !ready()) return;
    if (!make_image(al, cb, ext, g.rec, g.rec_alloc, g.rec_view) ||
        !make_buffer(al, (4 + VkDeviceSize(ext.width) * ext.height) * sizeof(uint32_t), g.rays, g.rays_alloc)) {
        free_sized(al);
        g.failed = true;
        log::info("[refl] no memory for the reflections' record: the sky's gradient only");
        return;
    }
    g.ext = ext;
    log::infof("[refl] reflections in their own pass, %ux%u", ext.width, ext.height);
}

bool refl_tr_active() { return !g.failed && g.pipe[1] && g.rec_view && g.rays; }
VkImageView refl_tr_record() { return g.rec_view ? g.rec_view : g.dummy_view; }
VkBuffer refl_tr_rays() { return g.rays ? g.rays : g.dummy_buf; }

void refl_tr_reset(VkCommandBuffer cmd) {
    const uint32_t head[4] = { 256, 0, 1, 0 };      // (rows of 256 work groups, none yet; no rays: refl_common.glsl ReflRays)
    if (g.rays) vkCmdUpdateBuffer(cmd, g.rays, 0, sizeof(head), head);
}

void refl_tr_dispatch(VkCommandBuffer cmd, ReflStep step, VkPipelineLayout layout, VkDescriptorSet set, VkBuffer tiles) {
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, layout, 0, 1, &set, 0, nullptr);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, g.pipe[size_t(step)]);
    if (step == ReflStep::Trace) vkCmdDispatchIndirect(cmd, g.rays, 0);
    else vkCmdDispatchIndirect(cmd, tiles, 16);      // (filter_tiles.glsl: the tiles with reflections)
}

void refl_tr_destroy(VkDevice dev, VmaAllocator al) {
    if (!g.dev) g.dev = dev;
    ready();
    if (g.job.valid()) { g.pipe = g.job.get(); }
    free_sized(al);
    if (g.dummy_view) vkDestroyImageView(dev, g.dummy_view, nullptr);
    if (g.dummy) vmaDestroyImage(al, g.dummy, g.dummy_alloc);
    if (g.dummy_buf) vmaDestroyBuffer(al, g.dummy_buf, g.dummy_buf_alloc);
    g.dummy_view = VK_NULL_HANDLE; g.dummy = VK_NULL_HANDLE; g.dummy_alloc = nullptr;
    g.dummy_buf = VK_NULL_HANDLE; g.dummy_buf_alloc = nullptr;
    for (VkPipeline& p : g.pipe) { if (p) vkDestroyPipeline(dev, p, nullptr); p = VK_NULL_HANDLE; }
    g.failed = false;
}

} // namespace vibe
