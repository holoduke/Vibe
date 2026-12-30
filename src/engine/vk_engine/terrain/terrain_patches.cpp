// The patch terrain: the visible ground found by rasterising a mesh instead of marching a ray.
//
// The ray march (shaders/terrain_raymarch.frag) finds, for every pixel, where its ray meets the
// height formula - dozens of evaluations of the formula a pixel. This renderer finds the same
// point the way the reference game draws its ground (read from its compiled shaders):
//
//   * ONE grid patch of (N + 3)^2 vertices - N quads a side, the outer ring a skirt that hangs
//     down from the edge - drawn once per instance. An instance is a patch's corner and the
//     spacing of its vertices; the spacing IS the level of detail.
//   * A quadtree on the CPU picks the instances every frame: a node near the camera is split
//     into four of half the spacing, a node out of the view is dropped (frustum planes against
//     the node's box, whose lowest and highest ground are kept from the CPU's own ground
//     function). Seams between levels are hidden by the skirts alone.
//   * The vertex shader (shaders/terrain_patch.vert) places each vertex at the height formula's
//     value there - the formula itself, not a copy.
//
// What is done with the mesh is this engine's own: it is rasterised depth-only, before the
// world pass, into a depth picture of its own, and the terrain's full-screen pass reads this
// pixel's distance there in place of marching (terrain_rm_heightfield.glsl rm_patch_hit) - one
// evaluation of the formula a pixel, to put the point exactly on the surface. Everything after
// that - materials, roads, shadows, the water, what stands in front, the far march beyond the
// patches' reach - is the code it always was. Drawing the patches straight into the world pass
// with the full shader would shade the slivers a level ground is at a distance several times
// over (every small triangle shades whole 2 x 2 blocks), and the world pass's depth is too
// coarse beyond a kilometre to sort far hills; a depth picture with reversed depth has neither
// problem.
//
// Per frame (frame.cpp): update_terrain_patches() before the scene constants are written,
// render_terrain_patch_depth() where the low-resolution terrain would be drawn.
// Setting: rt_.terrain_patches (VIBE_TERRAIN_PATCHES=0|1). VIBE_LOG_TERRAIN_PATCHES=1 logs
// what was drawn. See docs/ARCHITECTURE.md "Patch terrain".

#include "engine/vk_engine.h"
#include "engine/vk_engine/systems/ground.h"
#include "engine/vk_engine/systems/party.h"
#include "engine/vk_engine/systems/plants.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/state/environment.h"
#include "engine/vk_engine/state/terrain_patches.h"
#include "engine/vk_engine/state/terrain_raymarch.h"

#include "engine/cpu_prof.h"
#include "engine/frustum.h"
#include "engine/globe.h"
#include "engine/log.h"
#include "engine/terrain.h"
#include "engine/terrain_patch_nodes.h"
#include "engine/vk_engine/state/forest_omm.h"
#include "engine/vk_initializers.h"
#include "engine/vk_pipelines.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <numeric>
#include <string>

