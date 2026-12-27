#pragma once
// places/balloons.cpp, places/kites.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
#include "engine/vk_engine.h"

namespace vibe {

using BalloonsSys = VulkanEngine::Sys<struct BalloonsSysTag>;

template<> struct VulkanEngine::Sys<BalloonsSysTag> : SysBase {
    using SysBase::SysBase;

    void      balloons_tick(float dt);      // (places/balloons.cpp)
    void      balloons_lamps(glm::vec3 eye, float night) const;
    void      balloons_glows(glm::vec3 eye, float night, const std::function<void(glm::vec3, float, float, float, glm::vec3)>& glow) const;
    void      balloons_people(npc::View* v) const;
    int       balloons_hands(int i, glm::vec3 (&grip)[2], glm::vec3 (&fingers)[2], glm::vec3 (&palm)[2], glm::vec3& look) const;
    void      balloons_destroy();
    void      kites_tick(float dt);      // (places/kites.cpp)
    void      kites_people(npc::View* v) const;
    int       kites_hands(int i, glm::vec3 (&grip)[2], glm::vec3 (&fingers)[2], glm::vec3 (&palm)[2], glm::vec3& look) const;
    void      kites_destroy();
};

} // namespace vibe
