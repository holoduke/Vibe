#pragma once
// SOMEBODY IS UNEASY ABOUT A PLAYER (2026-12-26): not only what a player does is noticed (a shot, a crash: npc/crowd.h),
// also what he is about to do.
//   A GUN AIMED at him:   he sees it, or is close enough to feel it: after a moment he runs - or, right in front of it
//                         and no hero, he crouches with his hands to his head.
//   A GUN CARRIED:        most people take no notice for long; who sees it near him for some seconds looks at it, and
//                         the timid then walk off.
//   FOLLOWED:             somebody who walks and has a player behind him all the time turns round after a while, asks
//                         what he wants, and walks off in a hurry when it goes on.
// Pure numbers, one person against one player: npc_crowd.cpp crowd_unease feeds it, tests/test_lives.cpp "[unease]".
#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>

namespace vibe::npc {

struct Presence {                    // a player on foot, as those near see him
    glm::vec3 pos{0.0f};             // his feet
    glm::vec2 dir{0.0f, -1.0f};      // where he looks, level
    glm::vec2 vel{0.0f};
    bool gun = false, aiming = false;
    float pitch = 0.0f;              // rad, up
};

namespace unease {

constexpr float kReach = 34.0f;             // m: further off nobody minds
constexpr float kAimSoon = 0.45f;           // s of being aimed at before he understands
constexpr float kGunNear = 9.0f, kGunLook = 3.5f, kGunLeave = 8.0f;      // a carried gun: within so many m; s to a look, s to walking off
constexpr float kTailNear = 7.5f, kTailAsk = 14.0f, kTailLeave = 23.0f;  // behind him within so many m; s to turning round, s to walking off
constexpr float kRest = 45.0f;              // s before he minds a carried gun or the same follower again

enum class Do : uint8_t { Nothing, Look, Ask, Leave, Cower, Run };

struct State { float aimed = 0.0f, gun = 0.0f, tail = 0.0f, rest = 0.0f; bool looked = false, asked = false; };

struct Person { glm::vec3 pos{0.0f}; float yaw = 0.0f, speed = 0.0f; bool walking = false; float courage = 0.5f; };

// Is the gun on him: the line of the view passes within a shoulder's breadth (a little more far off).
inline bool on_him(const Presence& p, const Person& a, float d) {
    const glm::vec2 to(a.pos.x - p.pos.x, a.pos.z - p.pos.z);
    const float along = glm::dot(to, p.dir), side = std::abs(to.x * p.dir.y - to.y * p.dir.x);
    const float up = (a.pos.y + 1.1f) - (p.pos.y + 1.6f) - std::tan(std::clamp(p.pitch, -1.4f, 1.4f)) * d;
    return along > 0.0f && side < 0.55f + 0.02f * d && std::abs(up) < 1.3f + 0.03f * d;
}

// `clear()`: is there nothing between them (asked only when it matters).
template <class Clear> Do step(State& s, const Presence& p, const Person& a, float dt, Clear&& clear) {
    const glm::vec2 to(p.pos.x - a.pos.x, p.pos.z - a.pos.z), fwd(std::sin(a.yaw), -std::cos(a.yaw));
    const float d = glm::length(to), pace = glm::length(p.vel);
    s.rest = std::max(0.0f, s.rest - dt);
    if (d > kReach || std::abs(p.pos.y - a.pos.y) > 6.0f) { s.aimed = 0.0f; s.gun = std::max(0.0f, s.gun - dt); s.tail = std::max(0.0f, s.tail - dt); return Do::Nothing; }
    const float facing = d > 0.1f ? glm::dot(fwd, to) / d : 1.0f;
    const bool sees = facing > -0.1f || d < 3.0f;

    if (p.gun && p.aiming && sees && on_him(p, a, d) && (s.aimed > 0.0f || clear())) {
        if ((s.aimed += dt) >= kAimSoon && clear()) {
            s = {}; s.rest = kRest;
            return d < 7.0f && a.courage < 0.55f ? Do::Cower : Do::Run;
        }
        return Do::Nothing;
    }
    s.aimed = 0.0f;
    if (s.rest > 0.0f) { s.gun = s.tail = 0.0f; s.looked = s.asked = false; return Do::Nothing; }

    // (standing right by him, still: he wants to talk, gun or not)
    if (p.gun && sees && d < kGunNear && !(d < 2.6f && pace < 0.6f)) {
        s.gun += dt * (d < 4.0f ? 1.5f : 1.0f);
        if (s.gun >= kGunLeave && a.courage < 0.40f && clear()) { s = {}; s.rest = kRest; return Do::Leave; }
        if (s.gun >= kGunLeave) { s.gun = 0.0f; s.looked = false; s.rest = kRest; return Do::Nothing; }      // (he has seen worse)
        if (s.gun >= kGunLook && !s.looked) { s.looked = true; if (clear()) return Do::Look; }
    } else s.gun = std::max(0.0f, s.gun - 0.5f * dt);

    const bool behind = facing < -0.5f && d > 1.0f && d < kTailNear;
    const bool after = a.walking && a.speed > 0.6f && pace > 0.5f && glm::dot(p.vel, fwd) > 0.6f * pace;
    if (behind && after) {
        s.tail += dt;
        if (s.tail >= kTailAsk && !s.asked) { s.asked = true; return Do::Ask; }
        if (s.tail >= kTailLeave) { s = {}; s.rest = kRest; return Do::Leave; }
    } else s.tail = std::max(0.0f, s.tail - (s.asked ? 0.15f : 0.6f) * dt);      // (once he has asked he keeps an eye on him)
    if (s.tail <= 0.0f) s.asked = false;
    return Do::Nothing;
}

}  // namespace unease
}  // namespace vibe::npc
