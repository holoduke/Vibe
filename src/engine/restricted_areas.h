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
    return 0;
}
} // namespace vibe::restricted_areas
