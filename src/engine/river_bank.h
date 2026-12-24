// river_bank.h - THE STONY BANKS OF THE SMALL STREAMS (2026-12-14; docs/ARCHITECTURE.md "Stony stream banks").
// The owner: "the sides of the small rivers must have more grassless stone like you see in reality". A real stream has a
// band of bare washed stone and gravel along both sides - a cobble bar on the inside of a bend, rounded stones at the
// waterline, gravel up to the flood line - and the grass starts above it; a steep cut bank on the outside of a bend has
// only a thin seam. Here the rule for that band, 0..1 at a place, from the nearest segment of the stream's course:
//   e      metres out from the water's edge (the channel's half width + its bank up from the bed: hw + depth / 0.55; < 0 in the water)
//   hab    the ground's height over the water's surface there
//   size   the channel's half width (m): a wider stream has a wider band and a higher flood line
//   inner  -1 the outside of a bend .. +1 the inside (the course's turn toward this side x 12 m)
//   speed  the current (m/s, water_course.cpp flow_speed's rule): slow water (pools, the level reaches) leaves mud, not gravel
//   ny     the ground's normal's y: a steep face (a cut bank) keeps only a seam
//   n      a ragged-edge noise 0..1 (scarpet::noise at two scales)
// Read on the GPU by tuft_place.comp (shaders/river_bank.glsl is the GLSL twin - KEEP IN STEP): the grass, the turf, the
// meadow and the wild flora give way inside it, the stone carpet lays rounded river stones there. The segments near the eye
// come from plant_gpu.cpp (THE BANK ROWS). The ground's material along it is the bank strip of terrain_rm_main_light.glsl.
// No engine types: tests/test_river_bank.cpp.
#pragma once
#include <algorithm>
#include <cmath>

namespace vibe::rbank {

constexpr int   kSegs = 48;             // segments near the eye sent to the GPU (plant_gpu.cpp; river_bank.glsl kRbSegs)
constexpr float kReach = 140.0f;        // m round the eye they are taken from
constexpr float kBendR = 12.0f;         // a turn of 1 / kBendR (rad/m) is a full inner / outer bank
constexpr float kBankRise = 0.55f;      // the carve's bank: m up a metre out from the bed (water_course.cpp carve)

inline float sstep(float e0, float e1, float x) { float t = std::fmin(std::fmax((x - e0) / (e1 - e0), 0.0f), 1.0f); return t * t * (3.0f - 2.0f * t); }

// The band's width out from the water's edge (m), before the ragged edge.
inline float width(float size, float inner, float ny) {
    const float s = std::clamp(size, 0.3f, 3.0f);
    float w = 1.4f + 0.9f * s;                                                   // (half width 1 m: 2.3 m of stones; round 2: 1.7x round 1)
    w *= 1.0f + 0.8f * std::fmax(inner, 0.0f);                                   // (the inside of a bend: the gravel bar)
    w *= 1.0f - 0.6f * std::fmax(-inner, 0.0f);                                  // (the outside: the cut bank)
    w *= 0.4f + 0.6f * sstep(0.55f, 0.90f, ny);                                  // (a steep face: a seam only)
    return std::clamp(w, 0.25f, 5.0f);
}
// The flood line: how high over the water the bare stones reach (m).
inline float flood(float size, float inner) {
    const float s = std::clamp(size, 0.3f, 3.0f);
    return (0.70f + 0.45f * s) * (1.0f + 0.4f * std::fmax(inner, 0.0f));
}
// How stony (bare of grass) the ground is at a place by the stream, 0..1.
inline float stony(float e, float hab, float size, float inner, float speed, float ny, float n) {
    if (e > 7.0f || hab > 3.5f) return 0.0f;
    const float W = width(size, inner, ny) * (0.65f + 0.7f * n);
    const float F = flood(size, inner) * (0.75f + 0.5f * n);
    float s = (1.0f - sstep(W - 0.3f, W + 0.3f, e)) * (1.0f - sstep(F - 0.15f, F + 0.15f, hab));
    s *= sstep(-1.0f, -0.4f, e);                                                 // (a few stones out in the water, not across the bed)
    // soft, muddy stretches: slow water on the outside or the level (pools) - reeds and turf come down to it there
    const float slow = 1.0f - sstep(0.78f, 0.95f, speed);
    s *= 1.0f - 0.75f * slow * (1.0f - 0.6f * std::fmax(inner, 0.0f));
    return std::clamp(s, 0.0f, 1.0f);
}
// The same for a RIVER (water_course.h Run::big): by the height over the water alone - the carve's gravel bar runs out flat
// and wide on the inside of a bend, the cut bank stands up on the outside (inner: the turn x 120 m).
inline float river_stony(float hab, float inner, float ny, float n) {
    const float F = (0.30f + 0.55f * n + 0.35f * std::fmax(inner, 0.0f)) * (1.0f - 0.6f * std::fmax(-inner, 0.0f));
    return (1.0f - sstep(F - 0.15f, F + 0.15f, hab)) * sstep(-0.7f, -0.15f, hab) * sstep(0.45f, 0.75f, ny);
}
// The stream's current by its surface's fall a metre (water_course.cpp flow_speed, without the slower margins).
inline float speed_of(float slope) { const float sn = slope / std::sqrt(1.0f + slope * slope); return std::fmin(0.75f + 3.0f * sn, 4.5f); }

}  // namespace vibe::rbank
