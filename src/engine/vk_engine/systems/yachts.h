#pragma once
// places/yachts.cpp, places/harbor_life.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
#include "engine/vk_engine.h"

namespace vibe {

using YachtsSys = VulkanEngine::Sys<struct YachtsSysTag>;

template<> struct VulkanEngine::Sys<YachtsSysTag> : SysBase {
    using SysBase::SysBase;

    void      yachts_tick(float dt);
    void      yachts_keep_out(const std::function<void(glm::vec3 mid, glm::vec2 half, glm::vec2 speed)>& out) const;
    void      yachts_lamps(glm::vec3 eye, float night) const;
    void      yachts_glows(glm::vec3 eye, float night, const std::function<void(glm::vec3, float, float, float, glm::vec3)>& glow) const;
    void      yachts_people(npc::View* v) const;
    int       yachts_hands(int n, glm::vec3 (&grip)[2], glm::vec3 (&fingers)[2], glm::vec3 (&palm)[2], glm::vec3& look) const;
    void      yachts_destroy();
    // THE HARBOUR'S OWN LIFE (places/harbor_life.cpp): the sounds of its crane, forklifts, ship and trades, the welder's sparks.
    void      harbor_life_tick(float dt);
    void      harbor_people_views(std::vector<npc::View>& views) const;      // (npc_world.cpp) the forklifts' drivers and the crane's operator, after the story's
};

} // namespace vibe
