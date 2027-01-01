// Compose pass — samples TAA history (HDR), tonemaps, blends bloom +
// lens flare, encodes to swapchain (LDR). The TAA pass that produces
// that history lives in vk_engine/taa.cpp; the bloom mip chain that
// feeds binding 3 lives in vk_engine/bloom.cpp.

#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/systems/water.h"
#include "engine/vk_engine/systems/world_textures.h"
#include "engine/globe.h"
#include "engine/home_mountains.h"
#include "engine/river_table.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/state/atmosphere.h"
#include "engine/vk_engine/state/bloom.h"
#include "engine/vk_engine/state/fsr2.h"
#include "engine/vk_engine/state/fog.h"
#include "engine/vk_engine/state/taau.h"
#include "engine/vk_engine/state/clouds.h"
#include "engine/vk_engine/state/compose.h"
#include "engine/vk_engine/state/svgf.h"
#include "engine/vk_engine/state/taa.h"
#include "engine/vk_engine/state/fsr3.h"
#include "engine/vk_engine/state/sun_shadow.h"
#include "engine/vk_engine/state/dlss.h"
#include "engine/vk_engine/state/environment.h"
#include "engine/vk_pipelines.h"

#include <GLFW/glfw3.h>
#include <algorithm>

namespace vibe {

VkImageView terrain_hit_view();      // (terrain_water_pass.cpp)

void VulkanEngine::prepare_compose_layout() {
    if (!taa_->vert_module)
        taa_->vert_module = vkpipe::load_shader_module(device_, std::string(VIBE_SHADER_DIR) + "/taa.vert.spv");
    {
        VkDescriptorSetLayoutBinding b[kComposeBindings]{};   // (10: post_fx parameters, 11: local tone mapping fit - post_fx.cpp; 12 - 14: lens_fx.cpp; 15: the terrain's hit record; 16: the clouds' distance; 17: the planet's relief; 18: the clouds' shadows; 19: home's mountains from high up)
        for (uint32_t i = 0; i < kComposeBindings; ++i) {
            b[i].binding = i;
            b[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            b[i].descriptorCount = 1;
            b[i].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
        }
        b[4].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;   // exposure SSBO
        b[10].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;  // post_fx parameters
        b[14].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;  // lens_fx block (moon, lens rain, shimmer)
        VkDescriptorSetLayoutCreateInfo lci{
            .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
            .pNext = nullptr, .flags = 0,
            .bindingCount = kComposeBindings, .pBindings = b,
        };
        vk_check(vkCreateDescriptorSetLayout(device_, &lci, nullptr,
                                             &compose_->desc_set_layout),
                 "compose set layout");
    }
    VkPushConstantRange compose_pc{};
    compose_pc.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    compose_pc.offset = 0;
    // 10 vec4 (viewport, bloom, sun_dir, sun_color, sky, flare, flare2,
    //          sun_screen, sharpen_params, brush_indicator) +
    //          mat4 inv_view_proj.
    compose_pc.size = sizeof(glm::vec4) * 12 + sizeof(glm::mat4);   // + atmo + tone (= 256 B)

    VkPipelineLayoutCreateInfo cplci{
        .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
        .pNext = nullptr, .flags = 0,
        .setLayoutCount = 1, .pSetLayouts = &compose_->desc_set_layout,
        .pushConstantRangeCount = 1, .pPushConstantRanges = &compose_pc,
    };
    vk_check(vkCreatePipelineLayout(device_, &cplci, nullptr, &compose_->pipeline_layout),
             "compose pipeline layout");

    {
        std::string sd2 = VIBE_SHADER_DIR;
        compose_->frag_module = vkpipe::load_shader_module(device_, sd2 + "/compose.frag.spv");
        compose_->plain_module = vkpipe::load_shader_module(device_, sd2 + "/compose_plain.frag.spv");
    }
}

void VulkanEngine::prepare_compose_pipelines(VkPipeline* revised_display) {
    if (compose_->pipeline_layout && !revised_display) return;
    if (!compose_->pipeline_layout) prepare_compose_layout();
    vkpipe::GraphicsPipelineConfig ccfg{};
    ccfg.vert = taa_->vert_module;       // reuse the fullscreen-triangle VS
    ccfg.frag = compose_->frag_module;
    ccfg.layout = compose_->pipeline_layout;
    ccfg.color_format = swapchain_format_;
    ccfg.depth_format = VK_FORMAT_UNDEFINED;
    ccfg.cull = VK_CULL_MODE_NONE;
    ccfg.depth_test = false;
    ccfg.depth_write = false;
    vkpipe::build_graphics_pipeline_startup(device_, ccfg, revised_display ? revised_display : &compose_->pipeline);
    if (compose_->plain_module) {
        if (compose_->plain_job.valid()) { compose_->plain_job.wait(); collect_compose_effects(); }
        if (compose_->plain) { vkDestroyPipeline(device_, compose_->plain, nullptr); compose_->plain = VK_NULL_HANDLE; }      // (never drawn with yet: the settings chose another format at the start)
        vkpipe::GraphicsPipelineConfig pcfg = ccfg;
        pcfg.frag = compose_->plain_module;
        compose_->plain_job = vkpipe::build_graphics_pipeline_async(device_, pcfg, 1);
    }
    if (revised_display) return;
    // Sky fill (compose.frag -DSKY_FILL): same layout / set / push
    // constants, renders into the render-res scene colour before DLSS.
    {
        std::string sd3 = VIBE_SHADER_DIR;
        sky_fill_frag_module_ = vkpipe::load_shader_module(device_, sd3 + "/sky_fill.frag.spv");
        vkpipe::GraphicsPipelineConfig scfg = ccfg;
        scfg.frag = sky_fill_frag_module_;
        scfg.color_format = scene_color_format_;
        // + the motion vectors of the sky pixels (the camera's turn): without them
        // the upscaler and frame generation treat the sky as standing still and
        // the clouds trail behind when looking around.
        scfg.color_formats = { scene_color_format_, motion_vec_format_ };
        scfg.dst_alpha_add_blend = true;
        vkpipe::build_graphics_pipeline_startup(device_, scfg, &sky_fill_pipeline_);
        // Sun shafts before the upscaler: plain additive into the scene colour.
        sun_->shafts_frag_module = vkpipe::load_shader_module(device_, sd3 + "/sun_shafts.frag.spv");
        if (sun_->shafts_frag_module) {
            vkpipe::GraphicsPipelineConfig hcfg = ccfg;
            hcfg.frag = sun_->shafts_frag_module;
            hcfg.color_format = scene_color_format_;
            hcfg.additive_blend = true;
            compose_->shafts = vkpipe::build_graphics_pipeline_async(device_, hcfg, 1);
        }
        // A tunnel's light against the day's: multiplied into the scene colour (places/tunnels.cpp).
        compose_->tunnel_module = vkpipe::load_shader_module(device_, sd3 + "/tunnel_light.frag.spv");
        if (compose_->tunnel_module) {
            vkpipe::GraphicsPipelineConfig tcfg = ccfg;
            tcfg.frag = compose_->tunnel_module;
            tcfg.color_format = scene_color_format_;
            VkPipelineColorBlendAttachmentState times{};
            times.blendEnable = VK_TRUE;
            times.srcColorBlendFactor = VK_BLEND_FACTOR_ZERO; times.dstColorBlendFactor = VK_BLEND_FACTOR_SRC_COLOR; times.colorBlendOp = VK_BLEND_OP_ADD;
            times.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO; times.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;       times.alphaBlendOp = VK_BLEND_OP_ADD;
            times.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT;
            tcfg.color_formats = { scene_color_format_ };
            tcfg.blend_states = { times };
            compose_->tunnel = vkpipe::build_graphics_pipeline_async(device_, tcfg, 1);
        }
        // The cloud layer in front of the land (camera inside / above it), before the upscaler.
        clouds_over_frag_module_ = vkpipe::load_shader_module(device_, sd3 + "/clouds_over.frag.spv");
        if (clouds_over_frag_module_) {
            vkpipe::GraphicsPipelineConfig ocfg = ccfg;
            ocfg.frag = clouds_over_frag_module_;
            ocfg.color_format = scene_color_format_;
            ocfg.color_formats = { scene_color_format_, motion_vec_format_ };
            // Colour: premultiplied over the land, alpha the transmittance. Motion: the cloud's, by its opacity.
            VkPipelineColorBlendAttachmentState over{};
            over.blendEnable = VK_TRUE;
            over.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;  over.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA; over.colorBlendOp = VK_BLEND_OP_ADD;
            over.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO; over.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA; over.alphaBlendOp = VK_BLEND_OP_ADD;
            over.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
            VkPipelineColorBlendAttachmentState moves = over;
            moves.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
            ocfg.blend_states = { over, moves };
            compose_->clouds = vkpipe::build_graphics_pipeline_async(device_, ocfg, 1);
        }
    }
}

// Both draw sites already guard missing optional pipelines. Publish
// only at a frame boundary on the render thread, never from a compiler.
void VulkanEngine::collect_compose_effects() {
    auto take = [](auto& future, VkPipeline& target) {
        if (future.valid() && future.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
            try { target = future.get(); }
            catch (...) { log::info("Optional compose pipeline unavailable"); }
    };
    take(compose_->shafts, sun_->shafts_pipeline);
    take(compose_->clouds, clouds_over_pipeline_);
    take(compose_->tunnel, compose_->tunnel_pipeline);
    take(compose_->plain_job, compose_->plain);
}

void VulkanEngine::init_compose() {
    // Compose set's binding 3 samples bloom_->mip_views[0], so init_bloom()
    // must have run first. linear_sampler_ comes from init_taa(). Both are
    // sequenced from VulkanEngine::init() — this method just assumes them.
    init_exposure();   // SSBO + compute; compose binding 4 reads the buffer
    init_atmosphere();  // LUTs + aerial volume; compose bindings 5-7 sample them
    {
        VkDescriptorPoolSize sizes[] = {
            { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, kHistorySlots * 10 },
            { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,         kHistorySlots * 2 },   // + binding 10: post_fx.cpp's parameter block
            { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, kHistorySlots * 7 },   // + 12, 13: lens_fx.cpp (lens water, shimmer), 15: the terrain's hit record, 16: the clouds' distance, 17: the planet's relief, 18: the clouds' shadows
            { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,         kHistorySlots },       // + 14: lens_fx.cpp's block (moon, lens, shimmer)
        };
        VkDescriptorPoolCreateInfo pci{
            .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
            .pNext = nullptr, .flags = 0,
            .maxSets = kHistorySlots, .poolSizeCount = 4, .pPoolSizes = sizes,
        };
        vk_check(vkCreateDescriptorPool(device_, &pci, nullptr, &compose_->desc_pool),
                 "compose desc pool");
    }
    // (data, not a picture: kept as it is, a block-packed slope is a stair)
    if (!compose_->relief.ok) compose_->relief = upload_texture_from_file(device_, allocator_, graphics_queue_, graphics_queue_family_,
                                                                          "assets/planet/relief.png", VK_FORMAT_R8G8B8A8_UNORM, false);
    if (!compose_->relief.ok) log::warn("[planet] assets/planet/relief.png is missing: the land from high up is flat");
    if (!compose_->mountains.ok) {
        const std::vector<uint8_t> px = home_mountains::picture();
        compose_->mountains = upload_texture_from_pixels(device_, allocator_, graphics_queue_, graphics_queue_family_, px.data(),
                                                         home_mountains::width, home_mountains::depth, VK_FORMAT_R8G8B8A8_UNORM, "home mountains", false);
    }
    prepare_compose_pipelines();
    {
        VkDescriptorSetLayout layouts[kHistorySlots] = {
            compose_->desc_set_layout, compose_->desc_set_layout
        };
        VkDescriptorSetAllocateInfo dai{
            .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
            .pNext = nullptr,
            .descriptorPool = compose_->desc_pool,
            .descriptorSetCount = kHistorySlots, .pSetLayouts = layouts,
        };
        vk_check(vkAllocateDescriptorSets(device_, &dai, compose_->desc_sets),
                 "compose set alloc");
        rewrite_compose_image_bindings();
    }

    log::info("Compose pass initialized (ACES Fitted tonemap + sRGB encode)");
}

void VulkanEngine::rewrite_compose_image_bindings(bool only_if_changed) {
    if (!compose_->desc_sets[0]) return;
    using Source = upscale_plan::Source;
    const auto plan = upscale_plan::frame_plan({render_extent_.width, render_extent_.height},
        {swapchain_extent_.width, swapchain_extent_.height}, rt_.fsr2_enabled, rt_.fsr_backend,
        rt_.taau_enabled && taau_->pipeline);
    // Prepare the selected producer before recording. This is also the only
    // place that rebinds its image after a resize or a settings change.
    if (plan.enabled && plan.backend == 2 && dlss_->supported && !dlss_output_ready()) {
        if (dlss_->output_view) vkDeviceWaitIdle(device_);
        init_dlss();
    }
#ifdef VIBE_HAVE_FSR3
    if (plan.enabled && plan.backend == 1 && !fsr3_->context_valid && !fsr3_->fatal)
        init_fsr3();
#endif
    const bool dlss = dlss_output_ready();
    const bool fsr3 = fsr3_->context_valid && fsr3_->output_view && !fsr3_->fatal;
    const bool need_fsr2 = plan.needs_fsr2(dlss, fsr3);
    if (need_fsr2 && !fsr2_->attempted) {
        fsr2_->attempted = true;
        init_fsr2();
    }
    if (!need_fsr2 && !fsr2_->context_valid) fsr2_->attempted = false;
    const auto next = plan.source(dlss, fsr3, fsr2_->context_valid && fsr2_->output_view);
    if (next == Source::Fsr2 && fsr3_->fatal && rt_.fsr_backend == 1) {
        // Preserve the FSR3 quality floor on fallback, even during resize.
        rt_.render_scale = effective_render_scale(rt_.render_scale);
        rt_.fsr_backend = 0;
    }
    const bool changed = next != compose_->source;
    if (only_if_changed && !changed) return;
    wait_gpu_frames_idle();
    // Only the active temporal upsampler needs two screen-sized histories.
    // After resize these sets must also point at the new scene and depth views.
    if (next == Source::Taau) {
        if (!taau_->view[0]) create_taau_targets();
    } else if (taau_->view[0]) {
        release_taau_targets();
    }
    if (!need_fsr2 && fsr2_->context_valid) destroy_fsr2();
    if (changed) {
        svgf_->history_valid = false;
        taa_->history_valid = false;
        taau_->history_valid = false;
        fsr2_->reset_history = true;
        fsr3_->reset_history = true;
        dlss_->reset = true;
        compose_->source = next;
        log::infof("compose source switched to %s", next == Source::Dlss ? "DLSS" :
                   next == Source::Fsr3 ? "FSR3" : next == Source::Fsr2 ? "FSR2" :
                   next == Source::Taau ? "TAAU" : "TAA");
    }
    sys<WorldTexturesSys>().refresh_material_sampler();
    // Update every size-dependent source before the post and DoF copies
    // inherit bindings 12-14. No shimmer image can be replaced during draw.
    pfx_resize_targets();
    write_lens_fx_compose_bindings();
    if (VkImageView hit = terrain_hit_view())      // (15: how far the land of each pixel is - compose.frag THE LONG RANGE)
        for (int s = 0; s < kHistorySlots; ++s) {
            VkDescriptorImageInfo ih{ linear_sampler_, hit, VK_IMAGE_LAYOUT_GENERAL };
            VkWriteDescriptorSet wh{};
            wh.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            wh.dstSet = compose_->desc_sets[s]; wh.dstBinding = 15; wh.descriptorCount = 1;
            wh.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; wh.pImageInfo = &ih;
            vkUpdateDescriptorSets(device_, 1, &wh, 0, nullptr);
        }
    VkImageView finished[kHistorySlots]{};
    for (int s = 0; s < kHistorySlots; ++s) {
        VkImageView hist_src = next == Source::Dlss ? dlss_->output_view
                              : next == Source::Fsr3 ? fsr3_->output_view
                              : next == Source::Fsr2 ? fsr2_->output_view
                              : next == Source::Taau ? taau_->view[s]
                              : history_view_[s];
        finished[s] = hist_src;
        VkDescriptorImageInfo i_hist{ linear_sampler_, hist_src,
                                       VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        VkDescriptorImageInfo i_depth{ linear_sampler_, depth_view_,
                                        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        VkDescriptorImageInfo i_sky { skybox_.sampler, skybox_.view,
                                        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        VkDescriptorImageInfo i_bloom{ linear_sampler_,
                                        bloom_->mip_views[0],
                                        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        VkWriteDescriptorSet w[4]{};
        w[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w[0].dstSet = compose_->desc_sets[s];
        w[0].dstBinding = 0;
        w[0].descriptorCount = 1;
        w[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        w[0].pImageInfo = &i_hist;
        w[1] = w[0]; w[1].dstBinding = 1; w[1].pImageInfo = &i_depth;
        w[2] = w[0]; w[2].dstBinding = 2; w[2].pImageInfo = &i_sky;
        w[3] = w[0]; w[3].dstBinding = 3; w[3].pImageInfo = &i_bloom;
        VkDescriptorBufferInfo bi{ exposure_buf_, 0, VK_WHOLE_SIZE };
        VkWriteDescriptorSet wb = w[0];
        wb.dstBinding = 4;
        wb.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        wb.pImageInfo = nullptr;
        wb.pBufferInfo = &bi;
        vkUpdateDescriptorSets(device_, 4, w, 0, nullptr);
        if (exposure_buf_) vkUpdateDescriptorSets(device_, 1, &wb, 0, nullptr);
        // Atmosphere LUTs (GENERAL layout, see atmosphere.cpp).
        if (atmo_->sampler) {
            VkDescriptorImageInfo ai[5] = {
                { atmo_->sampler, atmo_->trans.view, VK_IMAGE_LAYOUT_GENERAL },
                { atmo_->sampler, atmo_->sky.view,   VK_IMAGE_LAYOUT_GENERAL },
                { atmo_->sampler, atmo_->ap.view,    VK_IMAGE_LAYOUT_GENERAL },
                { atmo_->sampler, cloud_->img.view ? cloud_->img.view : atmo_->sky.view, VK_IMAGE_LAYOUT_GENERAL },
                { atmo_->sampler, fog_->integ.view ? fog_->integ.view : atmo_->ap.view, VK_IMAGE_LAYOUT_GENERAL },
            };
            VkWriteDescriptorSet wa[5]{};
            for (int k = 0; k < 5; ++k) {
                wa[k] = w[0];
                wa[k].dstBinding = uint32_t(5 + k);
                wa[k].pImageInfo = &ai[k];
            }
            vkUpdateDescriptorSets(device_, 5, wa, 0, nullptr);
            VkDescriptorImageInfo in{ atmo_->sampler, cloud_->near_map.view ? cloud_->near_map.view : atmo_->sky.view, VK_IMAGE_LAYOUT_GENERAL };
            wa[0].dstBinding = 16; wa[0].pImageInfo = &in;
            vkUpdateDescriptorSets(device_, 1, wa, 0, nullptr);
            VkDescriptorImageInfo ir{ texture_sampler_, compose_->relief.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
            if (!compose_->relief.ok) ir = in;
            wa[0].dstBinding = 17; wa[0].pImageInfo = &ir;
            vkUpdateDescriptorSets(device_, 1, wa, 0, nullptr);
            VkDescriptorImageInfo im{ texture_sampler_, compose_->mountains.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
            if (!compose_->mountains.ok) im = in;
            wa[0].dstBinding = 19; wa[0].pImageInfo = &im;
            vkUpdateDescriptorSets(device_, 1, wa, 0, nullptr);
            init_cloud_shadow_map();
            VkDescriptorImageInfo is{ cloud_->shadow_sampler, cloud_->shadow_map.view, VK_IMAGE_LAYOUT_GENERAL };
            wa[0].dstBinding = 18; wa[0].pImageInfo = &is;
            vkUpdateDescriptorSets(device_, 1, wa, 0, nullptr);
        }
        // Exposure compute reads the same image compose shows.
        if (exposure_sets_[s]) {
            VkWriteDescriptorSet we[3]{};
            we[0] = w[0]; we[0].dstSet = exposure_sets_[s]; we[0].dstBinding = 0;
            we[1] = w[1]; we[1].dstSet = exposure_sets_[s]; we[1].dstBinding = 1;
            we[2] = wb;   we[2].dstSet = exposure_sets_[s]; we[2].dstBinding = 2;
            vkUpdateDescriptorSets(device_, 3, we, 0, nullptr);
        }
        // Post effects: the parameter block (compose 10, exposure 3), the local tone mapping
        // fit (compose 11), and post_fx's own copies of this set (post_fx.cpp).
        post_fx_bind_compose(s, hist_src);
        // Bloom's first level reads the RESOLVED picture: the built-in TAA's history, or the SDK
        // upscaler's output (2026-12-19). Until then an upscaler's frame ran the whole TAA pass
        // only to feed bloom - and before the sky fill, the cloud layer and the sun shafts, so
        // bloom saw the placeholder sky. (recreate_bloom_targets writes the history view; every
        // caller of it comes here afterwards. The pass still steps in render texels - bloom.cpp -
        // so a display-sized source is covered without holes.)
        if (bloom_->image && bloom_->down_sets[s][0]) {
            VkDescriptorImageInfo i_src{ linear_sampler_, upscale_plan::external(next) ? hist_src : history_view_[s],
                                         VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
            VkWriteDescriptorSet wbl = w[0];
            wbl.dstSet = bloom_->down_sets[s][0];
            wbl.dstBinding = 0;
            wbl.pImageInfo = &i_src;
            vkUpdateDescriptorSets(device_, 1, &wbl, 0, nullptr);
        }
    }
    sys<WaterSys>().water_mirror_bind(finished[0], finished[1]);
}

void VulkanEngine::destroy_compose() {
    // At shutdown queued compiles were cancelled and running compiles joined.
    if (compose_->shafts.valid()) compose_->shafts.wait();
    if (compose_->clouds.valid()) compose_->clouds.wait();
    if (compose_->tunnel.valid()) compose_->tunnel.wait();
    if (compose_->plain_job.valid()) compose_->plain_job.wait();
    collect_compose_effects();
    destroy_exposure();
    destroy_post_fx();
    destroy_lens_fx();
    destroy_atmosphere();
    if (sky_fill_pipeline_)        vkDestroyPipeline(device_, sky_fill_pipeline_, nullptr);
    if (sun_->shafts_pipeline)      vkDestroyPipeline(device_, sun_->shafts_pipeline, nullptr);
    if (clouds_over_pipeline_)     vkDestroyPipeline(device_, clouds_over_pipeline_, nullptr);
    if (compose_->tunnel_pipeline) vkDestroyPipeline(device_, compose_->tunnel_pipeline, nullptr);
    if (compose_->tunnel_module)   vkDestroyShaderModule(device_, compose_->tunnel_module, nullptr);
    compose_->tunnel_pipeline = VK_NULL_HANDLE; compose_->tunnel_module = VK_NULL_HANDLE;
    if (clouds_over_frag_module_)  vkDestroyShaderModule(device_, clouds_over_frag_module_, nullptr);
    clouds_over_pipeline_ = VK_NULL_HANDLE; clouds_over_frag_module_ = VK_NULL_HANDLE;
    if (sun_->shafts_frag_module)   vkDestroyShaderModule(device_, sun_->shafts_frag_module, nullptr);
    sun_->shafts_pipeline = VK_NULL_HANDLE; sun_->shafts_frag_module = VK_NULL_HANDLE;
    if (sky_fill_frag_module_)     vkDestroyShaderModule(device_, sky_fill_frag_module_, nullptr);
    sky_fill_pipeline_ = VK_NULL_HANDLE; sky_fill_frag_module_ = VK_NULL_HANDLE;
    if (compose_->pipeline)         vkDestroyPipeline(device_, compose_->pipeline, nullptr);
    if (compose_->plain)            vkDestroyPipeline(device_, compose_->plain, nullptr);
    if (compose_->plain_module)     vkDestroyShaderModule(device_, compose_->plain_module, nullptr);
    compose_->plain = VK_NULL_HANDLE; compose_->plain_module = VK_NULL_HANDLE;
    if (compose_->pipeline_layout)  vkDestroyPipelineLayout(device_, compose_->pipeline_layout, nullptr);
    if (compose_->frag_module)      vkDestroyShaderModule(device_, compose_->frag_module, nullptr);
    if (compose_->desc_set_layout)  vkDestroyDescriptorSetLayout(device_, compose_->desc_set_layout, nullptr);
    if (compose_->desc_pool)        vkDestroyDescriptorPool(device_, compose_->desc_pool, nullptr);
    if (compose_->relief.ok)        destroy_texture_2d(device_, allocator_, compose_->relief);
    compose_->relief = {};
    if (compose_->mountains.ok)     destroy_texture_2d(device_, allocator_, compose_->mountains);
    compose_->mountains = {};
    compose_->pipeline         = VK_NULL_HANDLE;
    compose_->pipeline_layout  = VK_NULL_HANDLE;
    compose_->frag_module      = VK_NULL_HANDLE;
    compose_->desc_set_layout  = VK_NULL_HANDLE;
    compose_->desc_pool        = VK_NULL_HANDLE;
}


// ---------------------------------------------------------------------
// Auto-exposure (shaders/exposure.comp)
// ---------------------------------------------------------------------
void VulkanEngine::init_exposure() {
    init_post_fx();   // the parameter block the exposure pass writes into (post_fx.cpp)
    {
        VkBufferCreateInfo bci{};
        bci.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        // The planet shader has its own descriptors. Its immutable course
        // follows the frame and lattice refreshed in frame.cpp.
        const auto& river = river_data::packed();
        bci.size = river_data::compose_offset + sizeof(river);
        bci.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        VmaAllocationCreateInfo aci{};
        aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        vk_check(vmaCreateBuffer(allocator_, &bci, &aci, &exposure_buf_, &exposure_alloc_, nullptr),
                 "exposure buffer");
        vkinit::one_time_submit(device_, graphics_queue_, graphics_queue_family_, [&](VkCommandBuffer cb) {
            vkCmdFillBuffer(cb, exposure_buf_, 0, 112, 0u);   // valid = 0 -> first frame snaps
            vkCmdUpdateBuffer(cb, exposure_buf_, river_data::compose_offset, sizeof(river), &river);
            VkMemoryBarrier2 ready{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2, nullptr,
                VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT};
            VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
            dep.memoryBarrierCount = 1;
            dep.pMemoryBarriers = &ready;
            vkCmdPipelineBarrier2(cb, &dep);
        });
    }
    {
        VkDescriptorSetLayoutBinding b[4]{};   // (3: post_fx parameters)
        for (int i = 0; i < 4; ++i) {
            b[i].binding = uint32_t(i);
            b[i].descriptorType = (i >= 2) ? VK_DESCRIPTOR_TYPE_STORAGE_BUFFER
                                           : VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            b[i].descriptorCount = 1;
            b[i].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
        }
        VkDescriptorSetLayoutCreateInfo lci{};
        lci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        lci.bindingCount = 4; lci.pBindings = b;
        vk_check(vkCreateDescriptorSetLayout(device_, &lci, nullptr, &exposure_set_layout_),
                 "exposure set layout");
        VkDescriptorPoolSize sizes[] = {
            { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, kHistorySlots * 2 },
            { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,         kHistorySlots * 2 },
        };
        VkDescriptorPoolCreateInfo pci{};
        pci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        pci.maxSets = kHistorySlots; pci.poolSizeCount = 2; pci.pPoolSizes = sizes;
        vk_check(vkCreateDescriptorPool(device_, &pci, nullptr, &exposure_pool_), "exposure pool");
        VkDescriptorSetLayout layouts[kHistorySlots] = { exposure_set_layout_, exposure_set_layout_ };
        VkDescriptorSetAllocateInfo dai{};
        dai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        dai.descriptorPool = exposure_pool_;
        dai.descriptorSetCount = kHistorySlots; dai.pSetLayouts = layouts;
        vk_check(vkAllocateDescriptorSets(device_, &dai, exposure_sets_), "exposure sets");
    }
    {
        VkPushConstantRange pc{ VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(float) * 4 };
        VkPipelineLayoutCreateInfo plci{};
        plci.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        plci.setLayoutCount = 1; plci.pSetLayouts = &exposure_set_layout_;
        plci.pushConstantRangeCount = 1; plci.pPushConstantRanges = &pc;
        vk_check(vkCreatePipelineLayout(device_, &plci, nullptr, &exposure_pipeline_layout_),
                 "exposure pipeline layout");
        VkShaderModule m = vkpipe::load_shader_module(device_, std::string(VIBE_SHADER_DIR) + "/exposure.comp.spv");
        VkComputePipelineCreateInfo cci{};
        cci.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
        cci.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        cci.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
        cci.stage.module = m;
        cci.stage.pName = "main";
        cci.layout = exposure_pipeline_layout_;
        vk_check(vkCreateComputePipelines(device_, pipeline_cache_, 1, &cci, nullptr, &exposure_pipeline_),
                 "exposure pipeline");
        vkDestroyShaderModule(device_, m, nullptr);
    }
    log::info("[exposure] luminance-reduction auto-exposure ready");
}

void VulkanEngine::destroy_exposure() {
    if (exposure_pipeline_) vkDestroyPipeline(device_, exposure_pipeline_, nullptr);
    if (exposure_pipeline_layout_) vkDestroyPipelineLayout(device_, exposure_pipeline_layout_, nullptr);
    if (exposure_pool_) vkDestroyDescriptorPool(device_, exposure_pool_, nullptr);
    if (exposure_set_layout_) vkDestroyDescriptorSetLayout(device_, exposure_set_layout_, nullptr);
    if (exposure_buf_) vmaDestroyBuffer(allocator_, exposure_buf_, exposure_alloc_);
    exposure_pipeline_ = VK_NULL_HANDLE; exposure_pipeline_layout_ = VK_NULL_HANDLE;
    exposure_pool_ = VK_NULL_HANDLE; exposure_set_layout_ = VK_NULL_HANDLE;
    exposure_buf_ = VK_NULL_HANDLE; exposure_alloc_ = nullptr;
    exposure_sets_[0] = exposure_sets_[1] = VK_NULL_HANDLE;
}

void VulkanEngine::dispatch_exposure(VkCommandBuffer cmd) {
    // (always metered: the AgX look and the glare threshold use the average even with auto
    // exposure off. One workgroup.)
    if (!exposure_pipeline_) return;
    // (its times and the sky's luminance are in the post effects' own block: post_fx.cpp expo2, expo3)
    const glm::vec3 eye = current_frame_view_.eye_pos;
    const float sun_up = float((glm::transpose(globe::frame_at(globe::current(), eye.x, eye.z)) * env_->planet_sun).y);
    const glm::vec4 pc(glm::smoothstep(60000.0f, 500000.0f, eye.y) * glm::smoothstep(-0.25f, 0.25f, sun_up), 0.0f, 0.0f, 0.0f);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, exposure_pipeline_);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, exposure_pipeline_layout_, 0, 1,
                            &exposure_sets_[history_write_slot_], 0, nullptr);
    vkCmdPushConstants(cmd, exposure_pipeline_layout_, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pc), &pc);
    vkCmdDispatch(cmd, 1, 1, 1);
    VkMemoryBarrier2 mb{ VK_STRUCTURE_TYPE_MEMORY_BARRIER_2, nullptr,
                         VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
                         VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                         VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT };
    VkDependencyInfo di{}; di.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    di.memoryBarrierCount = 1; di.pMemoryBarriers = &mb;
    vkCmdPipelineBarrier2(cmd, &di);
}

} // namespace vibe
