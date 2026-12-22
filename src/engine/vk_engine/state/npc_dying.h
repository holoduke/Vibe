#pragma once
// A shot NPC reacting before physics takes over (VulkanEngine::npc_dying_; npc_world.cpp
// npc_dying_pose). Out of engine/vk_engine.h since 2026-12-03: it holds an animator's input by value, and
// vk_engine.h no longer includes the animator. Include it where npc_dying_ is touched.
#include "engine/vk_engine.h"
#include "anim/character_animator.h"

namespace vibe {

struct VulkanEngine::NpcDying {
    MpAvatar  av;
    anim::CharacterAnimationInput in;
    glm::mat4 model{1.0f}, view_inv{1.0f};
    int       clip = -1;
    float     t = 0.0f, hand = 1.0f;               // seconds into the clip; when the physics takes over
    glm::vec3 hit_pos{0.0f}, hit_dir{0.0f};
    glm::vec3 parts_prev[kCorpseParts]{};
    glm::vec3 vel_prev[kCorpseParts]{};            // each part's velocity the frame before (a frame whose pose jumped hands on this one: hit::handover_velocity)
    bool      have_vel = false;
    bool      mirror = false;                      // the clip played left for right (the side the shot came from)
    float     turn = 0.0f;                         // radians the body is turned over the first moments, so it goes down the way the shot pushed
    glm::mat4 model0{1.0f};                        // where it stood when hit
    bool      running = false;                     // retain the stride and its forward travel until release
    float     release = 1e9f;                      // s: the physics takes over by then whatever the clip has left (a wall in the way, another shot)
    int       hit_part = -1;                       // which of the ragdoll's parts the shot struck (found in the first pose)
    bool      fresh = true, have_prev = false;
};

} // namespace vibe
