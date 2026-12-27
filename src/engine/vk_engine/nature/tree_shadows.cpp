#include "engine/vk_engine.h"
#include "engine/vk_engine/systems/plants.h"
#include "engine/vk_engine/state/forest_omm.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/scene_ubo.h"
#include "engine/vk_pipelines.h"
#include "engine/globe.h"
#include "engine/log.h"
#include "engine/veg_lod.h"
#include "engine/bruna_trees.h"

#include <bit>
#include <cstdlib>

#ifndef VIBE_SHADER_DIR
#define VIBE_SHADER_DIR "shaders"
#endif

namespace vibe {

void PlantsSys::init_tree_shadows() {
    if (std::getenv("VIBE_NO_TREE_SHADOW")) return; // Disable the cached distant crown shadows on terrain.
    auto& cache = eng.tree_shadow_;
    VkShaderModule mod = vkpipe::load_shader_module(eng.device_, std::string(VIBE_SHADER_DIR) + "/tree_shadow.comp.spv");
    if (!mod) return;

    // Reuse veg_set_ bindings 0 and 3. Sharing the buffer through the scene
    // block also lets the three terrain lighting paths use the same lookup.
    VkComputePipelineCreateInfo ci{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
    ci.layout = eng.veg_cull_layout_;
    ci.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    ci.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    ci.stage.module = mod;
    ci.stage.pName = "main";
    const auto result = vkCreateComputePipelines(eng.device_, vkpipe::pipeline_cache(), 1, &ci, nullptr, &cache.pipeline);
    vkDestroyShaderModule(eng.device_, mod, nullptr);
    if (result != VK_SUCCESS) {
        log::infof("[veg] distant shadow pipeline unavailable (%d)", int(result));
        return;
    }
    VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bi.size = treesun::grid_bytes + (forest_omm::enabled?treesun::stamp_bytes:0);
    bi.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    VmaAllocationCreateInfo ai{};
    ai.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    if (vmaCreateBuffer(eng.allocator_, &bi, &ai, &cache.buffer, &cache.allocation, nullptr) != VK_SUCCESS) {
        log::infof("[veg] no space for distant shadow grid");
        destroy_tree_shadows();
        return;
    }
    cache.address = buffer_device_address(eng.device_, cache.buffer);
    eng.init_far_object_shadows();      // (the third square: render/far_object_shadow.cpp)
}

void PlantsSys::destroy_tree_shadows() {
    eng.destroy_far_object_shadows();
    auto& cache = eng.tree_shadow_;
    if (cache.pipeline) vkDestroyPipeline(eng.device_, cache.pipeline, nullptr);
    if (cache.buffer) vmaDestroyBuffer(eng.allocator_, cache.buffer, cache.allocation);
    cache = {};
    eng.tree_rt_rim_ = 0.0f;
}

void PlantsSys::prepare_tree_shadows(SceneUBO& data) {
    auto& cache = eng.tree_shadow_;
    const float range = std::min(eng.object_far_, eng.rt_.tree_draw_distance);
    // The terrain's distant forest colour follows the tree range even
    // when the sun is down or the optional shadow buffer is unavailable.
    data.tree_shadow_map = glm::uvec4(0, 0, std::bit_cast<uint32_t>(range), 0);
    data.tree_shadow_right = data.tree_shadow_up = data.tree_shadow_sun = glm::vec4(0);
    const uint32_t count = eng.veg_cluster_count_ ? eng.veg_cluster_first_ : eng.veg_count_;
    // Stamped ground follows the plant list around the clock. A zero sun in
    // the key forces a refresh at both transitions, even at a stationary eye.
    const bool lit=data.rt_flags.x && data.rt_params.w>0.001f && data.sun_direction.y>0.02f;
    if (!cache.address || !eng.veg_set_ || !count || range <= 0.0f || (!lit && !forest_omm::enabled) ||
        (veglod::hook_skip() & 48u) == 48u) {
        cache.key = {};
        cache.pending = false;
        return;
    }

    const glm::vec3 eye(data.camera_pos);
    const float rim = treesun::ray_coverage(eng.tree_rt_rim_, eye, eng.veg_rt_pick_eye_);
    const float bias = std::max(0.25f, eng.rt_.veg_lod_bias) * veg_lod_res_scale();
    const float pixels = veglod::tree_pixels(float(eng.swapchain_extent_.height), eng.current_frame_view_.proj[1][1], bias, veglod::hook_no_fade());
    const treesun::Key next{eye, lit ? glm::vec3(data.sun_direction) : glm::vec3(0), range, data.season.w, pixels, rim,
        volcano::snags::eye_height(eye,eng.rt_.water_level), globe::chart_serial(), count, eng.tree_shadow_revision_, eng.frame_number_};
    if (treesun::refresh(cache.key, next)) {
        cache.key = next;
        cache.planes = treesun::project(lit ? next.sun : glm::vec3(0,1,0), next.eye);
        cache.pending = true;
    }
    // A cached grid must always be sampled with the transform that built it.
    data.tree_shadow_right = cache.planes.right;
    data.tree_shadow_up = cache.planes.up;
    data.tree_shadow_sun = cache.planes.sun;
    data.tree_shadow_map.x = uint32_t(cache.address);
    data.tree_shadow_map.y = uint32_t(cache.address >> 32);
    data.tree_shadow_map.w = std::bit_cast<uint32_t>(rim)|(forest_omm::enabled?treesun::stamp_bit:0u);
}

void PlantsSys::record_tree_shadows(VkCommandBuffer cmd) {
    auto& cache = eng.tree_shadow_;
    eng.far_object_shadow_watch();      // (casters streamed in or out: a refresh, through the revision)
    if (!cache.pending) return;
    const auto& k = cache.key;
    const bool lit = k.sun.y>0.02f;
    struct Push {
        treesun::Projection planes;
        glm::uvec4 grid;
        glm::vec4 eye, params;
    } pc{cache.planes,
         {uint32_t(cache.address), uint32_t(cache.address >> 32), k.count, std::bit_cast<uint32_t>(k.rim)|(forest_omm::enabled?treesun::stamp_bit:0u)},
         {k.eye, lit ? k.range : 0.f}, {k.pixels, k.winter, k.altitude, veglod::hook_no_fade() ? 1.0f : 0.0f}};
    static_assert(sizeof(Push) == 96 && offsetof(Push, grid) == 48);

    // flush_frame_uploads orders the clear after all previous-frame readers
    // and makes arriving vegetation slots visible to this dispatch.
    vkCmdFillBuffer(cmd, cache.buffer, 0, VK_WHOLE_SIZE, 0u);
    VkMemoryBarrier2 mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
    VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    dep.memoryBarrierCount = 1;
    dep.pMemoryBarriers = &mb;
    mb.srcStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
    mb.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
    mb.dstStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    mb.dstAccessMask = VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
    vkCmdPipelineBarrier2(cmd, &dep);

    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, cache.pipeline);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, eng.veg_cull_layout_, 1, 1, &eng.veg_set_, 0, nullptr);
    vkCmdPushConstants(cmd, eng.veg_cull_layout_, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pc), &pc);
    vkCmdDispatch(cmd, (k.count + 127u) / 128u, 1, 1);
    eng.prof_mark(cmd, "tree_shadow");
    // The still objects' far shadows into the third square (cleared above; the barrier below covers it).
    if (lit) eng.record_far_object_shadows(cmd, cache.address, cache.planes, k.eye, k.sun);

    mb.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_2_TRANSFER_BIT;
    mb.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT | VK_ACCESS_2_TRANSFER_WRITE_BIT;
    mb.dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
    mb.dstAccessMask = VK_ACCESS_2_SHADER_STORAGE_READ_BIT;
    vkCmdPipelineBarrier2(cmd, &dep);
    cache.pending = false;
    eng.prof_mark(cmd, "far_object_shadow");      // (approximate: the two dispatches may overlap)
}

} // namespace vibe
