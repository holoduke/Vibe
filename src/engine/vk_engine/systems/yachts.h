#pragma once
// What the engine asks of a level's own code here, and what it gets without one: the city's is levels/city/code/yachts_city.h
// (how it gets here: engine/level_code.h). What only that code needs goes there, not in this file.
#include "anim/seat_extras.h"
#include "engine/vk_engine.h"

namespace vibe {

using YachtsSys = VulkanEngine::Sys<struct YachtsSysTag>;

template<> struct VulkanEngine::Sys<YachtsSysTag> : SysBase {
    using SysBase::SysBase;

    virtual void yachts_tick(float) {}
    virtual void yachts_keep_out(const std::function<void(glm::vec3, glm::vec2, glm::vec2 speed)>&) const {}
    virtual void yachts_lamps(glm::vec3, float) const {}
    virtual void yachts_glows(glm::vec3, float, const std::function<void(glm::vec3, float, float, float, glm::vec3)>&) const {}
    virtual void yachts_people(npc::View*) const {}
    virtual int yachts_hands(int, glm::vec3 (&grip)[2], glm::vec3 (&fingers)[2], glm::vec3 (&palm)[2], glm::vec3&) const { return 0; }
    virtual void yachts_destroy() {}
    // THE HARBOUR'S OWN LIFE (levels/city/code/harbor_life.cpp): the sounds of its crane, forklifts, ship and trades, the welder's sparks.
    virtual void harbor_life_tick(float) {}
    virtual void harbor_people_views(std::vector<npc::View>&) const {}      // (npc_world.cpp) the forklifts' drivers and the crane's operator, after the story's
    // Where one of them sits and has his hands and feet (the seat, the wheel or the levers of that machine), as CarStreamSys::npc_car_seat; false: not one of them.
    virtual bool harbor_seat(const npc::View&, glm::mat4& /*hip*/, glm::vec3& /*hand_l*/, glm::vec3& /*hand_r*/, anim::SeatExtras&) const { return false; }
};

} // namespace vibe
