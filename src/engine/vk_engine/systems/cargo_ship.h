#pragma once
// vehicles/cargo_ship.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
#include "engine/vk_engine.h"

namespace vibe {

using CargoShipSys = VulkanEngine::Sys<struct CargoShipSysTag>;

template<> struct VulkanEngine::Sys<CargoShipSysTag> : SysBase {
    using SysBase::SysBase;

    void      cargo_ship_stream(float away);      // her model comes and goes by the eye's distance (m)
    void      cargo_ship_make(int bank);
    void      cargo_ship_destroy();
    void      cargo_ship_step(float dt);      // one fixed step
    void      cargo_ship_boxes(std::vector<collision::AABB>& out) const;
    void      cargo_ship_carry();      // who stands on her goes with her
    void      cargo_ship_after(float dt);
    void      cargo_ship_parts(std::vector<const CastleMeshGpu*>& out) const;
    void      cargo_ship_lamps(glm::vec3 eye, float night) const;
    glm::vec4 cargo_ship_at() const;      // xyz amidships at the waterline, w m/s to the east
};

} // namespace vibe