namespace vibe {


// The setting is on and the renderer can run. (The low-resolution terrain and the march
// pre-pass are off then: tr_use_lowres, tr_march_prepass_on.)
bool GroundSys::terrain_patches_on() const {
    return eng.rt_.terrain_patches && eng.rt_.terrain_raymarch_enabled && eng.tp_ && eng.tp_->pipeline != VK_NULL_HANDLE &&
           eng.tp_->inst_map != nullptr;
}

// The pass that works out the heights the mesh patches stand at (terrain_patch_heights.comp).
void GroundSys::init_patch_heights() {
    TerrainPatchState& S = *eng.tp_;
    VkShaderModule module = vkpipe::load_shader_module(eng.device_, std::string(VIBE_SHADER_DIR) + "/terrain_patch_heights.comp.spv");
    if (!module) return;
    const VkDescriptorSetLayout sets[] = { eng.scene_desc_set_layout_, S.cull_set_layout };
    const VkPushConstantRange range{ VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(PushConstants) };
    VkPipelineLayoutCreateInfo layout{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
    layout.setLayoutCount = 2; layout.pSetLayouts = sets;
    layout.pushConstantRangeCount = 1; layout.pPushConstantRanges = &range;
    vk_check(vkCreatePipelineLayout(eng.device_, &layout, nullptr, &S.height_layout), "terrain patch heights layout");
    VkComputePipelineCreateInfo cci{ VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO };
    cci.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    cci.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    cci.stage.module = module;
    cci.stage.pName = "main";
    cci.layout = S.height_layout;
    vk_check(vkCreateComputePipelines(eng.device_, vkpipe::pipeline_cache(), 1, &cci, nullptr, &S.height_pipeline), "terrain patch heights pipeline");
    vkDestroyShaderModule(eng.device_, module, nullptr);
}

// This frame's patches get their places in the kept heights, and the due ones are listed behind the instances (host memory,
// before the submit). Returns how many are due; ~0u: more patches than places - the indexed patches then, which work out their own.
uint32_t GroundSys::place_patch_heights(uint32_t slot) {
    TerrainPatchState& S = *eng.tp_;
    if (S.count > tpnodes::HeightCache::kPlaces) return ~0u;
    if (S.height_serial != globe::chart_serial()) { S.height_cache.clear(); S.height_serial = globe::chart_serial(); }
    static const bool kFresh = std::getenv("VIBE_PATCH_FRESH") != nullptr;      // (every height every frame: to compare)
    const bool fresh = kFresh || (int(eng.occl_mode_ + 0.5f) & 2) == 0;         // (a cut of the camera)
    auto* inst = reinterpret_cast<TerrainPatchState::Instance*>(static_cast<char*>(S.inst_map) + S.inst_offset);
    auto* due = reinterpret_cast<glm::vec4*>(static_cast<TerrainPatchState::Instance*>(S.inst_map) + size_t(kFrameOverlap) * TerrainPatchState::kMaxPatches) + size_t(slot) * tpnodes::HeightCache::kPlaces;
    uint32_t n = 0;
    for (size_t i = 0; i < S.order.size(); ++i) {
        const auto& node = S.list_n[S.order[i]];
        const auto at = S.height_cache.place(node.key, node.level, uint32_t(eng.frame_number_), fresh);
        const glm::vec4& P = S.list[S.order[i]].patch;
        inst[i].view.w = float(at.at * 4096u);
        if (at.due) due[n++] = glm::vec4(P.x, P.y, P.z, float(at.at));
    }
    return n;
}

void GroundSys::init_terrain_patches() {
    // terrain_patch_cull.comp allocates four masks per invocation and
    // terrain_patch_tiles.glsl divides the skirted 66-quad grid in thirds.
    static_assert(TerrainPatchState::kMaxPatches <= 4 * 256);
    static_assert(TerrainPatchState::kN == 64 && TerrainPatchState::kTileAxis == 3);
    // The grid: (kN + 3)^2 vertices in rows, two triangles a quad.
    {
        auto idx = tpnodes::grid_indices<TerrainPatchState::kN>();
        eng.tp_->index_count = uint32_t(idx.size());
        // The direct draw uses the full grid. The indirect indexed draw
        // reads just one tile at firstIndex = index_count.
        const auto tile = tpnodes::grid_indices<TerrainPatchState::kN, TerrainPatchState::kTileAxis>();
        idx.insert(idx.end(), tile.begin(), tile.end());
        VkBufferCreateInfo bci{};
        bci.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        bci.size = idx.size() * sizeof(idx[0]);
        bci.usage = VK_BUFFER_USAGE_INDEX_BUFFER_BIT;
        bci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        VmaAllocationCreateInfo aci{};
        aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_HOST;
        aci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
        VmaAllocationInfo ai{};
        vk_check(vmaCreateBuffer(eng.allocator_, &bci, &aci, &eng.tp_->index_buf, &eng.tp_->index_alloc, &ai), "terrain patch index buffer");
        std::memcpy(ai.pMappedData, idx.data(), idx.size() * sizeof(idx[0]));
        vmaFlushAllocation(eng.allocator_, eng.tp_->index_alloc, 0, VK_WHOLE_SIZE);
    }
    {
        VkBufferCreateInfo bci{};
        bci.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        bci.size = VkDeviceSize(kFrameOverlap) * (TerrainPatchState::kMaxPatches * sizeof(TerrainPatchState::Instance) + tpnodes::HeightCache::kPlaces * sizeof(glm::vec4));
        bci.usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;     // (storage: terrain_patch_cull.comp reads it, terrain_patch_heights.comp its last part)
        bci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        VmaAllocationCreateInfo aci{};
        aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_HOST;
        aci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
        VmaAllocationInfo ai{};
        vk_check(vmaCreateBuffer(eng.allocator_, &bci, &aci, &eng.tp_->inst_buf, &eng.tp_->inst_alloc, &ai), "terrain patch instance buffer");
        eng.tp_->inst_map = ai.pMappedData;
    }
    // Occlusion: the cull's output list and command, its pipeline (terrain_patch_cull.comp).
    {
        VkBufferCreateInfo bci{};
        bci.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        bci.size = VkDeviceSize(kFrameOverlap) * TerrainPatchState::kMaxPatches * TerrainPatchState::kTiles * sizeof(TerrainPatchState::Instance);
        bci.usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
        bci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        VmaAllocationCreateInfo aci{};
        aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        vk_check(vmaCreateBuffer(eng.allocator_, &bci, &aci, &eng.tp_->vis_buf, &eng.tp_->vis_alloc, nullptr), "terrain patch visible buffer");
        bci.size = VkDeviceSize(kFrameOverlap) * sizeof(VkDrawIndexedIndirectCommand);
        bci.usage = VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
        aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_HOST;
        aci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
        VmaAllocationInfo ai{};
        vk_check(vmaCreateBuffer(eng.allocator_, &bci, &aci, &eng.tp_->cmd_buf, &eng.tp_->cmd_alloc, &ai), "terrain patch command buffer");
        eng.tp_->cmd_map = ai.pMappedData;
        std::memset(eng.tp_->cmd_map, 0, size_t(bci.size));

        // The kept heights (8.7 MB), for the mesh patches alone.
        bci.size = eng.patch_mesh_draw_ ? VkDeviceSize(tpnodes::HeightCache::kPlaces) * tpnodes::HeightCache::kHeights * sizeof(float) : sizeof(glm::vec4);
        bci.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
        aci = {};
        aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        vk_check(vmaCreateBuffer(eng.allocator_, &bci, &aci, &eng.tp_->height_buf, &eng.tp_->height_alloc, nullptr), "terrain patch heights");

        VkDescriptorSetLayoutBinding b[5]{};
        for (uint32_t i = 0; i < 3; ++i) b[i] = { i, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
        if (eng.patch_mesh_draw_) b[1].stageFlags |= VK_SHADER_STAGE_MESH_BIT_EXT;
        b[3] = { 3, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
        b[4] = b[1]; b[4].binding = 4;
        VkDescriptorSetLayoutCreateInfo lci{};
        lci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        lci.bindingCount = 5; lci.pBindings = b;
        vk_check(vkCreateDescriptorSetLayout(eng.device_, &lci, nullptr, &eng.tp_->cull_set_layout), "terrain patch cull set layout");
        VkDescriptorPoolSize ps[2] = { { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 4 }, { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1 } };
        VkDescriptorPoolCreateInfo pci{};
        pci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        pci.maxSets = 1; pci.poolSizeCount = 2; pci.pPoolSizes = ps;
        vk_check(vkCreateDescriptorPool(eng.device_, &pci, nullptr, &eng.tp_->cull_pool), "terrain patch cull pool");
        VkDescriptorSetAllocateInfo dai{};
        dai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        dai.descriptorPool = eng.tp_->cull_pool; dai.descriptorSetCount = 1; dai.pSetLayouts = &eng.tp_->cull_set_layout;
        vk_check(vkAllocateDescriptorSets(eng.device_, &dai, &eng.tp_->cull_set), "terrain patch cull set");
        VkDescriptorBufferInfo bi[4] = { { eng.tp_->inst_buf, 0, VK_WHOLE_SIZE }, { eng.tp_->vis_buf, 0, VK_WHOLE_SIZE }, { eng.tp_->cmd_buf, 0, VK_WHOLE_SIZE }, { eng.tp_->height_buf, 0, VK_WHOLE_SIZE } };
        VkWriteDescriptorSet w[4]{};
        for (uint32_t i = 0; i < 4; ++i) {
            w[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            w[i].dstSet = eng.tp_->cull_set; w[i].dstBinding = i < 3 ? i : 4; w[i].descriptorCount = 1;
            w[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; w[i].pBufferInfo = &bi[i];
        }
        vkUpdateDescriptorSets(eng.device_, 4, w, 0, nullptr);
        VkPushConstantRange pr{ VK_SHADER_STAGE_COMPUTE_BIT, 0, 192 };
        VkPipelineLayoutCreateInfo plci{};
        plci.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        plci.setLayoutCount = 1; plci.pSetLayouts = &eng.tp_->cull_set_layout;
        plci.pushConstantRangeCount = 1; plci.pPushConstantRanges = &pr;
        vk_check(vkCreatePipelineLayout(eng.device_, &plci, nullptr, &eng.tp_->cull_layout), "terrain patch cull layout");
        eng.tp_->cull_module = vkpipe::load_shader_module(eng.device_, std::string(VIBE_SHADER_DIR) + "/terrain_patch_cull.comp.spv");
        if (eng.tp_->cull_module) {
            VkComputePipelineCreateInfo cci{};
            cci.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
            cci.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
            cci.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
            cci.stage.module = eng.tp_->cull_module;
            cci.stage.pName = "main";
            cci.layout = eng.tp_->cull_layout;
            vk_check(vkCreateComputePipelines(eng.device_, vkpipe::pipeline_cache(), 1, &cci, nullptr, &eng.tp_->cull_pipeline), "terrain patch cull pipeline");
        }
        write_patch_hiz_binding();
    }
    eng.tp_->vert = vkpipe::load_shader_module(eng.device_, std::string(VIBE_SHADER_DIR) + "/terrain_patch.vert.spv");
    if (eng.tp_->vert) {
        VkVertexInputBindingDescription b0{};
        b0.binding = 0; b0.stride = sizeof(TerrainPatchState::Instance);
        b0.inputRate = VK_VERTEX_INPUT_RATE_INSTANCE;
        VkVertexInputAttributeDescription a0{}, a1{};
        a0.location = 0; a0.binding = 0; a0.format = VK_FORMAT_R32G32B32A32_SFLOAT; a0.offset = 0;
        a1.location = 1; a1.binding = 0; a1.format = VK_FORMAT_R32G32B32A32_SFLOAT; a1.offset = 16;
        vkpipe::GraphicsPipelineConfig cfg{};
        cfg.vert = eng.tp_->vert;
        cfg.frag = VK_NULL_HANDLE;                  // depth only
        cfg.layout = eng.pipeline_layout_;
        cfg.color_attachment_count = 0;
        cfg.depth_format = eng.depth_format_;
        // Only the upper side (and a skirt's outer side) is drawn: an eye that is under the surface
        // for a moment - crouched in a hollow of rough ground - then looks through it at the ground
        // beyond, not at a ceiling. (The grid's upper side is the pipeline's default front face.)
        cfg.cull = VK_CULL_MODE_BACK_BIT;
        cfg.depth_test = true;
        cfg.depth_write = true;
        // NOT the scene's depth, and not subject to VIBE_REVZ / dz_std: this pass has a depth picture and a
        // projection of its own (update_terrain_patches: rel_proj, depth = kNear / distance - the far end at 0
        // with no far plane), in a reversed AND in a standard-depth build alike. Its readers undo exactly
        // that (kPatchNear / z in terrain_rm_heightfield.glsl, terrain_rm_main_water.glsl, hiz_build.comp
        // mode 2), so GREATER here and the 0 clear below are right in both builds. Do not turn them round.
        cfg.own_depth = true;
        cfg.depth_compare = VK_COMPARE_OP_GREATER;
        cfg.vbindings = { b0 };
        cfg.vattrs = { a0, a1 };
        eng.tp_->pipeline = vkpipe::build_graphics_pipeline(eng.device_, cfg);
        if (eng.patch_mesh_draw_ && eng.tp_->cull_pipeline) {
            static_assert(TerrainPatchState::kN == 64 && TerrainPatchState::kMaxPatches == 1024);
            VkDescriptorSetLayout sets[] = {eng.scene_desc_set_layout_, eng.tp_->cull_set_layout};
            VkPushConstantRange range{VK_SHADER_STAGE_MESH_BIT_EXT, 0, sizeof(PushConstants)};
            VkPipelineLayoutCreateInfo layout{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
            layout.setLayoutCount = 2;
            layout.pSetLayouts = sets;
            layout.pushConstantRangeCount = 1;
            layout.pPushConstantRanges = &range;
            if (vkCreatePipelineLayout(eng.device_, &layout, nullptr, &eng.tp_->mesh_layout) == VK_SUCCESS) {
                cfg.vert = vkpipe::load_shader_module(eng.device_, std::string(VIBE_SHADER_DIR) + "/terrain_patch.mesh.spv");
                cfg.mesh_stage = true;
                cfg.layout = eng.tp_->mesh_layout;
                init_patch_heights();
                if (cfg.vert && eng.tp_->height_pipeline) {
                    try { eng.tp_->mesh_pipeline = vkpipe::build_graphics_pipeline(eng.device_, cfg); }
                    catch (const std::runtime_error&) { log::info("[terrain] mesh pipeline unavailable, using indexed patches"); }
                    vkDestroyShaderModule(eng.device_, cfg.vert, nullptr);
                }
            }
        }
    }
    log::infof("[terrain] patches: grid %d x %d quads + skirt, %u indices, %s", TerrainPatchState::kN, TerrainPatchState::kN, eng.tp_->index_count,
               eng.tp_->pipeline ? "pipeline built" : "NO pipeline (shader missing)");
}

void GroundSys::destroy_terrain_patches() {
    if (!eng.tp_) return;
    jobs::wait(eng.tp_->job);                       // (the node boxes being sampled write into tp_)
    if (eng.tp_->mesh_pipeline) vkDestroyPipeline(eng.device_, eng.tp_->mesh_pipeline, nullptr);
    if (eng.tp_->mesh_layout) vkDestroyPipelineLayout(eng.device_, eng.tp_->mesh_layout, nullptr);
    if (eng.tp_->height_pipeline) vkDestroyPipeline(eng.device_, eng.tp_->height_pipeline, nullptr);
    if (eng.tp_->height_layout) vkDestroyPipelineLayout(eng.device_, eng.tp_->height_layout, nullptr);
    if (eng.tp_->height_buf) vmaDestroyBuffer(eng.allocator_, eng.tp_->height_buf, eng.tp_->height_alloc);
    eng.tp_->height_pipeline = VK_NULL_HANDLE; eng.tp_->height_layout = VK_NULL_HANDLE; eng.tp_->height_buf = VK_NULL_HANDLE;
    eng.tp_->mesh_pipeline = VK_NULL_HANDLE;
    eng.tp_->mesh_layout = VK_NULL_HANDLE;
    if (eng.tp_->pipeline) vkDestroyPipeline(eng.device_, eng.tp_->pipeline, nullptr);
    if (eng.tp_->vert) vkDestroyShaderModule(eng.device_, eng.tp_->vert, nullptr);
    if (eng.tp_->index_buf) vmaDestroyBuffer(eng.allocator_, eng.tp_->index_buf, eng.tp_->index_alloc);
    if (eng.tp_->inst_buf) vmaDestroyBuffer(eng.allocator_, eng.tp_->inst_buf, eng.tp_->inst_alloc);
    if (eng.tp_->vis_buf) vmaDestroyBuffer(eng.allocator_, eng.tp_->vis_buf, eng.tp_->vis_alloc);
    if (eng.tp_->cmd_buf) vmaDestroyBuffer(eng.allocator_, eng.tp_->cmd_buf, eng.tp_->cmd_alloc);
    if (eng.tp_->cull_pipeline) vkDestroyPipeline(eng.device_, eng.tp_->cull_pipeline, nullptr);
    if (eng.tp_->cull_layout) vkDestroyPipelineLayout(eng.device_, eng.tp_->cull_layout, nullptr);
    if (eng.tp_->cull_pool) vkDestroyDescriptorPool(eng.device_, eng.tp_->cull_pool, nullptr);
    if (eng.tp_->cull_set_layout) vkDestroyDescriptorSetLayout(eng.device_, eng.tp_->cull_set_layout, nullptr);
    if (eng.tp_->cull_module) vkDestroyShaderModule(eng.device_, eng.tp_->cull_module, nullptr);
    eng.tp_->vis_buf = eng.tp_->cmd_buf = VK_NULL_HANDLE; eng.tp_->cmd_map = nullptr;
    eng.tp_->cull_pipeline = VK_NULL_HANDLE; eng.tp_->cull_layout = VK_NULL_HANDLE; eng.tp_->cull_pool = VK_NULL_HANDLE;
    eng.tp_->cull_set_layout = VK_NULL_HANDLE; eng.tp_->cull_module = VK_NULL_HANDLE; eng.tp_->cull_set = VK_NULL_HANDLE; eng.tp_->hiz_bound = false;
    eng.tp_->pipeline = VK_NULL_HANDLE; eng.tp_->vert = VK_NULL_HANDLE;
    eng.tp_->index_buf = eng.tp_->inst_buf = VK_NULL_HANDLE;
    eng.tp_->inst_map = nullptr;
}

// Pick this frame's patches. Before update_scene_ubo (the scene constants say whether the
// march pre-pass runs, which it does not while the patches are drawn).
void GroundSys::update_terrain_patches() {
    if (!eng.tp_) return;
    TerrainPatchState& S = *eng.tp_;
    S.active = false;
    S.count = 0;
    S.drawn = S.drawn_early = S.culled = false;
    const bool on = terrain_patches_on();
    // A settings change can happen after this frame's allocation point.
    // Fall back to the full pass until depth and colour both match.
    const auto path = render::terrain_path(eng.rt_.terrain_raymarch_enabled, on, eng.rt_.terrain_raymarch_scale);
    // The full-size targets are intentional while the two-output shader
    // compiles. Its completion queues one resize if this mode is still active.
    const bool need_low = path == render::TerrainPath::Low && !eng.terrain_lite_lr_build_.valid();
    if (need_low != eng.tr_->lowres_targets ||
        (path == render::TerrainPath::PatchGrid) != (eng.tr_->grid_extent.width != 0))
        eng.tr_lowres_recreate_pending_ = true;
    if (!on) return;
    if (eng.tr_->lr_extent.width != eng.render_extent_.width || eng.tr_->lr_extent.height != eng.render_extent_.height ||
        eng.tr_->lr_depth_view == VK_NULL_HANDLE) {
        eng.tr_lowres_recreate_pending_ = true;         // (not yet at full size: the march, this frame)
        return;
    }
    const FrameView& fv = eng.current_frame_view_;
    const glm::vec3 eye = fv.eye_pos;
    // From the air the whole landscape is the far march's (terrain_raymarch.frag `air`:
    // the eye above terrainMaxHeight() + 60 = the highest ground, 120 m, + 80 + 60).
    S.range = eng.rt_.terrain_extended ? 6144.f : TerrainPatchState::kRange;
    if (eye.y > (eng.rt_.terrain_extended ? 4800.f : 260.f)) return;

    const bool home = globe::current().home;
    const float wl = eng.rt_.water_level;
    const auto ground = [&](float x, float z) {
        return home ? eng.sample_terrain_height(x, z) : world_drawn_ground_height(x, z, wl, 9);
    };
    S.cam_h = std::max(eye.y - ground(eye.x, eye.z), 0.0f);
    const bool adaptive = forest_omm::adaptive_ground;

    // A node's lowest and highest ground: 5 x 5 samples of the CPU's ground, kept. The CPU's
    // ground is not the drawn one to the centimetre (fewer octaves, no close relief), and the
    // samples miss what lies between them: a margin that grows with the node.
    // (2026-12-05: sampled on a worker, a node not yet sampled drawn with its parent's box - engine/terrain_patch_nodes.h)
    if (S.bounds_serial != globe::chart_serial() || S.bounds.size() > 60000) {
        S.bounds.clear();
        S.want.clear(); S.asked.clear();          // (a running job's nodes are dropped when it lands: its serial is old)
        S.bounds_serial = globe::chart_serial();
    }
    // The worker's boxes, when it is done (and still of this chart and this ground).
    if (!S.job_in.empty() && !S.job.busy()) {
        if (S.job_serial == S.bounds_serial && S.job_home == home)
            for (size_t i = 0; i < S.job_in.size(); ++i) S.bounds.emplace(S.job_in[i].key, TerrainPatchState::Bounds{ S.job_out[i].lo, S.job_out[i].hi, S.job_out[i].residual });
        for (const auto& a : S.job_in) S.asked.erase(a.key);
        S.job_in.clear();
    }
    // VIBE_TP_SYNC_BOUNDS=1: every box sampled on the frame thread when first looked at (the old way, to compare)
    static const bool kSyncBounds = std::getenv("VIBE_TP_SYNC_BOUNDS") != nullptr;
    S.bounds_made = 0;
    S.bounds_borrowed = 0;
    const auto t_frame0 = std::chrono::steady_clock::now();
    constexpr double kSyncBudgetMs = 1.0;          // boxes sampled at once a frame (coarse nodes come first in the walk), the rest are asked for
    const auto ask = [&](int level, int ix, int iz, uint64_t key) {
        if (S.asked.insert(key).second) S.want.push_back({ key, level, ix, iz });
    };
    const auto node_bounds = [&](int level, int ix, int iz, float size, TerrainPatchState::Bounds parent, bool has_parent) {
        const uint64_t key = tpnodes::key(level, ix, iz);
        auto it = S.bounds.find(key);
        if (it != S.bounds.end()) return it->second;
        if (kSyncBounds || !has_parent ||
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t_frame0).count() < kSyncBudgetMs) {
            const tpnodes::Bounds tb = tpnodes::sample(ground, ix, iz, size, adaptive);
            TerrainPatchState::Bounds b{ tb.lo, tb.hi, tb.residual };
            S.bounds.emplace(key, b);
            ++S.bounds_made;
            return b;
        }
        ask(level, ix, iz, key);
        ++S.bounds_borrowed;
        parent.residual = -1.f;
        return parent;
    };

    // Split a node while the camera is nearer than kSplit times its side: vertices are then
    // never further apart than about 1 / (kSplit * kN) of their distance - two to five pixels.
    static const float kSplit = [] { const char* e = std::getenv("VIBE_TEST_PATCH_SPLIT"); return e ? std::clamp(float(std::atof(e)), 0.75f, 6.0f) : 2.0f; }();
    const Frustum& fr = fv.frustum;
    S.list.clear(); S.list_d.clear(); S.list_n.clear();
    std::fill(std::begin(S.per_level), std::end(S.per_level), 0);
    const auto t_pick = std::chrono::steady_clock::now();
    struct SlowLog {      // (a pick over 8 ms says why: how many node boxes it had to sample)
        const decltype(t_pick)& t0; TerrainPatchState& S; bool home;
        ~SlowLog() {
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            if (ms > 8.0) log::warnf("[terrain-patches] slow pick %.1f ms: %d node boxes sampled, %d borrowed (%s), %zu kept", ms, S.bounds_made, S.bounds_borrowed, home ? "home" : "away", S.bounds.size());
        }
    } slow_log{ t_pick, S, home };
    // Scale projected spacing with viewport height, within the vertex budget.
    const float split = eye.y > 260.f ? kSplit * std::clamp(float(eng.render_extent_.height)/1080.f, .65f, 1.35f) : kSplit;
    const float range = S.range;
    const float focal_px = std::abs(fv.proj[1][1]) * float(eng.render_extent_.height) * .5f;
    // (levels under 0: in snow only, by distance alone)
    const int finest = eng.env_ && eng.env_->snow > 0.05f ? -TerrainPatchState::kSnowLevels : 0;
    const auto refine = [&](const TerrainPatchState::Bounds& b, float dist, float size) {
        return adaptive ? tpnodes::refine(dist, size, split, b.residual, focal_px, TerrainPatchState::kN, b.split)
                        : dist < split * size;
    };
    // Keep an aligned hierarchy for the shader from the same asynchronous
    // node samples as the patch picker. Queue missing leaves, never wait.
    if (eng.rt_.terrain_height_cache && eng.rt_.terrain_extended && eye.y > 260.f) {
        // The nodes of 256 m, the cells' own size. (Till 2026-12-30 these were level 7, 2 km nodes, asked for by the 256 m cells' numbers:
        // the heights of land eight times as far off.)
        constexpr int kCell = 4;
        static_assert(float(TerrainPatchState::kN) * TerrainPatchState::kSpacing0 * float(1 << kCell) == 256.f);
        const int x0=int(std::floor(eye.x/256.f))-8, z0=int(std::floor(eye.z/256.f))-8;
        S.height_origin=glm::vec2(x0,z0)*256.f;
        for (int j=0;j<16;++j) for (int i=0;i<16;++i) {
            const auto key=tpnodes::key(kCell,x0+i,z0+j);
            auto it=S.bounds.find(key);
            auto& cell=S.heights.range[j*16+i];
            if (it==S.bounds.end()) { cell={1,-1}; ask(kCell,x0+i,z0+j,key); }
            else cell={it->second.lo,it->second.hi};
        }
        S.heights.reduce();
    }
    struct Node { int level, ix, iz; TerrainPatchState::Bounds pb; bool has_parent; };
    Node stack[256];
    int sp = 0;
    {
        const int top = TerrainPatchState::kLevels - 1;
        const float size = TerrainPatchState::side(top);
        const int x0 = int(std::floor((eye.x - range) / size)), x1 = int(std::floor((eye.x + range) / size));
        const int z0 = int(std::floor((eye.z - range) / size)), z1 = int(std::floor((eye.z + range) / size));
        for (int iz = z0; iz <= z1; ++iz)
            for (int ix = x0; ix <= x1; ++ix)
                if (sp < 200) stack[sp++] = { top, ix, iz, {0.0f, 0.0f}, false };
    }
    while (sp > 0) {
        const Node n = stack[--sp];
        const float size = TerrainPatchState::side(n.level);
        const TerrainPatchState::Bounds b = n.level < 0 ? n.pb : node_bounds(n.level, n.ix, n.iz, size, n.pb, n.has_parent);
        const glm::vec3 mn(float(n.ix) * size, b.lo, float(n.iz) * size), mx(mn.x + size, b.hi, mn.z + size);
        const glm::vec3 near_p = glm::clamp(eye, mn, mx);
        const float dist = glm::length(near_p - eye);
        if (dist > range) continue;
        // The patches use the world's side and near planes, with no far
        // plane. Reversed projection swaps the two depth planes.
#ifdef VIBE_REVZ
        constexpr int near_plane = 5;
#else
        constexpr int near_plane = 4;
#endif
        const float skirt = tpnodes::skirt_depth(mn.x - eye.x, mn.z - eye.z, size, S.cam_h);
        bool out = false;
        for (int p = 0; p < 5 && !out; ++p) {
            const glm::vec4& pl = fr.planes[p == 4 ? near_plane : p];
            const glm::vec3 v(pl.x > 0.0f ? mx.x : mn.x, pl.y > 0.0f ? mx.y : mn.y - skirt, pl.z > 0.0f ? mx.z : mn.z);
            out = glm::dot(glm::vec3(pl), v) + pl.w < 0.0f;
        }
        if (out) continue;
        // Reserve a slot for every pending node. When the budget runs
        // out, keep the parent instead of dropping a later visible patch.
        const bool subdivide = S.list.size() + sp + 4 <= TerrainPatchState::kMaxPatches &&
            (n.level > 0 ? refine(b, dist, size) : n.level > finest && dist < TerrainPatchState::kSnowReach[-n.level]) && sp + 4 <= 256;
        if (adaptive && b.residual >= 0.f && n.level > 0 && b.split != subdivide)
            S.bounds.at(tpnodes::key(n.level, n.ix, n.iz)).split = subdivide;
        if (subdivide) {
            for (int k = 0; k < 4; ++k) stack[sp++] = { n.level - 1, n.ix * 2 + (k & 1), n.iz * 2 + (k >> 1), b, true };
            continue;
        }
        TerrainPatchState::Instance in{};
        in.patch = glm::vec4(mn.x, mn.z, TerrainPatchState::side(n.level) / float(TerrainPatchState::kN), range);
        // (.yz: the box terrain_patch_cull.comp tests - down to the skirt's foot at the patch's far side)
        in.view = glm::vec4(S.cam_h, b.lo - skirt, b.hi, 0.0f);
        S.list.push_back(in);
        S.list_d.push_back(dist);
        S.list_n.push_back({ tpnodes::key(n.level, n.ix, n.iz), n.level });
        ++S.per_level[std::max(n.level, 0)];
    }
    // AHEAD: the same tree from where the camera will be in tpnodes::kLeadS seconds, every side (no view
    // test - the camera may turn), only asking for the boxes it lacks. Every other frame while moving.
    {
        glm::vec3 vel(0.0f);
        if (S.last_eye_ok && eng.last_frame_dt_ > 1e-4f) {
            vel = (eye - S.last_eye) / eng.last_frame_dt_;
            if (glm::length(vel) > 400.0f) vel = glm::vec3(0.0f);      // (a jump, not travel)
        }
        S.last_eye = eye; S.last_eye_ok = true;
        const glm::vec3 ahead = tpnodes::lead_point(eye, vel, tpnodes::kLeadS, tpnodes::kLeadMax);
        if (!kSyncBounds && ahead != eye && (eng.frame_number_ & 1u) == 0u) {
            const int top = TerrainPatchState::kLevels - 1;
            const float tsize = TerrainPatchState::side(top);
            sp = 0;
            const int x0 = int(std::floor((ahead.x - range) / tsize)), x1 = int(std::floor((ahead.x + range) / tsize));
            const int z0 = int(std::floor((ahead.z - range) / tsize)), z1 = int(std::floor((ahead.z + range) / tsize));
            for (int iz = z0; iz <= z1; ++iz)
                for (int ix = x0; ix <= x1; ++ix)
                    if (sp < 200) stack[sp++] = { top, ix, iz, {0.0f, 0.0f}, false };
            while (sp > 0) {
                const Node n = stack[--sp];
                const float size = TerrainPatchState::side(n.level);
                const uint64_t key = tpnodes::key(n.level, n.ix, n.iz);
                TerrainPatchState::Bounds b = n.pb;
                if (auto it = S.bounds.find(key); it != S.bounds.end()) b = it->second;
                else if (n.has_parent) { ask(n.level, n.ix, n.iz, key); b.residual = -1.f; }
                else continue;                     // (a top node not yet seen: the walk from the eye samples it when it comes in range)
                const glm::vec3 mn(float(n.ix) * size, b.lo, float(n.iz) * size), mx(mn.x + size, b.hi, mn.z + size);
                const float dist = glm::length(glm::clamp(ahead, mn, mx) - ahead);
                if (dist > range) continue;
                if (n.level > 0 && refine(b, dist, size) && sp + 4 <= 256)
                    for (int k = 0; k < 4; ++k) stack[sp++] = { n.level - 1, n.ix * 2 + (k & 1), n.iz * 2 + (k >> 1), b, true };
            }
        }
    }
    // Hand what was asked to a worker (one job at a time, up to kJobMax nodes, nearest the eye first).
    if (S.job_in.empty() && !S.want.empty()) {
        const size_t n = std::min<size_t>(S.want.size(), size_t(tpnodes::kJobMax));
        const auto node_d2 = [&](const TerrainPatchState::Ask& a) {
            const float size = TerrainPatchState::side(a.level);
            const float dx = (float(a.ix) + 0.5f) * size - eye.x, dz = (float(a.iz) + 0.5f) * size - eye.z;
            return dx * dx + dz * dz;
        };
        if (n < S.want.size())
            std::nth_element(S.want.begin(), S.want.begin() + ptrdiff_t(n), S.want.end(),
                             [&](const TerrainPatchState::Ask& a, const TerrainPatchState::Ask& b) { return node_d2(a) < node_d2(b); });
        S.job_in.assign(S.want.begin(), S.want.begin() + ptrdiff_t(n));
        S.want.erase(S.want.begin(), S.want.begin() + ptrdiff_t(n));
        S.job_out.assign(n, TerrainPatchState::Bounds{ 0.0f, 0.0f });
        S.job_serial = S.bounds_serial;
        S.job_home = home;
        TerrainPatchState* st = &S;
        jobs::run_long(S.job, [this, st, home, wl, adaptive] {
            CPU_SCOPE("+tp-bounds-job");
            const auto g = [&](float x, float z) { return home ? eng.sample_terrain_height(x, z) : world_drawn_ground_height(x, z, wl, 9); };
            for (size_t i = 0; i < st->job_in.size(); ++i) {
                const auto& a = st->job_in[i];
                const float size = TerrainPatchState::side(a.level);
                const tpnodes::Bounds b = tpnodes::sample(g, a.ix, a.iz, size, adaptive);
                st->job_out[i] = { b.lo, b.hi, b.residual };
            }
        });
    }
    if (S.list.empty()) return;
    // Nearest first: what lies behind is then rejected by the depth test before it is filled.
    S.order.resize(S.list.size());
    std::iota(S.order.begin(), S.order.end(), 0u);
    std::sort(S.order.begin(), S.order.end(), [&](uint32_t a, uint32_t b) { return S.list_d[a] < S.list_d[b]; });
    const uint32_t slot = uint32_t(eng.frame_number_ % kFrameOverlap);
    S.inst_offset = VkDeviceSize(slot) * TerrainPatchState::kMaxPatches * sizeof(TerrainPatchState::Instance);
    auto* dst = reinterpret_cast<TerrainPatchState::Instance*>(static_cast<char*>(S.inst_map) + S.inst_offset);
    for (size_t i = 0; i < S.order.size(); ++i) dst[i] = S.list[S.order[i]];
    S.count = uint32_t(S.list.size());

    // The patches' own projection: the world's (with this frame's sub-pixel offset), its depth
    // replaced by near / distance - reversed, exact at any range, no far plane.
    glm::mat4 proj = fv.proj;
    proj[2][2] = 0.0f;
    proj[3][2] = TerrainPatchState::kNear;
    S.rel_proj = glm::mat4(glm::dmat4(proj) * glm::dmat4(glm::dmat3(fv.view)));
    S.active = true;

    static const bool kLog = std::getenv("VIBE_LOG_TERRAIN_PATCHES") != nullptr;
    if (kLog && (eng.frame_number_ % 120) == 100) {
        const uint32_t vper = uint32_t(TerrainPatchState::kN + 3) * uint32_t(TerrainPatchState::kN + 3);
        std::string lv;
        for (int l = 0; l < TerrainPatchState::kLevels; ++l) lv += (l ? " " : "") + std::to_string(S.per_level[l]);
        log::infof("[terrain-patches] %u patches (per level, finest first: %s), %u vertices, %u triangles; camera %.1f m above the ground; node bounds kept %zu (+%d this frame)",
                   S.count, lv.c_str(), S.count * vper, S.count * (S.index_count / 3), double(S.cam_h), S.bounds.size(), S.bounds_made);
    }
}

// The patches, depth only, into the low-resolution terrain's depth target (full size while the
// patches are on; scene binding 11). In its own pass, before the world pass.
void GroundSys::render_terrain_patch_depth(VkCommandBuffer cmd) {
    if (!eng.tp_ || !eng.tp_->active || eng.tp_->count == 0 || eng.tp_->drawn) return;
    TerrainPatchState& S = *eng.tp_;
    S.drawn = true;
    // (from a cellar no ground is to be seen: the picture says "nothing anywhere", and the GPU is not asked about a single patch)
    const bool sealed = eng.sys<PartySys>().party_sealed();
    PushConstants pc{};
    pc.mvp = eng.current_frame_view_.vp;
    pc.model = S.rel_proj;
    pc.prev_mvp = eng.current_frame_view_.vp;
    // (the constants of the terrain's full-screen pass - world_render.cpp render_world - which the
    //  height formula in the vertex shader reads as the fragment shader does)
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
    bool mesh = false;                  // drawn as mesh patches, from the kept heights
    // Occlusion (VIBE_NO_PATCH_OCCL=1: off): the patches hidden behind last frame's depth are
    // left out of the list on the GPU, and the list is drawn with one indirect draw. On a camera
    // cut only the current frustum is used. The mesh path passes a nine-tile mask per patch.
    static const bool no_occl = std::getenv("VIBE_NO_PATCH_OCCL") != nullptr;
    const uint32_t slot = uint32_t(S.inst_offset / (TerrainPatchState::kMaxPatches * sizeof(TerrainPatchState::Instance)));
    if (!sealed && !no_occl && S.cull_pipeline && S.hiz_bound) {
        static const bool kLog = std::getenv("VIBE_LOG_TERRAIN_PATCHES") != nullptr;
        if (kLog && (eng.frame_number_ % 120) == 100) {
            // (the command this slot held: kFrameOverlap frames ago, finished - the fence waited for it)
            const auto* c = static_cast<const VkDrawIndexedIndirectCommand*>(S.cmd_map) + slot;
            const uint32_t tiles = S.mesh_pipeline ? 1u : TerrainPatchState::kTiles;
            log::infof("[terrain-patches] occlusion: %u of %u %s drawn (%d frames ago); mode %d", c->instanceCount, S.count_slot[slot] * tiles,
                       S.mesh_pipeline ? "patches" : "tiles", int(kFrameOverlap), int(eng.occl_mode_ + 0.5f));
        }
        S.count_slot[slot] = S.count;
        const uint32_t due = S.mesh_pipeline ? place_patch_heights(slot) : ~0u;
        mesh = due != ~0u;
        if (kLog && mesh && (eng.frame_number_ % 120) == 100) log::infof("[terrain-patches] heights worked out for %u of %u patches", due, S.count);
        struct { glm::vec4 planes[6]; glm::vec4 cam; glm::mat4 prev_vp; glm::uvec4 info; } cull{};
        const FrameView& fv = eng.current_frame_view_;
        for (int i = 0; i < 6; ++i) cull.planes[i] = fv.frustum.planes[i];
        cull.cam = glm::vec4(fv.eye_pos, float(int(eng.occl_mode_ + 0.5f) & 2));      // (last frame's pyramid only: layer 1 is these patches)
        cull.prev_vp = eng.veg_cull_prev_vp_;
        cull.info = glm::uvec4(S.count, slot * TerrainPatchState::kMaxPatches, mesh ? 121u : S.index_count, slot * 5u);
        VkMemoryBarrier2 mb{};
        mb.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
        mb.srcStageMask  = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_2_HOST_BIT | (mesh ? VK_PIPELINE_STAGE_2_MESH_SHADER_BIT_EXT : 0);      // (mesh: last frame's draw has read the heights)
        mb.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT | VK_ACCESS_2_HOST_WRITE_BIT;
        mb.dstStageMask  = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        mb.dstAccessMask = VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT | VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
        VkDependencyInfo dep{};
        dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
        dep.memoryBarrierCount = 1; dep.pMemoryBarriers = &mb;
        vkCmdPipelineBarrier2(cmd, &dep);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, S.cull_pipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, S.cull_layout, 0, 1, &S.cull_set, 0, nullptr);
        vkCmdPushConstants(cmd, S.cull_layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(cull), &cull);
        vkCmdDispatch(cmd, 1, 1, 1);
        if (mesh && due > 0) {          // (beside the cull: neither waits for the other)
            pc.grass_params = glm::vec4(float(kFrameOverlap * TerrainPatchState::kMaxPatches * 2 + slot * tpnodes::HeightCache::kPlaces), S.cam_h, 0.0f, 0.0f);
            const VkDescriptorSet sets[] = { eng.scene_desc_set_, S.cull_set };
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, S.height_pipeline);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, S.height_layout, 0, 2, sets, 0, nullptr);
            vkCmdPushConstants(cmd, S.height_layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pc), &pc);
            vkCmdDispatch(cmd, (tpnodes::HeightCache::kHeights + 63) / 64, due, 1);
        }
        mb.srcStageMask  = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        mb.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
        mb.dstStageMask  = VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_2_VERTEX_ATTRIBUTE_INPUT_BIT;
        mb.dstAccessMask = VK_ACCESS_2_INDIRECT_COMMAND_READ_BIT | VK_ACCESS_2_VERTEX_ATTRIBUTE_READ_BIT;
        if (mesh) {
            mb.dstStageMask |= VK_PIPELINE_STAGE_2_MESH_SHADER_BIT_EXT;
            mb.dstAccessMask |= VK_ACCESS_2_SHADER_STORAGE_READ_BIT;
        }
        vkCmdPipelineBarrier2(cmd, &dep);
        S.culled = true;
        eng.prof_mark(cmd, "patch_heights");
    }
    vkinit::transition_image_aspect(cmd, eng.tr_->lr_depth_image, VK_IMAGE_LAYOUT_UNDEFINED,
                                    VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_IMAGE_ASPECT_DEPTH_BIT);
    VkClearValue clear{};
    clear.depthStencil.depth = 0.0f;                // 0 = nothing: the pass's own depth (kNear / distance), in every build - see its pipeline
    VkRenderingAttachmentInfo depth_att{
        .sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
        .pNext = nullptr,
        .imageView = eng.tr_->lr_depth_view,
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
        .renderArea = { {0, 0}, eng.tr_->lr_extent },
        .layerCount = 1, .viewMask = 0,
        .colorAttachmentCount = 0, .pColorAttachments = nullptr,
        .pDepthAttachment = &depth_att, .pStencilAttachment = nullptr,
    };
    vkCmdBeginRendering(cmd, &ri);
    VkViewport vp{};
    vp.width  = static_cast<float>(eng.tr_->lr_extent.width);
    vp.height = static_cast<float>(eng.tr_->lr_extent.height);
    vp.minDepth = 0.0f; vp.maxDepth = 1.0f;
    vkCmdSetViewport(cmd, 0, 1, &vp);
    VkRect2D sc{ {0, 0}, eng.tr_->lr_extent };
    vkCmdSetScissor(cmd, 0, 1, &sc);
    if (sealed) {
        // (cleared, no more)
    } else if (mesh) {
        VkDescriptorSet sets[] = {eng.scene_desc_set_, S.cull_set};
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, S.mesh_pipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, S.mesh_layout, 0, 2, sets, 0, nullptr);
        pc.grass_params.x = float(slot * TerrainPatchState::kMaxPatches);
        vkCmdPushConstants(cmd, S.mesh_layout, VK_SHADER_STAGE_MESH_BIT_EXT, 0, sizeof(pc), &pc);
        eng.patch_mesh_draw_(cmd, S.cmd_buf, slot * sizeof(VkDrawIndexedIndirectCommand), 1, sizeof(VkDrawIndexedIndirectCommand));
    } else {
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, S.pipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, eng.pipeline_layout_, 0, 1, &eng.scene_desc_set_, 0, nullptr);
        vkCmdPushConstants(cmd, eng.pipeline_layout_, kPushConstantStages, 0, sizeof(PushConstants), &pc);
        vkCmdBindIndexBuffer(cmd, S.index_buf, 0, VK_INDEX_TYPE_UINT16);
        if (S.culled) {
            const VkDeviceSize tile_offset = S.inst_offset * TerrainPatchState::kTiles;
            vkCmdBindVertexBuffers(cmd, 0, 1, &S.vis_buf, &tile_offset);
            vkCmdDrawIndexedIndirect(cmd, S.cmd_buf, VkDeviceSize(slot) * sizeof(VkDrawIndexedIndirectCommand), 1, sizeof(VkDrawIndexedIndirectCommand));
        } else {
            vkCmdBindVertexBuffers(cmd, 0, 1, &S.inst_buf, &S.inst_offset);
            vkCmdDrawIndexed(cmd, S.index_count, S.count, 0, 0, 0);
        }
    }
    vkCmdEndRendering(cmd);
    vkinit::transition_image_aspect(cmd, eng.tr_->lr_depth_image, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
                                    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_ASPECT_DEPTH_BIT);
}

