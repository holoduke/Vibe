#pragma once
// What the engine asks of a level's own code here, and what it gets without one: the city's is levels/city/code/bus_boards_city.h
// (how it gets here: engine/level_code.h). What only the boards themselves need goes in there, not in this file.
#include "engine/vk_engine.h"

#include <vector>

namespace vibe {

using BusBoardsSys = VulkanEngine::Sys<struct BusBoardsSysTag>;

template<> struct VulkanEngine::Sys<BusBoardsSysTag> : SysBase {
    using SysBase::SysBase;

    // THE BUS STATION'S BOARDS: what is written on them just now (their cases, headings and lines are the place's own mesh).
    virtual void tick(float) {}
    virtual void parts(std::vector<const CastleMeshGpu*>&) const {}      // (signals_parts)
    virtual void destroy() {}
};

} // namespace vibe
