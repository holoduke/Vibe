#pragma once
// places/sites.cpp, places/landmarks.cpp, places/residential.cpp, places/world.cpp, places/works_depot.cpp: a system of the engine (engine/systems.h). New functions and variables of it go here.
#include "engine/vk_engine.h"
#include "engine/stone_stairs.h"

namespace vibe {

using SitesSys = VulkanEngine::Sys<struct SitesSysTag>;

template<> struct VulkanEngine::Sys<SitesSysTag> : SysBase {
    using SysBase::SysBase;

    void init_world();
    void phys_stream_tick();      // (world.cpp: the static world's cells near the player and what moves - physics_world.h static_stream)
    void      init_sites();
    void      update_sites();
    bool      load_site(int k);
    void      unload_site();
    void      destroy_sites();
    bool      site_here() const;      // the slot's content exists where the engine is now
    void      travel_to_site(int k);
    std::vector<int> sites_by_distance(int max_n) const;
    glm::vec4 site_uniform(glm::vec4* shape = nullptr) const;
    void      site_labels_hud();
    void init_landmarks();
    void destroy_landmarks();
    void landmark_parts(std::vector<const CastleMeshGpu*>& out);
    stone_stairs::Run stairs_;                            // (the castle stairs' line: what the land and the plants keep to - engine/stone_stairs.h)
    void castle_grounds_marks(const Heightmap& hm);      // (places/world.cpp: the castle's surroundings' lanterns, bridge and towers, from their packages)
    // Shoreside, the residential quarter, is the place package `shoreside` (package_stream.cpp); its behaviour: places/residential.cpp.
    void      resi_test_walk(InputFrame& in);      // VIBE_TEST_RESI_WALK: the player walks a house's tour (residential.cpp)
    void      works_init();
    void      works_parts(std::vector<const CastleMeshGpu*>& out) const;
    void      works_destroy();
    void      place_house(game::Level& lv, glm::vec3 hp);      // (sites.cpp) one small stone house on a site of another planet
};

} // namespace vibe
