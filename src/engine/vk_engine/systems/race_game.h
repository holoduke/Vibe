#pragma once
// places/race_game.cpp, places/race_track.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
#include "engine/vk_engine.h"

namespace vibe {

using RaceGameSys = VulkanEngine::Sys<struct RaceGameSysTag>;

template<> struct VulkanEngine::Sys<RaceGameSysTag> : SysBase {
    using SysBase::SysBase;

    void      place_race_track();      // (places/race_track.cpp) the dirt race track's pieces, paddock and ground tiles (levels/city/world/home.track)
    // MINI GAMES (2026-12-06; places/race_game.cpp, game/minigame.h, game/race.h): the dirt track's race - its start circle, its pit, the AI cars, the crew
    void      minigame_place();      // (place_race_track) the circle's ring and the pit, into the level's meshes
    void      minigame_drive(float dt);      // after jeep_tick: a race car held through the count, or driven by the crew
    bool      minigame_use();
    bool      solo_event_active() const;
    void      minigame_tick(float dt);      // after the physics: the phases, the AI cars, the laps, the crew
    void      minigame_views(std::vector<npc::View>& views);      // (npc_tick) the drivers, the mechanics, their pickup - after the works' views
    void      minigame_hud();
    bool      race_car_impulse(JeepState& J, glm::vec3 impulse, glm::vec3 at, bool blow);      // an AI race car (its own cage, race_game.cpp) struck or leaned on: false when J is none (blow: its own contact deals no dent for 0.5 s)
};

} // namespace vibe
