#pragma once
// player/stair_steps.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
#include "engine/vk_engine.h"

#include "anim/stair_walk.h"

namespace vibe {

using StairStepsSys = VulkanEngine::Sys<struct StairStepsSysTag>;

template<> struct VulkanEngine::Sys<StairStepsSysTag> : SysBase {
    using SysBase::SysBase;

    // The player on foot, just before his body is posed: the treads his feet go to, if there is a stair under his way (anim/stair_walk.h).
    // `free`: nothing else has his legs.
    void feet(anim::CharacterAnimationInput& in, bool free);
    // The share of the pace he asks for (m/s) that a stair leaves him: the controller's (game_loop.cpp).
    float pace(float wish) const;

    anim::StairWalk walk_;
};

} // namespace vibe
