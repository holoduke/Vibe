// The baked ground texture: the ground's material kept in pictures round the camera, so the
// terrain pass does not work it out again for every pixel of every frame.
//
// What it is, and what is in the pictures: shaders/terrain_rm_bake.glsl. In short - kLevels
// square pictures of kSize texels, each level's texel twice the last, all centred on the camera;
// a texel's place in a picture is its world index modulo kSize (the sampler repeats), so when
// the camera moves only the strips that came into a level's window are drawn anew. They are
// drawn by a build of the terrain shader itself (terrain_bake.frag.spv, -DVIBE_BAKE): the same
// material code, standing over each texel at the level's own distance.
//
// update_terrain_bake(), once a frame before the world pass:
//   * the material's inputs are hashed (terrain_bake_signature, from the scene constants: snow,
//     season, the palette, the road, the chart ...). When the hash has changed and then stood
//     still for 20 frames, every level is filled in tiles, coarsest first.
//   * ordinary motion draws new strips immediately. Large moves queue the affected
//     tiles. The terrain pass shades pixels itself until the required levels are ready.
// The terrain pass (terrain_raymarch.frag, with the patch terrain only) reads the pictures for
// ground nearer than 512 x t0 (1.6 km; 64 x t0 with VIBE_NO_GROUND_VT=1) and works the material
// out itself beyond that, on steep faces, under water and round footprints.
//
// The levels are kept block-compressed: the bake draws into uncompressed staging pictures and
// terrain_bake_bc.comp encodes the same rectangles (VIBE_GROUND_VT_RAW=1: uncompressed).
//
// Setting: rt_.terrain_bake (VIBE_TERRAIN_BAKE=0|1). VIBE_LOG_TERRAIN_BAKE=1 logs what is drawn.

#include "engine/clipmap_scroll.h"
#include "engine/vk_engine.h"
#include "engine/vk_engine/systems/terrain_data.h"
#include "engine/vk_engine/systems/ground.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/scene_ubo.h"
#include "engine/vk_engine/state/terrain_bake.h"

#include "engine/bake_levels.h"
#include "engine/bake_octaves.h"
#include "engine/globe.h"
#include "engine/highway_jn_key.h"
#include "engine/log.h"
#include "engine/vk_initializers.h"
#include "engine/vk_pipelines.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <string>

