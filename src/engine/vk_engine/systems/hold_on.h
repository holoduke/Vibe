#pragma once
// people/hold_on.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
#include "engine/vk_engine.h"

namespace vibe {

namespace npc { struct View; }

using HoldOnSys = VulkanEngine::Sys<struct HoldOnSysTag>;

template<> struct VulkanEngine::Sys<HoldOnSysTag> : SysBase {
    using SysBase::SysBase;

    // Somebody on foot who is on the jet's stairs, or in the doorway or the aisle of a bus that stands: a foot to every tread, and a
    // free hand on what is there to hold (npc/handholds.h). `model`: his body's place in the world. A hand that already has something
    // (CharacterAnimationInput::hold_hands) keeps it.
    void people(const npc::View& v, const glm::mat4& model, anim::CharacterAnimationInput& in) const;
};

} // namespace vibe
