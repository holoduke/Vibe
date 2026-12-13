#pragma once
// RAIN ON THE GPU: what one frame draws (2026-12-13; fx.cpp, shaders/rain.vert, docs/ARCHITECTURE.md
// "Rain at night"). Pure numbers from the weather - unit tested (tests/test_rain_params.cpp).
//
//   n_near    streaks in the 20 x 14 x 20 m box round the eye (as many as the CPU rain had: 5200 at 1)
//   n_far     streaks in the 72 x 40 x 72 m box, seen from 7 to 34 m (the rain in a lamp's cone down
//             the street; far thinner per cubic metre - each is drawn at least a pixel wide)
//   n_splash  drops landing within 14 m (each lives 0.32 s of a 0.55 s cycle)
//   fall      the fall velocity: 9.2 m/s down, leaned by the wind, at most 3.3 m/s sideways (20 deg)
//   exposure  the streak's length in seconds of fall (1/12 s, the old CPU streak's 0.8 m)
// Nothing when it is dry, when it snows (the CPU streaks draw the snow) or with the eye under water.

#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>

namespace vibe {

struct RainGpu {
    bool      on = false;
    float     rain = 0.0f;
    int       n_near = 0, n_far = 0, n_splash = 0;
    glm::vec3 fall{0.0f, -9.2f, 0.0f};
    float     exposure = 1.0f / 11.5f;
    float     bright = 1.0f;
};

inline RainGpu rain_gpu_from(float rain, float snowfall, glm::vec3 wind, bool under_water) {
    RainGpu r;
    if (rain <= 0.01f || snowfall > rain || under_water) return r;
    r.on = true;
    r.rain = std::min(rain, 1.0f);
    r.n_near   = int(5200.0f * r.rain);
    r.n_far    = int(14000.0f * r.rain);
    r.n_splash = int(2600.0f * r.rain);
    glm::vec3 drift(wind.x * 0.22f, 0.0f, wind.z * 0.22f);
    const float dl = glm::length(drift);
    if (dl > 3.3f) drift *= 3.3f / dl;
    r.fall = drift + glm::vec3(0.0f, -9.2f, 0.0f);
    return r;
}

} // namespace vibe
