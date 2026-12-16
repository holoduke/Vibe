#pragma once
#include <algorithm>
#include <cmath>

namespace harbor_crane {
enum class Part { Fixed, Trolley, Hoist, Freight, LiftA, LiftB, PalletA, PalletB, Feeder };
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
struct Shuttle { float east, up, south; };
inline Shuttle shuttle(Part rig, float seconds) {
    if (rig==Part::Feeder) {
        const float t=std::abs(std::fmod(seconds,300.f)-150.f);
        const float f=std::clamp((t-35.f)/115.f,0.f,1.f);
        return {420.f*f*f*(3.f-2.f*f), .105f*std::sin(seconds*1.57079633f),0};
    }
    const bool other=rig==Part::LiftB || rig==Part::PalletB;
    const bool forks=rig==Part::PalletA || rig==Part::PalletB;
    const float t=std::abs(std::fmod(seconds+(other?20.f:0.f),40.f)-20.f);
    const float f=std::clamp((t-2.f)/16.f,0.f,1.f);
    const float lift=std::clamp(std::min(t,20.f-t)-.5f,0.f,1.f);
    return {0, forks ? lift*.54f : 0.f, -50.f*f*f*(3.f-2.f*f)};
}
inline float cable_scale(Pose pose) { return 1.f - pose.lift / (18.f - 10.48f); }
} // namespace harbor_crane
