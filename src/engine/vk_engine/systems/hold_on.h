#pragma once
// people/hold_on.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
#include "engine/vk_engine.h"
#include "npc/handholds.h"

#include <map>

namespace vibe {

namespace npc { struct View; }

using HoldOnSys = VulkanEngine::Sys<struct HoldOnSysTag>;

template<> struct VulkanEngine::Sys<HoldOnSysTag> : SysBase {
    using SysBase::SysBase;

    // A stair of a place whose own people go up and down it (the club's: levels/city/code/party_centre.cpp), in the world; null: it is gone.
    void flight(const char* name, const npc::handholds::Flight* f) { if (f) flights_[name] = *f; else flights_.erase(name); }

    // Somebody on foot who is on such a stair, on the jet's, or in the doorway or the aisle of a bus that stands: a foot to every tread, and a
    // free hand on what is there to hold (npc/handholds.h). `model`: his body's place in the world. A hand that already has something
    // (CharacterAnimationInput::hold_hands) keeps it.
    void people(const npc::View& v, const glm::mat4& model, anim::CharacterAnimationInput& in) const;

    std::map<std::string, npc::handholds::Flight> flights_;
};

} // namespace vibe
