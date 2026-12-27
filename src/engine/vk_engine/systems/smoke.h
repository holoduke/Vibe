#pragma once
// smoke_volume.cpp, fx.cpp, gpu_particles_gpu.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
#include "engine/vk_engine.h"

namespace vibe {

using SmokeSys = VulkanEngine::Sys<struct SmokeSysTag>;

template<> struct VulkanEngine::Sys<SmokeSysTag> : SysBase {
    using SysBase::SysBase;

    void tick_airstrike(float dt, bool fire_pressed);
    bool airstrike_ground_point(glm::vec3 origin, glm::vec3 dir, glm::vec3& out) const;
    void call_airstrike(glm::vec3 target);
    void spawn_airstrike(glm::vec3 target, glm::vec3 dir, bool remote);      // the run itself (also another player's, multiplayer)
    // Unit vector from a parachute bomb toward its canopy.
    glm::vec3 bomb_chute_axis(const Bomb& b) const;
    void init_flags();
    void tick_flags(float dt);
    void spawn_explosion(glm::vec3 pos, float size, bool ground);
    void tick_fx(float dt);
    void init_fx();
    void destroy_fx();
    void render_fx(VkCommandBuffer cmd);
    void play_explosion_audio(glm::vec3 pos, float size);      // distance-modelled boom
    void play_aa_burst_audio(glm::vec3 muzzle, float start_s = 0.0f);      // distance-modelled AA burst recording
    void queue_distant_sound(int clip, glm::vec3 pos, float start_s, float gain, bool gated);
    void tick_aa_sounds(float dt);
    // The tyre smoke's flipbook and the air grid behind a smoking car (vk_engine/smoke_volume.cpp).
    void smoke_volume_init();
    void smoke_volume_destroy();
    void smoke_volume_bind(VkDescriptorSet set);
    glm::vec4 smoke_volume_update(VkCommandBuffer cmd, uint32_t slot, float dt);
    void smoke_volume_draw(VkCommandBuffer cmd);      // the marched volume into the FX pass
    void smoke_volume_motion(VkCommandBuffer cmd);      // its motion vectors, after the FX pass
    bool smoke_volume_wanted() const;      // the setting smoke_volume (VIBE_SMOKE_VOLUME wins)
    int  smoke_detail() const;      // the setting smoke_detail, 0 low .. 3 ultra (VIBE_SMOKE_DETAIL wins)
    bool smoke_volume_drawing() const;      // this frame the volume is drawn (the particles hide inside it)
    int  smoke_look() const;      // 0 the procedural billow, 1 the flipbook (VIBE_SMOKE_LOOK)
    int  smoke_air() const;      // 0 vortons, 1 the grid, 2 both (VIBE_SMOKE_AIR)
    // GPU particles (vk_engine/gpu_particles_gpu.cpp; emitters: engine/gpu_particles.h): simulated
    // and sorted before render_fx, drawn in it. State private to that file (state/gpu_particles.h).
    void init_gpu_particles();
    void destroy_gpu_particles();
    void gpu_particles_update(VkCommandBuffer cmd);
    void gpu_particles_draw(VkCommandBuffer cmd);
    bool gpu_particles_drawing() const;
};

} // namespace vibe
