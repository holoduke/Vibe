#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace vibe::footsteps {
enum Surface { Paving, Grass, Gravel, Sand, Snow, Floor, Count };
inline constexpr int variants = 4;
inline constexpr const char* names[Count] = {"hard","soft","crunch","sand","snow","floor"};

inline Surface surface(bool paved, float above, float elevation, float slope, float winter) {
    if (above > .25f) return Floor;
    if (paved) return Paving;
    if (winter > .5f) return Snow;
    if (elevation < 1.8f) return Sand;
    return slope < .80f ? Gravel : Grass;
}

struct Cadence {
    float distance = 0;
    uint32_t seed = 0x7d2194ab;
    int leg = 0;
    int last[2] = {-1,-1};
    int advance(float speed, float dt, bool active) {
        if (!active) { distance = 0; return -1; }
        distance += speed * dt;
        // A slower, longer roll at walking pace and a quicker rhythm at a run.
        const float spacing = std::clamp(.53f + .115f*speed, .61f, 1.52f);
        const float stride = std::max(spacing,speed/3.38f);
        if (distance < stride) return -1;
        distance = std::fmod(distance,stride);
        seed = 1664525u*seed + 1013904223u;
        int v = int(seed >> 30);
        while (v == last[0] || v == last[1]) v = (v+1)%variants;
        last[leg] = v;
        leg ^= 1;
        return v;
    }
};
}
