#pragma once
// THE KITES on Shoreside's beach (2026-12-25): three, each on a line that ends in the hands of somebody who stands there. Pure rules
// (tests/test_gliders.cpp); drawn by vk_engine/places/kites.cpp, the models tools/outdoor/make_kites.py. A kite hangs down the wind of its
// holder at the end of its line, some fifty degrees up, sways to and fro and leans the way it slides.
#include "engine/sailing.h"

namespace vibe::kites {
using glm::vec2;
using glm::vec3;
constexpr int kCount = 3, kTail = 9, kLine = 10;
constexpr float kPiece = 0.42f;      // a piece of the tail
struct Flyer { vec2 at; float line; int kind; uint8_t look; };      // kind: 0 the delta, 1 the diamond, 2 the sled
constexpr Flyer kFlyer[kCount] = { { { 2063.0f, 2643.0f }, 41.0f, 0, 2 }, { { 2067.0f, 2712.0f }, 33.0f, 1, 5 }, { { 2064.0f, 2771.0f }, 27.0f, 2, 9 } };

struct Pose { vec3 knot; vec3 nose, port, back; vec3 dir; };      // knot: where the line ends; the kite's axes (make_kites.py x, y, z); dir: from the hand
inline vec3 along(int i, float t, vec2 blows, float wind) {
    const float k = 2.0f * sailing::kPi / 3600.0f, q = float(i) * 1.7f, lively = std::clamp(0.5f + wind * 0.09f, 0.6f, 1.5f);
    const float az = std::atan2(blows.y, blows.x) + lively * (0.16f * std::sin(t * k * 283.0f + q) + 0.07f * std::sin(t * k * 611.0f + 2.0f * q));
    const float el = (0.80f + 0.035f * std::min(wind, 7.0f) * 0.7f) + lively * (0.05f * std::sin(t * k * 397.0f + q) + 0.03f * std::sin(t * k * 907.0f + 3.0f * q));
    return { std::cos(el) * std::cos(az), std::sin(el), std::cos(el) * std::sin(az) };
}
inline Pose pose(int i, vec3 hand, float t, vec2 blows, float wind) {
    Pose p; p.dir = along(i, t, blows, wind); p.knot = hand + p.dir * kFlyer[i].line;
    const vec3 slide = (along(i, t + 0.2f, blows, wind) - along(i, t - 0.2f, blows, wind)) * (kFlyer[i].line / 0.4f);
    const vec3 side = glm::normalize(glm::cross(p.dir, vec3(0, 1, 0)));                       // level, to the right as the holder sees it
    vec3 up = glm::normalize(glm::cross(side, p.dir)), nose = up * std::cos(0.42f) - p.dir * std::sin(0.42f);      // (the nose a little toward him: it meets the wind at a small angle)
    const float lean = std::clamp(glm::dot(slide, side) * 0.16f, -0.6f, 0.6f);
    p.nose = glm::normalize(nose * std::cos(lean) + side * std::sin(lean));
    p.back = glm::normalize(p.dir - p.nose * glm::dot(p.dir, p.nose)); p.port = glm::cross(p.back, p.nose);
    return p;
}
// The line: it sags a little.
inline vec3 line(vec3 hand, vec3 knot, float u) { return glm::mix(hand, knot, u) - vec3(0, 1, 0) * (glm::distance(hand, knot) * 0.028f * 4.0f * u * (1.0f - u)); }
// Piece j of the tail streams from the one before: off the kite's end at first, then down the wind, waving.
inline vec3 tail_dir(const Pose& p, int j, float t, vec2 blows, float wind) {
    const vec3 w = glm::normalize(vec3(blows.x, -1.6f / std::max(wind, 1.0f) - 0.25f, blows.y)), s = glm::normalize(glm::cross(w, vec3(0, 1, 0)));
    const float u = std::min(1.0f, float(j) * 0.22f), a = (0.10f + 0.05f * float(j)) * std::sin(t * 5.4978f - 0.75f * float(j)), b = 0.05f * float(j) * std::sin(t * 3.9270f - 0.6f * float(j) + 1.0f);      // (the clock's hour holds a whole number of both)
    return glm::normalize(glm::mix(-p.nose, w, u) + s * a + vec3(0, 1, 0) * b);
}
inline bool out(int i, float hour, float wind, float rain, float thunder, float snowfall, float night) {
    return hour > 9.5f + 0.7f * float(i) && hour < 19.3f - 0.5f * float(i) && night < 0.3f && wind > 1.5f && wind < 12.0f && rain < 0.03f && thunder < 0.05f && snowfall < 0.03f;
}
}  // namespace vibe::kites
