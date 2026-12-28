#pragma once
// places/far_sectors.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
// THE PLACES SEEN FROM FAR AWAY (docs/systems/places.md "Places seen from far away"): every place the register or the rule has within
// sight, however far off - a simple model of blocks from where the real models end, a patch of colour with its lights on the planet from
// high up and from space. One small buffer, made on a worker out of the places' cards (engine/sector_card.h, engine/far_window.h).
#include "engine/vk_engine.h"

#include <memory>

namespace vibe {

using FarSectorsSys = VulkanEngine::Sys<struct FarSectorsTag>;

struct FarPlan;      // (places/far_sectors.cpp)

template<> struct VulkanEngine::Sys<FarSectorsTag> : SysBase {
    explicit Sys(VulkanEngine& engine);
    ~Sys();

    void tick();                                         // once a frame: takes what the worker has made, starts its next round
    void stop();                                         // the game ends: its worker is waited for
    void destroy();                                      // ... and what it had on the graphics card goes
    void draw(VkCommandBuffer cmd);                      // the simple models, into the lit picture (a small pass of its own, none when there is nothing)
    bool any() const;                                    // is there one to draw this frame?
    uint64_t window() const;                             // the buffer's address for shaders/compose_planet.glsl; 0: nothing in sight

private:
    std::unique_ptr<FarPlan> plan_;
};

} // namespace vibe
