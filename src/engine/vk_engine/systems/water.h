#pragma once
// water/terrain_water_pass.cpp, water/water_fx.cpp, water/water_grid.cpp, water/water_sim.cpp, water/water_solver.cpp, water/water_spray.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
#include "engine/vk_engine.h"

namespace vibe {

using WaterSys = VulkanEngine::Sys<struct WaterSysTag>;

template<> struct VulkanEngine::Sys<WaterSysTag> : SysBase {
    using SysBase::SysBase;

    // The terrain's hit pass and water pass (vk_engine/terrain_water_pass.cpp): the hit pass finds
    // each pixel's surface and leaves it at binding 64; the ground builds (VIBE_GROUND) shade the
    // ground's pixels from it, the water pass the water's. lr = the low-resolution terrain pass.
    void init_terrain_water_pass();      // (from init_terrain_raymarch_pipeline)
    void destroy_terrain_water_pass();
    void water_history_fill(SceneUBO& data);
    // The last frame's finished picture, which the water mirrors (water/water_mirror.cpp; shaders/water_mirror.glsl).
    void water_mirror_bind(VkImageView a, VkImageView b);      // (when the pictures are made: post.cpp; no frame in flight)
    void water_mirror_fill(SceneUBO& data);
    void mirror_land_poll();                                   // (the land's heights 4 km each way, for the rays that leave the picture)
    void mirror_land_upload(VkCommandBuffer cmd);              // (with the frame's uploads)
    void destroy_water_mirror();
    void terrain_water_pass_prepare();      // (per frame, before recording)
    void terrain_hit_fit();      // (the hit picture at least as large as the render extent; the GPU idle, before the sets that read it are written)
    bool terrain_split_ready() const;      // (... be it with the stand-in water: the native terrain may be drawn in passes)
    VkPipeline terrain_ground_read() const;      // (the build that only reads the baked ground; null: not this frame)
    bool terrain_water_pass_ready(bool lr);      // (hit and water pass built: the ground builds may be drawn)
    void render_terrain_hit(VkCommandBuffer cmd, bool lr);      // (a pass of its own, before the terrain's draw)
    void draw_terrain_water_pass(VkCommandBuffer cmd, bool lr);      // (inside the terrain's pass, after the ground)
    void water_bodies_tick(float dt);      // loose things in the water float or sink, drift (water_fx.cpp)
    bool  water_at(float x, float z) const;
    // The sea's swell at (x, z) now: the surface about water_level (m), the CPU twin of the
    // water shader's wt_swell (terrain_rm_water.glsl). 0 on lakes, the river, at the shore.
    float water_swell_height(float x, float z) const;
    // The water surface at (x, z): the sea's level with its swell, or the stream's own surface
    // where that stands higher (water_fx.cpp; engine/water_course.h).
    float water_surface_y(float x, float z) const;
    float water_lens_slope(glm::vec3 eye) const;      // the surface's lean at the eye, two numbers in one float (shaders/underwater.glsl uw_unpack_slope); 0 lean away from the water
    // The river's current at (x, z) (m/s, world x z): the CPU twin of the water shader's
    // (terrain_rm_water.glsl wt_river + the current block). 0 away from the river.
    glm::vec2 water_river_flow(float x, float z) const;
    // ... before the piers and rocks bend it (water_fx.cpp): what the shallow-water solver pulls toward.
    glm::vec2 water_course_flow(float x, float z) const;
    // The current that carries things: the shallow-water solver's (read back from the GPU, a few
    // frames late) inside its window round the camera, else water_river_flow (water_solver.cpp).
    // `ring` > 0: the mean round a ring of that radius - the free stream round a body, without the
    // water the body itself drags along (a wader was carried by his own wake).
    glm::vec2 water_flow_at(float x, float z, float ring = 0.0f) const;
    float water_surface_live(float x, float z) const;      // water_surface_y + the solver's wave there, as drawn (water_solver.cpp)
    float water_surface_drawn(float x, float z) const;      // ... as the shader draws it, to the hand: what swims (water_fx.cpp)
    // Spray and mist at the stream's falls, at rocks the water hits hard, off the sea's whitecaps
    // in a strong wind (water_spray.cpp; drawn by render_fx: droplets kind 4, mist kind 8).
    void tick_water_spray(float dt);
    void water_spray_fx(std::vector<Vertex>& drops, std::vector<Vertex>& mist, glm::vec3 eye, glm::vec3 cam_right, glm::vec3 cam_up);
    void water_fall_curtains(std::vector<Vertex>& out, glm::vec3 eye);
    // The river's sound: one source on the course nearest the listener (water_fx.cpp).
    void  tick_river_sound(float dt);
    void  add_water_ripple(float x, float z, float amp);
    void  spawn_water_splash(glm::vec3 pos, float scale);
    void  tick_water_fx(float dt);
    void  tick_under_water(float dt);      // the ears under water, the breath's bubbles (water_fx.cpp)
    void  swim_drops(glm::vec3 pos, glm::vec3 velocity, float k);      // (water_fx.cpp)
    // The water's simulation (vk_engine/water_sim.cpp): the wind sea's FFT cascades, the ripple
    // field round the camera; scene bindings 51..53. State private to that file.
    void init_water_sim();
    void destroy_water_sim();
    void water_sim_update(VkCommandBuffer cmd);
    void water_sim_fill(struct SceneUBO& d);
    // The local shallow-water solver round the camera (vk_engine/water_solver.cpp): scene binding
    // 54, its foam particles drawn at the end of render_fx. State private to that file.
    void init_water_solver();
    void destroy_water_solver();
    void water_solver_update(VkCommandBuffer cmd);
    void water_solver_fill(struct SceneUBO& d);
    void water_solver_draw(VkCommandBuffer cmd);
    bool water_solver_drawing() const;
    // The open sea's camera-projected grid (vk_engine/water_grid.cpp): its depth picture, scene
    // binding 62, read by the terrain pass for the sea's hit. State private to that file.
    void init_water_grid();
    void destroy_water_grid();
    void water_grid_prepare();      // (before any recording: size, this frame's on / off)
    void water_grid_cull(VkCommandBuffer cmd);      // (with the frame's other culls: which of its tiles can be seen)
    void render_water_grid(VkCommandBuffer cmd);
};

} // namespace vibe
