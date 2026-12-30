#pragma once
// places/place_sounds.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
// WHAT A PLACE SOUNDS LIKE (docs/systems/hosting-a-sector.md "Its sounds"): the `sound` lines of the place packages near the player
// (engine/place_package.h Sound), each a loop that sounds from its nearest point through the game's own sound in space (engine/world_sound.h:
// distance, direction, walls between, the echo of the surroundings). A file is read on a worker when somebody comes near and given back when
// they have gone; the loudest kVoices sound at once, so that a place costs the same however many lines it has.
#include "engine/vk_engine.h"

#include <memory>

namespace vibe {

using PlaceSoundsSys = VulkanEngine::Sys<struct PlaceSoundsTag>;

struct PlaceSounds;      // (places/place_sounds.cpp)

template<> struct VulkanEngine::Sys<PlaceSoundsTag> : SysBase {
    explicit Sys(VulkanEngine& engine);
    ~Sys();

    void tick(float dt);      // once a frame, after the packages' lists: which sound, from where, how loud
    void stop();              // the game ends: before the sound engine goes (its thread reads from here)

private:
    std::unique_ptr<PlaceSounds> s_;
};

} // namespace vibe
