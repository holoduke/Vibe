#pragma once
#include "game/level.h"
#include <glm/geometric.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace vibe::forest_bark {

// Material 8 has two halves. Values above 8 carry the root's ground
// weight. Use the other half of the float's bin in the GPU copy for
// azimuth (7 bits) and distance along a limb (13 bits, centimetres).
// Neither the vertex format nor the priority/radius in u changes.
inline float tag(unsigned sector, unsigned sides, float metres) {
    const unsigned turn = (sector*128u + sides/2u)/sides;
    const unsigned cm = unsigned(std::clamp(metres*100.f + .5f, 0.f, 8191.f));
    return 7.5f + float((cm<<7) | turn)*(1.f/2097152.f);
}
inline bool tube(float v) { return v >= 7.5f && v <= 8.f; }

// The procedural tubes (eztree.cpp) connect successive rings with pairs
// of triangles. Read the original order before the cache remap. A tube's
// last sector shares vertices with its first, so veg.vert interpolates a
// unit circle rather than the wrapped angle. Leave other meshes untouched.
template<class Write>
size_t map_tubes(const game::LevelMesh& mesh, Write write) {
    const auto& idx = mesh.idx;
    const auto& verts = mesh.verts;
    const size_t end = std::min<size_t>(mesh.card_index_start, idx.size());
    size_t written = 0;
    uint32_t previous = ~0u;
    float length = 0.f;
    auto centre = [&](size_t i, uint32_t n) {
        glm::vec3 c(0.f);
        for (uint32_t j=0; j<n; ++j) c += verts[i+j].p;
        return c/float(n);
    };
    for (size_t t = mesh.rt_index_start; t+5 < end;) {
        const uint32_t first = idx[t], n = idx[t+1]-first;
        bool valid = n>=3 && n<=64 && size_t(first)+2*n<=verts.size() && t+6*n<=end;
        for (uint32_t j=0; valid && j<n; ++j) {
            const uint32_t a = first+j, b = first+(j+1)%n;
            const size_t p = t+6*j;
            valid = verts[a].v==8.f && verts[a+n].v==8.f &&
                    idx[p]==a && idx[p+1]==a+n && idx[p+2]==b &&
                    idx[p+3]==b && idx[p+4]==a+n && idx[p+5]==b+n;
        }
        if (!valid) { t += 3; continue; }
        // (a ring at a limb's foot is laid on its parent's round side - eztree.cpp Weld -: every point has its own place along the limb)
        const glm::vec3 from = centre(first,n), step = centre(first+n,n)-from;
        const float stretch = glm::length(step);
        const glm::vec3 along = stretch>1e-6f ? step/stretch : glm::vec3(0.f);
        auto ring = [&](uint32_t start) {
            const glm::vec3 c = start==first ? from : from+step;
            for (uint32_t j=0; j<n; ++j) write(start+j, tag(j,n,length+glm::dot(verts[start+j].p-c,along)));
            written += n;
        };
        if (previous != first) {
            length = 0.f;
            ring(first);
        }
        previous = first+n;
        length += stretch;
        ring(previous);
        t += 6*n;
    }
    return written;
}

} // namespace vibe::forest_bark
