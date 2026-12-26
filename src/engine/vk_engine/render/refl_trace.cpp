// Reflections in a pass of their own (2026-12-26; docs/systems/rendering.md "Reflections in a pass of their own").
// The lighting pass leaves a record per pixel that mirrors something (shaders/refl_common.glsl); after it, by compute:
//   refl_list.comp     those pixels as one tight list
//   refl_trace.comp    a ray for each and the light of what it meets into the picture (binding 48), 64 a work group: no idle
//                      threads, and none of the lighting pass's registers. A card that sorts its threads (g_rt.reorder) runs the
//                      same text as a ray generation program: they are regrouped by the place their ray met before it is lit
// Bindings 49 (the record) and 54 (the list) of the lighting pass's set. The filter of the path without Ray Reconstruction
// (refl_denoise.cpp) reads the same record afterwards.
#include "engine/vk_engine/render/refl_trace.h"
#include "engine/vk_engine/internal.h"
#include "engine/vk_pipelines.h"
#include "engine/vk_initializers.h"
#include "engine/log.h"

#include <array>
#include <chrono>
#include <cstring>
#include <future>
#include <string>

namespace vibe {

namespace {

struct ReflTrace {
    VkDevice dev = VK_NULL_HANDLE;
    std::array<VkPipeline, 3> pipe{};      // (the list; the rays by compute; the rays sorted - one of the two is null)
    std::future<std::array<VkPipeline, 3>> job;
    bool failed = false;
    VkImage rec = VK_NULL_HANDLE, dummy = VK_NULL_HANDLE;
    VmaAllocation rec_alloc = nullptr, dummy_alloc = nullptr, rays_alloc = nullptr, dummy_buf_alloc = nullptr;
    VkImageView rec_view = VK_NULL_HANDLE, dummy_view = VK_NULL_HANDLE;
    VkBuffer rays = VK_NULL_HANDLE, dummy_buf = VK_NULL_HANDLE;
    VkExtent2D ext{ 0, 0 };
    // (a card that sorts: the rays from a ray generation program; its shader binding table has that one entry)
    VkBuffer table = VK_NULL_HANDLE;
    VmaAllocation table_alloc = nullptr;
    VkStridedDeviceAddressRegionKHR raygen{};
    VkDeviceAddress rays_at = 0;
    PFN_vkCreateRayTracingPipelinesKHR create_rt = nullptr;
    PFN_vkGetRayTracingShaderGroupHandlesKHR handles = nullptr;
    PFN_vkCmdTraceRaysIndirectKHR trace_rays = nullptr;
};
ReflTrace g;

// (the programs are there: taken over from the build that ran beside the start-up)
bool ready() {
    if (g.job.valid() && g.job.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        g.pipe = g.job.get();
        g.failed = !g.pipe[0] || (!g.pipe[1] && !g.pipe[2]);
        if (g.failed) log::info("[refl] the reflections' programs could not be made: the sky's gradient only");
    }
    return !g.failed && g.pipe[0];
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

VkPipeline build_sorted(VkDevice dev, VkPipelineCache cache, VkPipelineLayout layout, const char* file) {
    VkShaderModule m = vkpipe::load_shader_module(dev, std::string(VIBE_SHADER_DIR) + "/" + file);
    if (!m) return VK_NULL_HANDLE;
    VkPipelineShaderStageCreateInfo stage{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
    stage.stage = VK_SHADER_STAGE_RAYGEN_BIT_KHR; stage.module = m; stage.pName = "main";
    VkRayTracingShaderGroupCreateInfoKHR group{VK_STRUCTURE_TYPE_RAY_TRACING_SHADER_GROUP_CREATE_INFO_KHR};
    group.type = VK_RAY_TRACING_SHADER_GROUP_TYPE_GENERAL_KHR;
    group.generalShader = 0; group.closestHitShader = group.anyHitShader = group.intersectionShader = VK_SHADER_UNUSED_KHR;
    VkRayTracingPipelineCreateInfoKHR ci{VK_STRUCTURE_TYPE_RAY_TRACING_PIPELINE_CREATE_INFO_KHR};
    ci.stageCount = 1; ci.pStages = &stage; ci.groupCount = 1; ci.pGroups = &group;
    ci.maxPipelineRayRecursionDepth = 1;
    ci.layout = layout;
    VkPipeline p = VK_NULL_HANDLE;
    if (g.create_rt(dev, VK_NULL_HANDLE, cache, 1, &ci, nullptr, &p) != VK_SUCCESS) p = VK_NULL_HANDLE;
    vkDestroyShaderModule(dev, m, nullptr);
    return p;
}

VkDeviceAddress address(VkBuffer b) {
    VkBufferDeviceAddressInfo i{VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO};
    i.buffer = b;
    return vkGetBufferDeviceAddress(g.dev, &i);
}
bool make_table(VmaAllocator al) {
    uint8_t handle[64];
    if (g.handles(g.dev, g.pipe[2], 0, 1, 32, handle) != VK_SUCCESS) return false;      // (shaderGroupHandleSize is 32 by the specification)
    VkBufferCreateInfo bci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bci.size = 64;
    bci.usage = VK_BUFFER_USAGE_SHADER_BINDING_TABLE_BIT_KHR | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
    VmaAllocationCreateInfo aci{};
    aci.usage = VMA_MEMORY_USAGE_AUTO;
    aci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
    VmaAllocationInfo info{};
    if (vmaCreateBufferWithAlignment(al, &bci, &aci, 64, &g.table, &g.table_alloc, &info) != VK_SUCCESS) { g.table = VK_NULL_HANDLE; return false; }
    std::memcpy(info.pMappedData, handle, 32);
    vmaFlushAllocation(al, g.table_alloc, 0, VK_WHOLE_SIZE);
    g.raygen = { address(g.table), 64, 64 };
    return true;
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
    bci.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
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
    const bool sorted = g_rt.reorder;
    if (sorted) {
        g.create_rt = reinterpret_cast<PFN_vkCreateRayTracingPipelinesKHR>(vkGetDeviceProcAddr(dev, "vkCreateRayTracingPipelinesKHR"));
        g.handles = reinterpret_cast<PFN_vkGetRayTracingShaderGroupHandlesKHR>(vkGetDeviceProcAddr(dev, "vkGetRayTracingShaderGroupHandlesKHR"));
        g.trace_rays = reinterpret_cast<PFN_vkCmdTraceRaysIndirectKHR>(vkGetDeviceProcAddr(dev, "vkCmdTraceRaysIndirectKHR"));
    }
    g.job = std::async(std::launch::async, [=] {
        const VkPipeline by_card = sorted ? build_sorted(dev, cache, layout, "refl_sort_pf.rgen.spv") : VK_NULL_HANDLE;
        return std::array<VkPipeline, 3>{ build(dev, cache, layout, "refl_list.comp.spv"),
                                          by_card ? VK_NULL_HANDLE : build(dev, cache, layout, position_fetch ? "refl_trace_pf.comp.spv" : "refl_trace.comp.spv"), by_card };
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
        !make_buffer(al, (8 + VkDeviceSize(ext.width) * ext.height) * sizeof(uint32_t), g.rays, g.rays_alloc) || (g.pipe[2] && !g.table && !make_table(al))) {
        free_sized(al);
        g.failed = true;
        log::info("[refl] no memory for the reflections' record: the sky's gradient only");
        return;
    }
    g.ext = ext;
    g.rays_at = address(g.rays);
    log::infof("[refl] reflections in their own pass, %ux%u", ext.width, ext.height);
}

bool refl_tr_active() { return !g.failed && g.pipe[0] && g.rec_view && g.rays; }
VkImageView refl_tr_record() { return g.rec_view ? g.rec_view : g.dummy_view; }
VkBuffer refl_tr_rays() { return g.rays ? g.rays : g.dummy_buf; }

void refl_tr_reset(VkCommandBuffer cmd) {
    const uint32_t head[8] = { 256, 0, 1, 0, 1, 1, 0, 0 };      // (rows of 256 work groups, none yet; no rays: refl_common.glsl ReflRays)
    if (g.rays) vkCmdUpdateBuffer(cmd, g.rays, 0, sizeof(head), head);
}

void refl_tr_dispatch(VkCommandBuffer cmd, ReflStep step, VkPipelineLayout layout, VkDescriptorSet set, VkBuffer tiles) {
    const bool sorted = g.pipe[2] && step == ReflStep::Trace;
    const VkPipelineBindPoint point = sorted ? VK_PIPELINE_BIND_POINT_RAY_TRACING_KHR : VK_PIPELINE_BIND_POINT_COMPUTE;
    vkCmdBindDescriptorSets(cmd, point, layout, 0, 1, &set, 0, nullptr);
    vkCmdBindPipeline(cmd, point, g.pipe[sorted ? 2 : size_t(step)]);
    if (sorted) {      // (one launch as long as the list: its count and the two ones after it - refl_common.glsl ReflRays)
        const VkStridedDeviceAddressRegionKHR none{};
        g.trace_rays(cmd, &g.raygen, &none, &none, &none, g.rays_at + 12);
        return;
    }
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
    if (g.table) vmaDestroyBuffer(al, g.table, g.table_alloc);
    g.table = VK_NULL_HANDLE; g.table_alloc = nullptr;
    if (g.dummy_buf) vmaDestroyBuffer(al, g.dummy_buf, g.dummy_buf_alloc);
    g.dummy_view = VK_NULL_HANDLE; g.dummy = VK_NULL_HANDLE; g.dummy_alloc = nullptr;
    g.dummy_buf = VK_NULL_HANDLE; g.dummy_buf_alloc = nullptr;
    for (VkPipeline& p : g.pipe) { if (p) vkDestroyPipeline(dev, p, nullptr); p = VK_NULL_HANDLE; }
    g.failed = false;
}

} // namespace vibe
