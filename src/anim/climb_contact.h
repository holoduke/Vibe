#pragma once
#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>

namespace vibe::anim {
// Work in model space. Probe either side of the palm so that a narrow
// spike or the lip of a step isn't the only thing bearing the hand.
template<class Height>
bool climb_grip(glm::vec3& target, glm::vec3 shoulder, float reach, Height height) {
    const float sign = target.x < 0.f ? -1.f : 1.f;
    float best = 1e6f;
    glm::vec3 pick{};
    for (glm::vec2 shift : {glm::vec2(0),glm::vec2(0,.14f),glm::vec2(-.105f,.06f),
                            glm::vec2(.11f,.06f),glm::vec2(0,.28f)}) {
        glm::vec3 p = target + glm::vec3(sign*shift.x,0,shift.y);
        p.y = height(p)+.065f;
        if (!(p.y>=.28f && p.y<=1.55f)) continue;
        const float gap = glm::length(p-shoulder)-reach;
        if (gap > .18f) continue;
        const glm::vec3 across(.043f,0,0);
        const float left = height(p-across), right = height(p+across);
        const float roll = std::abs(right-left);
        const float uneven = std::abs(.5f*(left+right)+.065f-p.y);
        if (roll>.115f || uneven>.048f) continue;
        const float cost = glm::length(shift) + roll*.4f + uneven + 3.f*std::max(0.f,gap+.02f);
        if (cost < best) { best=cost; pick=p; }
        if (cost<.035f) break;
    }
    if (best>=1e6f) return false;
    target=pick;
    return true;
}
} // namespace vibe::anim
