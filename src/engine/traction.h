#pragma once
// THE TRACTION CONTROL'S READING (2026-12-05 review; jeep.cpp "traction control" uses it, tests/test_cage_car.cpp holds it).
// A wheelspin is a driven wheel turning faster than the road: (wheel speed - road speed) / road speed (3 m/s at least).
#include <algorithm>
#include <cmath>

namespace vibe::traction {

// A wheel's spin read as wheelspin: how much faster than the road it turns (0: rolling; under 0: slower).
inline float spin_slip(float wheel_spin, float wheel_radius, float v_fwd) {
    return (std::abs(wheel_spin) * wheel_radius - std::abs(v_fwd)) / std::max(std::abs(v_fwd), 3.0f);
}

// The throttle's share the control allows from `slip` (spin_slip's most of the driven wheels): free up to `free_slip`,
// then off by `gain` a unit of slip, never under `floor_share`.
inline float cut_for(float slip, float free_slip, float gain, float floor_share) {
    return std::clamp(1.0f - (slip - free_slip) * gain, floor_share, 1.0f);
}

// Hold the last throttle share while the gearbox has no drive. A tyre
// can break loose again as soon as the clutch starts transmitting torque.
inline float through_shift(float cut, float tc_now, bool shifting, float clutch) {
    return shifting && clutch<=0.f ? tc_now : cut;
}

}  // namespace vibe::traction