// The pyramid the cull reads (both layers; vegetation.cpp calls this when it is made again).
void GroundSys::write_patch_hiz_binding() {
    if (!eng.tp_ || !eng.tp_->cull_set || !eng.veg_hiz_arr_view_ || !eng.veg_hiz_sampler_) return;
    VkDescriptorImageInfo ii{ eng.veg_hiz_sampler_, eng.veg_hiz_arr_view_, VK_IMAGE_LAYOUT_GENERAL };
    VkWriteDescriptorSet w{};
    w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    w.dstSet = eng.tp_->cull_set; w.dstBinding = 3; w.descriptorCount = 1;
    w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    w.pImageInfo = &ii;
    vkUpdateDescriptorSets(eng.device_, 1, &w, 0, nullptr);
    eng.tp_->hiz_bound = true;
}

// THIS FRAME'S TERRAIN AS AN OCCLUDER (2026-11-30; docs/ARCHITECTURE.md "Occlusion test"). Called
// before the object culls (frame.cpp, after occlusion_begin): the patches - culled against last
// frame's pyramid - are drawn now instead of before the terrain pass (their depth picture is
// read only by that pass and nothing in between touches it), and layer 1 of the pyramid is made
// from them: a hill hides trees, plants, rocks and castle clusters in the very frame it is
// drawn - after a camera cut, a teleport or a fast turn too, where last frame's depth is of no
// use. The world's slow fields (wm_cache_bake) the height formula reads are brought up to date
// first; its later call then has nothing to do. VIBE_NO_TERRAIN_OCCL=1: the patches are drawn
// where they were, and the culls see last frame's depth only.
void GroundSys::terrain_patches_early(VkCommandBuffer cmd) {
    static const bool off = std::getenv("VIBE_NO_TERRAIN_OCCL") != nullptr || std::getenv("VIBE_NO_HIZ") != nullptr ||
                            std::getenv("VIBE_HIZ_OLD") != nullptr;
    if (off || !terrain_patches_active() || !eng.tr_->lr_depth_view) return;
    // Use the same readiness as the procedural terrain draw. The separate
    // mesh water plane may never be requested on this rendering path.
    if (!eng.terrain_detail_ready()) return;
    eng.wm_cache_bake(cmd);
    eng.prof_mark(cmd, "patch_fields");
    render_terrain_patch_depth(cmd);
    eng.prof_mark(cmd, "patch_draw");
    eng.tp_->drawn_early = true;
    if (!eng.sys<PartySys>().party_sealed()) eng.sys<PlantsSys>().build_terrain_hiz(cmd);      // (no ground drawn: nothing it could hide)
}

bool GroundSys::terrain_patches_active() const { return eng.tp_ && eng.tp_->active && eng.tp_->count > 0; }

} // namespace vibe
