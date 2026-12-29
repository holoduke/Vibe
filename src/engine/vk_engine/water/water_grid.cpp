// The open sea as a camera-projected grid (after the reference game's sea surface; the code is ours).
//
// The full-screen terrain pass used to SEARCH every sea pixel's ray for the swell and the wind sea
// (terrain_raymarch.frag: 6 steps + 4 of regula falsi, heights only - no horizontal displacement).
// Here the sea surface is a grid laid out on the SCREEN: each vertex's view ray is dropped onto the
// sea plane and displaced there by the five swell waves and the four FFT cascades - height AND the
// cascades' horizontal ("choppy") displacement, so the crests are as sharp as the spectrum makes
// them - and by the foam's lift. The cells beyond the screen's sides and bottom are stretched, so a
// vertex pushed sideways never opens a gap at the frame's edge. The grid is rasterised DEPTH ONLY
// into a depth picture of its own (reversed depth from kNear, no far plane: the patch terrain's
// technique, terrain_patches.cpp), and the terrain pass reads the sea's hit there (scene binding 62)
// instead of iterating. Only the open sea: lakes, the river and the stream keep their march.
// The CPU twin (water_fx.cpp water_swell_height + water_sim.cpp water_fft_height) is unchanged: it
// already reads the same cascades back (heights; the horizontal displacement only moves where a
// crest stands, not how high it is).
//
// Per frame (frame.cpp): water_grid_prepare() before any recording (the picture's size; whether it
// is drawn this frame - the scene block's water_grid.x says so), render_water_grid() as pass 0.52b
// after the patch terrain's depth picture (gpu mark `water_grid`).
// Switch: VIBE_NO_SEA_GRID=1 (the search along the ray, as before). VIBE_LOG_SEA_GRID=1: the grid's size.
// THE TILES (2026-12-29). The grid covers the whole screen, whatever stands before the sea: over a million points a frame at
// 3440 x 1400, 0.7 ms at the service station with no sea in sight. It is drawn in tiles of 30 x 16 cells, each by a command of its
// own, and water_grid_cull.comp (with the frame's other culls) gives a tile an instance only where the sea can be seen: not behind
// this frame's ground, not behind what stood before it last frame, not in the sky. The points of those tiles are then worked out
// once each (water_grid_points.comp) and read by the vertex shader. The points themselves are the same, so the picture is.
// VIBE_SEA_GRID_ALL=1: every tile, to compare.
#include "engine/vk_engine.h"
#include "engine/vk_engine/systems/water.h"
#include "engine/vk_engine/systems/party.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/state/environment.h"
#include "engine/vk_engine/state/ray_buffer.h"

#include "engine/globe.h"
#include "engine/log.h"
#include "engine/vk_initializers.h"
#include "engine/vk_pipelines.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <string>

