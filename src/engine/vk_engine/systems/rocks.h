#pragma once
// nature/rock_bake.cpp, nature/rock_formations_gpu.cpp, nature/scree_stream.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
#include "engine/vk_engine.h"
#include "engine/vk_engine/rock_formations.h"

#include <string>
#include <unordered_map>
#include <vector>

namespace vibe {

using RocksSys = VulkanEngine::Sys<struct RocksSysTag>;

template<> struct VulkanEngine::Sys<RocksSysTag> : SysBase {
    using SysBase::SysBase;

    void      scree_set_params(const ScatterParams& p);
    void      scree_poll();
    void      scree_ground_changed(float x, float z, float r);      // a crater, a height tile that came or went: the chunks there are made again
    void      scree_draw(VkCommandBuffer cmd, const std::function<bool(const ScatterCell&)>& visible);
    void      scree_destroy();
    void      rockf_poll();
    void      rockf_destroy();
    // The rocks a place's sidecar brings (home coordinates; empty: they go). They wait here until the kits are in.
    void      rocks_of(const std::string& owner, std::vector<rockf::Guest> rocks);
    std::unordered_map<std::string, std::vector<rockf::Guest>> rocks_wait;
    void      rockf_parts(std::vector<const CastleMeshGpu*>& out) const;
    const std::vector<const tricol::Mesh*>& rockf_walk_meshes() const;      // the rock formations' surfaces near the player (the walker)
    void      rockf_drop_colliders();
    void      rockf_ground_changed(float x0, float z0, float x1, float z1);      // a place from outside brought ground: what stood there is looked at again
    void init_rock_bake();
    void destroy_rock_bake();
    glm::vec4 rock_bake_block() const;      // what the shaders may read of it (gfx.rock)
    // The formations' tops from above, round the camera (rock_bake.cpp / rock_formations_gpu.cpp): what the
    // grass placement stands blades on (tuft_place.comp binding 10).
    void rock_tops_upload(const float* rg);      // kRockTopsN x kRockTopsN pairs (height, flag); row 0 = the header
    VkImageView rock_tops_view() const;
    VkSampler   rock_tops_sampler() const;
    void rockf_tops_poll();
};

} // namespace vibe
