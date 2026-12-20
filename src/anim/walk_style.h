#pragma once

#include <cstdint>

namespace vibe::anim {

// Each gait rides the matched stride, including mirrored captures and turns.
// Angles in radians, distances in metres. Arm changes are relative to the
// existing loose swing. A negative swing draws the hands closer to the hips.
enum class WalkStyle : uint8_t { Natural, Stroll, Purposeful, Compact, Loose };

struct WalkProfile {
    float cadence, lift, sway, sink;
    float pitch, twist, roll;
    float swing, elbow, flex, lag;
};

inline constexpr WalkProfile walk_profile(WalkStyle style) {
    switch (style) {
        // Longer steps with low, trailing hands.
        case WalkStyle::Stroll:
            return {.94f,.006f,.009f,.004f, .012f,.026f,.009f, -.070f,-.044f,-.032f,.037f};
        // Drive the opposite shoulder and bend the leading elbow.
        case WalkStyle::Purposeful:
            return {1.04f,.019f,.004f,.007f, -.062f,.077f,.006f, .076f,.195f,.108f,.004f};
        // Short steps, softly bent knees and hands close to the sides.
        case WalkStyle::Compact:
            return {1.10f,.012f,.003f,.019f, -.016f,-.023f,.004f, -.133f,.105f,-.040f,.012f};
        // Settle onto one hip, with a delayed sweep of the forearm.
        case WalkStyle::Loose:
            return {.97f,.014f,.021f,.011f, -.009f,.055f,.038f, .035f,.022f,.032f,.058f};
        default: return {1.f};
    }
}

}  // namespace vibe::anim
