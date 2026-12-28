#pragma once
// The city's own code behind the engine's CargoShipSys (engine/vk_engine/systems/cargo_ship.h: what each function is asked): cargo_ship.cpp.
#include "engine/vk_engine/systems/cargo_ship.h"

namespace vibe {
using CargoShipCity = VulkanEngine::Sys<struct CargoShipCityTag>;

template<> struct VulkanEngine::Sys<CargoShipCityTag> final : CargoShipSys {      // (a member of the engine: it may use its private parts)
    using CargoShipSys::CargoShipSys;


    void cargo_ship_stream(float away);      // her model comes and goes by the eye's distance (m)
    void cargo_ship_make(int bank);
    void cargo_ship_destroy() override;
    void cargo_ship_step(float dt) override;
    void cargo_ship_boxes(std::vector<collision::AABB>& out) const override;
    void cargo_ship_carry() override;
    bool cargo_ship_walk(game::Player& pl, const game::PlayerInput& in, const std::vector<collision::AABB>& others, float dt) const override;
    void cargo_ship_after(float dt) override;
    void cargo_ship_parts(std::vector<const CastleMeshGpu*>& out) const override;
    void cargo_ship_lamps(glm::vec3 eye, float night) const override;
    glm::vec4 cargo_ship_at() const override;
};
} // namespace vibe
