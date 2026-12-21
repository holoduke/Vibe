#pragma once
#include <glm/glm.hpp>
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>

namespace vibe::forest {
using glm::vec3;
using glm::uvec4;
using glm::mix;
using glm::fract;
using glm::smoothstep;
using std::abs;
using std::max;
using uint = uint32_t;
#include "../../shaders/forest_depth.glsl"

// Accumulate the nearby trees around the eye, independently of the view
// direction. One tree contributes at most one unit, split between neighbours.
// A row across a field is insufficient: require some local shelter as well.
struct Shelter {
    static constexpr float reach = 54.f;
    float local = 0.f;
    float crowns = 0.f, leaves = 0.f;
    // A group of trees in the distance or a lone street tree cannot put
    // the camera in forest shade. Count nearby crowns above the eye, even
    // between short trees where no single crown is directly overhead.
    float shade() const {
        return smoothstep(5.f,15.f,local) * smoothstep(.5f,4.f,crowns)
             * (leaves / max(crowns,.001f));
    }
    std::array<float,16> layers{};
    void add(vec3 base, float height, float leafiness = 1.f) {
        const float d2 = base.x*base.x + base.z*base.z;
        if (d2 >= reach*reach || height <= 3.f) return;
        const float d = std::sqrt(d2);
        const float top = base.y + height;
        const float weight = smoothstep(3.f,8.f,height) * smoothstep(1.f,6.f,top)
                           * (1.f - smoothstep(3.f,10.f,base.y));
        local += weight * (1.f - smoothstep(10.f,24.f,d));
        const float overhead = weight * (1.f - smoothstep(5.f,15.f,d));
        crowns += overhead;
        leaves += overhead * leafiness;
        // A trunk next to the eye changes azimuth very quickly. It can
        // indicate shelter, but is a poor predictor of a distant view.
        const float w = weight * smoothstep(3.f,10.f,d) * (1.f - smoothstep(36.f,reach,d));
        const float a = forest_sector(base.x,base.z);
        const unsigned i = unsigned(a);
        layers[i & 15] += w*(1.f-fract(a));
        layers[(i+1) & 15] += w*fract(a);
    }
    uvec4 pack(float proj_y) const {
        // Ease the reduction away for narrow lenses / scoped views.
        const float amount = smoothstep(4.5f,10.f,local) * (1.f-smoothstep(1.55f,2.4f,abs(proj_y)));
        uvec4 bits(0);
        for (unsigned i=0; i<16; ++i) {
            const float m = amount * smoothstep(1.2f,5.f,layers[i]);
            bits[i/4] |= unsigned(255.f*m+.5f) << ((i%4)*8);
        }
        return bits;
    }
};

// Reuse the list across camera movement. Only membership is cached: direction,
// distance and height always use the current eye, even during a camera cut.
template<class Groups, class Position>
const auto& nearby(Groups& groups, vec3 eye, Position position) {
    auto& cache = groups.nearby;
    const glm::vec2 centre(eye.x,eye.z);
    const auto motion = centre-cache.centre;
    constexpr float travel = 24.f;
    constexpr float radius = Shelter::reach + travel + 1.f;
    if (cache.radius == radius && glm::dot(motion,motion) <= travel*travel) return cache.ids;
    cache.centre = centre;
    cache.radius = radius;
    cache.ids.clear();
    for (size_t g=0; g<groups.boxes.size(); ++g) {
        const auto& b = groups.boxes[g];
        if (!b.lo.w || eye.x < b.lo.x-radius || eye.x > b.hi.x+radius ||
            eye.z < b.lo.z-radius || eye.z > b.hi.z+radius) continue;
        const auto& mask = groups.trees[g];
        for (unsigned k=0; k<mask.size(); ++k)
            for (uint32_t m=mask[k]; m; m &= m-1) {
                const auto i = uint32_t((g*mask.size()+k)*32 + std::countr_zero(m));
                const auto p = position(i);
                const glm::vec2 delta(p.x-eye.x,p.z-eye.z);
                if (glm::dot(delta,delta) < radius*radius) cache.ids.push_back(i);
            }
    }
    return cache.ids;
}
} // namespace vibe::forest
