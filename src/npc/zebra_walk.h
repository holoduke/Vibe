#pragma once
#include "npc/crossing.h"
#include "npc/foot_traffic.h"

namespace vibe::npc {

// Bus routes have a single waypoint on the opposite pavement. Keep aiming
// for it, with a short local detour only while a vehicle blocks the walk.
template<class Land>
float zebra_stride(Crossings& crossings, VehicleSpace* space, uint32_t id, glm::vec3 from,
                   glm::vec2 goal, float& yaw, float speed, float dt, foot_traffic::Choice& pass,
                   std::vector<const VBox*>& near, std::vector<foot_traffic::Outline>& obstacles, Land land) {
    const glm::vec2 p(from.x,from.z);
    auto wish=glm::normalize(goal-p);
    bool blocked=false;
    obstacles.clear();
    const int i=crossings.at(p,kCxDetour,from.y);
    if (space && i>=0) {
        const auto& d=crossings.def(i);
        const glm::vec2 road(d.walk.y,-d.walk.x);
        const glm::vec2 centre(d.c.x,d.c.z);
        space->around(p,12.f,near);
        for (const auto* b:near) {
            if ((b->flags & kVsPerson) || vs_stop_line(b->key) || std::abs(b->y-from.y)>kVsHeight) continue;
            auto& box=obstacles.emplace_back(*b);
            if (vs_sys(b->key)==VSys::Traffic) {
                // Match keep_apart's full vehicle outline, including small cars.
                box.half=glm::max(box.half/glm::vec2(kVsBodyW,kVsBodyL),glm::vec2(1.02f,2.35f));
            }
        }
        auto allowed=[&](glm::vec2 q) {
            return std::abs(glm::dot(q-centre,road)) < d.width*.5f+kCxDetour-.15f && land(q);
        };
        wish=foot_traffic::steer(obstacles,p,goal,wish,kCxWalk,pass,allowed);
        // Never chase a moving corner into another lane. Keep calling the
        // controller even when boxed in, so the detour stays protected.
        blocked=glm::dot(wish,wish)<.01f;
        if (pass.key) for (const auto& b:obstacles)
            if (b.key==pass.key && glm::dot(b.velocity,b.velocity)>.25f) blocked=true;
        if (blocked) wish=glm::normalize(goal-p);
    } else pass={};
    const float turn=std::remainder(std::atan2(wish.x,-wish.y)-yaw,6.28318531f);
    yaw=std::remainder(yaw+std::clamp(turn,-3.5f*dt,3.5f*dt),6.28318531f);
    const glm::vec2 facing(std::sin(yaw),-std::cos(yaw));
    const bool bypass=i>=0 && (pass.key || !crossings.on_road(from));
    const auto to=blocked ? from : from+glm::vec3(facing.x,0.f,facing.y)*std::max(speed*dt,.35f);
    if (!crossings.may_step(id,from,to,bypass) || blocked) return 0.f;
    const float step=speed*dt*(pass.key ? std::max(0.f,glm::dot(wish,facing)) : 1.f);
    return foot_traffic::stride(obstacles,p,facing,step,dt);
}

} // namespace vibe::npc
