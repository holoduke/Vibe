#pragma once
// The city's own code behind the engine's TowerSys (engine/vk_engine/systems/tower.h: what each function is asked): tower.cpp.
#include "engine/vk_engine/systems/tower.h"

namespace vibe {
using TowerCity = VulkanEngine::Sys<struct TowerCityTag>;

template<> struct VulkanEngine::Sys<TowerCityTag> final : TowerSys {      // (a member of the engine: it may use its private parts)
    using TowerSys::TowerSys;

    void tower_tick(float dt) override;
    void tower_lift_press(int shaft, int stop) override;
    int tower_lift_at(bool* riding) const override;
    bool tower_home() override;
    bool tower_cue(std::string_view what, bool open) override;
    bool tower_press(std::string_view button) override;
    bool tower_button_anchor(std::string_view name, glm::vec3& p, glm::vec3& n) const override;
    bool tower_button(int i, bool by_scene);      // ("press") the button i pressed (E or a scene's finger): the light and what it does
    bool tower_use() override;
    bool tower_button_looked() const override;
    void tower_hud() override;
    void tower_parts(std::vector<const CastleMeshGpu*>& out) const override;
    void tower_destroy() override;
};
} // namespace vibe
