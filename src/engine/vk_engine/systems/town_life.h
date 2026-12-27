#pragma once
// places/beach.cpp, places/camp_fire.cpp, places/insects.cpp, places/trail_things.cpp, places/garden_world.cpp, places/spotting.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
#include "engine/vk_engine.h"

namespace vibe {

using TownLifeSys = VulkanEngine::Sys<struct TownLifeSysTag>;

template<> struct VulkanEngine::Sys<TownLifeSysTag> : SysBase {
    using SysBase::SysBase;

    void  camp_fires_tick(float dt);      // (the hikers' campfires: places/camp_fire.cpp)
    void  camp_fire_lights(std::vector<glm::vec4>& out) const;      // ... their light, as car_crashfx_lights
    void      place_beach();      // (places/beach.cpp) Shoreside's beach and its bar (tools/beach)
    bool      garden_line(const char* line, glm::vec3 base);      // a .col line: true if it was a planter / pot / plant
    void      garden_instances(std::vector<VegInstance>& out) const;      // appends them as vegetation instances
    bool      garden_instance(const garden::Spot& s, VegInstance& vi) const;      // one plant (a far package's: veg_stream.cpp wv_plants_set)
    void      garden_destroy();
    void      insects_tick(float dt);      // (places/insects.cpp)
    float     insects_flowers(glm::vec2 p) const;
    void      insects_destroy();
    // THE PLANE SPOTTERS' VIEWPOINT (places/spotting.cpp; engine/spotting.h): E at the caravan's counter buys, its prompt
    bool      spot_use();
    void      spot_hud();
    void      spot_tick();
    // THE BEACH BAR'S RIG (places/beach.cpp "THE EVENING"): moving heads, the mirror ball, lamps whose colour follows the music
    void      beach_party_tick(float dt);
    void      beach_party_parts(std::vector<const CastleMeshGpu*>& out) const;
    void trail_things_init();      // the walking trails' logs, signposts and cairns (places/trail_things.cpp)
    void  fireflies_tick(float dt);      // (warm evenings, woods and river: places/fireflies.cpp)
    void      ducks_tick(float dt);      // (places/ducks.cpp)
    void      ducks_noise(glm::vec3 at, float reach);      // (a shot, a blast: they fly up)
    void      ducks_destroy();
};

} // namespace vibe
