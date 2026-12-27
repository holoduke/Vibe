#pragma once
#include <algorithm>
#include <cstdint>

namespace vibe::render {
// Detail levels 0..3, 0 being the full crown. Apply hysteresis at all
// transitions and never increase the triangle count of a raster-selected LOD.
constexpr uint32_t canopy_level(uint32_t level, int last, float edge, float pixels, bool medium = false) {
    if (edge > (last==3 ? 210.f : 240.f) && pixels<26.f) return 3;
    if (edge > (last>=2 ? 85.f : 100.f) && pixels<52.f) return std::max(level,2u);
    if (medium && edge > (last >= 1 ? 80.f : 95.f) && pixels < (last >= 1 ? 72.f : 64.f))
        return std::max(level, 1u);
    return level;
}

// Cloud Lab detail is relative to the output, capped by the pre-upscale sky pass.
// Applying the detail factor to already downscaled pixels loses detail twice.
constexpr uint32_t cloud_side(uint32_t render, uint32_t output, double detail) {
    const auto requested = uint32_t(double(output) * std::clamp(detail, .25, 1.) + .5);
    return std::max(16u, std::min(render, requested));
}

struct CloudUpdate {
    bool history, light, partial_shadow;
};
constexpr CloudUpdate cloud_update(bool temporal, bool continuous, float motion, float clearance,
                                   float cover, uint64_t frame) {
    // (the history is moved by each cloud's own distance: at speed and among the clouds too. Beyond a jump's worth of way
    //  - 25 m in a frame, more the higher the eye is over them - nothing of last frame is where it was.)
    const bool reuse=temporal && continuous && motion<25.f+.01f*(clearance<0.f ? -clearance : 0.f) && cover>.1f;
    const bool steady=reuse && motion<.5f && clearance>300.f;
    return {reuse, !steady || (frame&1u)==0, steady};
}
}
