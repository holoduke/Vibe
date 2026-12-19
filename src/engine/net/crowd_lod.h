#pragma once

#include <algorithm>
#include <cstdint>

namespace vibe::net {

// Rank only bodies large enough to draw. Give a recent interaction and a
// previously detailed body a head start, then break ties by network identity.
struct CrowdRank {
    float score;
    uint32_t id;
    int index;
    bool operator<(const CrowdRank& other) const {
        return score == other.score ? id < other.id : score < other.score;
    }
};

inline float crowd_priority(float distance, bool reacting, int previous_lod) {
    return distance * (reacting ? 0.35f : 1.f) * (previous_lod == 0 ? 0.86f : previous_lod == 1 ? 0.94f : 1.f);
}

struct CrowdDetail { int lod, mesh_floor, period; };
inline CrowdDetail crowd_detail(int lod, int rank, float distance, bool reacting) {
    if (lod >= 3) return {3, 0, 1};
    if (reacting && distance < 15.f) return {lod, 0, 1};
    const int floor = rank < 12 ? 0 : rank < 36 ? 1 : 2;
    lod = std::max(lod, floor);
    // Keep fine meshes at touching distance. Decimate distant poses only,
    // with an independent, continuously interpolated root every frame.
    const int mesh = distance < 5.f ? 0 : distance < 14.f ? std::min(floor, 1) : floor;
    const int period = reacting || lod < 2 || distance < 9.f ? 1 : (rank >= 64 && distance > 25.f ? 3 : 2);
    return {lod, mesh, period};
}

inline bool reuse_pose(int period, uint32_t id, uint64_t frame, int skipped, float elapsed) {
    return period > 1 && skipped < period - 1 && elapsed < 0.067f && (frame + id) % uint32_t(period) != 0;
}

} // namespace vibe::net
