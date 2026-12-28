#pragma once
// places/charts.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
#include "engine/vk_engine.h"

namespace vibe {

using ChartsSys = VulkanEngine::Sys<struct ChartsSysTag>;

template<> struct VulkanEngine::Sys<ChartsSysTag> : SysBase {
    using SysBase::SysBase;

    // The engine's coordinates have just shifted by whole tiles (old = new + s): what the
    // renderer remembers of the last frame in coordinates is shifted with them, so that
    // nothing reads the shift as motion (places/charts.cpp).
    void globe_shift_history(glm::dvec2 s);
    void globe_update();      // re-anchor when the player has left the chart's reach
    void globe_enter(const struct GlobeChartRef& c);      // move the player (same place on the planet) into another chart
    void globe_go_home();      // ... into home's chart (before anything sets home coordinates)
    bool car_by(double x, double z, double m) const;      // a car of the players' within m of there (home's coordinates)
    glm::dvec3 globe_planet_pos(glm::vec3 p) const;      // a chart position in the planet frame (m from the centre)
};

} // namespace vibe
