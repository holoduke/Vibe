#pragma once
#include <algorithm>
#include <array>
#include <cstddef>

namespace vibe::electric_drive {

// Shared by both vehicle solvers. Full launch torque, then a near-constant
// power region and a smooth roll-off approaching the motor speed limit.
struct Point { float speed, torque; };
inline constexpr std::array<Point,7> curve{{
    {0.f,1.f}, {.33f,1.f}, {.45f,.73f}, {.60f,.55f}, {.8f,.41f}, {.94f,.35f}, {1.f,0.f}
}};
inline float torque(float fraction) {
    for (std::size_t i=1;i<curve.size();++i) {
        const auto a=curve[i-1], b=curve[i];
        if (fraction<=b.speed)
            return a.torque+(b.torque-a.torque)*(fraction-a.speed)/(b.speed-a.speed);
    }
    return 0.f;
}

// Lift-off torque fades below walking pace. Never apply regenerative
// braking at rest or while the driver requests propulsion.
inline float regen(float pedal,float rpm) {
    return .17f * std::clamp(1.f-5.f*pedal,0.f,1.f) * std::clamp(rpm/850.f,0.f,1.f);
}
} // namespace vibe::electric_drive
