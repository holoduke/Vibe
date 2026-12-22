#pragma once

#include <algorithm>
#include <glm/glm.hpp>

namespace vibe::npc {
struct NoWalk {
    glm::vec2 lo, hi;
    bool inside(glm::vec2 p) const { return p.x>lo.x && p.x<hi.x && p.y>lo.y && p.y<hi.y; }

    // Test the whole step against the box axes and the segment's perpendicular.
    bool crosses(glm::vec2 p, glm::vec2 q) const {
        if (std::max(p.x,q.x)<=lo.x || std::min(p.x,q.x)>=hi.x ||
            std::max(p.y,q.y)<=lo.y || std::min(p.y,q.y)>=hi.y) return false;
        const glm::vec2 normal(q.y-p.y,p.x-q.x);
        return std::abs(glm::dot(normal,(lo-p)+(hi-p))) <= glm::dot(glm::abs(normal),hi-lo);
    }
};
} // namespace vibe::npc
