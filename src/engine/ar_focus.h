#pragma once
#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace vibe::arhud {
// Only retain the best few screen-space candidates. Visibility is checked
// later, avoiding a physics query for every pedestrian in the world.
struct Target {
    glm::vec3 point{};
    float score{}, distance{}, speed{};
    int model = -1, person = -1, place = -1;
    bool patrol = false;
    int vehicle_id = -1;
    int fleet = -1;
};
struct Scan {
    glm::vec3 eye;
    glm::mat4 vp;
    float aspect;
    Target targets[6]{};
    int count = 0;
    // Aim at the visible part of a nearby car, even when its centre is
    // below the frame or the player is looking through a row of vehicles.
    glm::vec3 car_point(const glm::mat4& body,glm::vec3 centre,glm::vec3 extent) const {
        const glm::vec3 axis(vp[0].w,vp[1].w,vp[2].w);
        const glm::vec3 world(body*glm::vec4(centre,1));
        const glm::vec3 d=world-eye;
        const glm::vec3 offset=glm::transpose(glm::mat3(body))*(axis*glm::dot(axis,d)-d);
        return world+glm::mat3(body)*glm::clamp(offset,-extent,extent);
    }
    void consider(glm::vec3 p, int model, int person, float speed, bool patrol = false, int place = -1, int vehicle_id = -1, int fleet = -1) {
        const auto d = p - eye;
        const float sq = glm::dot(d,d);
        const float reach = place >= 0 ? 105.f : person >= 0 ? 32.f : 56.f;
        if (sq < .36f || sq > reach*reach) return;
        const glm::vec4 q = vp * glm::vec4(p,1.f);
        if (q.w < .1f) return;
        const float distance = std::sqrt(sq);
        const glm::vec2 uv(q.x*aspect/q.w,q.y/q.w);
        const float width = person >= 0 ? .32f : place >= 0 ? 2.8f : 1.16f;
        const bool vehicle = person<0 && place<0;
        const float radius = std::min(vehicle ? .62f : .34f,.038f+width/distance);
        const float y = std::max(0.f,std::abs(uv.y)-(person >= 0 ? .67f/distance : 0.f));
        const float delta = uv.x*uv.x+y*y;
        if (delta > radius*radius) return;
        const float score = delta/(radius*radius) + distance*.009f + (place >= 0 ? .55f : 0.f);
        int i = count;
        while (i && targets[i-1].score>score) --i;
        if (i>=6) return;
        count=std::min(count+1,6);
        for (int j=count-1; j>i; --j) targets[j]=targets[j-1];
        targets[i]={p,score,distance,speed,model,person,place,patrol,vehicle_id,fleet};
    }
};
inline uint32_t mix(uint32_t id) {
    id ^= id>>16; id *= 0x7feb352du; id ^= id>>15; id *= 0x846ca68bu;
    return id ^ (id>>16);
}
} // namespace vibe::arhud
