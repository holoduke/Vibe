// The ray-marched terrain in three passes: hit, ground, water.
//
// The terrain shader used to find the surface, shade the ground AND shade the water in one draw: one
// program so large that a graphics driver needed two minutes and several GB to compile each of its
// builds. It is now three programs from the same source (shaders/terrain_raymarch.frag):
//
//   * the hit pass (terrain_hit.frag.spv, VIBE_HIT): the march (the patch terrain's depth picture,
//     the march, the far march), the water's surface (the plane, the stream, the sea's swell and
//     grid). It writes each pixel's result into a picture (scene binding 64, RGBA32F; layout in the
//     shader): no surface / the ground at distance t / the water with what its shading needs.
//     A render pass of its own with no attachments, before the pass that draws the terrain.
//   * the ground pass (terrain_raymarch.frag.spv and its summer / low-resolution builds,
//     VIBE_GROUND): the ground's material and light for the pixels the hit says are ground.
//   * the water pass (terrain_water_pass.frag.spv, VIBE_WATER_PASS): the water for the pixels the
//     hit says are water. Drawn right after the ground, in the same render pass (the two touch
//     different pixels); it writes the water's depth itself, tested against what is in front.
//
// The lite build (first start) still does all three in one, simply; the three-pass path is drawn
// only once the hit and water passes are built (terrain_water_pass_ready). Every pixel of the hit
// pass's area is written every frame, so the picture needs no clearing.
#include "engine/vk_engine.h"
#include "engine/vk_engine/systems/terrain_data.h"
#include "engine/vk_engine/systems/ground.h"
#include "engine/vk_engine/systems/water.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/scene_ubo.h"
#include "engine/vk_engine/state/terrain_raymarch.h"

#include "engine/log.h"
#include "engine/vk_initializers.h"
#include "engine/vk_pipelines.h"

#include <algorithm>
#include <cstdlib>
#include <future>
#include <string>

