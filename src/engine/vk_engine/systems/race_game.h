#pragma once
// THE RACE a level may have, as the engine knows it: what it asks of one, and what it gets when there is none. The city's is
// levels/city/code/race_game.cpp and race_track.cpp (race_game_city.h; how it gets here: engine/level_code.h). What only the
// race itself needs goes in there, not in this file.
#include "engine/vk_engine.h"

namespace vibe {
namespace cage_car { struct RaceField; }

using RaceGameSys = VulkanEngine::Sys<struct RaceGameSysTag>;

template<> struct VulkanEngine::Sys<RaceGameSysTag> : SysBase {
    using SysBase::SysBase;

    virtual void place_race_track() {}      // (levels/city/code/race_track.cpp) the dirt race track's pieces, paddock and ground tiles (levels/city/world/home.track)
    // MINI GAMES (2026-12-06; levels/city/code/race_game.cpp, game/minigame.h, game/race.h): the dirt track's race - its start circle, its pit, the AI cars, the crew
    virtual void minigame_drive(float) {}      // after jeep_tick: a race car held through the count, or driven by the crew
    virtual bool minigame_use() { return false; }
    virtual bool solo_event_active() const { return false; }
    virtual void minigame_tick(float) {}      // after the physics: the phases, the AI cars, the laps, the crew
    virtual void minigame_views(std::vector<npc::View>&) {}      // (npc_tick) the drivers, the mechanics, their pickup - after the works' views
    virtual void minigame_hud() {}
    virtual bool minigame_circle(glm::vec2&, std::string&, bool&, int) const { return false; }      // (xz, name, open now, which one) for the map
    virtual bool circuit_driver_controls() const { return false; }      // the player drives a circuit car in a race: the car's own pedals, no help
    virtual cage_car::RaceField* prepare_race_field(const void*) { return nullptr; }      // (the player's car) the AI cars' own cages, for the frame's physics
    virtual bool race_car_impulse(JeepState&, glm::vec3, glm::vec3, bool) { return false; }      // an AI race car (its own cage, race_game.cpp) struck or leaned on: false when J is none (blow: its own contact deals no dent for 0.5 s)
    // THE REPLAY of the last seconds of a drive (F5 at the wheel; levels/city/code/car_replay.inl)
    virtual bool car_replay_tick(float) { return false; }      // before the frame: true while it plays - the game stands still and draws the clip
    virtual void car_replay_record(float) {}      // after the physics: one more sample
    virtual void car_replay_restore() {}      // the cars and the eye back where the game left them
};

} // namespace vibe
