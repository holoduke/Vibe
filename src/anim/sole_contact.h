#pragma once
#include <algorithm>
#include <cmath>

namespace vibe::anim {

// A stair riser is not a continuous incline under the sole. Only pay
// for a midpoint on pronounced height changes, and fade across rough edges.
template<class Midpoint>
float sole_tilt(float start, float end, float span, float limit, Midpoint midpoint) {
    const float rise = end - start;
    float weight = 1.f;
    if (std::abs(rise) > .04f) {
        const float error = std::abs(midpoint() - (start + end) * .5f);
        const float edge = std::clamp((error - .02f) / .025f, 0.f, 1.f);
        weight -= edge * edge * (3.f - 2.f * edge);
    }
    return weight * std::clamp(std::atan2(rise, span), -limit, limit);
}

} // namespace vibe::anim
