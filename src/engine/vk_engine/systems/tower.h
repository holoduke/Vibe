#pragma once
// What the engine asks of a level's own code here, and what it gets without one: the city's is levels/city/code/tower_city.h
// (how it gets here: engine/level_code.h). What only that code needs goes there, not in this file.
#include "engine/vk_engine.h"

namespace vibe {

using TowerSys = VulkanEngine::Sys<struct TowerSysTag>;

template<> struct VulkanEngine::Sys<TowerSysTag> : SysBase {
    using SysBase::SysBase;

    // THE TOWER'S INSIDE (levels/city/code/tower.cpp; engine/tower.h): the two-car lifts, the apartment as home.
    virtual void tower_tick(float) {}
    virtual void tower_lift_press(int, int) {}      // the key at a stop's doors (0 the lobby, 1 floor 33), for a scene
    virtual int tower_lift_at(bool* /*riding*/ = nullptr) const { return -1; }      // the stop of the car the player is in (-1: none)
    virtual bool tower_home() { return false; }      // the player to the apartment (anchor apartment_spawn)
    virtual bool tower_cue(std::string_view, bool) { return false; }      // a scene's cue by name: lobby_lift, lift_car, floor_lift, floor_car, apartment_door
    virtual bool tower_press(std::string_view) { return false; }      // ("press") a button anchor pressed by a scene's finger: it lights and does what E on it does
    virtual bool tower_button_anchor(std::string_view, glm::vec3&, glm::vec3&) const { return false; }      // ("press") a button anchor (tower.col `button`): its face point and normal, in the world
    virtual bool tower_use() { return false; }      // E at a lift's button the eye looks at (game_loop.cpp's chain)
    virtual bool tower_button_looked() const { return false; }      // ... one is looked at (the doors' prompt gives way)
    virtual void tower_hud() {}      // its prompt
    virtual void tower_parts(std::vector<const CastleMeshGpu*>&) const {}      // the floor indicators' digits (signals_parts)
    virtual void tower_destroy() {}      // their parts, the hum (shutdown)
};

} // namespace vibe
