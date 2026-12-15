#pragma once
#include <algorithm>
#include <cstdint>

namespace vibe::render {
// Detail levels 0..3, 0 being the full crown. Apply hysteresis at both
// transitions and never increase the triangle count of a raster-selected LOD.
constexpr uint32_t canopy_level(uint32_t level, int last, float edge, float pixels) {
    if (edge > (last==3 ? 210.f : 240.f) && pixels<26.f) return 3;
    if (edge > (last>=2 ? 85.f : 100.f) && pixels<52.f) return std::max(level,2u);
    return level;
}

struct CloudUpdate {
    bool history, light, partial_shadow;
};
constexpr CloudUpdate cloud_update(bool temporal, bool continuous, float motion, float clearance,
                                   float cover, uint64_t frame) {
    const bool reuse=temporal && continuous && motion<4.f && clearance>300.f && cover>.1f;
    const bool steady=reuse && motion<.5f;
    return {reuse, !steady || (frame&1u)==0, steady};
}
}
