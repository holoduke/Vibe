// Fullscreen deferred lighting reads pass-through pixels from the world
// target and shades directly into the scene target consumed by FX and TAA.

#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/player/gun_fx_api.h"   // gunfire's look (2026-12-13)
#include "engine/vk_engine/state/clutter_shadow.h"
#include "engine/vk_engine/state/clouds.h"
#include "engine/vk_engine/state/sun_shadow.h"
#include "engine/vk_engine/state/atmosphere.h"
#include "engine/vk_engine/state/lights.h"
#include "engine/vk_engine/render/light_vis_lamps.h"
#include "engine/vk_engine/render/lamp_denoise.h"
#include "engine/vk_engine/render/refl_denoise.h"
#include "engine/vk_pipelines.h"
#include "engine/upscale_inputs.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace vibe {

VkImageView terrain_hit_view();      // (terrain_water_pass.cpp)

// Mirrors the layout of the shader's PC block (std430 packed under push
// constant rules). Total 192 B — under the 256 B threshold all desktop
// GPUs expose.
struct DeferredLightingPC {
    glm::mat4 inv_vp;
    // Previous frame's view-proj — the GI temporal accumulator
    // reprojects each pixel's world position into last frame's screen
    // to fetch its history (in-shader reprojection; static geometry
    // needs no motion-vector plumbing).
    glm::mat4 prev_vp;
    glm::vec4 light_pos[4];   // .xyz pos, .w radius (m); .w == 0 disables
    glm::vec4 light_col[4];   // .rgb colour, .a intensity multiplier
};
static_assert(sizeof(DeferredLightingPC) == 256,
              "DeferredLightingPC layout mismatch — check std140 expectations");