namespace vibe {

namespace {
struct TerrainPasses {
    VkImage image = VK_NULL_HANDLE;
    VmaAllocation alloc = nullptr;
    VkImageView view = VK_NULL_HANDLE;
    VkExtent2D extent{ 0, 0 };
    VkPipeline pipe = VK_NULL_HANDLE, pipe_lr = VK_NULL_HANDLE;
    // The hit pass, built when a frame first needs it: [0] with the march from the eye, [1] without - while the patches
    // draw the ground, which is a third of the code and of the driver's compile time.
    VkPipeline hit[2]{};
    std::future<VkPipeline> build_hit[2];
    int no_patches = 0;                       // frames in a row without them
    std::future<VkPipeline> build, build_lr;
    // THE GROUND THAT IS READ (2026-12-25, the far level). `read` draws the ground's pixels that the baked picture covers -
    // out to some 3.5 km, nearly all of a frame - and nothing else; it is a quarter of the ground shader. The full one draws
    // what is left: walls, prints, the ground before the feet. On a first start `read` and `water_lite` (flat water) stand
    // in for the full ground and water shaders, which take the driver much longer. No snow in it (VIBE_SUMMER).
    VkPipeline read = VK_NULL_HANDLE, water_lite = VK_NULL_HANDLE;
    std::future<VkPipeline> build_read, build_water_lite;
    // THE BLOCKS (2026-12-26; shaders/water_tiles.glsl): the hit pass marks the 64 x 64 blocks with water, the water pass is
    // drawn over those alone. VIBE_NO_WATER_TILES=1: over the whole picture, as before. `tiles_drawn`: marked this frame.
    VkBuffer tiles = VK_NULL_HANDLE;
    VmaAllocation tiles_alloc = nullptr;
    VkDeviceAddress tiles_address = 0;
    uint32_t tile_frame = 0, tile_count = 0;
    bool tiles_drawn = false;
    bool lr_asked = false;
    VkBuffer history = VK_NULL_HANDLE;
    VmaAllocation history_alloc = nullptr;
    VkDeviceAddress history_address = 0;
    uint32_t history_mode = 0;
    water_work::HistoryLayout layout{};
    water_work::View previous{};
    bool history_enabled = false, history_reported = false;
};
TerrainPasses g_tp;
}  // namespace
// The hit record (binding 64) for the deferred pass: the water pass leaves its light and transmittance
// there where an object stands in the water (deferred_lighting.frag THE WATER OVER AN OBJECT).
VkImageView terrain_hit_view() { return g_tp.view; }
namespace {

void tp_make_history(VkDevice dev, VmaAllocator al, TerrainPasses& w) {
    if (w.history) vmaDestroyBuffer(al, w.history, w.history_alloc);
    w.history = VK_NULL_HANDLE;
    w.history_alloc = nullptr;
    w.history_address = 0;
    w.previous = {};
    w.history_enabled = w.history_reported = false;
    const char* setting = std::getenv("VIBE_WATER_HISTORY");
    w.history_mode = setting ? uint32_t(std::clamp(std::atoi(setting), 0, 3)) : 0;
    if (!w.history_mode) return;
    w.layout = water_work::history_layout(w.extent.width, w.extent.height);
    VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bi.size = w.layout.bytes;
    bi.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    VmaAllocationCreateInfo ai{};
    ai.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    if (vmaCreateBuffer(al, &bi, &ai, &w.history, &w.history_alloc, nullptr) != VK_SUCCESS) {
        log::warn("Water history allocation failed, using full rate");
        return;
    }
    w.history_address = buffer_device_address(dev, w.history);
    if (!w.history_address || (w.history_address & 15u)) {
        log::warn("Invalid water history address, using full rate");
        vmaDestroyBuffer(al, w.history, w.history_alloc);
        w.history = VK_NULL_HANDLE;
        w.history_alloc = nullptr;
        w.history_address = 0;
        return;
    }
    log::infof("[water] one-frame history mode %u, stride %u, %.1f MiB", w.history_mode, w.layout.stride, double(bi.size) / 1048576.);
}

void tp_make_tiles(VkDevice dev, VmaAllocator al, TerrainPasses& w) {
    if (w.tiles) vmaDestroyBuffer(al, w.tiles, w.tiles_alloc);
    w.tiles = VK_NULL_HANDLE; w.tiles_alloc = nullptr; w.tiles_address = 0;
    if (std::getenv("VIBE_NO_WATER_TILES")) return;
    VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bi.size = VkDeviceSize((w.extent.width + 63) / 64) * ((w.extent.height + 63) / 64) * 4;
    bi.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
    VmaAllocationCreateInfo ai{};
    ai.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    if (vmaCreateBuffer(al, &bi, &ai, &w.tiles, &w.tiles_alloc, nullptr) != VK_SUCCESS) { w.tiles = VK_NULL_HANDLE; w.tiles_alloc = nullptr; return; }
    w.tiles_address = buffer_device_address(dev, w.tiles);
}

void tp_make_image(VkDevice dev, VmaAllocator al, VkExtent2D ext, VkQueue q, uint32_t qf, VkDescriptorSet set) {
    TerrainPasses& W = g_tp;
    if (W.view) vkDestroyImageView(dev, W.view, nullptr);
    if (W.image) vmaDestroyImage(al, W.image, W.alloc);
    W.view = VK_NULL_HANDLE; W.image = VK_NULL_HANDLE; W.alloc = nullptr;
    VkImageCreateInfo ici{};
    ici.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ici.imageType = VK_IMAGE_TYPE_2D;
    ici.format = VK_FORMAT_R32G32B32A32_SFLOAT;
    ici.extent = { std::max(ext.width, 1u), std::max(ext.height, 1u), 1 };
    ici.mipLevels = 1; ici.arrayLayers = 1;
    ici.samples = VK_SAMPLE_COUNT_1_BIT;
    ici.tiling = VK_IMAGE_TILING_OPTIMAL;
    ici.usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    VmaAllocationCreateInfo aci{};
    aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    vk_check(vmaCreateImage(al, &ici, &aci, &W.image, &W.alloc, nullptr), "terrain hit picture");
    VkImageViewCreateInfo vci{};
    vci.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    vci.image = W.image;
    vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vci.format = ici.format;
    vci.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    vk_check(vkCreateImageView(dev, &vci, nullptr, &W.view), "terrain hit picture view");
    W.extent = VkExtent2D{ ici.extent.width, ici.extent.height };
    tp_make_tiles(dev, al, W);
    tp_make_history(dev, al, W);
    vkinit::one_time_submit(dev, q, qf, [&](VkCommandBuffer cb) {
        if (W.history) {
            vkCmdFillBuffer(cb, W.history, 0, VK_WHOLE_SIZE, 0);
            VkMemoryBarrier clear{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
            clear.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            clear.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
            vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                                 0, 1, &clear, 0, nullptr, 0, nullptr);
        }
        vkinit::transition_image(cb, W.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL);
        VkClearColorValue z{};
        VkImageSubresourceRange rr{ VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        vkCmdClearColorImage(cb, W.image, VK_IMAGE_LAYOUT_GENERAL, &z, 1, &rr);
    });
    VkDescriptorImageInfo ii{ VK_NULL_HANDLE, W.view, VK_IMAGE_LAYOUT_GENERAL };
    VkWriteDescriptorSet w{};
    w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET; w.dstSet = set;
    w.dstBinding = 64; w.descriptorCount = 1;
    w.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE; w.pImageInfo = &ii;
    vkUpdateDescriptorSets(dev, 1, &w, 0, nullptr);
}

void tp_collect() {
    TerrainPasses& W = g_tp;
    auto ready = [](std::future<VkPipeline>& f) { return f.valid() && f.wait_for(std::chrono::milliseconds(0)) == std::future_status::ready; };
    if (ready(W.build)) W.pipe = W.build.get();
    if (ready(W.build_lr)) W.pipe_lr = W.build_lr.get();
    if (ready(W.build_read)) W.read = W.build_read.get();
    if (ready(W.build_water_lite)) W.water_lite = W.build_water_lite.get();
    for (int i = 0; i < 2; ++i) if (ready(W.build_hit[i])) W.hit[i] = W.build_hit[i].get();
}

bool tp_edge_view() { static const bool on = std::getenv("VIBE_DEBUG_STREAM_EDGE") != nullptr; return on; }      // (its colours are in the full build only)
// The hit pass that may draw this frame: the short one ONLY with patches, the full one with either.
VkPipeline tp_hit(bool patches) {
    const TerrainPasses& W = g_tp;
    return patches && W.hit[1] && !tp_edge_view() ? W.hit[1] : W.hit[0];
}
void tp_ask_hit(VkDevice dev, VkShaderModule vert, VkPipelineLayout layout, bool patches) {
    TerrainPasses& W = g_tp;
    const int which = patches && !tp_edge_view() ? 1 : 0;
    if (tp_hit(patches) || W.build_hit[which].valid() || !vert) return;
    vkpipe::GraphicsPipelineConfig cfg{};
    cfg.vert = vert;
    cfg.layout = layout;
    cfg.color_attachment_count = 0;          // (writes binding 64 only)
    cfg.depth_format = VK_FORMAT_UNDEFINED;
    cfg.depth_test = false;
    cfg.depth_write = false;
    cfg.cull = VK_CULL_MODE_NONE;
    const std::string name = which ? "/terrain_hit_patches.frag.spv" : "/terrain_hit.frag.spv";
    W.build_hit[which] = vkpipe::build_graphics_pipeline_async(dev, cfg, 0, {std::string(VIBE_SHADER_DIR) + name, which ? 2983644u : 4870560u});
}

// The water pass's pipeline: as the ground's (same vertex shader and layout), its own depth tested
// against what was drawn before it.
vkpipe::GraphicsPipelineConfig tp_water_config(VkShaderModule vert, VkPipelineLayout layout,
                                               std::vector<VkFormat> formats, VkFormat depth, bool vrs) {
    vkpipe::GraphicsPipelineConfig cfg{};
    cfg.vert = vert;
    cfg.layout = layout;
    cfg.color_formats = std::move(formats);
    cfg.depth_format = depth;
    cfg.cull = VK_CULL_MODE_NONE;
    cfg.depth_test = true;
    cfg.depth_write = true;
    cfg.depth_compare = VK_COMPARE_OP_LESS_OR_EQUAL;
    cfg.enable_vrs = vrs;
    return cfg;
}
} // namespace

void WaterSys::init_terrain_water_pass() {
    TerrainPasses& W = g_tp;
    tp_make_image(eng.device_, eng.allocator_, eng.render_extent_, eng.graphics_queue_, eng.graphics_queue_family_, eng.scene_desc_set_);
    const std::string sd = VIBE_SHADER_DIR;
    if (!eng.terrain_raymarch_vert_module_) return;
    // (queued before the ground's builds, which are drawn only once these are there)
    tp_ask_hit(eng.device_, eng.terrain_raymarch_vert_module_, eng.pipeline_layout_, eng.rt_.terrain_patches && !std::getenv("VIBE_TERRAIN_PATCHES"));
    const auto cfg = tp_water_config(eng.terrain_raymarch_vert_module_, eng.pipeline_layout_,
                                     { eng.scene_color_format_, eng.motion_vec_format_, eng.gbuffer0_format_, eng.gbuffer1_format_ }, eng.depth_format_, eng.vrs_supported_);
    if (!std::getenv("VIBE_NO_GROUND_READ")) {
        W.build_water_lite = vkpipe::build_graphics_pipeline_async(eng.device_, cfg, -2, {sd + "/terrain_water_lite.frag.spv", 15604});
        W.build_read = vkpipe::build_graphics_pipeline_async(eng.device_, cfg, -1, {sd + "/terrain_ground_read.frag.spv", 1296072});
    }
    W.build = vkpipe::build_graphics_pipeline_async(eng.device_, cfg, 0, {sd + "/terrain_water_pass.frag.spv",2813088});
}

void WaterSys::destroy_terrain_water_pass() {
    TerrainPasses& W = g_tp;
    if (W.build.valid()) W.pipe = W.build.get();
    if (W.build_lr.valid()) W.pipe_lr = W.build_lr.get();
    if (W.build_read.valid()) W.read = W.build_read.get();
    if (W.build_water_lite.valid()) W.water_lite = W.build_water_lite.get();
    if (W.tiles) vmaDestroyBuffer(eng.allocator_, W.tiles, W.tiles_alloc);
    for (int i = 0; i < 2; ++i) if (W.build_hit[i].valid()) W.hit[i] = W.build_hit[i].get();
    for (VkPipeline p : { W.pipe, W.pipe_lr, W.hit[0], W.hit[1], W.read, W.water_lite }) if (p) vkDestroyPipeline(eng.device_, p, nullptr);
    if (W.view) vkDestroyImageView(eng.device_, W.view, nullptr);
    if (W.image) vmaDestroyImage(eng.allocator_, W.image, W.alloc);
    if (W.history) vmaDestroyBuffer(eng.allocator_, W.history, W.history_alloc);
    W = TerrainPasses{};
}

void WaterSys::terrain_water_pass_prepare() {
    // Publish once before recording. A hit shader finishing between the hit
    // and colour draws must not make the latter sample an unwritten image.
    tp_collect();
    TerrainPasses& W = g_tp;
    // (the full build only once the patches have been away for a while: it is minutes of the driver's work)
    W.no_patches = eng.sys<GroundSys>().terrain_patches_active() ? 0 : W.no_patches + 1;
    if (W.no_patches == 0 || W.no_patches > 60)
        tp_ask_hit(eng.device_, eng.terrain_raymarch_vert_module_, eng.pipeline_layout_, W.no_patches == 0);
    // Climbing, the patches end some kilometres up: the full build is asked for on the way, or the plain stand-in shows there.
    if (W.no_patches == 0 && eng.current_frame_view_.eye_pos.y > 1200.0f)
        tp_ask_hit(eng.device_, eng.terrain_raymarch_vert_module_, eng.pipeline_layout_, false);
}

// Called with the other pictures' rebuild (setup.cpp rebuild_render_targets), not a frame later: the sets of the lighting and
// the final picture that read it are written there, and kept the old one's view.
void WaterSys::terrain_hit_fit() {
    TerrainPasses& W = g_tp;
    if (!W.image) return;
    // (the full-resolution pass is the larger of the two that use it)
    if (eng.render_extent_.width <= W.extent.width && eng.render_extent_.height <= W.extent.height) return;
    eng.wait_gpu_frames_idle();
    tp_make_image(eng.device_, eng.allocator_, eng.render_extent_, eng.graphics_queue_, eng.graphics_queue_family_, eng.scene_desc_set_);
}

void WaterSys::water_history_fill(SceneUBO& data) {
    auto& w = g_tp;
    if (++w.tile_frame == 0) w.tile_frame = 1;      // (0: no blocks this frame)
    const bool fits = w.tiles_address && eng.render_extent_.width <= w.extent.width && eng.render_extent_.height <= w.extent.height;
    data.water_tiles = { uint32_t(w.tiles_address), uint32_t(w.tiles_address >> 32), eng.render_extent_.width | (eng.render_extent_.height << 16), fits ? w.tile_frame : 0u };
    data.water_history = glm::uvec4(0);
    w.history_enabled = false;
    if (!w.history_address) return;
    const auto& fv = eng.current_frame_view_;
    const bool lr = eng.tr_use_lowres();
    const auto extent = lr ? eng.tr_->lr_extent : eng.render_extent_;
    if (extent.width > w.extent.width || extent.height > w.extent.height) return;
    const water_work::View view{fv.eye_pos, glm::mat3(fv.view), {fv.proj[0][0], fv.proj[1][1]},
        {extent.width, extent.height}, glm::vec3(data.sun_direction), {data.rt_params.x, data.terrain_params.w},
        eng.terrain_height_upload_, eng.frame_number_, lr};
    const bool reuse = eng.prev_view_proj_valid_ && water_work::continuous(w.previous, view);
    w.previous = view;
    if (!reuse) return; // Avoid both reads and writes while the view is moving.
    w.history_enabled = true;
    data.water_history = {uint32_t(w.history_address), uint32_t(w.history_address >> 32),
                          w.layout.blocks_per_row, w.history_mode | (w.layout.stride << 2)};
}

bool WaterSys::terrain_water_pass_ready(bool lr) {
    TerrainPasses& W = g_tp;
    if (lr && !W.pipe_lr && !W.lr_asked && eng.terrain_raymarch_vert_module_) {
        // (the low-resolution terrain's build: only when that path is used - colour and motion, no VRS)
        W.lr_asked = true;
        W.build_lr = vkpipe::build_graphics_pipeline_async(eng.device_,
            tp_water_config(eng.terrain_raymarch_vert_module_, eng.pipeline_layout_,
                            { eng.scene_color_format_, eng.motion_vec_format_ }, eng.depth_format_, false), 0,
            {std::string(VIBE_SHADER_DIR) + "/terrain_water_pass.frag.spv",2813088});
    }
    return tp_hit(eng.sys<GroundSys>().terrain_patches_active()) != VK_NULL_HANDLE && (lr ? W.pipe_lr != VK_NULL_HANDLE : W.pipe != VK_NULL_HANDLE);
}

// The passes can draw this frame's native landscape, be it with the stand-in water.
bool WaterSys::terrain_split_ready() const {
    return tp_hit(eng.sys<GroundSys>().terrain_patches_active()) && (g_tp.pipe || g_tp.water_lite);
}
VkPipeline WaterSys::terrain_ground_read() const { return eng.sys<TerrainDataSys>().terrain_bake_readable() ? g_tp.read : VK_NULL_HANDLE; }

void WaterSys::render_terrain_hit(VkCommandBuffer cmd, bool lr) {
    TerrainPasses& W = g_tp;
    const VkPipeline hit = tp_hit(eng.sys<GroundSys>().terrain_patches_active());
    if (!hit || !W.image) return;
    const VkExtent2D ext = lr ? eng.tr_->lr_extent : eng.render_extent_;
    // (last frame's ground and water passes read the picture: done before it is written again)
    VkMemoryBarrier mb{};
    mb.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    mb.srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
    mb.dstAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    if (W.history_address) {
        // The previous split water draw can be in a different frame slot.
        // Order previous reads/writes before this frame's reads/writes.
        mb.srcAccessMask |= VK_ACCESS_SHADER_WRITE_BIT;
        mb.dstAccessMask |= VK_ACCESS_SHADER_READ_BIT;
    }
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_VERTEX_SHADER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 1, &mb, 0, nullptr, 0, nullptr);
    VkRenderingInfo ri{
        .sType = VK_STRUCTURE_TYPE_RENDERING_INFO,
        .pNext = nullptr, .flags = 0,
        .renderArea = { {0, 0}, ext },
        .layerCount = 1, .viewMask = 0,
        .colorAttachmentCount = 0, .pColorAttachments = nullptr,
        .pDepthAttachment = nullptr, .pStencilAttachment = nullptr,
    };
    vkCmdBeginRendering(cmd, &ri);
    VkViewport vp{};
    vp.width = float(ext.width); vp.height = float(ext.height);
    vp.minDepth = 0.0f; vp.maxDepth = 1.0f;
    vkCmdSetViewport(cmd, 0, 1, &vp);
    VkRect2D sc{ {0, 0}, ext };
    vkCmdSetScissor(cmd, 0, 1, &sc);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, hit);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, eng.pipeline_layout_, 0, 1, &eng.scene_desc_set_, 0, nullptr);
    eng.terrain_rm_push(cmd, lr);
    vkCmdDraw(cmd, 3, 1, 0, 0);
    vkCmdEndRendering(cmd);
    mb.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    mb.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_VERTEX_SHADER_BIT, 0, 1, &mb, 0, nullptr, 0, nullptr);
    W.tiles_drawn = !lr && W.tiles_address && ext.width <= W.extent.width && ext.height <= W.extent.height;
    W.tile_count = ((ext.width + 63) / 64) * ((ext.height + 63) / 64);
}

void WaterSys::draw_terrain_water_pass(VkCommandBuffer cmd, bool lr) {
    TerrainPasses& W = g_tp;
    const VkPipeline pipe = lr ? W.pipe_lr : W.pipe ? W.pipe : W.water_lite;
    if (!pipe) return;
    if (W.history_enabled && !W.history_reported) {
        log::infof("[water] draw with history mode %u enabled", W.history_mode);
        W.history_reported = true;
    }
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);      // (the ground's push constants and set stay)
    if (!lr && W.tiles_drawn) vkCmdDraw(cmd, 6, W.tile_count, 6, 0);      // (its blocks alone)
    else vkCmdDraw(cmd, 3, 1, 0, 0);
}

} // namespace vibe
