#pragma once
#include <glm/glm.hpp>

namespace vibe::npc::shop {
// Kestrel Court, west anchor. See tools/mall/mall_shops.py and mall.places.
constexpr unsigned shutter = 16;
constexpr bool open(float hour) { return hour >= 7 && hour < 22; }
inline bool inside(glm::vec3 p) {
    return p.x>1298.5f && p.x<1314.5f && p.z>1662.5f && p.z<1726.5f &&
           p.y>=70 && p.y<76;
}
// A person approaching from the shop can still get out after closing.
inline bool leaving(glm::vec3 p) {
    return inside(p) && p.x>1310 && p.z>1696 && p.z<1703;
}
} // namespace vibe::npc::shop
