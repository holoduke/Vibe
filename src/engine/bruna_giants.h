#pragma once
// The giant boulders of the volcano: giant_boulders.h on the mountain's own survey. Made once, on first use.
#include "engine/giant_boulders.h"
#include "engine/bruna_flows.h"
#include "engine/bruna_vent.h"
#include "engine/volcano.h"

namespace vibe::volcano {
inline const std::vector<giants::Boulder>& giant_boulders() {
    static const std::vector<giants::Boulder> list = [] {
        const auto ground = [](float px, float pz) { return sample(px, pz, false).height; };
        const auto start = [](giants::Rng& r, glm::vec2& p) {
            const float a = r.in(0.f, 6.2832f), d = r.in(520.f, 1350.f);
            p = glm::vec2(x + d * std::cos(a), z + d * std::sin(a));
            const Sample s = sample(p.x, p.y, false);
            return s.weight > .99f && s.height > 330.f;
        };
        const auto free = [](glm::vec2 p, float r) {
            const Sample s = sample(p.x, p.y, false);
            return s.weight > .5f && s.height > 60.f && s.road > 13.f + r && !touches_lava(p.x, p.y, 4.f + r);
        };
        return giants::place({ 9, 34, 95, 0xB0DAu }, ground, start, free);
    }();
    return list;
}
// A plant of radius r at (px, pz) would stand in one of them.
inline bool in_giant(float px, float pz, float r) {
    for (const auto& b : giant_boulders()) {
        const float R = r + .62f * giants::reach(b.kind) * b.size;
        const float dx = px - b.at.x, dz = pz - b.at.y;
        if (dx * dx + dz * dz < R * R) return true;
    }
    return false;
}
} // namespace vibe::volcano
