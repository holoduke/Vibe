#pragma once
// The city's own code behind the engine's BeachSys (engine/vk_engine/systems/beach.h: what each function is asked): beach.cpp, beach_music.cpp.
#include "engine/vk_engine/systems/beach.h"

namespace vibe {
using BeachCity = VulkanEngine::Sys<struct BeachCityTag>;

template<> struct VulkanEngine::Sys<BeachCityTag> final : BeachSys {      // (a member of the engine: it may use its private parts)
    using BeachSys::BeachSys;

    void place_beach() override;
    bool beach_sound_place(glm::vec3& p) const override;
    void beach_music_tick(WorldSound* ws, bool there, glm::vec3 place, glm::vec3 eye, float hours, float fair, double session_s, float dt) override;
    void beach_music_stop(WorldSound* ws) override;
    const BeachPartyNow& beach_party_now() const override;
    void beach_party_tick(float dt) override;
    void beach_party_parts(std::vector<const CastleMeshGpu*>& out) const override;
    float beach_bar_lamps(const glm::vec3& at) const override;
    void beach_lights_add(glm::vec3 eye, float night_all) const override;
    void beach_party_fx(glm::vec3 eye, const std::function<void(glm::vec3, glm::vec3, float, float, float, float, glm::vec3)>& beam, const std::function<void(glm::vec3, float, glm::vec3)>& blob) const override;
};
} // namespace vibe
