#pragma once
// OVER A LOW OBSTACLE: WHEN, AND HOW (2026-12-11; the rule and the path new 2026-12-26, the owner: "many annoying situations that
// our character jumps over objects weirdly. in the fuelstation shop it happens").
// What was wrong: the sprint key alone sent him over any box 0.5 - 1.2 m high up to SIX METRES ahead - a shop's counter, a
// table, a stand of goods - and took the stick out of the player's hands from there (the in-between model needed that lead).
//
// THE RULE (over_choice: numbers in, a choice out; tests/test_vault.cpp [vault]). What he meets is
//   Step   low enough to be walked over (collision::slide_move does it): never more than that;
//   Vault  only when it is meant - he runs AT it: the stick held, straight on; sprinting, or the jump key pressed on the run;
//          under the open sky; a fixed, level, broad thing standing on the ground, of a height and depth for a hand and a leap;
//          room over it, a floor and room beyond it; and he is AT it: one leap away, never seconds before;
//   Block  anything else: he stops at it or slides along it (and the jump key is a plain jump).
//
// THE PATH (VaultPlan): on at the pace he ran; off the ground `rise` before the obstacle's middle, over its top while his box is over
// it, down as long after. The motion is the clip `vault` (a hand on the top, both legs swung past: player_body.cpp), its crossing
// at the path's (clip_time), its hand on the obstacle's real edge (hand_at). Until his feet leave the ground the stick let go or
// something in the way calls it off; in the air anything in the way does (player.cpp).

#include "game/collision.h"

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <span>

namespace vibe::game {

enum class Over { Step, Vault, Block };

// What is ahead, in numbers: metres, seconds, degrees; heights over the feet.
struct Ahead {
    float top = 0.0f;            // the obstacle's top
    float depth = 0.0f;          // along the way
    float side = 0.0f;           // how far it reaches past the body's middle, on its shorter side (across the way)
    float angle = 0.0f;          // the way he goes against its face: 0 straight on
    float cross = 0.0f;          // seconds until he is over its middle at his pace
    float speed = 0.0f;
    float stick = 0.0f;          // how far the stick is pushed along the way he goes (0 .. 1)
    bool  sprint = false, jump = false;      // (jump: pressed this very tick)
    bool  fixed = true;          // it stands still for good (no crate, car, door, person)
    bool  level = true;          // a flat top on the ground (no boulder, no trunk, no gap to see through under it)
    bool  roofed = false;        // he is indoors
    bool  room = true;           // nothing before, over and beyond it in the body's way, nobody there
    float landing = 0.0f;        // the floor beyond
    float runout = 0.0f;         // ... and the lowest of it over the next strides
};

struct OverRules {
    float step = 0.45f;                                  // walked over (collision::slide_move)
    float min_top = 0.50f, max_top = 1.15f;
    float max_depth = 1.30f, max_depth_high = 0.70f;     // (a high thing must be thin: from max_top, more depth the lower it is)
    float min_side = 0.40f;                              // broad: a wall, a planter - not a bin, a bollard, a stand of goods
    float max_angle = 30.0f;
    float min_sprint = 4.6f, min_run = 3.0f;             // the pace with the sprint key alone, and with the jump key
    float min_stick = 0.85f;
    float max_step_down = 0.60f, max_step_up = 0.40f;    // the floor beyond against the one here
    float max_drop = 1.20f;                              // ... and no edge right behind it
    float early_sprint = 0.10f, early_jump = 0.40f;      // s before the take-off he may be when it is decided
};

struct VaultPlan {
    bool  active = false;
    int   seq = 0;                    // counts vaults
    glm::vec3 from{0.0f};             // the body's centre when it began
    glm::vec2 dir{0.0f, -1.0f};       // the way, unit, horizontal (x, z)
    float near_d = 0.0f, far_d = 0.0f;   // the near and far face along the way, from `from`
    float top = 0.0f;                 // the top over the feet at `from`
    float land = 0.0f;                // the floor beyond over the feet at `from`
    float speed = 4.0f;               // m/s along the way, all through
    float rise = 0.42f;               // s from the take-off to the crossing (as long down again)
    float t = 0.0f;                   // s since it began
    float rest = 0.0f;                // (not active) s before the next may begin
    static constexpr float kHalf = 0.3f;        // the body's half width (Player::kHalfExtents.x)
    static constexpr float kClear = 0.06f;      // the feet this much over the top
    static constexpr float kClipCross = 1.20f, kClipAir = 0.42f;      // the clip: its crossing, and its take-off / touch-down that long before / after it
    static constexpr float kRest = 0.45f;

