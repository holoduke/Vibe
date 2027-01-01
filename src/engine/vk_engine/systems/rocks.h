#pragma once
// nature/rock_bake.cpp, nature/rock_scans.cpp, nature/sea_rocks.cpp, nature/rock_formations_gpu.cpp, nature/rock_fall.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
#include "engine/rock_pictures.h"
#include "engine/vk_engine.h"
#include "engine/vk_engine/rock_formations.h"

#include <string>
#include <unordered_map>
#include <vector>

namespace vibe {

struct TextureStreamSource;

using RocksSys = VulkanEngine::Sys<struct RocksSysTag>;

template<> struct VulkanEngine::Sys<RocksSysTag> : SysBase {
    using SysBase::SysBase;

    void      rock_fall_make();
    void      rock_fall_destroy();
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
    bool rock_picture(const TextureStreamSource& s, uint32_t tail, VulkanEngine::TextureSlot& out);      // a picture's small levels, as a texture of its own
    void init_rock_scans(int first, int n);  // the scanned cliff walls' photographs (rock_scans.cpp)
    void destroy_rock_scans();
    glm::vec4 rock_scan_block() const;       // (gfx.scan)
    void rock_pictures_near(glm::vec3 eye, rockf::PictureNeed& need) const;      // how near each picture's nearest rock is (texture streaming)
    void init_sea_rocks();                   // how far the nearest rock is, for the sea's wash (sea_rocks.cpp)
    void sea_rocks_draw(float sea);
    void sea_rocks_poll();
    float sea_rock_gap(float x, float z) const;      // metres to the nearest rock out of the water there (8: none near; the sea cliffs' coast only)
    void destroy_sea_rocks();
    glm::vec4 rock_bake_block() const;      // what the shaders may read of it (gfx.rock)
    // The formations' tops from above, round the camera (rock_bake.cpp / rock_formations_gpu.cpp): what the
    // grass placement stands blades on (tuft_place.comp binding 10).
    void rock_tops_upload(const float* rg);      // kRockTopsN x kRockTopsN pairs (height, flag); row 0 = the header
    VkImageView rock_tops_view() const;
    VkSampler   rock_tops_sampler() const;
    void rockf_tops_poll();
};

} // namespace vibe
