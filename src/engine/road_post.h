#pragma once

#include "engine/highway.h"
#include "engine/volcano.h"

#include <glm/glm.hpp>
#include <optional>

namespace vibe::road_post {

// Car collisions use world-aligned boxes. The main road network includes
// slip lanes and bus bays. Bruna Pass has its own surveyed pavement.
inline bool clear(glm::vec2 p, float half) {
    for (float dx : {0.f, -half, half})
        for (float dz : {0.f, -half, half}) {
            const auto q = p + glm::vec2(dx,dz);
            if (highway::distance(q.x,q.y) <= highway::kPaved ||
                volcano::sample(q.x,q.y,false).road <= volcano::half_width) return false;
        }
    return true;
}

// A wide board has two posts equally far from its centre. Move the
// entire sign towards its own verge, keeping its station and bearing.
inline std::optional<glm::vec2> site(glm::vec2 centre, glm::vec2 out, float half, float spread = 0.f) {
    for (int step=0; step<=12; ++step) {
        const auto p = centre + out*(step*.25f);
        if (clear(p-out*spread,half) && (spread==0.f || clear(p+out*spread,half))) return p;
    }
    return std::nullopt;
}

}  // namespace vibe::road_post
