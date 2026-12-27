#pragma once
// The dirt track's race (race_game.cpp) and what stands along the track (race_track.cpp): the city's own, in the place of the
// engine's RaceGameSys (engine/vk_engine/systems/race_game.h - what each function is asked is written there).
#include "engine/vk_engine/systems/race_game.h"

namespace vibe {
using RaceGameCity = VulkanEngine::Sys<struct RaceGameCityTag>;

template<> struct VulkanEngine::Sys<RaceGameCityTag> final : RaceGameSys {      // (a member of the engine: it may use its private parts)
    using RaceGameSys::RaceGameSys;

    void place_race_track() override;
    void minigame_place();      // (place_race_track) the circle's ring and the pit, into the level's meshes
    void minigame_drive(float dt) override;
    bool minigame_use() override;
    bool solo_event_active() const override;
    void minigame_tick(float dt) override;
    void minigame_views(std::vector<npc::View>& views) override;
    void minigame_hud() override;
    bool minigame_circle(glm::vec2& xz, std::string& name, bool& open_now, int index) const override;
    bool circuit_driver_controls() const override;
    cage_car::RaceField* prepare_race_field(const void* player) override;
    bool car_replay_tick(float dt) override;
    void car_replay_record(float dt) override;
    void car_replay_restore() override;
    bool race_car_impulse(JeepState& J, glm::vec3 impulse, glm::vec3 at, bool blow) override;
};
} // namespace vibe
