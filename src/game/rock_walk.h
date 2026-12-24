#pragma once
// THE WALKER ON STONE (one tick, after the boxes and the terrain have had their say): rock formations and round obstacles
// (boulders, trunks) are surfaces, not boxes. Taken out of vk_engine/core/game_loop.cpp so the tests can march a walker over
// stones of every size and slope (tests/test_rock_walk.cpp); the reasons for the step stand there.
#include "game/player.h"
#include "game/tri_collision.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace vibe::game::rock_walk {

inline constexpr float kRadius = 0.3f, kWalkN = 0.55f, kStepUp = 0.48f, kStepDown = 0.45f;

// UPHILL a stone's top is measured from the ground he steps up FROM: on a slope of 30 degrees a stone 30 cm high stood 55 cm over
// the feet and stopped him dead (2026-12-24, the owner: "stones are blocking my character where I expect to walk over it. rounded,
// maybe 30 cm high"). The ground's own rise over a stride ahead goes on top of the step. `height`: the terrain at (x, z)
template <class Height>
float uphill(const Player& p, glm::vec3 from, Height&& height) {
    glm::vec2 d(p.velocity.x, p.velocity.z); if (glm::length(d) < 0.3f) d = glm::vec2(p.position.x - from.x, p.position.z - from.z);
    const float l = glm::length(d); if (l < 1e-4f) return 0.0f;
    d *= 0.55f / l; return std::clamp(height(p.position.x + d.x, p.position.z + d.y) - height(p.position.x, p.position.z), 0.0f, 0.45f);
}

struct Result { tricol::Contact contact; bool ground = false; };

inline Result step(Player& p, const std::vector<const tricol::Mesh*>& rocks, const std::vector<tricol::Round>& rounds,
                   bool was_on_ground, bool swimming, float step_up = kStepUp) {
    const float half = Player::kHalfExtents.y;
    const bool grounded_before = p.on_ground;
    glm::vec3 a(p.position.x, p.position.y - half + step_up + kRadius, p.position.z);
    glm::vec3 b = p.position + glm::vec3(0.0f, half - kRadius, 0.0f);
    Result out; tricol::Contact& c = out.contact;
    if (!rocks.empty()) c = tricol::resolve_capsule(rocks, a, b, kRadius, p.velocity, kWalkN);
    if (!rounds.empty()) tricol::resolve_capsule_rounds(rounds, a, b, kRadius, p.velocity, kWalkN, c);
    if (c.touched) p.position = b - glm::vec3(0.0f, half - kRadius, 0.0f);
    out.ground = c.ground;
    if (p.velocity.y <= 0.5f) {
        const float feet = p.position.y - half;
        float reach = (was_on_ground && !swimming) ? kStepDown : 0.06f;
        if (c.ground) reach = std::max(reach, step_up + 0.05f);       // (lifted by a slope: back down onto it)
        float best = 0.f;
        const bool found = tricol::step_floor(rocks, rounds, p.position.x, p.position.z, feet + step_up + .05f, feet - reach, kWalkN, best);
        // (not pulled down off ground the boxes or the terrain already carry)
        if (found && (!grounded_before || best >= feet)) {
            p.position.y = best + half;
            if (p.velocity.y < 0.0f) p.velocity.y = 0.0f;
            out.ground = true;
        }
    }
    if (out.ground) { p.on_ground = true; p.air_jumps_left = Player::kAirJumps; }
    return out;
}

}  // namespace vibe::game::rock_walk
