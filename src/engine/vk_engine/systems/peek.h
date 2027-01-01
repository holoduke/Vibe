#pragma once
// player/peek.cpp: a system of the engine (engine/systems.h) - the player leans out past a corner and comes up over a car when he aims (game/peek.h).
#include "engine/vk_engine.h"
#include "game/peek.h"

namespace vibe {

using PeekSys = VulkanEngine::Sys<struct PeekSysTag>;

template<> struct VulkanEngine::Sys<PeekSysTag> : SysBase {
    using SysBase::SysBase;

    void  tick(float dt, bool fires);      // (once a frame, before the shots and the camera) asks the world, moves Player::peek_side / peek_rise
    float view_roll() const;               // his own view tips with his head (radians)

    game::peek::State state;
};

}  // namespace vibe
