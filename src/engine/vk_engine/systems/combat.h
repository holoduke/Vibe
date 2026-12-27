#pragma once
// player/aim_assist.cpp, player/combat.cpp, player/gun_audio.cpp, player/flashlight.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
#include "engine/vk_engine.h"

namespace vibe {

using CombatSys = VulkanEngine::Sys<struct CombatSysTag>;

template<> struct VulkanEngine::Sys<CombatSysTag> : SysBase {
    using SysBase::SysBase;

    // Aim assist on the controller (player/aim_assist.cpp; its rules: game/aim_assist.h).
    float     aim_assist_look_scale() const;
    void      aim_assist_tick(const InputFrame& in, float dt);
    glm::vec3 aim_assist_bend(glm::vec3 origin, glm::vec3 dir, bool rifle);
    bool      aim_assist_sight(glm::vec3 eye, glm::vec3 at, float radius, float* blocked_at = nullptr) const;
    void      aim_assist_hud();
    void fire_projectile(glm::vec3 origin, glm::vec3 direction, bool rifle = false, bool shotgun = false);      // rifle: a bullet, not a laser bolt
    void update_projectiles(float dt);
    void draw_tracers(VkCommandBuffer cmd, const glm::mat4& vp);
    void spawn_hit_particles(glm::vec3 pos, glm::vec3 reflect_dir,
                             glm::vec3 incoming_dir);
    void update_particles(float dt);
    void draw_spark_trails(VkCommandBuffer cmd, const glm::mat4& vp);
    // Renders shadow-map debug visuals when rt_.shadow_debug_overlay is on:
    // wireframe of the light ortho frustum, sun-direction line at the
    // player, and a circle at the bake/shadow-map cross-fade boundary.
    // Lines are drawn as thin emissive cylinders (re-uses cylinder mesh).
    void draw_shadow_debug(VkCommandBuffer cmd, const glm::mat4& vp);
    void add_impact_decal(const Decal& d);
    bool decal_world(const Decal& d, bullet_mark::Frame& out) const;
    void spawn_impact_decal(glm::vec3 hit_pos, glm::vec3 incoming_dir, const glm::vec3* surface_n,
                            bullet_mark::Surface material, float scale);
    void update_decals(float dt);
    void draw_decals(VkCommandBuffer cmd, const glm::mat4& vp, const glm::mat4& inv_vp);
    void tick_flashlight(float dt);
    void draw_flashlight_model(VkCommandBuffer cmd, const glm::mat4& vp);
    void init_flashlight_meshes();
    void destroy_flashlight_meshes();
    void      spread_tick(float dt);      // once a frame (combat.cpp)
    glm::vec3 spread_shot_dir(glm::vec3 forward, bool rifle);      // the direction of the local player's next shot; heats the burst
    // A shot's sound (player/gun_audio.cpp; the layers engine/gun_sound.h, engine/gunfire_synth.h): `local` = the
    // player's own (the close layer at the ear, dry), else somebody else's at `at`, its layers by distance and the
    // surroundings, delayed by the speed of sound. `pistol`: the service pistol's.
    void play_rifle_shot(glm::vec3 at, bool local, bool pistol = false);
    void tick_rifle_sounds(float dt);
    // A bullet's step a -> b (somebody else's, fired at `muzzle`): if it passes the listener near, the pass-by (gun_audio.cpp).
    void bullet_passby(glm::vec3 a, glm::vec3 b, glm::vec3 muzzle);
    // After the player's tick: push any dynamic box the player is in contact
    // with. `pre_velocity` is the player's velocity *before* slide_move
    // clamped it — that's the velocity that would have continued into the box.
    void apply_player_pushes(glm::vec3 pre_velocity);
};

} // namespace vibe
