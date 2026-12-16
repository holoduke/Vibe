#pragma once
#include <algorithm>
#include <cmath>

namespace harbor_crane {
enum class Part { Fixed, Trolley, Hoist, Freight };
struct Pose { float travel, lift; };

// Local metres relative to the ship stack in tools/harbor/make_harbor.py.
// One minute per round trip, so the hourly scene clock wraps seamlessly.
inline Pose pose(float seconds) {
    const float t = 30.f - std::abs(std::fmod(seconds, 60.f) - 30.f);
    auto ease = [t](float begin, float end) {
        const float u = std::clamp((t - begin) / (end - begin), 0.f, 1.f);
        return u * u * (3.f - 2.f * u);
    };
    return {-19.95f * ease(8, 22), 3.2f * ease(2, 8) - 2.81f * ease(22, 28)};
}
inline float cable_scale(Pose pose) { return 1.f - pose.lift / (18.f - 10.48f); }
} // namespace harbor_crane