namespace vibe {

void TerrainDataSys::init_terrain_bake() {
    TerrainBakeState& S = *eng.tb_;
    // The far levels (7..9: the ground out to 1.6 km from the cache too). VIBE_NO_GROUND_VT=1: the
    // near seven only, as before (the terrain pass is told by terrain_bake_read_t0).
    {
        const char* e = std::getenv("VIBE_NO_GROUND_VT");
        S.levels = (e && std::atoi(e) != 0) ? TerrainBakeState::kNearLevels : TerrainBakeState::kLevels;
    }
    // The normal's two numbers want more than 8 bits (the asphalt's gloss shows steps).
    S.format[0] = VK_FORMAT_R8G8B8A8_UNORM;
    S.format[1] = VK_FORMAT_R16G16_UNORM;
    S.format[2] = VK_FORMAT_R8G8B8A8_UNORM;
    {
        VkFormatProperties fp{};
        vkGetPhysicalDeviceFormatProperties(eng.physical_device_, S.format[1], &fp);
        const VkFormatFeatureFlags need = VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
        if ((fp.optimalTilingFeatures & need) != need) S.format[1] = VK_FORMAT_R16G16_SFLOAT;
    }
    // Block compression (terrain_bake_bc.comp): BC7 / BC5 / BC3 when the device filters them and
    // the encoder is there. VIBE_GROUND_VT_RAW=1: uncompressed, as before.
    {
        const char* e = std::getenv("VIBE_GROUND_VT_RAW");
        S.bc = !(e && std::atoi(e) != 0);
        const VkFormat bcf[3] = { VK_FORMAT_BC7_UNORM_BLOCK, VK_FORMAT_BC5_UNORM_BLOCK, VK_FORMAT_BC3_UNORM_BLOCK };
        for (int i = 0; i < 3 && S.bc; ++i) {
            VkFormatProperties fp{};
            vkGetPhysicalDeviceFormatProperties(eng.physical_device_, bcf[i], &fp);
            if (!(fp.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT)) S.bc = false;
        }
        if (S.bc) {
            VkFormatProperties fp{};
            vkGetPhysicalDeviceFormatProperties(eng.physical_device_, VK_FORMAT_R32G32B32A32_UINT, &fp);
            if (!(fp.optimalTilingFeatures & VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT)) S.bc = false;
        }
        if (S.bc) {
            S.bc_module = vkpipe::load_shader_module(eng.device_, std::string(VIBE_SHADER_DIR) + "/terrain_bake_bc.comp.spv");
            if (!S.bc_module) S.bc = false;
        }
        if (S.bc)
            for (int i = 0; i < 3; ++i) { S.stage_format[i] = S.format[i]; S.format[i] = bcf[i]; }
    }
    for (int i = 0; i < 3; ++i) {
        VkImageCreateInfo ici{};
        ici.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        ici.imageType = VK_IMAGE_TYPE_2D;
        ici.format = S.format[i];
        ici.extent = { uint32_t(TerrainBakeState::kSize), uint32_t(TerrainBakeState::kSize), 1 };
        ici.mipLevels = 1;
        ici.arrayLayers = uint32_t(S.layers());
        ici.samples = VK_SAMPLE_COUNT_1_BIT;
        ici.tiling = VK_IMAGE_TILING_OPTIMAL;
        ici.usage = S.bc ? (VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT) : (VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
        // (compressed: written as 128-bit blocks through a R32G32B32A32_UINT view of each layer)
        if (S.bc) ici.flags = VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT | VK_IMAGE_CREATE_BLOCK_TEXEL_VIEW_COMPATIBLE_BIT | VK_IMAGE_CREATE_EXTENDED_USAGE_BIT;
        ici.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        ici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        VmaAllocationCreateInfo aci{};
        aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        vk_check(vmaCreateImage(eng.allocator_, &ici, &aci, &S.image[i], &S.alloc[i], nullptr), "terrain bake image");
        VkImageViewCreateInfo vci{};
        vci.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        vci.image = S.image[i];
        vci.viewType = VK_IMAGE_VIEW_TYPE_2D_ARRAY;
        vci.format = S.format[i];
        vci.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, uint32_t(S.layers()) };
        VkImageViewUsageCreateInfo vu{};       // (a BC view is only sampled; the storage use is the block view's)
        vu.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_USAGE_CREATE_INFO;
        vu.usage = VK_IMAGE_USAGE_SAMPLED_BIT;
        vci.pNext = S.bc ? &vu : nullptr;
        vk_check(vkCreateImageView(eng.device_, &vci, nullptr, &S.array_view[i]), "terrain bake view");
        vci.pNext = nullptr;
        for (int l = 0; l < S.layers(); ++l) {
            vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
            vci.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, uint32_t(l), 1 };
            if (S.bc) {
                vci.format = VK_FORMAT_R32G32B32A32_UINT;
                vk_check(vkCreateImageView(eng.device_, &vci, nullptr, &S.block_view[i][l]), "terrain bake block view");
                vci.format = S.format[i];
            } else {
                vk_check(vkCreateImageView(eng.device_, &vci, nullptr, &S.layer_view[i][l]), "terrain bake layer view");
            }
        }
        if (!S.bc) continue;
        // The staging picture the bake draws into (one level's size, uncompressed).
        ici.flags = 0;
        ici.format = S.stage_format[i];
        ici.arrayLayers = 1;
        ici.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
        vk_check(vmaCreateImage(eng.allocator_, &ici, &aci, &S.stage[i], &S.stage_alloc[i], nullptr), "terrain bake staging");
        vci.image = S.stage[i];
        vci.format = S.stage_format[i];
        vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
        vci.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        vk_check(vkCreateImageView(eng.device_, &vci, nullptr, &S.stage_view[i]), "terrain bake staging view");
    }
    {
        VkSamplerCreateInfo si{};
        si.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
        si.magFilter = VK_FILTER_LINEAR;
        si.minFilter = VK_FILTER_LINEAR;
        si.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
        si.addressModeU = si.addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        vk_check(vkCreateSampler(eng.device_, &si, nullptr, &S.sampler), "terrain bake sampler");
    }
    // (readable from the start: the terrain shader's bindings must be valid before anything is baked)
    vkinit::one_time_submit(eng.device_, eng.graphics_queue_, eng.graphics_queue_family_, [&](VkCommandBuffer cb) {
        for (int i = 0; i < 3; ++i) {
            VkImageMemoryBarrier b{};
            b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
            b.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
            b.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            b.image = S.image[i];
            b.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, VK_REMAINING_ARRAY_LAYERS };
            b.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
            vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
            if (!S.stage[i]) continue;
            b.image = S.stage[i];
            vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
        }
    });
    VkDescriptorImageInfo ii[3]{};
    VkWriteDescriptorSet w[3]{};
    for (int i = 0; i < 3; ++i) {
        ii[i] = { S.sampler, S.array_view[i], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        w[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w[i].dstSet = eng.scene_desc_set_;
        w[i].dstBinding = uint32_t(46 + i);
        w[i].descriptorCount = 1;
        w[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        w[i].pImageInfo = &ii[i];
    }
    vkUpdateDescriptorSets(eng.device_, 3, w, 0, nullptr);

    // The encoder's sets, one a level: 0..2 the staging pictures, 3..5 the level's block views.
    if (S.bc) {
        VkDescriptorSetLayoutBinding b[6]{};
        for (uint32_t i = 0; i < 6; ++i) {
            b[i].binding = i;
            b[i].descriptorType = i < 3 ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER : VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
            b[i].descriptorCount = 1;
            b[i].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
        }
        VkDescriptorSetLayoutCreateInfo lci{};
        lci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        lci.bindingCount = 6; lci.pBindings = b;
        vk_check(vkCreateDescriptorSetLayout(eng.device_, &lci, nullptr, &S.bc_set_layout), "terrain bake bc set layout");
        const uint32_t nl = uint32_t(S.layers());
        VkDescriptorPoolSize ps[2] = { { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 3 * nl }, { VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 3 * nl } };
        VkDescriptorPoolCreateInfo pci{};
        pci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        pci.maxSets = nl; pci.poolSizeCount = 2; pci.pPoolSizes = ps;
        vk_check(vkCreateDescriptorPool(eng.device_, &pci, nullptr, &S.bc_pool), "terrain bake bc pool");
        for (int l = 0; l < S.layers(); ++l) {
            VkDescriptorSetAllocateInfo dai{};
            dai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
            dai.descriptorPool = S.bc_pool; dai.descriptorSetCount = 1; dai.pSetLayouts = &S.bc_set_layout;
            vk_check(vkAllocateDescriptorSets(eng.device_, &dai, &S.bc_set[l]), "terrain bake bc set");
            VkDescriptorImageInfo bi[6]{};
            VkWriteDescriptorSet bw[6]{};
            for (uint32_t i = 0; i < 6; ++i) {
                bi[i] = i < 3 ? VkDescriptorImageInfo{ S.sampler, S.stage_view[i], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL }
                              : VkDescriptorImageInfo{ VK_NULL_HANDLE, S.block_view[i - 3][l], VK_IMAGE_LAYOUT_GENERAL };
                bw[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
                bw[i].dstSet = S.bc_set[l]; bw[i].dstBinding = i; bw[i].descriptorCount = 1;
                bw[i].descriptorType = b[i].descriptorType;
                bw[i].pImageInfo = &bi[i];
            }
            vkUpdateDescriptorSets(eng.device_, 6, bw, 0, nullptr);
        }
        VkPushConstantRange pcr{ VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(glm::ivec4) * 2 };
        VkPipelineLayoutCreateInfo pli{};
        pli.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        pli.setLayoutCount = 1; pli.pSetLayouts = &S.bc_set_layout;
        pli.pushConstantRangeCount = 1; pli.pPushConstantRanges = &pcr;
        vk_check(vkCreatePipelineLayout(eng.device_, &pli, nullptr, &S.bc_layout), "terrain bake bc layout");
        VkComputePipelineCreateInfo cci{};
        cci.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
        cci.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        cci.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
        cci.stage.module = S.bc_module;
        cci.stage.pName = "main";
        cci.layout = S.bc_layout;
        vk_check(vkCreateComputePipelines(eng.device_, vkpipe::pipeline_cache(), 1, &cci, nullptr, &S.bc_pipeline), "terrain bake bc pipeline");
    }

    if (eng.terrain_raymarch_vert_module_) {
        vkpipe::GraphicsPipelineConfig cfg{};
        cfg.vert = eng.terrain_raymarch_vert_module_;       // the full-screen triangle
        cfg.layout = eng.pipeline_layout_;
        cfg.color_formats = S.bc ? std::vector<VkFormat>{ S.stage_format[0], S.stage_format[1], S.stage_format[2] }
                                 : std::vector<VkFormat>{ S.format[0], S.format[1], S.format[2] };
        cfg.depth_format = VK_FORMAT_UNDEFINED;
        cfg.cull = VK_CULL_MODE_NONE;
        cfg.depth_test = false;
        cfg.depth_write = false;
        // (in the queue of the large builds, vk_pipelines.h: first - the smallest, and the ground's
        // look waits for it)
        S.build = vkpipe::build_graphics_pipeline_async(eng.device_, cfg, -1,
            {std::string(VIBE_SHADER_DIR) + "/terrain_bake.frag.spv",4454148});
    }
    const double mtex = double(TerrainBakeState::kSize) * TerrainBakeState::kSize / (1024.0 * 1024.0);
    log::infof("[terrain] baked ground texture: %d levels and %d finer ones of %d x %d texels (3 pictures, %.0f MB%s), level 0 at %.2f cm a texel",
               S.levels, TerrainBakeState::kFine, TerrainBakeState::kSize, TerrainBakeState::kSize,
               S.bc ? double(S.layers()) * mtex * 3.0 + mtex * 12.0 : double(S.layers()) * mtex * 12.0,
               S.bc ? ": BC7 / BC5 / BC3 + 48 MB staging" : ", uncompressed",
               double(TerrainBakeState::kTexel0) * 100.0);
}

void TerrainDataSys::destroy_terrain_bake() {
    if (!eng.tb_) return;
    TerrainBakeState& S = *eng.tb_;
    if (S.build.valid()) S.pipeline = S.build.get();
    if (S.pipeline) vkDestroyPipeline(eng.device_, S.pipeline, nullptr);
    if (S.sampler) vkDestroySampler(eng.device_, S.sampler, nullptr);
    if (S.bc_pipeline) vkDestroyPipeline(eng.device_, S.bc_pipeline, nullptr);
    if (S.bc_layout) vkDestroyPipelineLayout(eng.device_, S.bc_layout, nullptr);
    if (S.bc_pool) vkDestroyDescriptorPool(eng.device_, S.bc_pool, nullptr);
    if (S.bc_set_layout) vkDestroyDescriptorSetLayout(eng.device_, S.bc_set_layout, nullptr);
    if (S.bc_module) vkDestroyShaderModule(eng.device_, S.bc_module, nullptr);
    for (int i = 0; i < 3; ++i) {
        for (VkImageView& v : S.block_view[i]) if (v) vkDestroyImageView(eng.device_, v, nullptr);
        if (S.stage_view[i]) vkDestroyImageView(eng.device_, S.stage_view[i], nullptr);
        if (S.stage[i]) vmaDestroyImage(eng.allocator_, S.stage[i], S.stage_alloc[i]);
        for (VkImageView& v : S.layer_view[i]) if (v) vkDestroyImageView(eng.device_, v, nullptr);
        if (S.array_view[i]) vkDestroyImageView(eng.device_, S.array_view[i], nullptr);
        if (S.image[i]) vmaDestroyImage(eng.allocator_, S.image[i], S.alloc[i]);
    }
    S = TerrainBakeState{};
}

// The ground is made anew (sculpting, a crater): so are the pictures.
// (A crater changes it too, but only round itself: update_terrain_bake draws that part again and
//  this call, arriving with the crater or a frame or two later, is then not a reason to make
//  everything again.)
void TerrainDataSys::terrain_bake_invalidate() { if (eng.tb_) eng.tb_->height_dirty = true; }
// The ground inside a box changed (a region's height tile: regions.cpp): only that part of the
// pictures is drawn again.
void TerrainDataSys::terrain_bake_redraw(float x0, float z0, float x1, float z1, bool later) {
    static const bool kLater = [] { const char* e = std::getenv("VIBE_BAKE_LATER"); return !e || std::atoi(e) != 0; }();      // VIBE_BAKE_LATER=0: far ground that changed is drawn at once, as near ground is
    if (eng.tb_ && later && kLater) {
        const glm::vec4 b(x0, z0, x1, z1);
        for (auto& q : eng.tb_->later)
            if (q.box.x <= b.x && q.box.y <= b.y && q.box.z >= b.z && q.box.w >= b.w) { q.levels = ~0u; return; }
        if (eng.tb_->later.size() < 1024) { eng.tb_->later.push_back({ b, ~0u }); return; }
    }
    if (eng.tb_ && eng.tb_->redo_boxes.size() < 256) eng.tb_->redo_boxes.push_back(glm::vec4(x0, z0, x1, z1));
    else if (eng.tb_) eng.tb_->height_dirty = true;
}

// What the ground's material is worked out from, hashed: called by update_scene_ubo with the
// frame's scene constants. (Not the sun, not the camera: lighting stays per pixel, and the
// pictures follow the camera by themselves.)
void TerrainDataSys::terrain_bake_signature(const SceneUBO& d) {
    uint64_t h = 1469598103934665603ull;
    const auto add = [&](const void* p, size_t n) {
        const unsigned char* b = static_cast<const unsigned char*>(p);
        for (size_t i = 0; i < n; ++i) { h ^= b[i]; h *= 1099511628211ull; }
    };
    const auto addv = [&](const glm::vec4& v) { add(&v, sizeof(v)); };
    // (VIBE_LOG_TERRAIN_BAKE: the running hash after each group of inputs, so a change can be NAMED)
    static const bool lg_groups = std::getenv("VIBE_LOG_TERRAIN_BAKE") != nullptr;
    static constexpr int kGroups = 8;
    // VIBE_BAKE_K_STEPS=1: the camera's height factor in the hash in 11 steps, every step all ten levels made again (before 2026-12-07)
    static const bool kbake_steps = std::getenv("VIBE_BAKE_K_STEPS") != nullptr;
    static const char* const kGroupName[kGroups] = { "palette", "road / site / extra", "flower fields", "junctions", "stream", "water / globe / season", "viewport / perf", "formula / chart / textures" };
    static uint64_t g_was[kGroups] = {};
    uint64_t g_now[kGroups] = {};
    int gi = 0;
    const auto group = [&]() { if (lg_groups && gi < kGroups) g_now[gi++] = h; };
    addv(d.rm_rock); addv(d.rm_ground_dry); addv(d.rm_ground_green); addv(d.rm_red_sand);
    addv(d.terrain_sand_color); addv(d.grass_color_ground); addv(d.grass_color_ground_far); addv(d.grass_color_bottom);
    group();
    addv(d.road_info); addv(d.spom_params); addv(d.site_ground); addv(d.site_shape); addv(d.terrain_extra);
    group();
    for (const glm::vec4& f : d.flower_field) addv(f);       // (the ground in a flower field takes the field's colour with distance)
    group();
    // (a junction's paving and markings: highway.h Junction. Not the records as they are: their metres along the
    //  road are counted from the road field's own reference, which is another with every new field - each one
    //  was taken for a change of the ground and all ten pictures were drawn again, 42 million texels, three
    //  times on the coast drive. engine/highway_jn_key.h)
    for (size_t r = 0; r + 3 < sizeof(d.hw_jn) / sizeof(d.hw_jn[0]); r += 4) {
        float key[16];
        highway::jn_bake_key(&d.hw_jn[r], key);
        add(key, sizeof(key));
    }
    group();
    addv(d.stream_info); for (const glm::vec4& f : d.stream_pts) addv(f); for (const glm::vec4& f : d.stream_cdepth) addv(f); for (const glm::vec4& f : d.stream_shape) addv(f); for (const glm::vec4& f : d.stream_pools) addv(f); addv(d.stream_green);      // (the stream's channel is cut into the ground: engine/water_course.h)
    group();
    // (the profiling sweep's "shadows off" bits - 4, 8, 16, 32 - are the light's, not the ground's: with them in the key
    //  such a step measured the cache being made again)
    const float skip_bits = float(int(d.globe_info.w) & ~(4 | 8 | 16 | 32));
    const float q[] = { d.water_params.x, d.water_params.y, std::floor(d.ripple_info.z), d.globe_info.x, skip_bits,
                        std::round(d.season.x * 64.0f), std::round(d.season.y * 64.0f), std::round(d.season.z * 64.0f), std::round(d.season.w * 64.0f),
                        d.rm_perf.normal_px,
                        float(eng.rt_.terrain_raymarch_octaves), float(eng.rt_.terrain_raymarch_normal_octaves),
                        // (the formula's distances grow with the camera's height over the water - in steps
                        //  here: read to the last digit they changed every frame of a drive over a hill, and
                        //  the pictures were never made)
                        eng.rt_.terrain_raymarch_lod_near_m, eng.rt_.terrain_raymarch_lod_far_m, kbake_steps ? std::round(std::log2(std::max(eng.rm_air_lod_k_, 1.0f)) * 2.0f) : 0.0f,
                        float(eng.rt_.terrain_raymarch_lod_min_octaves), float(globe::chart_serial()), eng.rt_.textures_enabled ? 1.0f : 0.0f };
    add(q, 9 * sizeof(float)); group();
    // (not the render height, nor the texture bias that goes with it - bits 256..2048: a changed resolution moves the distance the levels
    //  are made for a little, no more. update_terrain_bake draws a level again in place when it has moved far enough)
    const int flags = d.rm_perf.flags & (2 | 64 | 128 | 4096 | 8192 | 16384 | 65536);
    add(&flags, sizeof(flags));
    add(q + 9, sizeof(float)); group();
    eng.tb_->bias_now = float((d.rm_perf.flags >> 8) & 15) * 0.25f;
    // The woodland tint is baked at the far levels. Only the draw
    // distance affects it. Never hash the address, camera or moving sun.
    add(&d.tree_shadow_map.z, sizeof(d.tree_shadow_map.z));
    add(q + 10, sizeof(q) - 10 * sizeof(float)); group();
    // (the height factor is not in the hash: what it changes - each level's octaves - is followed level by level,
    //  engine/bake_octaves.h; update_terrain_bake draws a level whose count changed again in place)
    {
        bake_octaves::In in;
        in.k = eng.rm_air_lod_k_;
        in.near_m = eng.rt_.terrain_raymarch_lod_near_m; in.far_m = eng.rt_.terrain_raymarch_lod_far_m;
        in.octaves = eng.rt_.terrain_raymarch_octaves; in.normal_octaves = eng.rt_.terrain_raymarch_normal_octaves;
        in.min_octaves = eng.rt_.terrain_raymarch_lod_min_octaves;
        in.t0 = std::min(3.2f, TerrainBakeState::kTexel0 * float(eng.render_extent_.height) / 1.68f);      // (= update_terrain_bake's S.t0)
        in.pixel = d.viewport.w; in.normal_px = d.rm_perf.normal_px;
        const auto key = bake_octaves::key<TerrainBakeState::kLevels>(in);
        for (int l = 0; l < TerrainBakeState::kLevels; ++l)
            eng.tb_->okey_now[l] = { key[size_t(3 * l)], key[size_t(3 * l + 1)], key[size_t(3 * l + 2)] };
    }
    // (VIBE_LOG_TERRAIN_BAKE: every change of the inputs - each one costs all the pictures)
    if (static const bool lg = std::getenv("VIBE_LOG_TERRAIN_BAKE") != nullptr; lg && h != eng.tb_->sig && eng.tb_->sig != 0)
    {
        // (the hash runs on through the groups: the first group after which it differs is the one that changed)
        const char* which = "?";
        for (int k = 0; k < kGroups; ++k) if (g_now[k] != g_was[k]) { which = kGroupName[k]; break; }
        log::infof("[terrain-bake] frame %llu: the material's inputs changed (%s) - every level will be drawn again", static_cast<unsigned long long>(eng.frame_number_), which);
    }
    if (lg_groups) std::memcpy(g_was, g_now, sizeof(g_was));
    eng.tb_->sig = h;
}

VkDescriptorImageInfo TerrainDataSys::terrain_bake_picture(int i) const { return { eng.tb_->sampler, eng.tb_->array_view[i], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL }; }
bool TerrainDataSys::terrain_bake_ready() const { return eng.tb_ && eng.tb_->ready && (eng.sys<GroundSys>().terrain_patches_active() || eng.tb_->air); }
bool TerrainDataSys::terrain_bake_readable() const { return eng.tb_ && (eng.tb_->ready || eng.tb_->filling) && (eng.sys<GroundSys>().terrain_patches_active() || eng.tb_->air); }
// The ground before the feet (engine/foot_ground.h) for the terrain pass, in one even number: how many levels finer than 0 may be
// read, in quarters, and by what share of the pixels, in fifteenths (terrain_rm_bake.glsl rm_bake_near takes them apart).
float TerrainDataSys::terrain_bake_near() const {
    if (!eng.tb_ || !eng.tb_->ready || !eng.sys<GroundSys>().terrain_patches_active()) return 0.0f;
    return 2.0f * (std::floor(eng.tb_->near_levels * 4.0f) + 16.0f * std::floor(eng.tb_->near_on * 15.0f));
}
// (with the first level in use this frame in the eights: terrain_raymarch.frag takes the two apart)
float TerrainDataSys::terrain_bake_t0() const { return eng.tb_ ? eng.tb_->t0 + 8.0f * float(eng.tb_->lmin) : 0.0f; }
// The same for the terrain pass, plus 4 when the far levels are not there (VIBE_NO_GROUND_VT=1;
// t0 is at most 3.2: terrain_raymarch.frag takes the 4 off and reads levels 0..6 only).
float TerrainDataSys::terrain_bake_read_t0() const {
    // (the profiling sweep's "far ground cache off" step: bit 268435456 of prof_rm_skip_ - gfx_quality.cpp)
    const bool no_far = eng.tb_ && (eng.tb_->levels < TerrainBakeState::kLevels || (eng.prof_rm_skip_ & 268435456) != 0);
    // (128 more while a fill runs: nearer than the first level the pictures are not to be read)
    return eng.tb_ ? terrain_bake_t0() + (no_far ? 4.0f : 0.0f) + (eng.tb_->ready ? 0.0f : 128.0f) : 0.0f;
}

void TerrainDataSys::update_terrain_bake(VkCommandBuffer cmd) {
    if (!eng.tb_) return;
    TerrainBakeState& S = *eng.tb_;
    S.texels_frame = 0;
    if (S.build.valid() && S.build.wait_for(std::chrono::milliseconds(0)) == std::future_status::ready) {
        S.pipeline = S.build.get();
        log::info("[terrain] baked ground texture: its shader is compiled");
    }
    static const bool kLogState = std::getenv("VIBE_LOG_TERRAIN_BAKE") != nullptr;
    // FROM THE AIR (the eye above 260 m: terrain_raymarch.frag `air`, where the patch terrain is not drawn) the
    // pictures are made and read too (2026-12-08): the ground pass worked out every pixel's material there,
    // 2.1 to 2.9 ms 300 to 700 m up. The setting for the patch terrain still has to be on (the pass's way of
    // reading them is that of the patch terrain). The terrain pass is told by a negative t0 (world_render.cpp).
    {
        // (VIBE_AIR_BAKE=0: not from the air, as before)
        static const bool kAirBake = [] { const char* e = std::getenv("VIBE_AIR_BAKE"); return !e || std::atoi(e) != 0; }();
        S.air = kAirBake && eng.sys<GroundSys>().terrain_patches_on() && !eng.sys<GroundSys>().terrain_patches_active() && eng.current_frame_view_.eye_pos.y > 260.0f;
    }
    if (kLogState && (eng.frame_number_ % 120) == 60)
        log::infof("[terrain-bake] state: setting %d, shader %d, patches drawn %d, ready %d, inputs unchanged for %d frames%s; %u levels redrawn for the height's octaves",
                   eng.rt_.terrain_bake ? 1 : 0, S.pipeline ? 1 : 0, eng.sys<GroundSys>().terrain_patches_active() ? 1 : 0, S.ready ? 1 : 0, S.sig_still,
                   S.sig != S.sig_baked ? " (changed since the pictures were made)" : "", S.okey_redraws);
    if (!eng.rt_.terrain_bake || !S.pipeline || !(eng.sys<GroundSys>().terrain_patches_active() || S.air)) { S.ready = S.filling = false; return; }

    // Craters (scene.craters: the bowl in the height, the mud, the paving gone): what is new or
    // changed in the list is drawn again in every level, at once and only within its reach.
    std::vector<glm::vec4> redo;
    for (size_t i = 0; i < eng.craters_.size(); ++i)
        if (i >= S.craters_seen.size() || S.craters_seen[i] != eng.craters_[i]) redo.push_back(eng.craters_[i]);
    if (!redo.empty()) { S.craters_seen = eng.craters_; S.crater_last = redo; S.crater_cool = 4; }
    else if (S.craters_seen.size() != eng.craters_.size()) S.craters_seen = eng.craters_;
    if (S.height_dirty) {
        S.height_dirty = false;
        if (S.crater_cool > 0) redo = S.crater_last;      // (the crater's bowl reached the height texture now)
        else S.sig_baked = ~0ull;                         // (sculpting: anywhere)
    }
    if (S.crater_cool > 0) --S.crater_cool;
    // Made again when the material's inputs have changed and then stood still for a moment
    // (snow that is still falling changes them every few frames: no use chasing it).
    if (S.sig != S.sig_baked) {
        if (S.sig == S.sig_seen) ++S.sig_still; else { S.sig_seen = S.sig; S.sig_still = 0; }
        S.ready = S.filling = false;
        if (S.sig_still < 20) return;
        if (!land_map_here() && ++S.land_wait < 240) return;      // (its colour goes by the lie of the land: made once, with it - terrain/land_map.cpp)
        S.land_wait = 0;
        S.sig_baked = S.sig;
        for (auto& lv : S.level) lv = {};
        S.redo_boxes.clear(); S.later.clear();                // (everything is drawn again anyway)
    }
    // Level 0 is made for the distance at which one of its texels is one pixel (never further
    // than its window allows: 3.2 m).
    S.t0 = std::min(3.2f, TerrainBakeState::kTexel0 * float(eng.render_extent_.height) / 1.68f);

    const int N = TerrainBakeState::kSize, H = N / 2;
    const glm::vec3 eye = eng.current_frame_view_.eye_pos;
    auto& updates = S.updates;
    updates.clear();
    const auto& rects = updates.rects();
    const auto add_world = [&](int level, int x0, int x1, int z0, int z1) {
        if (x1 <= x0 || z1 <= z0) return;
        // (compressed: whole 4 x 4 blocks - the encoder reads and writes blocks; a picture texel drawn
        //  beyond the box is still drawn right for the window it is in)
        if (S.bc) {
            x0 &= ~3; z0 &= ~3; x1 = std::min((x1 + 3) & ~3, x0 + N); z1 = std::min((z1 + 3) & ~3, z0 + N);
        }
        updates.wrap(level, N, {x0, z0, x1, z1});
    };
    for (int l = 0; l < S.layers(); ++l) {
        const TerrainBakeState::Level& lv = S.level[l];
        if (lv.full_redraw()) continue;
        const double texel = double(TerrainBakeState::kTexel0) * S.scale(l);
        const glm::ivec2 w0 = lv.c - H;
        for (const glm::vec4& cr : redo) {
            const double reach = 3.0 * double(std::max(cr.w, 0.5f)) + 1.0;
            const int x0 = std::max(int(std::floor((cr.x - reach) / texel)), w0.x), x1 = std::min(int(std::ceil((cr.x + reach) / texel)), w0.x + N);
            const int z0 = std::max(int(std::floor((cr.z - reach) / texel)), w0.y), z1 = std::min(int(std::ceil((cr.z + reach) / texel)), w0.y + N);
            add_world(l, x0, x1, z0, z1);
        }
    }
    // Keep edits to already drawn tiles even while other tiles are filling.
    for (int l = 0; l < S.layers(); ++l) {
        const auto& lv = S.level[l];
        if (lv.full_redraw()) continue;
        const double texel = double(TerrainBakeState::kTexel0) * S.scale(l);
        const glm::ivec2 w0 = lv.c - H;
        for (const glm::vec4& bx : S.redo_boxes) {
            const int x0 = std::max(int(std::floor(double(bx.x) / texel)), w0.x), x1 = std::min(int(std::ceil(double(bx.z) / texel)), w0.x + N);
            const int z0 = std::max(int(std::floor(double(bx.y) / texel)), w0.y), z1 = std::min(int(std::ceil(double(bx.w) / texel)), w0.y + N);
            if (x1 <= x0 || z1 <= z0) continue;
            add_world(l, x0, x1, z0, z1);
        }
    }
    S.redo_boxes.clear();
    const uint32_t crater_texels = updates.texels();
    // At speed the finest levels are left alone: their windows are the narrowest in metres, so
    // they are the ones a moving camera redraws most of (at 40 m/s level 0 alone was a third of
    // the texels drawn per frame, 1 ms in all), and what they hold - detail of millimetres - is
    // not seen on ground that crosses the screen that fast. Above 12 m/s reading starts at level
    // 1, above 28 m/s at level 2; slower again, the finer levels are filled before they are read.
    {
        const float dt = glm::clamp(eng.last_frame_dt_, 1.0f / 500.0f, 0.1f);
        const float v = glm::length(glm::vec2(eye.x - S.prev_eye.x, eye.z - S.prev_eye.z)) / dt;
        S.prev_eye = eye;
        S.speed += (std::min(v, 400.0f) - S.speed) * 0.1f;
        if (S.speed > 28.0f) S.speed_min = 2;
        else if (S.speed > 12.0f) S.speed_min = std::max(S.speed_min == 2 && S.speed > 20.0f ? 2 : 1, 1);
        else if (S.speed < 8.0f) S.speed_min = 0;
    }
    // FLYING (engine/bake_levels.h, 2026-12-11): the levels made for ground nearer than the eye is high are never read,
    // and at an aircraft's speed the finer ones cost more texels a second than the GPU has (measured: the pass was
    // 15 - 23 ms of every frame of a fast flight, at every height). VIBE_BAKE_FLY_RATE=<texels a second>: the
    // strips' allowance in the air (0: the rule off, as before).
    bool flying = false;
    {
        static const float kRate = [] { const char* e = std::getenv("VIBE_BAKE_FLY_RATE"); return e ? float(std::atof(e)) : 8.0e6f; }();      // VIBE_BAKE_FLY_RATE=<texels a second>: what the baked ground's strips may cost in the air (0: every level kept, as before 2026-12-11)
        bake_levels::In in;
        in.h = eye.y - std::max(eng.sample_terrain_height(eye.x, eye.z), eng.rt_.water_level);
        in.speed = S.speed; in.t0 = S.t0; in.texel0 = TerrainBakeState::kTexel0; in.size = N; in.levels = S.levels; in.rate = kRate;
        flying = kRate > 0.0f && bake_levels::flying(in.h);
        S.fly_min = kRate > 0.0f ? bake_levels::next_first_level(S.fly_min, in) : 0;
        S.want_min = std::max(S.speed_min, S.fly_min);
#ifdef __APPLE__      // (at this size of picture level 0 is for ground nearer than 1.6 m, level 1 than 3.2 m: under the feet, and three quarters of what a walk drew)
        static const int kFirst = [] { const char* e = std::getenv("VIBE_BAKE_FIRST"); return e ? std::atoi(e) : 2; }();
        if (S.t0 < 2.4f) S.want_min = std::max(S.want_min, kFirst);
#endif
    }
    // Gather all movement and edits before spending the rest of the frame on fills.
    const int T = N / 8;
    static_assert(T % 4 == 0 && TerrainBakeState::kSnap % 4 == 0);  // BC block alignment
    for (int l = S.levels - 1; l >= 0; --l) {
        TerrainBakeState::Level& lv = S.level[l];
        if (l < S.want_min) { updates.forget(l); lv = {}; continue; }
        const double step = double(TerrainBakeState::kTexel0) * double(1 << l) * double(TerrainBakeState::kSnap);
        const glm::ivec2 c(int(std::llround(double(eye.x) / step)) * TerrainBakeState::kSnap,
                           int(std::llround(double(eye.z) / step)) * TerrainBakeState::kSnap);
        if (lv.full_redraw() || std::abs(c.x - lv.c.x) >= N || std::abs(c.y - lv.c.y) >= N) {
            updates.forget(l);
            lv = {c};
            S.made(l);
        } else if (c != lv.c) {
            clipmap::exposed_strips(lv.c - H, c - H, N, [&](glm::ivec4 r) {
                add_world(l, r.x, r.z, r.y, r.w);
            });
            lv.c = c;
        }
    }
    int spare = bake_tiles::schedule(updates, std::span(S.level, size_t(S.levels)), S.want_min, T, flying, S.pace.tiles());
    // THE GROUND BEFORE THE FEET (engine/foot_ground.h): its two levels follow the eye like the others, but only while they are looked
    // at and the eye goes no faster than on foot. Filled a tile a frame (more where the ground is dear: Pace::near_tiles), the coarser
    // first: what is not there yet is worked out per pixel as ever. (VIBE_NO_NEAR_GROUND=1: always so.)
    {
        static const bool kOff = [] { const char* e = std::getenv("VIBE_NO_NEAR_GROUND"); return e && std::atoi(e) != 0; }();
        const float dt = glm::clamp(eng.last_frame_dt_, 0.0f, 0.1f);
        const glm::mat4& iv = eng.current_frame_view_.inv_view;
        if (const int turn = int(eng.frame_number_ % (2 * foot_ground::kWays)); (turn & 1) == 0) {      // (a direction every other frame)
            const float way = foot_ground::kWay[turn / 2];
            const float half = std::atan(1.0f / std::max(std::abs(eng.current_frame_view_.proj[1][1]), 0.1f));
            const glm::vec3 fwd = -glm::vec3(iv[2]), up = glm::vec3(iv[1]);
            glm::vec2 ahead(fwd.x, fwd.z);
            if (glm::length(ahead) < 0.05f) ahead = glm::vec2(up.x, up.z);         // (straight down: the picture's top is ahead)
            ahead = glm::length(ahead) > 1e-4f ? glm::normalize(ahead) : glm::vec2(1.0f, 0.0f);
            ahead = glm::vec2(ahead.x * std::cos(way) - ahead.y * std::sin(way), ahead.x * std::sin(way) + ahead.y * std::cos(way));
            float over[foot_ground::kSamples];
            for (int i = 0; i < foot_ground::kSamples; ++i) {
                const glm::vec2 p = glm::vec2(eye.x, eye.z) + ahead * (float(i) * foot_ground::kStep);
                over[i] = eye.y - eng.sample_terrain_height(p.x, p.y);
            }
            S.near_way[turn / 2] = foot_ground::share(over, std::asin(glm::clamp(-fwd.y, -1.0f, 1.0f)) + half, 2.0f * half, way);
            S.near_share = *std::max_element(std::begin(S.near_way), std::end(S.near_way));
        }
        S.near_worth = foot_ground::worth(S.near_worth, S.near_share);
        S.near_allowed = kOff || flying || S.want_min > 0 || S.air ? 0 : foot_ground::allowed(S.near_allowed, S.speed);
        S.near_idle = S.near_worth ? 0.0f : S.near_idle + dt;
        for (int j = 0; j < TerrainBakeState::kFine; ++j) {
            const int l = S.levels + j;
            TerrainBakeState::Level& lv = S.level[l];
            const auto drop = [&] { updates.forget(l); lv = {}; S.made(l); };
            if (j >= S.near_allowed || (!S.near_worth && lv.full_redraw())) { drop(); continue; }
            const double step = double(TerrainBakeState::kTexel0) * S.scale(l) * double(TerrainBakeState::kSnap);
            const glm::dvec2 at(double(eye.x) / step, double(eye.z) / step);
            const glm::ivec2 c(int(std::llround(at.x)) * TerrainBakeState::kSnap, int(std::llround(at.y)) * TerrainBakeState::kSnap);
            if (lv.full_redraw() || std::abs(c.x - lv.c.x) >= N || std::abs(c.y - lv.c.y) >= N) {
                updates.forget(l);
                lv = {c};
                S.made(l);
            } else if (std::max(std::abs(at.x * TerrainBakeState::kSnap - lv.c.x), std::abs(at.y * TerrainBakeState::kSnap - lv.c.y)) > 1.25 * TerrainBakeState::kSnap) {
                // (a step late: a breathing, bobbing head would draw the same three centimetres over and over)
                if (S.near_idle > 4.0f) { drop(); continue; }       // (nobody looked there for a while: not worth its strips)
                clipmap::exposed_strips(lv.c - H, c - H, N, [&](glm::ivec4 r) { add_world(l, r.x, r.z, r.y, r.w); });
                lv.c = c;
            }
            if (lv.ready() || spare <= 0 || !S.near_worth || !S.level[0].ready() || (j > 0 && !S.level[l - 1].ready())) continue;
            for (int k = std::min(spare, S.pace.near_tiles()); k > 0 && lv.pending; --k) {
                const int i = std::countr_zero(lv.pending);
                updates.add(l, {(i % 8) * T, (i / 8) * T, (i % 8 + 1) * T, (i / 8 + 1) * T});
                lv.pending &= lv.pending - 1;
            }
            spare = 0;
        }
        // What the terrain pass reads: all that is allowed, once it is there; faded in, so nobody sees the change.
        int have = 0;
        while (have < S.near_allowed && S.level[S.levels + have].ready()) ++have;
        if (have == 0) S.near_on = S.near_levels = 0.0f;
        else {
            if (S.near_on == 0.0f) S.near_levels = float(have);
            if (S.near_on > 0.0f || have == S.near_allowed) S.near_on = std::min(S.near_on + dt * 2.5f, 1.0f);
            S.near_levels = std::min(S.near_levels + dt * 2.5f, float(have));
        }
    }
    // FAR GROUND THAT CHANGED (terrain_bake_redraw `later`), coarsest level first, half a tile's worth a frame. A level that is being filled
    // is told too: its tiles that are whole already hold the old ground.
    // A box that is more than that at some level (a strip of road 4 km long: 640 000 texels of level 8) goes in slices, a slice a frame.
    if (!S.later.empty() && spare > 0) {
        int left = T * T / 2;
        std::vector<TerrainBakeState::Later> rest;
        for (int l = S.levels - 1; l >= 0 && left > 0; --l) {
            const TerrainBakeState::Level& lv = S.level[l];
            const bool drawn_whole = l < S.want_min || lv.full_redraw();
            const double texel = double(TerrainBakeState::kTexel0) * double(1 << l);
            const glm::ivec2 w0 = lv.c - H;
            for (TerrainBakeState::Later& q : S.later) {
                if (!(q.levels & (1u << l))) continue;
                if (left <= 0) break;
                q.levels &= ~(1u << l);
                if (drawn_whole) continue;
                const int x0 = std::max(int(std::floor(double(q.box.x) / texel)), w0.x), x1 = std::min(int(std::ceil(double(q.box.z) / texel)), w0.x + N);
                const int z0 = std::max(int(std::floor(double(q.box.y) / texel)), w0.y);
                int z1 = std::min(int(std::ceil(double(q.box.w) / texel)), w0.y + N);
                if (x1 <= x0 || z1 <= z0) continue;
                const int cut = bake_tiles::slice_end(x0, x1, z0, z1, left);
                if (cut < z1) { rest.push_back({ glm::vec4(q.box.x, float(double(cut) * texel), q.box.z, q.box.w), 1u << l }); z1 = cut; }
                add_world(l, x0, x1, z0, z1);
                left -= (x1 - x0) * (z1 - z0) + 1024;      // (a small box is not free)
                spare = 0;
            }
        }
        const uint32_t all = (1u << S.levels) - 1u;
        std::erase_if(S.later, [&](const TerrainBakeState::Later& q) { return (q.levels & all) == 0u; });
        S.later.insert(S.later.end(), rest.begin(), rest.end());
    }
    // A LEVEL WHOSE OCTAVES CHANGED WITH THE CAMERA'S HEIGHT (engine/bake_octaves.h; 2026-12-07): drawn again in place, a
    // tile a frame, and read all the while (VIBE_BAKE_K_STEPS=1: the old way, the hash). The same for a level made for ANOTHER RESOLUTION
    // (2026-12-29): the automatic scale changes it every few seconds, and each time every level was thrown away and drawn again - 7 ms
    // a frame for a second, the ground worked out per pixel meanwhile, so that the scale went down again.
    if (!std::getenv("VIBE_BAKE_K_STEPS"))
        for (int l = S.layers() - 1; l >= S.want_min && spare > 0; --l) {
            if (!S.level[l].ready()) continue;
            if (S.okey_redo[l] < 0 && S.stale(l)) { S.made(l); S.okey_redo[l] = 0; ++S.okey_redraws; }
            if (S.okey_redo[l] < 0) continue;
            // (one tile of 64 a frame: the level is read all the while, nobody waits for it. It was four on the ground, 4.6 ms a frame
            //  for 16 frames at every jump and every step up a slope - 2026-12-24, the owner's log)
            for (int k = std::min(spare, 1); k > 0 && S.okey_redo[l] >= 0; --k) {
                const int qd = S.okey_redo[l];
                const int x = (qd & 7) * T, y = (qd >> 3) * T;
                updates.add(l, {x, y, x + T, y + T});
                if (++S.okey_redo[l] == 64) S.okey_redo[l] = -1;
            }
            break;
        }
    const bool was_ready = S.ready;
    // (read from the finest level below which all are whole - so after a fill, or when the camera
    //  slows down, the coarser levels serve until the finer ones are there)
    int le = S.levels;
    while (le > 0 && S.level[le - 1].ready()) --le;
    S.ready = le <= std::max(2, S.want_min);
    // WHILE A JUMP'S FILL RUNS (2026-12-24): what is whole is read at once - the coarsest come first, so far ground, most of the
    // screen, has its pictures after a few frames; ground nearer than the first whole level stays per pixel (it was all of
    // it, for two seconds at twice the frame's cost). VIBE_BAKE_FILL_READ=0: as before.
    static const bool kFillRead = [] { const char* e = std::getenv("VIBE_BAKE_FILL_READ"); return !e || std::atoi(e) != 0; }();
    S.filling = kFillRead && !S.ready && le < S.levels;
    S.lmin = le;
    ++S.unread_frames;
    for (int l = S.want_min; l < le; ++l) ++S.unread[l];
    S.texels_frame = S.slot_texels[eng.prof_slot_] = updates.texels();
    if (rects.empty()) return;

    const auto barrier = [&](VkImageLayout from, VkImageLayout to) {
        VkImageMemoryBarrier b[3]{};
        for (int i = 0; i < 3; ++i) {
            b[i].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
            b[i].oldLayout = from; b[i].newLayout = to;
            b[i].srcQueueFamilyIndex = b[i].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            b[i].image = S.image[i];
            b[i].subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, VK_REMAINING_ARRAY_LAYERS };
            b[i].srcAccessMask = from == VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL ? VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT : VK_ACCESS_SHADER_READ_BIT;
            b[i].dstAccessMask = to == VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL ? (VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_COLOR_ATTACHMENT_READ_BIT) : VK_ACCESS_SHADER_READ_BIT;
        }
        const VkPipelineStageFlags fs = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, co = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        vkCmdPipelineBarrier(cmd, from == VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL ? co : fs | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                             to == VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL ? co : fs | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 3, b);      // (compute: the stones' placement reads the height)
    };
    // Compressed: the staging pictures and the arrays' layouts (terrain_bake_bc.comp).
    const auto ibar = [&](VkImage* imgs, VkImageLayout from, VkImageLayout to, VkAccessFlags sa, VkAccessFlags da,
                          VkPipelineStageFlags ss, VkPipelineStageFlags ds) {
        VkImageMemoryBarrier b[3]{};
        for (int i = 0; i < 3; ++i) {
            b[i].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
            b[i].oldLayout = from; b[i].newLayout = to;
            b[i].srcQueueFamilyIndex = b[i].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            b[i].image = imgs[i];
            b[i].subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, VK_REMAINING_ARRAY_LAYERS };
            b[i].srcAccessMask = sa; b[i].dstAccessMask = da;
        }
        vkCmdPipelineBarrier(cmd, ss, ds, 0, 0, nullptr, 0, nullptr, 3, b);
    };
    const VkPipelineStageFlags kFs = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, kCs = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                               kCo = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    if (!S.bc) barrier(VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    else ibar(S.image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL, VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_SHADER_WRITE_BIT, kFs | kCs, kCs);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, S.pipeline);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, eng.pipeline_layout_, 0, 1, &eng.scene_desc_set_, 0, nullptr);
    PushConstants pc{};
    pc.mvp = eng.current_frame_view_.vp;
    pc.prev_mvp = eng.current_frame_view_.vp;
    // (the terrain pass's constants for the height formula - world_render.cpp render_world; the
    //  step factor positive: this is not the full-resolution pass with its per-pixel helpers)
    pc.color = glm::vec4(0.0f, 0.0f, 11.5f, 22.0f);
    pc.emissive = glm::vec4(
        std::clamp(eng.rt_.terrain_raymarch_step_factor, 0.05f, 0.8f),
        std::max(1.0f, eng.rt_.terrain_raymarch_lod_near_m * eng.rm_air_lod_k_),
        std::max(eng.rt_.terrain_raymarch_lod_near_m * eng.rm_air_lod_k_ + 1.0f, eng.rt_.terrain_raymarch_lod_far_m * eng.rm_air_lod_k_),
        static_cast<float>(std::clamp(eng.rt_.terrain_raymarch_lod_min_octaves, 2, 8)));
    pc.tex_params = glm::vec4(
        static_cast<float>(std::clamp(eng.rt_.terrain_raymarch_max_steps, 60, 300)),
        static_cast<float>(std::clamp(eng.rt_.terrain_raymarch_shadow_steps, 16, 96)),
        static_cast<float>(std::clamp(eng.rt_.terrain_raymarch_octaves, 4, 24)),
        static_cast<float>(std::clamp(eng.rt_.terrain_raymarch_normal_octaves, 4, 32)));
    VkViewport vp{};
    vp.width = float(N); vp.height = float(N);
    vp.minDepth = 0.0f; vp.maxDepth = 1.0f;
    for (int l = 0; l < S.layers(); ++l) {
        bool any = false;
        for (const auto& r : rects) any = any || r.level == l;
        if (!any) continue;
        if (S.bc) ibar(S.stage, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_ACCESS_SHADER_READ_BIT,
                       VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_COLOR_ATTACHMENT_READ_BIT, kCs, kCo);
        VkRenderingAttachmentInfo att[3]{};
        for (int i = 0; i < 3; ++i) {
            att[i].sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
            att[i].imageView = S.bc ? S.stage_view[i] : S.layer_view[i][l];
            att[i].imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
            att[i].loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
            att[i].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        }
        VkRenderingInfo ri{};
        ri.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
        ri.renderArea = { { 0, 0 }, { uint32_t(N), uint32_t(N) } };
#ifdef __APPLE__      // (a GPU that works in tiles read and wrote the whole staging picture for a strip; nothing outside the strips is read)
        static const bool kPart = !std::getenv("VIBE_BAKE_WHOLE");
        if (kPart && S.bc) {
            glm::ivec4 bb(N, N, 0, 0);
            for (const auto& r : rects) if (r.level == l) bb = glm::ivec4(std::min(bb.x, r.box.x), std::min(bb.y, r.box.y), std::max(bb.z, r.box.z), std::max(bb.w, r.box.w));
            ri.renderArea = { { bb.x, bb.y }, { uint32_t(bb.z - bb.x), uint32_t(bb.w - bb.y) } };
            for (auto& a : att) a.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        }
#endif
        ri.layerCount = 1;
        ri.colorAttachmentCount = 3;
        ri.pColorAttachments = att;
        vkCmdBeginRendering(cmd, &ri);
        vkCmdSetViewport(cmd, 0, 1, &vp);
        const float texel = TerrainBakeState::kTexel0 * float(S.scale(l));
        // Resolve physical texels through the final window, including
        // edits that overlapped its newly exposed strips this frame.
        const glm::ivec2 w0 = S.level[l].c - H;
        for (const auto& r : rects) {
            if (r.level != l) continue;
            const VkRect2D sc{{r.box.x, r.box.y}, {r.width(), r.height()}};
            vkCmdSetScissor(cmd, 0, 1, &sc);
            pc.model = glm::mat4(0.0f);
            pc.model[0] = glm::vec4(float(w0.x), float(w0.y), texel, S.t0 * float(S.scale(l)));
            // (VIBE_TEST_GROUND_VT=1: the far levels are baked tinted magenta, to see where they are read)
            static const bool kTestVt = std::getenv("VIBE_TEST_GROUND_VT") && std::atoi(std::getenv("VIBE_TEST_GROUND_VT")) != 0;
            pc.model[1] = glm::vec4(kTestVt ? 1.0f : 0.0f, 0.0f, 0.0f, 0.0f);
            vkCmdPushConstants(cmd, eng.pipeline_layout_, kPushConstantStages, 0, sizeof(PushConstants), &pc);
            vkCmdDraw(cmd, 3, 1, 0, 0);
        }
        vkCmdEndRendering(cmd);
        if (!S.bc) continue;
        // The same rectangles, encoded into this level's layer (one thread a 4 x 4 block).
        ibar(S.stage, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
             VK_ACCESS_SHADER_READ_BIT, kCo, kCs);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, S.bc_pipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, S.bc_layout, 0, 1, &S.bc_set[l], 0, nullptr);
        for (const auto& r : rects) {
            if (r.level != l) continue;
            const glm::ivec4 bp[2] = { glm::ivec4(r.box.x / 4, r.box.y / 4, int(r.width()) / 4, int(r.height()) / 4), glm::ivec4(0) };
            vkCmdPushConstants(cmd, S.bc_layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(bp), bp);
            vkCmdDispatch(cmd, uint32_t(bp[0].z + 7) / 8u, uint32_t(bp[0].w + 7) / 8u, 1);
        }
    }
    if (!S.bc) barrier(VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    else ibar(S.image, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, kCs, kFs | kCs);

    static const bool kLog = std::getenv("VIBE_LOG_TERRAIN_BAKE") != nullptr;
    // (VIBE_LOG_TERRAIN_BAKE: the texels drawn by level, summed over each 60 frames - with the gpu-passes line, what a level's texel costs)
    if (kLog) {
        static uint64_t acc[TerrainBakeState::kAll] = {}; static int acc_n = 0;
        for (const auto& r : rects) acc[r.level] += uint64_t(r.width()) * r.height();
        if (++acc_n >= 60) {
            log::infof("[terrain-bake] 60 drawing frames to frame %llu: k texels by level %llu %llu %llu %llu %llu %llu %llu %llu %llu %llu; first level wanted %d (speed %d, flying %d), %.0f m/s",
                       static_cast<unsigned long long>(eng.frame_number_), acc[0] / 1000, acc[1] / 1000, acc[2] / 1000, acc[3] / 1000, acc[4] / 1000, acc[5] / 1000, acc[6] / 1000, acc[7] / 1000, acc[8] / 1000, acc[9] / 1000,
                       S.want_min, S.speed_min, S.fly_min, double(S.speed));
            log::infof("[terrain-bake] before the feet: k texels %llu and %llu; %.0f %% of the picture, %d levels allowed, %.2f read by %.0f %% of the pixels",
                       static_cast<unsigned long long>(acc[S.levels] / 1000), static_cast<unsigned long long>(acc[S.levels + 1] / 1000), double(S.near_share) * 100.0, S.near_allowed,
                       double(S.near_levels), double(S.near_on) * 100.0);
            log::infof("[terrain-bake] unread so far, frames of %u by level: %u %u %u %u %u %u %u %u %u %u %u %u; %zu boxes wait", S.unread_frames, S.unread[0], S.unread[1], S.unread[2],
                       S.unread[3], S.unread[4], S.unread[5], S.unread[6], S.unread[7], S.unread[8], S.unread[9], S.unread[10], S.unread[11], S.later.size());
            for (uint64_t& a : acc) a = 0;
            acc_n = 0;
        }
    }
    if (kLog && crater_texels > 0) log::infof("[terrain-bake] crater: %u texels drawn again round it", crater_texels);
    if (kLog && S.texels_frame > 150000u) {          // (a heavy frame for the GPU: what was drawn)
        uint32_t per[TerrainBakeState::kAll] = {};
        for (const auto& r : rects) per[r.level] += r.width() * r.height();
        log::infof("[terrain-bake] frame %llu: %u texels in %zu rectangles (by level: %u %u %u %u %u %u %u %u %u %u), levels read from %d",
                   static_cast<unsigned long long>(eng.frame_number_), S.texels_frame, rects.size(), per[0], per[1], per[2], per[3], per[4], per[5], per[6], per[7], per[8], per[9], S.lmin);
    }
    if (kLog && (S.ready != was_ready || (eng.frame_number_ % 60) == 0))
        log::infof("[terrain-bake] %u texels drawn this frame in %zu rectangles; %s (level 0 for ground nearer than %.2f m)",
                   S.texels_frame, rects.size(), S.ready ? "all levels whole" : "filling", double(S.t0));
}

} // namespace vibe
