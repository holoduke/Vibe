#pragma once
// vehicles/spacejets.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
#include "engine/vk_engine.h"

namespace vibe {

using JetsSys = VulkanEngine::Sys<struct JetsSysTag>;

template<> struct VulkanEngine::Sys<JetsSysTag> : SysBase {
    using SysBase::SysBase;

    void prepare_jet_breakup();
    void spawn_jet_breakup(const SpacejetFlight& f);
    void tick_jet_debris(float dt);
    void init_spacejet();
    void destroy_spacejet();
    void tick_spacejet(float dt);      // move + spawn + despawn
    void tick_jet_audio(float dt);      // predictive flyby sounds
};

} // namespace vibe