    float cross_time() const { return 0.5f * (near_d + far_d) / speed; }
    float take_off() const { return std::max(cross_time() - rise, 0.0f); }
    float duration() const { return cross_time() + rise; }
    bool  in_air() const { return t > take_off(); }
    // How long his box is over the obstacle, before and after the middle (s).
    float over_time() const { return (0.5f * (far_d - near_d) + kHalf + 0.03f) / speed; }
    // How far up the leap he is, 0 .. 1 .. 0 at time `at`.
    float share(float at) const {
        const float o = over_time(), ramp = std::max(rise - o, 0.05f), u = std::abs(at - cross_time());
        const float x = std::clamp((rise - u) / ramp, 0.0f, 1.0f);
        return x * x * (3.0f - 2.0f * x);
    }
    // The floor under the leap at time `at`, over the feet at `from`.
    float floor(float at) const { const float x = std::clamp((at - take_off()) / (2.0f * rise), 0.0f, 1.0f); return land * x * x * (3.0f - 2.0f * x); }
    float lift(float at) const { const float w = share(at), f = floor(at); return f + (top + kClear - f) * w; }
    // The clip's time: its crossing at ours, its leap as long as ours.
    float clip_time() const { return kClipCross + (t - cross_time()) * kClipAir / rise; }
};

// The body's centre at time `at` of the plan.
inline glm::vec3 vault_center(const VaultPlan& v, float at) {
    at = std::clamp(at, 0.0f, v.duration());
    const float s = v.speed * at;
    return v.from + glm::vec3(v.dir.x * s, v.lift(at), v.dir.y * s);
}

// The supporting hand's place on the top (world): on its near edge or a little in, `aside` to the right of the way.
inline glm::vec3 vault_hand(const VaultPlan& v, float half_h, float aside) {
    const float s = v.near_d + std::min(0.12f, 0.5f * (v.far_d - v.near_d));
    return v.from + glm::vec3(v.dir.x * s - v.dir.y * aside, v.top - half_h, v.dir.y * s + v.dir.x * aside);
}

// The leap for an obstacle: a low one is a shorter hop.
inline float vault_rise(float top) { return glm::mix(0.32f, 0.42f, std::clamp((top - 0.5f) / 0.5f, 0.0f, 1.0f)); }

// THE DECISION. `why`: the first reason against (VIBE_LOG_VAULT).
inline Over over_choice(const Ahead& a, const OverRules& r = {}, const char** why = nullptr) {
    auto no = [&](const char* w) { if (why) *why = w; return Over::Block; };
    if (a.top <= r.step) { if (why) *why = "a step"; return Over::Step; }
    if (!a.sprint && !a.jump) return no("not meant");
    if (a.speed < (a.jump ? r.min_run : r.min_sprint)) return no("slow");
    if (a.stick < r.min_stick) return no("stick");
    if (a.roofed) return no("indoors");
    if (!a.fixed) return no("moves");
    if (!a.level) return no("not level");
    if (a.top < r.min_top || a.top > r.max_top) return no("height");
    const float deep = glm::mix(r.max_depth, r.max_depth_high, std::clamp((a.top - 0.6f) / (r.max_top - 0.6f), 0.0f, 1.0f));
    if (a.depth > deep) return no("depth");
    if (a.side < r.min_side) return no("narrow");
    if (a.angle > r.max_angle) return no("slanted");
    if (!a.room) return no("no room");
    if (a.landing < -r.max_step_down || a.landing > r.max_step_up) return no("landing");
    if (a.runout < -r.max_drop) return no("a drop");
    const float rise = vault_rise(a.top), over = (0.5f * a.depth + VaultPlan::kHalf + 0.03f) / std::max(a.speed, 0.1f);
    if (a.cross > std::max(rise, over + 0.16f) + (a.jump ? r.early_jump : r.early_sprint)) return no("far");
    if (a.cross < over + 0.16f) return no("too near");
    if (why) *why = "ok";
    return Over::Vault;
}

// What the engine knows and the boxes do not say.
struct VaultWorld {
    bool  (*roofed)(void*) = nullptr;                           // is he indoors
    float (*ground)(void*, float x, float z) = nullptr;         // the ground without the boxes
    void* user = nullptr;
    std::span<const collision::AABB> people;                    // whoever stands about: never leapt over, never landed on
};

namespace vault_detail {
inline bool overlaps(const collision::AABB& a, glm::vec3 lo, glm::vec3 hi) {
    return a.min.x < hi.x && a.max.x > lo.x && a.min.y < hi.y && a.max.y > lo.y && a.min.z < hi.z && a.max.z > lo.z;
}
// Where the line from c along d meets the box widened by `w`: in [t0, t1]; `axis`: the face it comes in by (0 x, 1 z).
inline bool slab(const collision::AABB& a, glm::vec3 c, glm::vec2 d, float w, float& t0, float& t1, int& axis) {
    t0 = -1e9f; t1 = 1e9f; axis = 0;
    const float o[2] = { c.x, c.z }, dd[2] = { d.x, d.y }, mn[2] = { a.min.x - w, a.min.z - w }, mx[2] = { a.max.x + w, a.max.z + w };
    for (int k = 0; k < 2; ++k) {
        if (std::abs(dd[k]) < 1e-6f) { if (o[k] < mn[k] || o[k] > mx[k]) return false; continue; }
        float ta = (mn[k] - o[k]) / dd[k], tb = (mx[k] - o[k]) / dd[k];
        if (ta > tb) std::swap(ta, tb);
        if (ta > t0) { t0 = ta; axis = k; }
        t1 = std::min(t1, tb);
    }
    return t1 >= t0;
}
// Anything in the body's box carried from s0 to s1 along the way, in steps, its feet at y0 .. y1. Boxes no higher than `skip` do not count.
inline bool blocked(std::span<const collision::AABB> boxes, glm::vec3 c, glm::vec2 d, float s0, float s1, float y0, float y1, float skip) {
    const float h = VaultPlan::kHalf - 0.02f;
    for (float s = s0;; s = std::min(s + 0.25f, s1)) {
        const glm::vec3 lo(c.x + d.x * s - h, y0, c.z + d.y * s - h), hi(c.x + d.x * s + h, y1, c.z + d.y * s + h);
        for (const collision::AABB& a : boxes) if (a.max.y > skip && overlaps(a, lo, hi)) return true;
        if (s >= s1) return false;
    }
}
}  // namespace vault_detail

// The obstacle in his way, in the rule's numbers, and the plan for it; false: nothing in reach. `boxes`: the first `fixed` stand still.
inline bool look_ahead(glm::vec3 center, float half_h, glm::vec3 vel, std::span<const collision::AABB> boxes, size_t fixed,
                       const VaultWorld* world, Ahead& a, VaultPlan& p) {
    using namespace vault_detail;
    const glm::vec2 v(vel.x, vel.z);
    const float sp = glm::length(v);
    if (sp < 1.0f) return false;
    const glm::vec2 d = v / sp;
    const float feet = center.y - half_h, h = VaultPlan::kHalf;
    constexpr float kReach = 5.0f, kGap = 0.25f;
    auto counts = [&](const collision::AABB& b) { return b.max.y > feet + 0.45f && b.min.y < feet + 2.0f * half_h; };
    // the first thing his box meets, no matter how low (a kerb before a wall is walked over)
    size_t first = boxes.size(); float bn = kReach; int axis = 0;
    for (size_t i = 0; i < boxes.size(); ++i) {
        float t0, t1; int ax;
        if (!counts(boxes[i]) || !slab(boxes[i], center, d, h, t0, t1, ax) || t1 < 0.0f || t0 >= bn) continue;
        bn = t0; first = i; axis = ax;
    }
    if (first == boxes.size()) return false;
    a = Ahead{};
    a.speed = sp;
    a.angle = glm::degrees(std::acos(std::clamp(std::abs(axis == 0 ? d.x : d.y), 0.0f, 1.0f)));
    a.fixed = first < fixed;
    a.level = !boxes[first].round && boxes[first].min.y <= feet + 0.30f;
    // ... and what stands against it: a wall of several boxes, a rim round a planter - one thing
    float nd = 0.0f, fd = 0.0f, top = boxes[first].max.y, left = 0.0f, right = 0.0f;
    { int ax; float t0, t1; slab(boxes[first], center, d, h, t0, t1, ax); nd = t0 + h; fd = std::max(t1 - h, nd); }
    const glm::vec2 r(-d.y, d.x);
    auto across = [&](const collision::AABB& b) {
        const glm::vec2 m(0.5f * (b.min.x + b.max.x) - center.x, 0.5f * (b.min.z + b.max.z) - center.z), e(0.5f * (b.max.x - b.min.x), 0.5f * (b.max.z - b.min.z));
        const float c = glm::dot(m, r), w = std::abs(r.x) * e.x + std::abs(r.y) * e.y;
        left = std::max(left, w - c); right = std::max(right, w + c);
    };
    across(boxes[first]);
    for (bool grown = true; grown;) {
        grown = false;
        for (size_t i = 0; i < boxes.size(); ++i) {
            float t0, t1; int ax;
            if (i == first || !counts(boxes[i]) || !slab(boxes[i], center, d, h, t0, t1, ax) || t1 < 0.0f) continue;
            const float n = t0 + h, f = std::max(t1 - h, n);
            if (n > fd + kGap || (f <= fd && boxes[i].max.y <= top)) continue;
            if (i >= fixed) a.fixed = false;
            if (boxes[i].round) a.level = false;
            fd = std::max(fd, f); top = std::max(top, boxes[i].max.y);
            across(boxes[i]);
            grown = true;
        }
    }
    a.top = top - feet;
    a.depth = fd - nd;
    a.side = std::min(left, right);
    a.cross = 0.5f * (nd + fd) / sp;
    p = VaultPlan{};
    p.from = center; p.dir = d; p.near_d = nd; p.far_d = fd; p.top = a.top; p.speed = sp;
    // the floor beyond: the ground there, or a box's top near it
    const float land_s = nd + (fd - nd) * 0.5f + sp * vault_rise(a.top) + 0.2f;
    auto floor_at = [&](float s) {
        const glm::vec2 at = glm::vec2(center.x, center.z) + d * s;
        float y = world && world->ground ? world->ground(world->user, at.x, at.y) : -1e9f;
        for (const collision::AABB& b : boxes)
            if (at.x > b.min.x && at.x < b.max.x && at.y > b.min.z && at.y < b.max.z && b.max.y <= feet + 0.45f) y = std::max(y, b.max.y);
        return std::max(y - feet, -100.0f);
    };
    const float down = std::max(land_s, fd + h + 0.1f);
    p.land = a.landing = floor_at(down);
    a.runout = std::min(floor_at(down + 0.8f), floor_at(down + 1.6f));
    if (a.top > 0.45f && a.top < 1.5f) {
        const std::span<const collision::AABB> people = world ? world->people : std::span<const collision::AABB>();
        const float land_y = feet + std::clamp(a.landing, -0.6f, 0.45f), up = feet + a.top + VaultPlan::kClear, end = std::max(land_s, fd + h) + 0.5f;
        for (const auto& set : { boxes, people })
            if (blocked(set, center, d, 0.0f, std::max(nd - h - 0.05f, 0.0f), feet + 0.46f, feet + 2.0f * half_h, -1e9f) ||
                blocked(set, center, d, std::max(nd - h - 0.4f, 0.0f), fd + h + 0.4f, up, up + 2.0f * half_h, -1e9f) ||
                blocked(set, center, d, fd + h + 0.05f, end, land_y + 0.46f, land_y + 2.0f * half_h, -1e9f)) a.room = false;
        if (blocked(people, center, d, 0.0f, end, feet - 0.5f, feet + 2.0f * half_h, -1e9f)) a.room = false;
    }
    return true;
}

// He goes over it now: the plan of the thing ahead, when the rule says so.
inline bool find_vault(glm::vec3 center, float half_h, glm::vec3 vel, glm::vec2 stick, bool sprint, bool jump, std::span<const collision::AABB> boxes,
                       size_t fixed, const VaultWorld* world, VaultPlan& out, const char** why = nullptr, const OverRules& r = {}) {
    Ahead a; VaultPlan p;
    if (!look_ahead(center, half_h, vel, boxes, fixed, world, a, p)) { if (why) *why = "nothing"; return false; }
    a.sprint = sprint; a.jump = jump;
    a.stick = glm::dot(stick, p.dir);
    if (over_choice(a, r, why) != Over::Vault) return false;
    if (world && world->roofed && world->roofed(world->user)) { a.roofed = true; over_choice(a, r, why); return false; }      // (asked last: it may cost a ray)
    p.rise = std::max(vault_rise(p.top), p.over_time() + 0.16f);
    if (jump) p.rise = std::max(p.rise, std::min(p.cross_time() - 0.08f, 0.55f));      // (the key pressed a little early: he leaves the ground now, in a longer leap)
    p.rise = std::min(p.rise, p.cross_time());
    p.active = true;
    out = p;
    return true;
}

}  // namespace vibe::game
