#pragma once

#include "engine/physics_types.h"
#include "game/collision.h"
#include <glm/common.hpp>

namespace vibe::road_rock {
// Both trunks and boulders are round to walkers. Only a loose stone
// gets a rounded cap for vehicles and the other simulated bodies.
inline constexpr unsigned char boulder=2;
inline constexpr float buried=1.f;
inline constexpr uint64_t shapeTag=0x524f434b;

inline PhysStaticBox collider(const collision::AABB& a) {
    PhysStaticBox b{.5f*(a.min+a.max),.5f*(a.max-a.min)};
    if (a.round!=boulder) return b;
    const float ground=a.min.y+buried;
    const float exposed=std::max(0.f,a.max.y-ground);
    // Low loose stones give under a wheel. Leave a bump, then blend
    // back to the full visible height of a solid boulder.
    // Delay the steep part of the transition until the stone is
    // above wheel-centre height, especially for low front wings.
    const float solid=glm::smoothstep(.18f,.55f,exposed);
    const float h=exposed*glm::mix(.24f,1.f,solid*solid);
    const float foot=std::max(.03f,std::min(b.half_extents.x,b.half_extents.z));
    // Fit a spherical cap through the foot and crown. Limit its buried
    // width on slopes. Tall stones continue vertically below the cap.
    if (h>=.72f || h>foot) {
        b.profile=PhysStaticBox::Profile::RockFlank;
        b.half_extents={foot,.5f*(h+buried),foot};
    } else {
        const float radius=std::min(1.35f*foot,.5f*(foot*foot/std::max(.001f,h)+h));
        b.profile=PhysStaticBox::Profile::RockCap;
        b.half_extents=glm::vec3(radius);
    }
    b.center.y=ground+h-b.half_extents.y;
    return b;
}
}
