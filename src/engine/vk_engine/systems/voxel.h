#pragma once
#include "engine/systems.h"

namespace vibe {
using VoxelSys = VulkanEngine::Sys<struct VoxelSysTag>;

template<> struct VulkanEngine::Sys<VoxelSysTag> : SysBase {
    using SysBase::SysBase;

    // Voxel buildings (Session A — visuals only). Builds a procedural
    // tower 100 m north of the castle origin, stores it as a brickmap
    // (16³ bricks of 0.1 m voxels), uploads brick atlas + shape directory
    // as SSBOs, and ray-marches it during the world MRT pass. See
    // src/engine/vk_engine/voxel.cpp + shaders/voxel.{vert,frag}.
    void init_voxel();
    void destroy_voxel();
    void update_voxel_camera_ubo();
    void render_voxels(VkCommandBuffer cmd);
    // Carve at world `center`/`radius`: clears voxels and flushes ONLY the
    // touched bricks to the GPU atlas (the hole appears instantly, cheap).
    // The expensive structural-collapse + collision rebuild are NOT done
    // here — they're deferred + debounced via process_voxel_updates so a
    // burst of impacts doesn't stall the frame. Returns voxels removed.
    // Carve a sphere out of voxel shape `shape_idx`. shape 0 = main static
    // tower; >0 = a falling chunk (the carve point is in world space and is
    // transformed into the chunk's local frame using its current Jolt body
    // pose). Returns number of voxels removed. Marks the shape dirty so the
    // next process_voxel_updates tick re-runs the collapse on JUST that
    // shape (chunks can split into smaller pieces when shot).
    int  apply_voxel_carve(int shape_idx, glm::vec3 world_center, float radius);
    // Once-per-frame: if a carve happened, run the debounced heavy work
    // (collapse → debris → collision rebuild) at most ~5×/sec, off the
    // bullet-impact hot path. dt in seconds.
    void process_voxel_updates(float dt);
    void rebuild_voxel_collision();
    // Flush a single brick slot's payload to the host-mapped GPU atlas.
    void  flush_voxel_brick_(uint32_t slot);
    // Batched flush: memcpy each slot's brick + a single vmaFlushAllocation
    // across the [min,max] range. Saves ~200 driver calls per large carve.
    void  flush_voxel_bricks_batched_(const std::vector<uint32_t>& slots);
    // Push fresh chunks (their bricks + directory) to the GPU, sized once at
    // init for thousands of bricks so growth is lock-free memcpys.
    void upload_voxel_growth_();
};
} // namespace vibe