void VulkanEngine::prepare_deferred_lighting_pipelines() {
    if (deferred_lighting_pipeline_layout_) return;
    // Visibility, lighting and both indirect filters share this layout.
    {
        // Binding 8 contains indirect dispatch commands, tile lists and pixel masks.
        VkDescriptorSetLayoutBinding b[52]{};
        b[0].binding = 0;
        b[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        b[0].descriptorCount = 1;
        b[0].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
        b[1].binding = 1;
        b[1].descriptorType = VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR;
        b[1].descriptorCount = 1;
        b[1].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
        for (int i = 2; i < 8; ++i) {
            b[i].binding = i;
            b[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            b[i].descriptorCount = 1;
            b[i].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
        }
        // 9/10: GI temporal-denoise history ping-pong (storage images,
        // GENERAL layout — read prev parity, write current parity).
        for (int i = 9; i < 11; ++i) {
            b[i].binding = i;
            b[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
            b[i].descriptorCount = 1;
            b[i].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
        }
        // 11: per-pixel motion vectors (written by the world pass,
        // SHADER_READ_ONLY by the time deferred lighting runs). The GI
        // accumulator uses dilated motion magnitude to shorten history
        // on and around MOVING OBJECTS — camera reprojection alone
        // can't see them and their stale GI ghosted.
        b[11].binding = 11;
        b[11].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        b[11].descriptorCount = 1;
        b[11].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
        // 12/13: fast (3-frame) GI luminance history ping-pong — the
        // fast/slow divergence detector that kills lighting-change
        // ghosts (moving crate shadows) the slow accumulator drags.
        for (int i = 12; i < 14; ++i) {
            b[i].binding = i;
            b[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
            b[i].descriptorCount = 1;
            b[i].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
        }
        // 14: small-object (flowers / ferns / clutter) sun shadow map.
        b[14].binding = 14;
        b[14].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        b[14].descriptorCount = 1;
        b[14].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
        // 15: terrain aux bake (curvature, sky-vis) - horizon AO on terrain.
        b[15].binding = 15;
        b[15].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        b[15].descriptorCount = 1;
        b[15].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
        for (int i = 16; i < 19; ++i) {   // radiance cache keys / acc / res
            b[i].binding = uint32_t(i);
            b[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
            b[i].descriptorCount = 1;
            b[i].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
        }
        b[19] = b[15];            // foliage atlas (leaf cut-outs for shadow rays)
        b[19].binding = 19;
        b[20] = b[15];            // whole-map terrain sun shadow (sun_horizon.cpp)
        b[20].binding = 20;
        b[21] = b[15];            // baked terrain height (lawn blade roots)
        b[21].binding = 21;
        b[22] = b[15];            // grass mask
        b[22].binding = 22;
        b[23] = b[15];            // sunlight through the cloud layer
        b[23].binding = 23;
        b[24] = b[15];            // the sky-view LUT: what the haze of distance fades into (ground_haze.glsl)
        b[24].binding = 24;
        // 25: the TLAS instances' materials table, 26: the lamp list, 27: the albedo textures
        // (the lighting ports: light_port.cpp)
        b[25] = b[16]; b[25].binding = 25;
        b[26] = b[16]; b[26].binding = 26;
        b[27] = b[15]; b[27].binding = 27; b[27].descriptorCount = uint32_t(kTextureCount);
        b[28] = b[15]; b[28].binding = 28;     // last frame's lit picture (the screen march)
        b[29] = b[15]; b[29].binding = 29;     // the wind sea's FFT cascades (water_sim.cpp): the reflected caustics
        b[30] = b[16]; b[30].binding = 30;     // the ground effects' block: the decals (ground_fx.cpp, shaders/ground_decals.glsl)
        b[31] = b[16]; b[31].binding = 31;     // the light list's neighbour reuse: last frame's picks (lights.cpp light_reuse_buffer)
        b[32] = b[9]; b[32].binding = 32;      // the terrain hit record: the water over an object in it (terrain_water_pass.cpp, 2026-12-01)
        // 33..42: the visibility pass (light_vis.cpp): its pictures (33..36 and 39..40 read here, 37..38 and 42 its own) and its tile list (41).
        // Its compute passes use this set and this layout, so every binding is open to the compute stage too.
        for (int i = 33; i < 41; ++i) { b[i] = b[9]; b[i].binding = uint32_t(i); }
        b[41] = b[16]; b[41].binding = 41;
        b[42] = b[9]; b[42].binding = 42;
        b[43] = b[9]; b[43].binding = 43;      // (the lamps' pick of each 2 x 2's traced pixel, rgba32ui, and its sprites' sum: light_vis_pick.comp)
        b[44] = b[9]; b[44].binding = 44;
        // 45..48: the lamps' shadow filter (lamp_denoise.cpp): the lighting pass's record, the two histories, the lit picture
        for (int i = 45; i < 49; ++i) { b[i] = b[9]; b[i].binding = uint32_t(i); }
        // 49..51: the glossy reflection filter (refl_denoise.cpp): the lighting pass's record, the two histories
        for (int i = 49; i < 52; ++i) { b[i] = b[9]; b[i].binding = uint32_t(i); }
        for (auto& e : b) e.stageFlags |= VK_SHADER_STAGE_COMPUTE_BIT;
        b[8] = b[41]; b[8].binding = 8;
        VkDescriptorSetLayoutCreateInfo dlci{
            .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
            .pNext = nullptr, .flags = 0,
            .bindingCount = 52, .pBindings = b,
        };
        vk_check(vkCreateDescriptorSetLayout(device_, &dlci, nullptr,
                                              &deferred_lighting_desc_layout_),
                 "deferred lighting desc layout");
    }

    // Pipeline layout. Push constant = inverse-VP (64 B) + 4 light_pos
    // vec4 (64 B) + 4 light_col vec4 (64 B) = 192 B total. Vulkan
    // guarantees 128 B minimum; modern desktop GPUs all expose ≥ 256 B,
    // so 192 is safe. (No fallback path — if the device can't take it
    // the pipeline create will report it.)
    {
        VkPushConstantRange pc{};
        pc.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_COMPUTE_BIT;      // (compute: the visibility pass, light_vis.cpp)
        pc.offset = 0;
        pc.size = sizeof(DeferredLightingPC);
        VkPipelineLayoutCreateInfo plci{
            .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
            .pNext = nullptr, .flags = 0,
            .setLayoutCount = 1, .pSetLayouts = &deferred_lighting_desc_layout_,
            .pushConstantRangeCount = 1, .pPushConstantRanges = &pc,
        };
        vk_check(vkCreatePipelineLayout(device_, &plci, nullptr,
                                         &deferred_lighting_pipeline_layout_),
                 "deferred lighting pipeline layout");
    }

    // The shared layout is also needed by the forward renderer.
    if (startup_shaders_.gbuffer) {
        std::string sd = VIBE_SHADER_DIR;
        deferred_lighting_vert_ = vkpipe::load_shader_module(
            device_, sd + "/deferred_lighting.vert.spv");
        VkPhysicalDeviceProperties props{};
        vkGetPhysicalDeviceProperties(physical_device_, &props);
        const bool amd = props.vendorID == 0x1002;
        const char* frag = amd
            ? (g_rt.pos_fetch ? "/deferred_lighting_amd_pf.frag.spv" : "/deferred_lighting_amd.frag.spv")
            : (g_rt.pos_fetch ? "/deferred_lighting_pf.frag.spv" : "/deferred_lighting.frag.spv");
        deferred_lighting_frag_ = vkpipe::load_shader_module(device_, sd + frag);

        vkpipe::GraphicsPipelineConfig cfg{};
        cfg.vert = deferred_lighting_vert_;
        cfg.frag = deferred_lighting_frag_;
        cfg.layout = deferred_lighting_pipeline_layout_;
        cfg.color_formats = { scene_color_format_ };
        cfg.depth_format  = VK_FORMAT_UNDEFINED;
        cfg.depth_test    = false;
        cfg.depth_write   = false;
        cfg.cull          = VK_CULL_MODE_NONE;
        cfg.vbindings.clear();
        cfg.vattrs.clear();
        vkpipe::build_graphics_pipeline_startup(device_, cfg, &deferred_lighting_pipeline_);     // (set at the end of init: vk_pipelines.h "the start's own builds")
    }

}

void VulkanEngine::init_deferred_lighting() {
    deferred_desc_sig_ = 0;   // handles may be recreated (even at the same address)
    init_radiance_cache();   // bindings 16-18
    prepare_deferred_lighting_pipelines();
    // Descriptor pool + set.
    {
        VkDescriptorPoolSize sizes[] = {
            { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,             1 },
            { VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR, 1 },
            { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,     23 + uint32_t(kTextureCount) },
            { VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,              24 },
            { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,             9 },
        };
        VkDescriptorPoolCreateInfo pci{
            .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
            .pNext = nullptr, .flags = 0,
            .maxSets = 1,
            .poolSizeCount = 5, .pPoolSizes = sizes,
        };
        vk_check(vkCreateDescriptorPool(device_, &pci, nullptr,
                                         &deferred_lighting_desc_pool_),
                 "deferred lighting desc pool");
        VkDescriptorSetAllocateInfo dsai{
            .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
            .pNext = nullptr,
            .descriptorPool = deferred_lighting_desc_pool_,
            .descriptorSetCount = 1,
            .pSetLayouts = &deferred_lighting_desc_layout_,
        };
        vk_check(vkAllocateDescriptorSets(device_, &dsai,
                                           &deferred_lighting_desc_set_),
                 "deferred lighting alloc desc set");
        ground_fx_bind_deferred();      // (binding 30: the ground effects' block - ground_fx.cpp; init_ground_fx ran before)
    }

    log::info("[deferred] lighting pass initialised "
              "(staging buffer + pipeline ready; default = deferred ON)");
}

void VulkanEngine::destroy_deferred_lighting() {
    destroy_radiance_cache();
    light_port_destroy(allocator_);
    light_vis_destroy(device_, allocator_);
    if (filter_tiles_) vmaDestroyBuffer(allocator_, filter_tiles_, filter_tiles_alloc_);
    filter_tiles_ = VK_NULL_HANDLE;
    filter_tiles_alloc_ = nullptr;
    filter_tile_words_ = 0;
    lamp_dn_destroy(device_, allocator_);
    refl_dn_destroy(device_, allocator_);
    if (deferred_lighting_pipeline_) {
        vkDestroyPipeline(device_, deferred_lighting_pipeline_, nullptr);
        deferred_lighting_pipeline_ = VK_NULL_HANDLE;
    }
    if (deferred_lighting_pipeline_layout_) {
        vkDestroyPipelineLayout(device_,
                                deferred_lighting_pipeline_layout_, nullptr);
        deferred_lighting_pipeline_layout_ = VK_NULL_HANDLE;
    }
    if (deferred_lighting_vert_) {
        vkDestroyShaderModule(device_, deferred_lighting_vert_, nullptr);
        deferred_lighting_vert_ = VK_NULL_HANDLE;
    }
    if (deferred_lighting_frag_) {
        vkDestroyShaderModule(device_, deferred_lighting_frag_, nullptr);
        deferred_lighting_frag_ = VK_NULL_HANDLE;
    }
    if (deferred_lighting_desc_pool_) {
        vkDestroyDescriptorPool(device_,
                                deferred_lighting_desc_pool_, nullptr);
        deferred_lighting_desc_pool_ = VK_NULL_HANDLE;
        deferred_lighting_desc_set_ = VK_NULL_HANDLE;
    }
    if (deferred_lighting_desc_layout_) {
        vkDestroyDescriptorSetLayout(device_,
                                     deferred_lighting_desc_layout_, nullptr);
        deferred_lighting_desc_layout_ = VK_NULL_HANDLE;
    }
}

void VulkanEngine::render_deferred_lighting(VkCommandBuffer cmd) {
    if (!deferred_pass_ready()) return;

    // All three passes share one descriptor set and the same in-flight
    // readers. Nothing is submitted between preparation and the update.
    const bool prepare_vis = light_vis_stale(render_extent_);
    const bool prepare_lamps = lamp_dn_stale(render_extent_);
    const bool refl_enabled = rt_.shadow_enabled && rt_.reflections_enabled &&
                              !(dlss_rr_active() && rt_.dlss_rr_low_samples);
    const bool prepare_reflections = refl_dn_stale(render_extent_, refl_enabled);
    const bool prepare = prepare_vis || prepare_lamps || prepare_reflections;
    if (prepare) wait_gpu_frames_idle();
    if (prepare_vis)
        light_vis_prepare(device_, allocator_, cmd, pipeline_cache_, deferred_lighting_pipeline_layout_, render_extent_);
    if (prepare_lamps)
        lamp_dn_prepare(device_, allocator_, cmd, pipeline_cache_, deferred_lighting_pipeline_layout_, render_extent_);
    if (prepare_reflections)
        refl_dn_prepare(device_, allocator_, cmd, pipeline_cache_, deferred_lighting_pipeline_layout_, render_extent_, refl_enabled);

    const uint32_t filters = (lamp_dn_active() ? 1u : 0u) | (refl_dn_active() ? 2u : 0u);
    const auto grid = render::filter_grid(render_extent_.width, render_extent_.height);
    // Keep only the header and a valid data word when no filter can run.
    const uint32_t words = filters ? grid.words() : 13u;
    const bool rebuild = prepare || words != filter_tile_words_;
    if (words != filter_tile_words_) {
        if (!prepare) wait_gpu_frames_idle();
        if (filter_tiles_) vmaDestroyBuffer(allocator_, filter_tiles_, filter_tiles_alloc_);
        VkBufferCreateInfo b{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        b.size = words * sizeof(uint32_t);
        b.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
                  VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT;
        VmaAllocationCreateInfo a{};
        a.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        vk_check(vmaCreateBuffer(allocator_, &b, &a, &filter_tiles_, &filter_tiles_alloc_, nullptr), "filter tiles");
        filter_tile_words_ = words;
    }

    // A rebuild can reuse a numeric handle for a new view. Refresh even
    // when the signature matches in that case.
    {
        VkDescriptorBufferInfo scene_bi{ scene_ubo_buffer_, 0, VK_WHOLE_SIZE };
        VkWriteDescriptorSetAccelerationStructureKHR tlas_w{
            .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET_ACCELERATION_STRUCTURE_KHR,
            .pNext = nullptr,
            .accelerationStructureCount = 1, .pAccelerationStructures = &tlas_,
        };
        VkDescriptorImageInfo g0_ii{ linear_sampler_, gbuffer0_view_,
                                      VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        VkDescriptorImageInfo g1_ii{ linear_sampler_, gbuffer1_view_,
                                      VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        VkDescriptorImageInfo dep_ii{ linear_sampler_, depth_view_,
                                       VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        VkDescriptorImageInfo ss_ii{ linear_sampler_, sun_->shadow_view,
                                      VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        VkDescriptorImageInfo sc_ii{ linear_sampler_, world_color_view(),
                                      VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        // Terrain shadow bake — falls back to gbuffer1 view if unset
        // (e.g. on terrain-less scenes); the shader gates the sample on
        // material_id == 3 anyway, so the bound texture is never read
        // off-terrain. linear_sampler_ matches cube.frag's 5x5 PCF.
        VkImageView terr_v = terrain_shadow_view_ ? terrain_shadow_view_
                                                   : gbuffer1_view_;
        VkDescriptorImageInfo ts_ii{ linear_sampler_, terr_v,
                                      VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        VkDescriptorImageInfo gih0_ii{ VK_NULL_HANDLE,
                                       deferred_gi_hist_view_[0],
                                       VK_IMAGE_LAYOUT_GENERAL };
        VkDescriptorImageInfo gih1_ii{ VK_NULL_HANDLE,
                                       deferred_gi_hist_view_[1],
                                       VK_IMAGE_LAYOUT_GENERAL };
        VkDescriptorImageInfo mot_ii{ linear_sampler_, motion_vec_view_,
                                      VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        VkDescriptorImageInfo gif0_ii{ VK_NULL_HANDLE,
                                       deferred_gi_fast_view_[0],
                                       VK_IMAGE_LAYOUT_GENERAL };
        VkDescriptorImageInfo gif1_ii{ VK_NULL_HANDLE,
                                       deferred_gi_fast_view_[1],
                                       VK_IMAGE_LAYOUT_GENERAL };
        // Binding 30 is owned by ground_fx.cpp. The others are submitted together.
        constexpr uint32_t base_writes = 31, visibility_writes = 12, filter_writes = 8;
        constexpr uint32_t write_count = base_writes + visibility_writes + filter_writes;
        VkWriteDescriptorSet w[write_count]{};
        w[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w[0].dstSet = deferred_lighting_desc_set_; w[0].dstBinding = 0;
        w[0].descriptorCount = 1;
        w[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        w[0].pBufferInfo = &scene_bi;
        w[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w[1].pNext = &tlas_w;
        w[1].dstSet = deferred_lighting_desc_set_; w[1].dstBinding = 1;
        w[1].descriptorCount = 1;
        w[1].descriptorType = VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR;
        for (int i = 2; i < 8; ++i) {
            w[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            w[i].dstSet = deferred_lighting_desc_set_; w[i].dstBinding = i;
            w[i].descriptorCount = 1;
            w[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        }
        w[2].pImageInfo = &g0_ii;
        w[3].pImageInfo = &g1_ii;
        w[4].pImageInfo = &dep_ii;
        w[5].pImageInfo = &ss_ii;
        w[6].pImageInfo = &sc_ii;
        w[7].pImageInfo = &ts_ii;
        for (int i = 9; i < 11; ++i) {
            w[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            w[i].dstSet = deferred_lighting_desc_set_; w[i].dstBinding = i;
            w[i].descriptorCount = 1;
            w[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        }
        w[9].pImageInfo  = &gih0_ii;
        w[10].pImageInfo = &gih1_ii;
        w[11].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w[11].dstSet = deferred_lighting_desc_set_; w[11].dstBinding = 11;
        w[11].descriptorCount = 1;
        w[11].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        w[11].pImageInfo = &mot_ii;
        for (int i = 12; i < 14; ++i) {
            w[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            w[i].dstSet = deferred_lighting_desc_set_; w[i].dstBinding = i;
            w[i].descriptorCount = 1;
            w[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        }
        w[12].pImageInfo = &gif0_ii;
        w[13].pImageInfo = &gif1_ii;
        VkDescriptorImageInfo cs_ii{ clutter_->shadow_sampler ? clutter_->shadow_sampler : linear_sampler_,
                                     clutter_->shadow_array_view ? clutter_->shadow_array_view : sun_->shadow_view,
                                     VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        w[14].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w[14].dstSet = deferred_lighting_desc_set_; w[14].dstBinding = 14;
        w[14].descriptorCount = 1;
        w[14].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        w[14].pImageInfo = &cs_ii;
        VkDescriptorImageInfo aux_ii{ terrain_aux_sampler_ ? terrain_aux_sampler_ : linear_sampler_,
                                      terrain_aux_view_ ? terrain_aux_view_ : clutter_->shadow_view,
                                      VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        w[15] = w[14];
        w[15].dstBinding = 15;
        w[15].pImageInfo = &aux_ii;
        VkDescriptorImageInfo leaf_ii{ texture_sampler_, albedo_textures_[kTexLeaf].view,
                                       VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        w[19] = w[14];
        w[19].dstBinding = 19;
        w[19].pImageInfo = &leaf_ii;
        VkDescriptorImageInfo hz_ii{ sun_->horizon_sampler ? sun_->horizon_sampler : linear_sampler_,
                                     sun_->horizon_view ? sun_->horizon_view : aux_ii.imageView,
                                     VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        w[20] = w[14];
        w[20].dstBinding = 20;
        w[20].pImageInfo = &hz_ii;
        VkDescriptorImageInfo lh_ii{ terrain_height_full_sampler_ ? terrain_height_full_sampler_ : linear_sampler_,
                                     terrain_height_full_view_ ? terrain_height_full_view_ : aux_ii.imageView,
                                     VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        VkDescriptorImageInfo gm_ii{ linear_sampler_, grass_mask_.view ? grass_mask_.view : aux_ii.imageView,
                                     VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        w[21] = w[14]; w[21].dstBinding = 21; w[21].pImageInfo = &lh_ii;
        w[22] = w[14]; w[22].dstBinding = 22; w[22].pImageInfo = &gm_ii;
        init_cloud_shadow_map();
        VkDescriptorImageInfo cloud_sh_ii{ cloud_->shadow_sampler, cloud_->shadow_map.view, VK_IMAGE_LAYOUT_GENERAL };
        w[23] = w[14]; w[23].dstBinding = 23; w[23].pImageInfo = &cloud_sh_ii;
        // (the atmosphere's pictures are made after this pass is set up: until then any picture -
        //  the shader does not read it while scene.atmo_params.x is 0)
        const bool sky_ok = atmo_ && atmo_->sky.view != VK_NULL_HANDLE;
        VkDescriptorImageInfo sky_ii{ sky_ok ? atmo_->sampler : linear_sampler_, sky_ok ? atmo_->sky.view : aux_ii.imageView,
                                      sky_ok ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        w[24] = w[14]; w[24].dstBinding = 24; w[24].pImageInfo = &sky_ii;
        // The lighting ports (light_port.cpp): 25 the materials table, 26 the lamp list, 27 the albedo textures.
        VkDescriptorBufferInfo mat_bi{ materials_buffer_ ? materials_buffer_ : rc_buf_[0], 0, VK_WHOLE_SIZE };
        VkBuffer lamp_b = light_port_lamp_buffer(allocator_);
        VkDescriptorBufferInfo lamp_bi{ lamp_b ? lamp_b : rc_buf_[0], 0, VK_WHOLE_SIZE };
        VkDescriptorImageInfo alb_ii[kTextureCount];
        for (int t = 0; t < kTextureCount; ++t)
            alb_ii[t] = { texture_sampler_, tex_stream_tail_view(t) ? tex_stream_tail_view(t)      // (a streamed slot: the view that stays - tex_stream_gpu.cpp)
                          : albedo_textures_[t].view ? albedo_textures_[t].view : leaf_ii.imageView,
                          VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        w[25].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w[25].dstSet = deferred_lighting_desc_set_; w[25].dstBinding = 25;
        w[25].descriptorCount = 1; w[25].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        w[25].pBufferInfo = &mat_bi;
        w[26] = w[25]; w[26].dstBinding = 26; w[26].pBufferInfo = &lamp_bi;
        VkBuffer reuse_b = light_reuse_buffer(allocator_, render_extent_);      // (w[30] is binding 31: the neighbour reuse - lights.cpp)
        VkDescriptorBufferInfo reuse_bi{ reuse_b ? reuse_b : rc_buf_[0], 0, VK_WHOLE_SIZE };
        w[30] = w[25]; w[30].dstBinding = 31; w[30].pBufferInfo = &reuse_bi;
        w[27] = w[14]; w[27].dstBinding = 27; w[27].descriptorCount = uint32_t(kTextureCount); w[27].pImageInfo = alb_ii;
        VkDescriptorImageInfo prev_ii{ linear_sampler_, light_port_prev_lit() ? light_port_prev_lit() : gbuffer0_view_,
                                       VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        w[28] = w[14]; w[28].dstBinding = 28; w[28].pImageInfo = &prev_ii;
        VkImageView wv = VK_NULL_HANDLE; VkSampler ws = VK_NULL_HANDLE;
        water_sim_grad_view(wv, ws);      // (the reflected caustics: water_sim.cpp)
        VkDescriptorImageInfo wgrad_ii{ ws ? ws : linear_sampler_, wv ? wv : cs_ii.imageView, wv ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        w[29] = w[14]; w[29].dstBinding = 29; w[29].pImageInfo = &wgrad_ii;
        // (32: the terrain hit record - the water pass leaves its light over an object in the water there; any
        //  storage image until the terrain passes exist: the shader checks a frame stamp before using it)
        VkImageView hitv = terrain_hit_view();
        VkDescriptorImageInfo hit_ii{ VK_NULL_HANDLE, hitv ? hitv : deferred_gi_hist_view_[0], VK_IMAGE_LAYOUT_GENERAL };
        w[8] = w[9]; w[8].dstBinding = 32; w[8].pImageInfo = &hit_ii;
        VkDescriptorBufferInfo rc_bi[3];
        for (int i = 0; i < 3; ++i) {
            rc_bi[i] = { rc_buf_[i], 0, VK_WHOLE_SIZE };
            w[16 + i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            w[16 + i].dstSet = deferred_lighting_desc_set_;
            w[16 + i].dstBinding = uint32_t(16 + i);
            w[16 + i].descriptorCount = 1;
            w[16 + i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
            w[16 + i].pBufferInfo = &rc_bi[i];
        }
        // (33..42: the visibility pass's pictures and tile list - light_vis.cpp)
        VkImageView lv_views[9]; VkBuffer lv_list = VK_NULL_HANDLE;
        light_vis_bindings(lv_views, lv_list);
        VkDescriptorImageInfo lv_ii[9];
        VkDescriptorBufferInfo lv_bi{ lv_list, 0, VK_WHOLE_SIZE };
        auto* lw = w + base_writes;
        for (int i = 0; i < 9; ++i) {
            lv_ii[i] = { VK_NULL_HANDLE, lv_views[i], VK_IMAGE_LAYOUT_GENERAL };
            lw[i] = w[9]; lw[i].dstBinding = uint32_t(i < 8 ? 33 + i : 42); lw[i].pImageInfo = &lv_ii[i];
        }
        lw[9] = w[25]; lw[9].dstBinding = 41; lw[9].pBufferInfo = &lv_bi;
        VkImageView sel_views[2];      // (43, 44: the lamps' pick - render/light_vis_lamps.h)
        light_vis_pick_bindings(sel_views);
        VkDescriptorImageInfo sel_ii[2];
        for (int i = 0; i < 2; ++i) {
            sel_ii[i] = { VK_NULL_HANDLE, sel_views[i], VK_IMAGE_LAYOUT_GENERAL };
            lw[10 + i] = w[9]; lw[10 + i].dstBinding = uint32_t(43 + i); lw[10 + i].pImageInfo = &sel_ii[i];
        }
        // (45..48: the lamps' shadow filter - lamp_denoise.cpp; 48 the lit picture itself, as a storage image)
        VkImageView dn_views[7];
        lamp_dn_bindings(dn_views);
        dn_views[3] = (lamp_dn_active() || refl_dn_active()) ? scene_color_view_ : dn_views[1];
        // (49..51: the glossy reflection filter - refl_denoise.cpp)
        VkImageView rf_views[3];
        refl_dn_bindings(rf_views);
        VkDescriptorImageInfo dn_ii[7];
        auto* dw = w + base_writes + visibility_writes;
        for (int i = 0; i < 7; ++i) {
            if (i >= 4) dn_views[i] = rf_views[i - 4];
            dn_ii[i] = { VK_NULL_HANDLE, dn_views[i], VK_IMAGE_LAYOUT_GENERAL };
            dw[i] = w[9]; dw[i].dstBinding = uint32_t(45 + i); dw[i].pImageInfo = &dn_ii[i];
        }
        VkDescriptorBufferInfo tile_bi{filter_tiles_, 0, VK_WHOLE_SIZE};
        dw[7] = w[25]; dw[7].dstBinding = 8; dw[7].pBufferInfo = &tile_bi;
        // Hash every bound image (including the season-dependent albedo
        // array) and buffer once. All buffer ranges here are fixed.
        uint64_t sig = 1469598103934665603ull;
        for (const auto& write : w) {
            if (write.pImageInfo) {
                for (uint32_t t = 0; t < write.descriptorCount; ++t) {
                    const auto& image = write.pImageInfo[t];
                    const uint64_t h = uint64_t(reinterpret_cast<uintptr_t>(image.imageView)) ^
                                       (uint64_t(reinterpret_cast<uintptr_t>(image.sampler)) << 1);
                    sig = (sig ^ h) * 1099511628211ull;
                }
            } else {
                const auto h = write.pBufferInfo ? reinterpret_cast<uintptr_t>(write.pBufferInfo->buffer)
                                                 : reinterpret_cast<uintptr_t>(tlas_);
                sig = (sig ^ h) * 1099511628211ull;
            }
        }
        if (rebuild || sig != deferred_desc_sig_) {
            if (!rebuild) wait_gpu_frames_idle();
            vkUpdateDescriptorSets(device_, write_count, w, 0, nullptr);
            deferred_desc_sig_ = sig;
        }
    }

    // The visibility pass: the sun's shadow and the occlusion rays, before the lighting (light_vis.cpp). It needs
    // the two matrices of this pass's push constants; the whole block is pushed again below.
    {
        DeferredLightingPC lv_pc{};
        lv_pc.inv_vp = current_frame_view_.inv_vp;
        lv_pc.prev_vp = prev_view_proj_valid_ ? prev_view_proj_ : current_frame_view_.vp;
        if (light_vis_dispatch(cmd, deferred_lighting_pipeline_layout_, deferred_lighting_desc_set_, &lv_pc, sizeof(lv_pc), render_extent_))
            prof_mark(cmd, prof_detail_ ? "visibility_publish" : "light_vis");
    }
    // (the water pass's stores into the terrain hit record - binding 32 here - are read below)
    {
        VkMemoryBarrier hb{};
        hb.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
        hb.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        hb.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 1, &hb, 0, nullptr, 0, nullptr);
    }
    // A bit per pixel replaces two full RGBA32UI clears. Previous bits
    // validate history even when an entire tile disappeared last frame.
    const glm::vec3 eye = current_frame_view_.eye_pos;
    const glm::vec3 delta = eye - filter_last_eye_;
    const bool history = !rebuild && filter_last_frame_ + 1 == frame_number_ &&
        !upscale_inputs::camera_cut(prev_view_proj_valid_, delta.x, delta.y, delta.z, last_frame_dt_, eye.y);
    filter_last_eye_ = eye;
    filter_last_frame_ = frame_number_;
    const uint32_t header[12] = {0, 1, grid.groups(), grid.side, 0, 1, grid.groups(), grid.columns,
                                 grid.count, grid.mask_words, filters, history ? 1u : 0u};
    vkCmdUpdateBuffer(cmd, filter_tiles_, 0, sizeof(header), header);
    if (filters) {
        const VkDeviceSize first = sizeof(header) + 4ull * grid.count * 3;
        vkCmdFillBuffer(cmd, filter_tiles_, sizeof(header), grid.count * 4ull, 0);
        vkCmdFillBuffer(cmd, filter_tiles_, first + (frame_number_ & 1u) * grid.mask_words * 8ull,
                        grid.mask_words * 8ull, 0);
    }
    VkMemoryBarrier2 reset{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
    reset.srcStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    reset.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT | VK_ACCESS_2_SHADER_WRITE_BIT;
    reset.dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT |
                         VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT;
    reset.dstAccessMask = VK_ACCESS_2_SHADER_READ_BIT | VK_ACCESS_2_SHADER_WRITE_BIT | VK_ACCESS_2_INDIRECT_COMMAND_READ_BIT;
    VkDependencyInfo reset_di{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    reset_di.memoryBarrierCount = 1; reset_di.pMemoryBarriers = &reset;
    vkCmdPipelineBarrier2(cmd, &reset_di);
    // Lighting covers the full target, including sky and pass-through materials.
    vkinit::transition_image(cmd, scene_color_image_,
                              VK_IMAGE_LAYOUT_UNDEFINED,
                              VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);

    VkRenderingAttachmentInfo color_att{
        .sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
        .pNext = nullptr,
        .imageView = scene_color_view_,
        .imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
        .resolveMode = VK_RESOLVE_MODE_NONE,
        .resolveImageView = VK_NULL_HANDLE,
        .resolveImageLayout = VK_IMAGE_LAYOUT_UNDEFINED,
        .loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE,
        .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
    };
    VkRenderingInfo ri{
        .sType = VK_STRUCTURE_TYPE_RENDERING_INFO,
        .pNext = nullptr, .flags = 0,
        .renderArea = { {0, 0}, render_extent_ },
        .layerCount = 1, .viewMask = 0,
        .colorAttachmentCount = 1, .pColorAttachments = &color_att,
        .pDepthAttachment = nullptr, .pStencilAttachment = nullptr,
    };
    vkCmdBeginRendering(cmd, &ri);

    VkViewport vp{};
    vp.x = 0.0f; vp.y = 0.0f;
    vp.width  = static_cast<float>(render_extent_.width);
    vp.height = static_cast<float>(render_extent_.height);
    vp.minDepth = 0.0f; vp.maxDepth = 1.0f;
    vkCmdSetViewport(cmd, 0, 1, &vp);
    VkRect2D sc{ {0, 0}, render_extent_ };
    vkCmdSetScissor(cmd, 0, 1, &sc);

    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                       deferred_lighting_pipeline_);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                             deferred_lighting_pipeline_layout_, 0, 1,
                             &deferred_lighting_desc_set_, 0, nullptr);
    // Fill the push-constant struct: inverse-VP + active point lights.
    // Slots 0-1: explosions (see below). Lanterns: scene UBO lamp_lights[].
    DeferredLightingPC pcd{};
    pcd.inv_vp = current_frame_view_.inv_vp;
    pcd.prev_vp = prev_view_proj_valid_ ? prev_view_proj_
                                        : current_frame_view_.vp;
    // Slot 0 used to mirror the muzzle flash here - but the shader also
    // applies the UBO muzzle light (shadow-tested, gun-gated), so it was
    // lit twice, through walls, and blew the gun out. UBO light only now.
    // Slots 0-1: the 2nd and 3rd strongest explosions (the strongest is the
    // UBO muzzle_pos light, same scoring as update_scene_ubo). The shader
    // fires one RT shadow ray per light - several simultaneous explosions
    // (bomb runs, jet crashes) each light and shadow the scene.
    {
        struct Cand { float score; glm::vec3 pos; float inten, radius; };
        std::vector<Cand> cands;
        const glm::vec3 eye = player_.eye_position();
        for (const auto& e : explosions_) {
            if (e.t > 3.5f) continue;
            float inten = e.size * (e.t < 0.12f ? 70.0f : 22.0f * std::exp(-e.t * 1.2f));
            float radius = 170.0f * e.size;
            float d = glm::distance(eye, e.pos);
            cands.push_back({ inten * std::max(0.05f, 1.0f - d / (radius * 2.5f)),
                              e.pos + glm::vec3(0.0f, 9.0f * e.size, 0.0f), inten, radius });
        }
        std::sort(cands.begin(), cands.end(), [](const Cand& a, const Cand& b) { return a.score > b.score; });
        // The top one went to the UBO slot unless the muzzle flash beat it.
        const float muzzle_score = muzzle_flash_timer_ > 0.0f && !gunfx_on()
            ? 2.2f * std::min(1.0f, muzzle_flash_timer_ / kMuzzleFlashDuration) * 0.05f : 0.0f;
        size_t first = (!cands.empty() && cands[0].score > muzzle_score) ? 1 : 0;
        for (int s = 0; s < 2 && first + size_t(s) < cands.size(); ++s) {
            const Cand& c = cands[first + size_t(s)];
            pcd.light_pos[s] = glm::vec4(c.pos, c.radius);
            pcd.light_col[s] = glm::vec4(1.0f, 0.52f, 0.20f, c.inten);
        }
        // (Road lanterns come from the scene UBO now - lamp_lights[] - so
        // explosions no longer switch them off.)
    }
    // Slots 2-3 of light_pos / light_col carry the clutter shadow light-VP
    // (columns 0-1 in light_pos, 2-3 in light_col; shader loop uses 0-1).
    pcd.light_pos[2] = clutter_->shadow_vp[0]; pcd.light_pos[3] = clutter_->shadow_vp[1];
    pcd.light_col[2] = clutter_->shadow_vp[2]; pcd.light_col[3] = clutter_->shadow_vp[3];
    vkCmdPushConstants(cmd, deferred_lighting_pipeline_layout_,
                       VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_COMPUTE_BIT,
                       0, sizeof(pcd), &pcd);
    VkImageLayout lit_layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    render::filters::record((filters & 1u) != 0, (filters & 2u) != 0, [&](render::Mask first) {
        // Publish HDR and the indirect commands in the same barrier.
        // Each in-place filter consumes the preceding version of HDR.
        VkDependencyInfo dependency{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        VkMemoryBarrier2 jobs{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
        if (first & render::filters::Jobs) {
            jobs.srcStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
            jobs.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
            jobs.dstStageMask = VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
            jobs.dstAccessMask = VK_ACCESS_2_INDIRECT_COMMAND_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_READ_BIT;
            dependency.memoryBarrierCount = 1;
            dependency.pMemoryBarriers = &jobs;
        }
        VkImageMemoryBarrier2 hdr{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
        if (first & (render::filters::Hdr | render::filters::Lamp)) {
            const bool draw = (first & render::filters::Hdr) != 0;
            if (draw) prof_mark(cmd, "deferred_lighting_main");
            hdr.srcStageMask = draw ? VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT : VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
            hdr.srcAccessMask = draw ? VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT : VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
            hdr.dstStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
            hdr.dstAccessMask = VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
            hdr.oldLayout = lit_layout;
            hdr.newLayout = VK_IMAGE_LAYOUT_GENERAL;
            hdr.srcQueueFamilyIndex = hdr.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            hdr.image = scene_color_image_;
            hdr.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            dependency.imageMemoryBarrierCount = 1;
            dependency.pImageMemoryBarriers = &hdr;
            lit_layout = hdr.newLayout;
        }
        vkCmdPipelineBarrier2(cmd, &dependency);
    }, [&](const render::Pass& pass) {
        if (pass.mode == 0) {
            vkCmdDraw(cmd, 3, 1, 0, 0);
            vkCmdEndRendering(cmd);
            return;
        }
        const auto dispatch = pass.mode == 1 ? lamp_dn_dispatch : refl_dn_dispatch;
        if (dispatch(cmd, deferred_lighting_pipeline_layout_, deferred_lighting_desc_set_, render_extent_, filter_tiles_))
            prof_mark(cmd, pass.name);
    });
    // Only the optional screen march needs a history copy.
    light_port_finish_lit(cmd, device_, allocator_, scene_color_image_, lit_layout,
                          render_extent_, scene_color_format_, frame_number_);
}

} // namespace vibe
