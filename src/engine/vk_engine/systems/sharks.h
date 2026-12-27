#pragma once
// people/sharks.cpp, people/megalodon_fx.cpp, people/wildlife.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
#include "engine/vk_engine.h"

namespace vibe {

using SharksSys = VulkanEngine::Sys<struct SharksSysTag>;

template<> struct VulkanEngine::Sys<SharksSysTag> : SysBase {
    using SysBase::SysBase;

    // ---- Sharks in the sea (vk_engine/sharks.cpp; the animals: npc/shark.h) ----
    void sharks_tick(float dt);      // (pose_characters_for_frame) their step, their poses into the bone palette
    void draw_sharks(VkCommandBuffer cmd);      // (the world pass, after the people)
    void draw_sharks_depth(VkCommandBuffer cmd);      // (the depth pre-pass: the water's cut-out finds them there)
    bool shark_bolt_hits(glm::vec3 a, glm::vec3 b, glm::vec3& hit);      // (combat.cpp, beside npc_bolt_hits)
    void sharks_noise(glm::vec3 at, float reach);      // (a blast: they bolt)
    bool shark_eats(glm::vec3& eye, glm::vec3& look);      // (the film camera in the megalodon's mouth: film_view.cpp)
    // the wild animals of the open land (people/wildlife.cpp, npc/wildlife.h)
    void wildlife_tick(float dt);
    void draw_wildlife(VkCommandBuffer cmd, const glm::mat4& vp);
    void wildlife_shadow_init(const void* config);
    void draw_wildlife_shadows(VkCommandBuffer cmd, const glm::mat4& light);
    void wildlife_noise(glm::vec3 at, float reach);
    void destroy_wildlife();
    void destroy_sharks();
    void megalodon_fx(const npc::shark::Shark* s, float dt);      // (people/megalodon_fx.cpp) its wake, its breach, its sound; null: none is there
    void      dogs_tick(float dt);      // (people/wildlife.cpp)
    bool      dog_collar(uint32_t owner, glm::vec3& at) const;
    void      dogs_test_walker(npc::View& v);
};

} // namespace vibe
