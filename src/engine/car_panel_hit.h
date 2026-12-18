#pragma once
#include "engine/bullet_mark.h"
#include <vector>

namespace vibe::bullet_mark {

// Immutable across the damage worker's panel subdivision. One copy per model.
// Conservative bounds let a short shot skip groups of unrelated triangles.
struct Panel {
    struct Block { glm::vec3 lo{1e9f}, hi{-1e9f}; };
    static constexpr size_t stride = 3*32;
    size_t offset{};
    std::vector<glm::vec3> positions;
    std::vector<uint32_t> indices;
    std::vector<Block> blocks;

    void build() {
        blocks.assign((indices.size()+stride-1)/stride, Block{});
        for (size_t i=0; i<indices.size(); ++i) {
            Block& b = blocks[i/stride];
            b.lo = glm::min(b.lo, positions[indices[i]]);
            b.hi = glm::max(b.hi, positions[indices[i]]);
        }
    }

    bool trace(glm::vec3 from, glm::vec3 delta, float& closest, glm::vec3& normal) const {
        const glm::vec3 to = from + delta*std::min(closest,1.f);
        const glm::vec3 lo = glm::min(from,to), hi = glm::max(from,to);
        const float initial = closest;
        for (size_t k=0; k<blocks.size(); ++k) {
            const Block& b = blocks[k];
            if (glm::any(glm::greaterThan(lo,b.hi)) || glm::any(glm::lessThan(hi,b.lo))) continue;
            const size_t end = std::min((k+1)*stride,indices.size());
            for (size_t i=k*stride; i+2<end; i+=3)
                triangle(from,delta,positions[indices[i]],positions[indices[i+1]],positions[indices[i+2]],closest,normal);
        }
        return closest < initial;
    }
};

// A wheel's axle runs along local X. Test the sidewall and the curved tread,
// leaving the corners of its bounding box clear for the painted wheel arch.
inline bool tyre(glm::vec3 p, glm::vec3 d, float half_width, float radius, float& closest, glm::vec3& n) {
    if (radius <= 0.f || half_width <= 0.f) return false;
    const float limit = std::min(1.f,closest);
    const float side = d.x < 0.f ? 1.f : -1.f;
    if (std::abs(d.x) > 1e-7f) {
        const float t = (side*half_width-p.x)/d.x;
        const glm::vec3 q = p + d*t;
        if (t > 0.f && t <= limit && t < closest && q.y*q.y+q.z*q.z <= radius*radius) {
            closest = t;
            n = {side,0,0};
            return true;
        }
    }
    const float a = d.y*d.y+d.z*d.z, b = p.y*d.y+p.z*d.z;
    const float h = b*b-a*(p.y*p.y+p.z*p.z-radius*radius);
    if (a < 1e-9f || h < 0.f || b >= 0.f) return false;
    const float t = (-b-std::sqrt(h))/a;
    if (t <= 0.f || t > limit || t >= closest || std::abs(p.x+t*d.x) > half_width) return false;
    closest = t;
    n = {0,(p.y+t*d.y)/radius,(p.z+t*d.z)/radius};
    return true;
}
} // namespace vibe::bullet_mark
