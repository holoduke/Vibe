#pragma once
// terrain/blast_dirt.cpp, terrain/craters.cpp, terrain/grass_trail.cpp, terrain/ground_fx.cpp, terrain/ground_shapes.cpp, terrain/kit_atlas.cpp, terrain/terrain_patches.cpp, terrain/trails_gpu.cpp, terrain/wind_fluid.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
#include "engine/vk_engine.h"
#include "engine/snow_feet.h"

#include <functional>
#include <vector>

namespace vibe {

using GroundSys = VulkanEngine::Sys<struct GroundSysTag>;

template<> struct VulkanEngine::Sys<GroundSysTag> : SysBase {
    using SysBase::SysBase;

    void init_terrain_patches();
    void destroy_terrain_patches();
    void update_terrain_patches();      // pick this frame's patches (before update_scene_ubo)
    void init_patch_heights();      // the pass that works out the heights the mesh patches stand at
    uint32_t place_patch_heights(uint32_t slot);      // this frame's patches get their places in them: how many are due
    void render_terrain_patch_depth(VkCommandBuffer cmd);      // their depth picture, in a pass of its own
    bool terrain_patches_on() const;      // the setting is on and the renderer can run
    bool terrain_patches_active() const;      // ... and this frame's ground comes from it
    void init_kit_atlas();      // the launch site's equipment atlas at scene binding 68 (kit_atlas.cpp)
    void destroy_kit_atlas();
    void init_ground_shapes();      // the level's ground shapes by cell round the camera: scene binding 78 (vk_engine/terrain/ground_shapes.cpp)
    void destroy_ground_shapes();
    void init_trails();      // the walking trails' words: scene binding 84 (terrain/trails_gpu.cpp)
    void destroy_trails();
    VkBuffer trails_buffer() const;
    // The drawn ground's fine heights round the eye, for the small stones (terrain/fine_ground.cpp).
    void init_fine_ground();
    void destroy_fine_ground();
    void fine_ground_frame(VkCommandBuffer cmd, glm::vec3 eye);
    void fine_ground_changed(glm::vec2 c, float radius);      // the ground there is another now: worked out again
    VkBuffer fine_ground_buffer() const;
    void record_ground_shapes_upload(VkCommandBuffer cmd, uint32_t fslot);
    void flush_pending_craters(VkCommandBuffer cmd);
    void collect_retired_buffers(bool all);
    // Dynamic crater (craters.cpp): bowl + rim pressed into the terrain
    // heightmap, propagated by REGION to the height textures, terrain mesh
    // vertices + BLAS refit, Jolt heightfield and scatter instances.
    void make_crater(glm::vec3 pos, float size);
    bool blast_dirt(glm::vec3 pos, float size, bool on_road);      // (spawn_explosion) false: not done (too small, or off)
    void blast_dirt_tick(float dt);      // (tick_fx)
    // Lamp posts / gravestones whose ground was blown away: gone, a physics body falls instead.
    void drop_loose_objects(glm::vec3 pos, float radius);
    void terrain_patches_early(VkCommandBuffer cmd);      // terrain_patches.cpp: cull + draw the patches before the object culls
    void write_patch_hiz_binding();      // terrain_patches.cpp
    void init_grass_trail();
    void destroy_grass_trail();
    void grass_trail_update(VkCommandBuffer cmd);
    // The snow round the feet (terrain/snow_feet.cpp).
    float snow_at(float x, float z, float ground) const;      // how deep it lies on the open ground there (m)
    // what this frame's legs press out of it, two rows a mark; hard(x, z, y): paving, a floor - nothing lies there
    void snow_feet_marks(std::vector<glm::vec4>& out, size_t most, float dt, const std::function<bool(float, float, float)>& hard);
    float snow_on_legs(uint32_t who) const;      // how high it clings to somebody's legs (m over the sole)
    float snow_settled = 0.0f;                   // 0..1: what falling snow has left on people's hair and shoulders
    std::vector<glm::vec4> scratch_marks;
    std::vector<snow_feet::Legs> legs;      // the legs of the people near by as they were last drawn (people/people_caps.cpp), the player's first
    float snow_underfoot = 0.0f;            // how deep the player stands in it (0 on paving, on a floor, in the air)
    // The wind field round the camera (vk_engine/wind_fluid.cpp): scene binding 45.
    void init_wind_fluid();
    void destroy_wind_fluid();
    void wind_fluid_update(VkCommandBuffer cmd);
    glm::vec4 grass_trail_window() const;
    void init_ground_fx();
    void destroy_ground_fx();
    void ground_fx_frame(VkCommandBuffer cmd);      // after the baked ground texture, before the world pass
    void gfx_lsd_capture(VkCommandBuffer cmd);      // the top-down capture: what came into the window / changed
    void gfx_decals_frame();      // the authored decals near the camera, into the GPU store
};

} // namespace vibe
