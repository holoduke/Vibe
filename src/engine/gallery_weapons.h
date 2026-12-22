#pragma once
#include "engine/police_station.h"
#include "game/inventory.h"
#include <algorithm>

namespace vibe::gallery_weapons {
// The issue counter behind lane 01, in gallery package coordinates. Its
// sloping pads face the arrivals aisle. See tools/gallery/make_gallery.py.
inline constexpr glm::vec3 centre{-2.f, 1.228f, -3.48f};
inline constexpr glm::vec3 pad(int slot) {
    return centre + glm::vec3(slot == 2 ? .42f : -.62f, 0.f, 0.f);
}
inline int aimed_weapon(glm::vec3 eye, glm::vec3 look, const game::Inventory& inventory = {},
                        glm::vec3 camera_offset = {}) {
    // Reach belongs to the player, even with the camera several metres behind.
    constexpr float reach = 2.6f;
    const glm::vec3 p = eye - centre;
    if (p.z > -.32f || p.z < -reach || std::abs(p.x) > 1.9f ||
        eye.y < .8f || eye.y > 2.25f || look.z < .2f) return 0;

    // Follow the crosshair across the entire display, including the labels
    // above the guns. A level view from either shoulder still hits the rack.
    const glm::vec3 camera = eye + camera_offset;
    const float t = (centre.z - camera.z) / look.z;
    if (t <= 0.f) return 0;
    const auto hit = camera + look*t;
    if (hit.y < .75f || hit.y > 2.2f) return 0;

    // A direct hit wins. In the gap or just outside, favour the nearest
    // occupied pad edge so a missing gun cannot swallow the prompt.
    float best = .36f;
    int slot = 0;
    for (const auto& stand : police_station::stands) {
        if (!inventory.available(stand.slot, true)) continue;
        const float x = pad(stand.slot).x, half = stand.width*.5f;
        const float dx = std::max(0.f, std::abs(eye.x-x) - half);
        if (dx*dx + p.z*p.z > reach*reach) continue;
        const float miss = std::abs(hit.x-x) - half;
        if (miss < best) {
            best = miss;
            slot = stand.slot;
        }
    }
    return slot;
}
} // namespace vibe::gallery_weapons
