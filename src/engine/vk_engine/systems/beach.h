#pragma once
// What the engine asks of a level's own code here, and what it gets without one: the city's is levels/city/code/beach_city.h
// (how it gets here: engine/level_code.h). What only that code needs goes there, not in this file.
#include "engine/vk_engine.h"
#include "engine/vk_engine/state/beach_party.h"

#include <functional>

namespace vibe {

class WorldSound;
using BeachSys = VulkanEngine::Sys<struct BeachSysTag>;

template<> struct VulkanEngine::Sys<BeachSysTag> : SysBase {
    using SysBase::SysBase;

    // SHORESIDE'S BEACH AND ITS BAR (levels/city/code/beach.cpp, beach_music.cpp)
    virtual void place_beach() {}      // at start-up, after the station
    virtual bool beach_sound_place(glm::vec3& p) const { p = glm::vec3(0.0f); return false; }      // where the bar's speakers stand; false: no beach in this world
    virtual void beach_music_tick(WorldSound*, bool, glm::vec3, glm::vec3, float, float, double, float) {}      // npc_world.cpp, beside the hours of the beach's people
    virtual void beach_music_stop(WorldSound*) {}      // (before the sound engine goes)
    virtual const BeachPartyNow& beach_party_now() const { static const BeachPartyNow none; return none; }      // the track that plays and its beat: the dancers, npc_world.cpp
    virtual void beach_party_tick(float) {}      // the rig: moving heads, the mirror ball, lamps whose colour follows the music
    virtual void beach_party_parts(std::vector<const CastleMeshGpu*>&) const {}
    virtual float beach_bar_lamps(const glm::vec3&) const { return 1.0f; }      // (castle_mesh.cpp) 1 anywhere but at the beach's bar after closing
    virtual void beach_lights_add(glm::vec3, float) const {}      // (render/lights.cpp) the bar's own lamps and the rig's, at night
    virtual void beach_party_fx(glm::vec3, const std::function<void(glm::vec3, glm::vec3, float, float, float, float, glm::vec3)>&, const std::function<void(glm::vec3, float, glm::vec3)>&) const {}      // (fx.cpp) beams of its lamps, flames, glints
};

} // namespace vibe
