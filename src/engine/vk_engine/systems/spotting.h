#pragma once
// What the engine asks of a level's own code here, and what it gets without one: the city's is levels/city/code/spotting_city.h
// (how it gets here: engine/level_code.h). What only that code needs goes there, not in this file.
#include "engine/vk_engine.h"

namespace vibe {

using SpottingSys = VulkanEngine::Sys<struct SpottingSysTag>;

template<> struct VulkanEngine::Sys<SpottingSysTag> : SysBase {
    using SysBase::SysBase;

    // THE PLANE SPOTTERS' VIEWPOINT (levels/city/code/spotting.cpp; engine/spotting.h): E at the caravan's counter buys, its prompt
    virtual bool spot_use() { return false; }
    virtual void spot_hud() {}
    virtual void spot_tick() {}
};

} // namespace vibe
