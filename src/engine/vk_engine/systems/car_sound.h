#pragma once
// vehicles/car_audio.cpp, vehicles/car_horn.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
#include "engine/vk_engine.h"

namespace vibe {

using CarSoundSys = VulkanEngine::Sys<struct CarSoundSysTag>;

template<> struct VulkanEngine::Sys<CarSoundSysTag> : SysBase {
    using SysBase::SysBase;

    void      car_audio_tick(float dt);      // (jeep.cpp) the engines' sound: the player's car and the nearest others
    void      car_horn_tick(float dt);      // the horns: when a driver sounds his, the players' own (vehicles/car_horn.cpp)
    void      siren_audio_tick(float dt);      // the sirens' sound: one voice a police car whose siren is on
    void      car_tyre_audio(float dt);      // the driven car's tyres squealing
};

} // namespace vibe
