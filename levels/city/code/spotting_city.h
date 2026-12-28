#pragma once
// The city's own code behind the engine's SpottingSys (engine/vk_engine/systems/spotting.h: what each function is asked): spotting.cpp.
#include "engine/vk_engine/systems/spotting.h"

namespace vibe {
using SpottingCity = VulkanEngine::Sys<struct SpottingCityTag>;

template<> struct VulkanEngine::Sys<SpottingCityTag> final : SpottingSys {      // (a member of the engine: it may use its private parts)
    using SpottingSys::SpottingSys;

    bool spot_use() override;
    void spot_hud() override;
    void spot_tick() override;
};
} // namespace vibe
