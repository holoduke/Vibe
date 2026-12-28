#pragma once
// places/through_traffic.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
// THROUGH TRAFFIC (docs/systems/hosting-a-sector.md "Its traffic"; the driving: npc/through.h): which road between places the player is
// near, made of the pieces that are loaded, handed to the people's world there is now.
#include "engine/vk_engine.h"

#include <cstdint>

namespace vibe {

namespace npc { class World; }

using ThroughTrafficSys = VulkanEngine::Sys<struct ThroughTrafficSysTag>;

template<> struct VulkanEngine::Sys<ThroughTrafficSysTag> : SysBase {
    using SysBase::SysBase;

    static constexpr int kCars = 6;                      // World::set_through_cars, of every world a player can be in
    void tick(float dt);                                 // once a frame, before npc_tick

private:
    float     look_in_ = 0.0f, log_in_ = 0.0f;
    uint64_t  gen_ = ~0ull;                              // the packages' lists it was made of ...
    uint32_t  serial_ = ~0u;                             // ... in this chart ...
    glm::vec3 at_{1e9f};                                 // ... round here ...
    const npc::World* for_ = nullptr;                    // ... and for whom
    bool      on_ = false;
};

} // namespace vibe
