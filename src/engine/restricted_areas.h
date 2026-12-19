#pragma once
#include "engine/airfield.h"
#include "engine/police_station.h"
#include <cmath>

namespace vibe::restricted_areas {
// The public station apron, visitor entrance and ground in front of the
// inner gate stay open. Dimensions are local to police.col's anchors.
inline int stars(glm::vec3 eye) {
    const auto p=eye-police_station::kAt;
    if (std::abs(p.x)<47.f && p.z>17.f && p.z<75.f && p.y>-.5f && p.y<6.f &&
        !(p.x>-4.f && p.x<13.f && p.z<25.f)) return 2;
    if (eye.x>airfield::kRwyX0 && eye.x<airfield::kRwyX1 &&
        std::abs(eye.z-airfield::kRwyZ)<airfield::kRwyHalfW &&
        std::abs(eye.y-airfield::level(eye.x))<4.f) return 2;
    // Gannet Rock. The public quay ends at the lower checkpoint. Follow
    // the grade up to the walls, leaving the lighthouse and overflights clear.
    const glm::vec3 g = eye - glm::vec3(3500.f, 22.2f, 830.f);
    if (g.x >= 14.f && g.x <= 66.f && std::abs(g.z) <= 25.f && g.y >= 21.f && g.y < 44.f) return 3;
    if (g.x >= -25.f && g.x < 14.f && std::abs(g.z) <= 4.f) {
        const float stair = .55f * (g.x + 26.f);
        if (g.y > stair - 1.f && g.y < stair + 6.f) return 3;
    }
    return 0;
}
} // namespace vibe::restricted_areas
