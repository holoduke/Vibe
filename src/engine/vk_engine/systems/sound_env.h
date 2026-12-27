#pragma once
// sound_env.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
#include "engine/vk_engine.h"

namespace vibe {

using SoundEnvSys = VulkanEngine::Sys<struct SoundEnvSysTag>;

template<> struct VulkanEngine::Sys<SoundEnvSysTag> : SysBase {
    using SysBase::SysBase;

    void      sound_env_tick(float dt, bool cabin);
    sound_occl::Result sound_occlusion(glm::vec3 ear, glm::vec3 source) const;      // what is between (engine/sound_occlusion.h)
    // A box that stands between sounds (a prop, a wall without a collision box): heard as its
    // material. Anything with a collider is heard without this (the physics rays find it).
    uint32_t  sound_occluder_add(glm::vec3 lo, glm::vec3 hi, sound_occl::Mat mat);
    void      sound_occluder_remove(uint32_t id);
};

} // namespace vibe