namespace vibe {

void water_grid_set_active(bool on);     // (water_wet.cpp: the scene block's water_grid.x)

namespace {
constexpr float kNear = 0.05f;           // (terrain_raymarch.frag wg_hit: keep the two the same)
static const int kCellPx = std::getenv("VIBE_SEA_GRID_PX") ? std::max(1, std::atoi(std::getenv("VIBE_SEA_GRID_PX"))) : 2;      // grid cell, pixels (2026-11-28: 8 -> 4, the crests were flat facets, "blocky waves"; 2026-12-01: 4 -> 2 - a steep wave's face seen from the front was still facets; VIBE_SEA_GRID_PX=n to compare)
constexpr int   kBorder = 2;             // stretched cells beyond the sides and the bottom
constexpr int   kTileW = 30, kTileH = 16;      // cells of a tile (shaders/water_grid_layout.glsl WG_TILE)
constexpr VkDeviceSize kTilePoints = (kTileW + 1) * (kTileH + 1);
constexpr VkDeviceSize kCommand = sizeof(VkDrawIndexedIndirectCommand);
struct Grid {
    VkImage        image = VK_NULL_HANDLE;
    VmaAllocation  alloc = nullptr;
    VkImageView    view  = VK_NULL_HANDLE;
    VkSampler      samp  = VK_NULL_HANDLE;
    VkExtent2D     extent{ 0, 0 };
    VkShaderModule vert = VK_NULL_HANDLE;
    VkPipeline     pipe = VK_NULL_HANDLE;
    bool           active = false;       // drawn this frame
    int            cols = 0, rows = 0;
    uint32_t       tiles = 0;
    uint64_t       tested = ~0ull;       // the frame whose commands are written
    // The tiles' test and what it writes (a set and a stretch of commands for each frame in flight).
    raybuf::Buffer index, commands, points;
    uint32_t       room = 0;             // tiles a frame's stretch holds
    VkShaderModule cull = VK_NULL_HANDLE;
    VkDescriptorSetLayout set_layout = VK_NULL_HANDLE;
    VkDescriptorPool pool = VK_NULL_HANDLE;
    VkPipelineLayout cull_layout = VK_NULL_HANDLE;
    VkPipeline     cull_pipe = VK_NULL_HANDLE;
    VkPipelineLayout points_layout = VK_NULL_HANDLE;      // (the scene's set and the terrain's push constants)
    VkPipeline     points_pipe = VK_NULL_HANDLE;
    VkDescriptorSet set[kFrameOverlap]{};
    VkImageView    hiz[kFrameOverlap]{};      // the pyramid each set points at
};
Grid g_wg;

bool wg_env_on(const char* k) { const char* v = std::getenv(k); return v && *v && *v != '0'; }
}  // namespace

// The grid's size for this picture, and room for its tiles' commands (the GPU is idle).
static void wg_layout(VkDevice dev, VmaAllocator al) {
    Grid& G = g_wg;
    G.cols = (int(G.extent.width) + kCellPx - 1) / kCellPx + 2 * kBorder;
    G.rows = (int(G.extent.height) + kCellPx - 1) / kCellPx + kBorder;
    G.tiles = uint32_t((G.cols + kTileW - 1) / kTileW) * uint32_t((G.rows + kTileH - 1) / kTileH);
    if (!G.cull_pipe || G.tiles <= G.room) return;
    G.commands.release(al);
    G.room = G.tiles;
    if (!G.commands.create(dev, al, kFrameOverlap * G.room * kCommand, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT, "sea grid tiles"))
        throw std::runtime_error("sea grid tiles");
    G.points.release(al);
    if (!G.points.create(dev, al, G.room * kTilePoints * 2 * sizeof(uint32_t), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, "sea grid points"))
        throw std::runtime_error("sea grid points");
    for (VkDescriptorSet set : G.set) {
        VkDescriptorBufferInfo bi{ G.commands.buffer, G.commands.offset, kFrameOverlap * G.room * kCommand };
        VkWriteDescriptorSet w{ VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
        w.dstSet = set; w.dstBinding = 1; w.descriptorCount = 1;
        w.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; w.pBufferInfo = &bi;
        vkUpdateDescriptorSets(dev, 1, &w, 0, nullptr);
    }
}

// A barrier between two steps of the grid.
static void wg_barrier(VkCommandBuffer cmd, VkPipelineStageFlags2 from, VkAccessFlags2 wrote, VkPipelineStageFlags2 to, VkAccessFlags2 reads) {
    VkMemoryBarrier2 mb{ VK_STRUCTURE_TYPE_MEMORY_BARRIER_2 };
    mb.srcStageMask = from; mb.srcAccessMask = wrote;
    mb.dstStageMask = to;   mb.dstAccessMask = reads;
    VkDependencyInfo dep{ VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
    dep.memoryBarrierCount = 1; dep.pMemoryBarriers = &mb;
    vkCmdPipelineBarrier2(cmd, &dep);
}

// The pass that works out the points.
static void wg_init_points(VkDevice dev, VkDescriptorSetLayout scene) {
    Grid& G = g_wg;
    VkShaderModule module = vkpipe::load_shader_module(dev, std::string(VIBE_SHADER_DIR) + "/water_grid_points.comp.spv");
    if (!module) return;
    const VkPushConstantRange range{ VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(PushConstants) };
    VkPipelineLayoutCreateInfo pli{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
    pli.setLayoutCount = 1; pli.pSetLayouts = &scene;
    pli.pushConstantRangeCount = 1; pli.pPushConstantRanges = &range;
    vk_check(vkCreatePipelineLayout(dev, &pli, nullptr, &G.points_layout), "sea grid points layout");
    VkComputePipelineCreateInfo cci{ VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO };
    cci.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    cci.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    cci.stage.module = module;
    cci.stage.pName = "main";
    cci.layout = G.points_layout;
    vk_check(vkCreateComputePipelines(dev, vkpipe::pipeline_cache(), 1, &cci, nullptr, &G.points_pipe), "sea grid points pipeline");
    vkDestroyShaderModule(dev, module, nullptr);
}

// The tiles' test: its pipeline, its sets, and one tile's triangles.
static void wg_init_cull(VkDevice dev, VmaAllocator al, VkBuffer scene) {
    Grid& G = g_wg;
    G.cull = vkpipe::load_shader_module(dev, std::string(VIBE_SHADER_DIR) + "/water_grid_cull.comp.spv");
    if (!G.cull) return;
    // (cells in blocks of 5 x 4: 30 points, about what the card keeps at hand, so a point is worked out once)
    if (!G.index.create(dev, al, kTileW * kTileH * 6 * sizeof(uint16_t), VK_BUFFER_USAGE_INDEX_BUFFER_BIT, "sea grid tile", true)) return;
    auto* ix = reinterpret_cast<uint16_t*>(G.index.mapped);
    for (int by = 0; by < kTileH; by += 4) for (int bx = 0; bx < kTileW; bx += 5)
        for (int y = by; y < by + 4; ++y) for (int x = bx; x < bx + 5; ++x) {
            const int a = y * (kTileW + 1) + x, b = a + kTileW + 1;
            for (int v : { a, a + 1, b, a + 1, b + 1, b }) *ix++ = uint16_t(v);
        }
    G.index.flush(al, kTileW * kTileH * 6 * sizeof(uint16_t));

    VkDescriptorSetLayoutBinding b[3]{};
    const VkDescriptorType kinds[3] = { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER };
    VkDescriptorPoolSize ps[3];
    for (uint32_t i = 0; i < 3; ++i) { b[i] = { i, kinds[i], 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr }; ps[i] = { kinds[i], kFrameOverlap }; }
    VkDescriptorSetLayoutCreateInfo lci{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO };
    lci.bindingCount = 3; lci.pBindings = b;
    vk_check(vkCreateDescriptorSetLayout(dev, &lci, nullptr, &G.set_layout), "sea grid set layout");
    VkDescriptorPoolCreateInfo pci{ VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
    pci.maxSets = kFrameOverlap; pci.poolSizeCount = 3; pci.pPoolSizes = ps;
    vk_check(vkCreateDescriptorPool(dev, &pci, nullptr, &G.pool), "sea grid pool");
    for (VkDescriptorSet& set : G.set) {
        VkDescriptorSetAllocateInfo dai{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
        dai.descriptorPool = G.pool; dai.descriptorSetCount = 1; dai.pSetLayouts = &G.set_layout;
        vk_check(vkAllocateDescriptorSets(dev, &dai, &set), "sea grid set");
        VkDescriptorBufferInfo bi{ scene, 0, VK_WHOLE_SIZE };
        VkWriteDescriptorSet w{ VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
        w.dstSet = set; w.dstBinding = 0; w.descriptorCount = 1;
        w.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER; w.pBufferInfo = &bi;
        vkUpdateDescriptorSets(dev, 1, &w, 0, nullptr);
    }
    VkPushConstantRange pcr{ VK_SHADER_STAGE_COMPUTE_BIT, 0, 2 * sizeof(glm::mat4) + 2 * sizeof(glm::vec4) };
    VkPipelineLayoutCreateInfo pli{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
    pli.setLayoutCount = 1; pli.pSetLayouts = &G.set_layout;
    pli.pushConstantRangeCount = 1; pli.pPushConstantRanges = &pcr;
    vk_check(vkCreatePipelineLayout(dev, &pli, nullptr, &G.cull_layout), "sea grid layout");
    VkComputePipelineCreateInfo cci{ VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO };
    cci.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    cci.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    cci.stage.module = G.cull;
    cci.stage.pName = "main";
    cci.layout = G.cull_layout;
    vk_check(vkCreateComputePipelines(dev, vkpipe::pipeline_cache(), 1, &cci, nullptr, &G.cull_pipe), "sea grid cull pipeline");
}

static void wg_make_image(VkDevice dev, VmaAllocator al, VkFormat fmt, VkExtent2D ext) {
    Grid& G = g_wg;
    VkImageCreateInfo ici{};
    ici.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ici.imageType = VK_IMAGE_TYPE_2D;
    ici.format = fmt;
    ici.extent = { std::max(ext.width, 1u), std::max(ext.height, 1u), 1 };
    ici.mipLevels = 1; ici.arrayLayers = 1;
    ici.samples = VK_SAMPLE_COUNT_1_BIT;
    ici.tiling = VK_IMAGE_TILING_OPTIMAL;
    ici.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    VmaAllocationCreateInfo aci{};
    aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    vk_check(vmaCreateImage(al, &ici, &aci, &G.image, &G.alloc, nullptr), "sea grid depth");
    VkImageViewCreateInfo vci{};
    vci.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    vci.image = G.image;
    vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vci.format = fmt;
    vci.subresourceRange = { VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1 };
    vk_check(vkCreateImageView(dev, &vci, nullptr, &G.view), "sea grid depth view");
    G.extent = VkExtent2D{ ici.extent.width, ici.extent.height };
}

// The picture at the render size, cleared to "no sea" and readable; binding 62 pointed at it.
// (Called at start-up and from water_grid_prepare, before anything is recorded, after the GPU is idle.)
static void wg_rebuild(VkDevice dev, VmaAllocator al, VkFormat fmt, VkExtent2D ext, VkQueue q, uint32_t qf, VkDescriptorSet set) {
    Grid& G = g_wg;
    if (G.view) vkDestroyImageView(dev, G.view, nullptr);
    if (G.image) vmaDestroyImage(al, G.image, G.alloc);
    G.view = VK_NULL_HANDLE; G.image = VK_NULL_HANDLE; G.alloc = nullptr;
    wg_make_image(dev, al, fmt, ext);
    wg_layout(dev, al);
    vkinit::one_time_submit(dev, q, qf, [&](VkCommandBuffer cb) {
        vkinit::transition_image_aspect(cb, G.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_ASPECT_DEPTH_BIT);
        VkClearDepthStencilValue z{ 0.0f, 0 };
        VkImageSubresourceRange rr{ VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1 };
        vkCmdClearDepthStencilImage(cb, G.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &z, 1, &rr);
        vkinit::transition_image_aspect(cb, G.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_ASPECT_DEPTH_BIT);
    });
    VkDescriptorImageInfo ii{ G.samp, G.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    VkWriteDescriptorSet w{};
    w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET; w.dstSet = set;
    w.dstBinding = 62; w.descriptorCount = 1;
    w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; w.pImageInfo = &ii;
    vkUpdateDescriptorSets(dev, 1, &w, 0, nullptr);
}

void WaterSys::init_water_grid() {
    Grid& G = g_wg;
    {
        VkSamplerCreateInfo si{};
        si.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
        si.magFilter = si.minFilter = VK_FILTER_NEAREST;
        si.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
        si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        si.maxLod = 0.0f;
        vk_check(vkCreateSampler(eng.device_, &si, nullptr, &G.samp), "sea grid sampler");
    }
    wg_init_cull(eng.device_, eng.allocator_, eng.scene_ubo_buffer_);
    wg_init_points(eng.device_, eng.scene_desc_set_layout_);
    wg_rebuild(eng.device_, eng.allocator_, eng.depth_format_, eng.render_extent_, eng.graphics_queue_, eng.graphics_queue_family_, eng.scene_desc_set_);
    G.vert = vkpipe::load_shader_module(eng.device_, std::string(VIBE_SHADER_DIR) + "/water_grid.vert.spv");
    if (G.vert && G.cull_pipe && G.points_pipe) {
        vkpipe::GraphicsPipelineConfig cfg{};
        cfg.vert = G.vert;
        cfg.frag = VK_NULL_HANDLE;                   // depth only
        cfg.layout = eng.pipeline_layout_;
        cfg.color_attachment_count = 0;
        cfg.depth_format = eng.depth_format_;
        cfg.cull = VK_CULL_MODE_NONE;                // (a folded crest turns cells over)
        cfg.depth_test = true;
        cfg.depth_write = true;
        cfg.own_depth = true;                        // (its own projection, reversed since it was made)
        cfg.depth_compare = VK_COMPARE_OP_GREATER;   // reversed depth
        G.pipe = vkpipe::build_graphics_pipeline(eng.device_, cfg);
    }
    log::infof("[sea-grid] projected grid: %s", G.pipe ? "pipeline built" : "NO pipeline (its shaders are missing)");
}

void WaterSys::destroy_water_grid() {
    Grid& G = g_wg;
    if (G.pipe) vkDestroyPipeline(eng.device_, G.pipe, nullptr);
    if (G.vert) vkDestroyShaderModule(eng.device_, G.vert, nullptr);
    if (G.view) vkDestroyImageView(eng.device_, G.view, nullptr);
    if (G.image) vmaDestroyImage(eng.allocator_, G.image, G.alloc);
    if (G.samp) vkDestroySampler(eng.device_, G.samp, nullptr);
    if (G.cull_pipe) vkDestroyPipeline(eng.device_, G.cull_pipe, nullptr);
    if (G.cull_layout) vkDestroyPipelineLayout(eng.device_, G.cull_layout, nullptr);
    if (G.cull) vkDestroyShaderModule(eng.device_, G.cull, nullptr);
    if (G.pool) vkDestroyDescriptorPool(eng.device_, G.pool, nullptr);
    if (G.set_layout) vkDestroyDescriptorSetLayout(eng.device_, G.set_layout, nullptr);
    if (G.points_pipe) vkDestroyPipeline(eng.device_, G.points_pipe, nullptr);
    if (G.points_layout) vkDestroyPipelineLayout(eng.device_, G.points_layout, nullptr);
    G.index.release(eng.allocator_);
    G.commands.release(eng.allocator_);
    G.points.release(eng.allocator_);
    G = Grid{};
}

void WaterSys::water_grid_prepare() {
    Grid& G = g_wg;
    static const bool off = wg_env_on("VIBE_NO_SEA_GRID");
    G.active = false;
    if (!G.pipe || off || !eng.veg_hiz_arr_view_ || !eng.rt_.water_enabled || !eng.rt_.terrain_raymarch_enabled) { water_grid_set_active(false); return; }
    if (eng.render_extent_.width != G.extent.width || eng.render_extent_.height != G.extent.height) {
        eng.wait_gpu_frames_idle();
        wg_rebuild(eng.device_, eng.allocator_, eng.depth_format_, eng.render_extent_, eng.graphics_queue_, eng.graphics_queue_family_, eng.scene_desc_set_);
    }
    // (the sea has height only with wind or the cascades on; from below the surface the march does it)
    const glm::vec3 eye = eng.current_frame_view_.eye_pos;
    const bool waves = eng.env_->water_wind.w > 1e-4f || water_fft_bound() > 0.0f;
    G.active = waves && !eng.sys<PartySys>().party_sealed() && eye.y > eng.rt_.water_level - 0.5f && eye.y < eng.rt_.water_level + 3000.0f;
    water_grid_set_active(G.active);
}

void WaterSys::water_grid_cull(VkCommandBuffer cmd) {
    Grid& G = g_wg;
    if (!G.active || G.tested == eng.frame_number_) return;
    G.tested = eng.frame_number_;
    const uint32_t slot = uint32_t(eng.frame_number_ % kFrameOverlap);
    // (the pyramid is made anew when the window's size changes; this slot's set is not in use now)
    if (G.hiz[slot] != eng.veg_hiz_arr_view_) {
        VkDescriptorImageInfo ii{ eng.veg_hiz_sampler_, eng.veg_hiz_arr_view_, VK_IMAGE_LAYOUT_GENERAL };
        VkWriteDescriptorSet w{ VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
        w.dstSet = G.set[slot]; w.dstBinding = 2; w.descriptorCount = 1;
        w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; w.pImageInfo = &ii;
        vkUpdateDescriptorSets(eng.device_, 1, &w, 0, nullptr);
        G.hiz[slot] = eng.veg_hiz_arr_view_;
    }
    static const bool all = wg_env_on("VIBE_SEA_GRID_ALL");
    const struct { glm::mat4 vp, prev_vp; glm::vec4 grid; glm::ivec4 mode; } pc{
        eng.current_frame_view_.vp, eng.veg_cull_prev_vp_,
        glm::vec4(float(G.cols), float(G.rows), float(kBorder), float(kBorder)),
        glm::ivec4(all ? -1 : int(eng.occl_mode_ + 0.5f), int(slot * G.room * 5u), 0, 0) };
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, G.cull_pipe);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, G.cull_layout, 0, 1, &G.set[slot], 0, nullptr);
    vkCmdPushConstants(cmd, G.cull_layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pc), &pc);
    vkCmdDispatch(cmd, (G.tiles + 63u) / 64u, 1, 1);
    wg_barrier(cmd, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
               VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_INDIRECT_COMMAND_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_READ_BIT);
}

void WaterSys::render_water_grid(VkCommandBuffer cmd) {
    Grid& G = g_wg;
    if (!G.active) return;
    water_grid_cull(cmd);      // (done with the other culls; here only where a frame had none)
    const FrameView& fv = eng.current_frame_view_;
    PushConstants pc{};
    // (this pass's own numbers, in a matrix the height formula does not read: the grid, and where the commands and the points lie)
    const VkDeviceSize commands = VkDeviceSize(eng.frame_number_ % kFrameOverlap) * G.room * kCommand;
    const uint64_t at[2] = { G.commands.address + commands, G.points.address };
    pc.mvp[0] = glm::vec4(float(G.cols), float(G.rows), float(kBorder), float(kBorder));
    std::memcpy(&pc.mvp[1], at, sizeof(at));
    glm::mat4 proj = fv.proj;
    proj[2][2] = 0.0f;
    proj[3][2] = kNear;
    pc.model = glm::mat4(glm::dmat4(proj) * glm::dmat4(glm::dmat3(fv.view)));
    // (the height formula's constants, as the terrain's full-screen pass has them: the bed's depth)
    pc.color = glm::vec4(0.0f, 0.0f, 11.5f, 22.0f);
    pc.emissive = glm::vec4(
        -std::clamp(eng.rt_.terrain_raymarch_step_factor, 0.05f, 0.8f),
        std::max(1.0f, eng.rt_.terrain_raymarch_lod_near_m * eng.rm_air_lod_k_),
        std::max(eng.rt_.terrain_raymarch_lod_near_m * eng.rm_air_lod_k_ + 1.0f, eng.rt_.terrain_raymarch_lod_far_m * eng.rm_air_lod_k_),
        static_cast<float>(std::clamp(eng.rt_.terrain_raymarch_lod_min_octaves, 2, 8)));
    pc.tex_params = glm::vec4(
        static_cast<float>(std::clamp(eng.rt_.terrain_raymarch_max_steps, 60, 300)),
        static_cast<float>(std::clamp(eng.rt_.terrain_raymarch_shadow_steps, 16, 96)),
        static_cast<float>(std::clamp(eng.rt_.terrain_raymarch_octaves, 4, 24)),
        static_cast<float>(std::clamp(eng.rt_.terrain_raymarch_normal_octaves, 4, 32)));
    // The points of the tiles that are drawn. (The cascades and the solver end in barriers of their own.)
    wg_barrier(cmd, VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT, 0, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, 0);      // (last frame's draw has read them)
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, G.points_pipe);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, G.points_layout, 0, 1, &eng.scene_desc_set_, 0, nullptr);
    vkCmdPushConstants(cmd, G.points_layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pc), &pc);
    vkCmdDispatch(cmd, uint32_t(kTilePoints + 63) / 64u, G.tiles, 1);
    wg_barrier(cmd, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT, VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_READ_BIT);

    vkinit::transition_image_aspect(cmd, G.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_IMAGE_ASPECT_DEPTH_BIT);
    VkClearValue clear{};
    clear.depthStencil.depth = 0.0f;                 // reversed depth: 0 = no sea
    VkRenderingAttachmentInfo da{
        .sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
        .pNext = nullptr,
        .imageView = G.view,
        .imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
        .resolveMode = VK_RESOLVE_MODE_NONE,
        .resolveImageView = VK_NULL_HANDLE,
        .resolveImageLayout = VK_IMAGE_LAYOUT_UNDEFINED,
        .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
        .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
        .clearValue = clear,
    };
    VkRenderingInfo ri{
        .sType = VK_STRUCTURE_TYPE_RENDERING_INFO,
        .pNext = nullptr, .flags = 0,
        .renderArea = { {0, 0}, G.extent },
        .layerCount = 1, .viewMask = 0,
        .colorAttachmentCount = 0, .pColorAttachments = nullptr,
        .pDepthAttachment = &da, .pStencilAttachment = nullptr,
    };
    vkCmdBeginRendering(cmd, &ri);
    VkViewport vp{};
    vp.width = float(G.extent.width); vp.height = float(G.extent.height);
    vp.minDepth = 0.0f; vp.maxDepth = 1.0f;
    vkCmdSetViewport(cmd, 0, 1, &vp);
    VkRect2D sc{ {0, 0}, G.extent };
    vkCmdSetScissor(cmd, 0, 1, &sc);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, G.pipe);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, eng.pipeline_layout_, 0, 1, &eng.scene_desc_set_, 0, nullptr);
    vkCmdPushConstants(cmd, eng.pipeline_layout_, kPushConstantStages, 0, sizeof(PushConstants), &pc);
    vkCmdBindIndexBuffer(cmd, G.index.buffer, G.index.offset, VK_INDEX_TYPE_UINT16);
    vkCmdDrawIndexedIndirect(cmd, G.commands.buffer, G.commands.offset + commands, G.tiles, uint32_t(kCommand));
    vkCmdEndRendering(cmd);
    vkinit::transition_image_aspect(cmd, G.image, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_ASPECT_DEPTH_BIT);
    static const bool kLog = wg_env_on("VIBE_LOG_SEA_GRID");
    if (kLog && (eng.frame_number_ % 120) == 100)
        log::infof("[sea-grid] %d x %d cells (%d px, %d stretched at the sides and bottom) in %u tiles, %u x %u depth picture",
                   G.cols, G.rows, kCellPx, kBorder, G.tiles, G.extent.width, G.extent.height);
}

}  // namespace vibe
