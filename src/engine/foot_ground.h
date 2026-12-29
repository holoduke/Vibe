#pragma once
// THE GROUND BEFORE THE FEET FROM A PICTURE (2026-12-28; terrain_bake.cpp, shaders/terrain_rm_bake.glsl,
// tests/test_bake_levels.cpp). No engine types.
//
// The baked ground's finest level has texels of 7.5 mm: two to four pixels of the screen right before the eye. So
// ground nearer than 3 m was worked out per pixel, every frame anew - looking down a third to a half of the whole frame
// (16 .. 20 ms of which 6 .. 11 were this). Two finer levels hold it now: 3.75 and 1.9 mm, windows of 7.7 and 3.8 m.
//
// They cost 12 MB each and, when the eye moves, strips: 2048 x speed / texel texels a second. So they are kept only
// while they earn that: some of the picture shows ground that near, and the eye goes no faster than on foot. At a run
// the coarser of the two only (what crosses the screen at 5 m/s is not seen to the millimetre).

#include <algorithm>
#include <cmath>

namespace vibe::foot_ground {

constexpr int   kLevels = 2;            // finer than level 0 (terrain_rm_bake.glsl kBakeFine: the same)
constexpr float kReach  = 3.2f;         // metres from the eye they serve (they hand over to level 0 at 2.7 .. 3.7)
constexpr int   kSamples = 7;           // the ground is looked at every kStep metres ahead of the eye, from right under it
constexpr float kStep   = 0.5f;

// How much of the picture's height shows ground nearer than kReach: the angle from its lowest ray up to the furthest
// such point ahead. `eye_over[i]`: the eye over the ground at i x kStep ahead; `lowest`: the lowest ray, radians under
// the horizon; `fov`: the picture's height in radians.
inline float share(const float (&eye_over)[kSamples], float lowest, float fov) {
    float top = 1e9f;
    for (int i = 0; i < kSamples; ++i) {
        const float d = float(i) * kStep, h = eye_over[i];
        if (d * d + h * h < kReach * kReach) top = std::min(top, std::atan2(h, std::max(d, 1e-3f)));
    }
    return top > 1e8f ? 0.0f : std::clamp((lowest - top) / std::max(fov, 1e-3f), 0.0f, 1.0f);
}

// Whether that is worth it (`had`: it was, so a nod of the head does not make and drop them over and over). Any of it is
// (2026-12-29, 3440 x 1400): at 7 % of the picture - standing upright, looking ahead - the ground per pixel was 2.3 ms, and
// the build that works it out costs 0.8 to 1.5 for a handful of pixels; the strips of a walk are about 0.5.
inline bool worth(bool had, float share) { return share > (had ? 0.0f : 0.005f); }

// How many of the levels the eye's speed allows (m/s; `had`: how many it allowed last).
inline int allowed(int had, float speed) {
    if (speed < (had >= 2 ? 3.8f : 3.0f)) return 2;
    if (speed < (had >= 1 ? 9.5f : 8.0f)) return 1;
    return 0;
}

}  // namespace vibe::foot_ground
