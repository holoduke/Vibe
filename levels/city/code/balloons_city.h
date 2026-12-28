#pragma once
// The city's own code behind the engine's BalloonsSys (engine/vk_engine/systems/balloons.h: what each function is asked): balloons.cpp, kites.cpp.
#include "engine/vk_engine/systems/balloons.h"

namespace vibe {
using BalloonsCity = VulkanEngine::Sys<struct BalloonsCityTag>;

template<> struct VulkanEngine::Sys<BalloonsCityTag> final : BalloonsSys {      // (a member of the engine: it may use its private parts)
    using BalloonsSys::BalloonsSys;

    void balloons_tick(float dt) override;
    void balloons_lamps(glm::vec3 eye, float night) const override;
    void balloons_glows(glm::vec3 eye, float night, const std::function<void(glm::vec3, float, float, float, glm::vec3)>& glow) const override;
    void balloons_people(npc::View* v) const override;
    int balloons_hands(int i, glm::vec3 (&grip)[2], glm::vec3 (&fingers)[2], glm::vec3 (&palm)[2], glm::vec3& look) const override;
    void balloons_destroy() override;
    void kites_tick(float dt) override;
    void kites_people(npc::View* v) const override;
    int kites_hands(int i, glm::vec3 (&grip)[2], glm::vec3 (&fingers)[2], glm::vec3 (&palm)[2], glm::vec3& look) const override;
    void kites_destroy() override;
};
} // namespace vibe
