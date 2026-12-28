#pragma once
// What the engine asks of a level's own code here, and what it gets without one: the city's is levels/city/code/cargo_ship_city.h
// (how it gets here: engine/level_code.h). What only that code needs goes there, not in this file.
#include "engine/vk_engine.h"

namespace vibe {

using CargoShipSys = VulkanEngine::Sys<struct CargoShipSysTag>;

template<> struct VulkanEngine::Sys<CargoShipSysTag> : SysBase {
    using SysBase::SysBase;
    virtual void cargo_ship_destroy() {}
    virtual void cargo_ship_step(float) {}      // one fixed step
    virtual void cargo_ship_boxes(std::vector<collision::AABB>&) const {}
    virtual bool cargo_ship_walk(game::Player&, const game::PlayerInput&, const std::vector<collision::AABB>&, float) const { return false; }      // (game_loop.cpp) the player's step while she turns under his feet; false: an ordinary one
    virtual void cargo_ship_carry() {}      // who stands on her goes with her
    virtual void cargo_ship_after(float) {}
    virtual void cargo_ship_parts(std::vector<const CastleMeshGpu*>&) const {}
    virtual void cargo_ship_lamps(glm::vec3, float) const {}
    virtual glm::vec4 cargo_ship_at() const { return {}; }      // xyz amidships at the waterline, w m/s to the east
};

} // namespace vibe
