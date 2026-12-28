#pragma once
// What the engine asks of a level's own code here, and what it gets without one: the city's is levels/city/code/balloons_city.h
// (how it gets here: engine/level_code.h). What only that code needs goes there, not in this file.
#include "engine/vk_engine.h"

namespace vibe {

using BalloonsSys = VulkanEngine::Sys<struct BalloonsSysTag>;

template<> struct VulkanEngine::Sys<BalloonsSysTag> : SysBase {
    using SysBase::SysBase;

    virtual void balloons_tick(float) {}      // (levels/city/code/balloons.cpp)
    virtual void balloons_lamps(glm::vec3, float) const {}
    virtual void balloons_glows(glm::vec3, float, const std::function<void(glm::vec3, float, float, float, glm::vec3)>&) const {}
    virtual void balloons_people(npc::View*) const {}
    virtual int balloons_hands(int, glm::vec3 (&grip)[2], glm::vec3 (&fingers)[2], glm::vec3 (&palm)[2], glm::vec3&) const { return 0; }
    virtual void balloons_destroy() {}
    virtual void kites_tick(float) {}      // (levels/city/code/kites.cpp)
    virtual void kites_people(npc::View*) const {}
    virtual int kites_hands(int, glm::vec3 (&grip)[2], glm::vec3 (&fingers)[2], glm::vec3 (&palm)[2], glm::vec3&) const { return 0; }
    virtual void kites_destroy() {}
};

} // namespace vibe
