#pragma once
// A LAMP'S STRENGTH FOLLOWS FROM HOW HIGH IT HANGS (2026-12-30). A place's sidecar only says where its night lamps are (`light x y z`).
// All of them shone like a street lamp at 7 m: a post of 4.35 m on a square gave the paving under it three times the light, a porch
// lamp at 2.2 m eleven times - plain white patches, no stone to be seen in them. Who hangs a lamp lower takes a weaker one.
// Worked out once, by the worker that reads the sidecar. Pure; test [lampstrength].
#include "engine/place_poles.h"
#include "game/collision.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace vibe::lamp_strength {

constexpr float kStreet = 16.0f;       // a street lamp's (scene.lamp_lights .w)
constexpr float kStreetHigh = 7.25f;   // m: and how high it hangs
constexpr float kPower = 1.5f;         // (2 would give every lamp the same light right under it; a low one may be a little brighter there)
constexpr float kLeastHigh = 1.0f, kMostHigh = 25.0f;

// The strength of a lamp `h` metres over what it lights; a higher one than a street lamp is as strong as that.
inline float of_height(float h) { return kStreet * std::pow(std::clamp(h, kLeastHigh, kStreetHigh) / kStreetHigh, kPower); }

// How high a lamp hangs: over the highest box under it, else over the place's own zero; a street lamp's height if neither can be.
inline float height_of(const glm::vec3& lamp, const std::vector<collision::AABB>& boxes, float zero) {
    constexpr float kBeside = 0.3f, kUnder = 0.8f;      // (m: a wall lamp hangs beside its step; its own bracket or table is not its floor)
    float top = -1e9f;
    for (const collision::AABB& b : boxes)
        if (lamp.x > b.min.x - kBeside && lamp.x < b.max.x + kBeside && lamp.z > b.min.z - kBeside && lamp.z < b.max.z + kBeside && b.max.y < lamp.y - kUnder)
            top = std::max(top, b.max.y);
    if (lamp.y - top <= kMostHigh) return lamp.y - top;
    const float h = lamp.y - zero;
    return h >= kLeastHigh && h <= kMostHigh ? h : kStreetHigh;
}

// Every lamp's strength; one on a post (place_poles.h) by its post's foot. `poles`' feet are in the lamps' frame less `base`.
inline std::vector<float> all(const std::vector<glm::vec3>& lamps, const std::vector<collision::AABB>& boxes, const std::vector<place_poles::Pole>& poles, const glm::vec3& base) {
    std::vector<float> s(lamps.size());
    for (size_t i = 0; i < lamps.size(); ++i) s[i] = of_height(height_of(lamps[i], boxes, base.y));
    for (const place_poles::Pole& p : poles) for (const int l : p.lights) if (l >= 0 && size_t(l) < lamps.size()) s[size_t(l)] = of_height(lamps[size_t(l)].y - (base.y + p.foot.y));
    return s;
}

}  // namespace vibe::lamp_strength
