#pragma once
// The city's own code behind the engine's YachtsSys (engine/vk_engine/systems/yachts.h: what each function is asked): harbor_life.cpp, yachts.cpp.
#include "engine/vk_engine/systems/yachts.h"

namespace vibe {
using YachtsCity = VulkanEngine::Sys<struct YachtsCityTag>;

template<> struct VulkanEngine::Sys<YachtsCityTag> final : YachtsSys {      // (a member of the engine: it may use its private parts)
    using YachtsSys::YachtsSys;

    void yachts_tick(float dt) override;
    void yachts_keep_out(const std::function<void(glm::vec3 mid, glm::vec2 half, glm::vec2 speed)>& out) const override;
    void yachts_lamps(glm::vec3 eye, float night) const override;
    void yachts_glows(glm::vec3 eye, float night, const std::function<void(glm::vec3, float, float, float, glm::vec3)>& glow) const override;
    void yachts_people(npc::View* v) const override;
    int yachts_hands(int n, glm::vec3 (&grip)[2], glm::vec3 (&fingers)[2], glm::vec3 (&palm)[2], glm::vec3& look) const override;
    void yachts_destroy() override;
    void harbor_life_tick(float dt) override;
    void harbor_people_views(std::vector<npc::View>& views) const override;
    bool harbor_seat(const npc::View& v, glm::mat4& hip, glm::vec3& hand_l, glm::vec3& hand_r, anim::SeatExtras& more) const override;
};
} // namespace vibe
