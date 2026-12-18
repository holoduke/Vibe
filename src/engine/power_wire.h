#pragma once
#include <algorithm>
#include <cmath>

namespace vibe::power::wire {
inline constexpr float phase = .012f, earth = .007f, spacer = .011f;
inline constexpr float spacing = .40f;
inline constexpr float keep = 700.f, reach = 1800.f;

// Full display height, regardless of the scene's internal resolution.
inline float focal_pixels(float projection_y, float height) {
    return std::max(.5f, .5f * std::abs(projection_y) * height);
}

// Distance per display pixel. Close the gap and fade the second strand
// together once a bundle starts to look like one line.
inline float split(float footprint) {
    const float t = std::clamp((footprint - .46f * spacing) / (.54f * spacing), 0.f, 1.f);
    return 1.f - t*t*(3.f - 2.f*t);
}

inline float radius(float separation) {
    return phase * (1.f + .65f*(1.f - separation));
}

// Stable catenary samples. Changing the chord count as the camera moved
// used to shift the centre of a wire by a fraction of a pixel.
inline int segments(float length) {
    return std::clamp(int(std::ceil(length / 8.f)), 8, 48);
}
} // namespace vibe::power::wire
