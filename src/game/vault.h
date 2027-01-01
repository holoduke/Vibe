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
//
// OVER IT WITHOUT A RUN-UP (2027-01-01, the owner: "should we also have jump over low obstacle animations. Like barrier of road or other
// low objects?"; then: "holding with both hands and then hop over it ... too much clipping"). From a stand or a walk: both hands on top, the
// knees bend, off the ground on the arms, the two legs drawn up together past it on his right, down on both feet. climb_choice:
// the jump key from a stand or a walk at a rail or a low wall, or a moment's push straight against a road's rail (kPush); outdoors, and
// of things long enough to be a barrier, never of furniture. The plan is a VaultPlan with `climb` set: the clip's own way over the
// ground (ClimbTake, measured from it), turned square to the barrier, its barrier laid on the real one; the body's box stays on the floor.
//
// A ROAD'S RAIL (Bar) lies at any angle, and the boxes a walker meets do not: a rail is a line with a thickness, and he is pushed off it
// along its own face (bars_push) - smooth along it, with no box to catch on.

#include "game/collision.h"

#include <glm/glm.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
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
    float face = 0.0f;           // m to its near face, along the way
    glm::vec2 square{0.0f, -1.0f};      // the way straight across it
    bool  bar = false;           // a road's rail or wall (Bar)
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
    // ... and over it without a run-up (climb_choice)
    float climb_top = 0.87f, climb_depth = 0.50f;        // (as high as a leg goes over, as deep as one stands astride)
    float fence_top = 1.32f, fence_depth = 0.35f;        // ... and what he takes both hands for: with the jump key only
    float climb_side = 0.55f, climb_angle = 55.0f;
    float climb_reach = 1.15f, push_reach = 0.50f;       // m from its face: with the jump key; pushing against it
};

// A rail or a wall along a road: a straight piece of it.
struct Bar {
    glm::vec3 foot{0.0f};               // its middle, on the ground
    glm::vec2 along{1.0f, 0.0f};        // unit (x, z)
    float half = 2.0f, thick = 0.05f;   // half its length, half its thickness
    float high = 0.7f;
    bool  boxed = false;                // the walker's boxes have it already (bars_push leaves it alone)
    glm::vec2 normal() const { return { -along.y, along.x }; }
};

// The takes of it: where the root is every tenth of a second (m from where it begins), where the barrier is, and when (s) the first foot is over
// it, down beyond it, the second over it, down. tests/anim/test_vault_clip.cpp holds the numbers to the clips.
struct ClimbTake {
    const char* clip;
    float rail;
    float over1, down1, over2, down2, length;
    float hand, off, right, leave;      // both hands are on it from, his feet are off the ground from, the right hand is on it until, the left hand until
    float out;                          // m/s he goes on at
    float high;                         // the barrier it was made for
    std::array<float, 30> at;
    float way(float t) const {
        const float x = std::clamp(t, 0.0f, length) * 10.0f;
        const int i = std::min(int(x), int(at.size()) - 2);
        return glm::mix(at[size_t(i)], at[size_t(i) + 1], std::min(x - float(i), 1.0f));
    }
};
enum class ClimbKind : int8_t { None = -1, Stand, Walk, Hurry, Fence };      // (all of them: both hands on top and over in one hop, the legs together past it on his right)
constexpr int kClimbKinds = 4;
const ClimbTake& climb_take(ClimbKind k);      // (climb.cpp)

struct VaultPlan {
    bool  active = false;
    ClimbKind climb = ClimbKind::None;      // (None: a leap)
    float lead = 0.0f;                // (a climb) s he walks on before the take begins
    float slack = 0.0f;               // ... and m he stands nearer to it than the take: made up before the first foot is over
    float deep = 0.0f;                // ... and m more he goes through the air before and after the middle: the barrier is deeper than the take's 10 cm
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
    static constexpr float kClear = 0.09f;      // the feet this much over the top
    static constexpr float kBeyond = 0.13f;     // (a climb) m he lands further out than the take
    static constexpr float kClipCross = 1.20f, kClipAir = 0.42f;      // the clip: its crossing, and its take-off / touch-down that long before / after it
    static constexpr float kRest = 0.45f;

    bool  climbs() const { return climb != ClimbKind::None; }
    float cross_time() const { return climbs() ? lead + 0.5f * (climb_take(climb).over1 + climb_take(climb).over2) : 0.5f * (near_d + far_d) / speed; }
    float take_off() const { return climbs() ? lead + climb_take(climb).hand : std::max(cross_time() - rise, 0.0f); }
    float duration() const { return climbs() ? lead + climb_take(climb).length : cross_time() + rise; }
    float down() const { const ClimbTake& c = climb_take(climb); return lead + std::max(c.down1, c.down2); }      // (a climb: both feet on the ground beyond)
    bool  in_air() const { return t > take_off(); }
    // How far along the way he is at time `at`.
    float way(float at) const {
        if (!climbs()) return speed * at;
        const ClimbTake& c = climb_take(climb);
        const float u = at - lead;
        if (u <= 0.0f) return speed * at;
        const float w = c.way(u), all = std::max(c.way(c.over1), 0.05f);
        // (past it he comes down kBeyond further out than the take, his thighs clear of its far side)
        const float first = std::min(c.over1, c.over2), last = std::max(c.over1, c.over2), down = std::min(c.down1, c.down2);
        return speed * lead + w - slack * std::min(w / all, 1.0f) + deep * glm::smoothstep(c.off, first, u) + (deep + kBeyond) * glm::smoothstep(last - 0.06f, down, u);
    }
    // How long his box is over the obstacle, before and after the middle (s).
    float over_time() const { return (0.5f * (far_d - near_d) + kHalf + 0.03f) / speed; }
    // How far up the leap he is, 0 .. 1 .. 0 at time `at`.
    float share(float at) const {
        if (climbs()) {      // (the picture's own rise as he goes over it: his hips come up a hand's width)
            const ClimbTake& c = climb_take(climb);
            const float a = lead + c.hand + 0.5f * (c.off - c.hand), b = lead + c.over1, e = lead + c.over2, f = lead + c.down1;
            return glm::smoothstep(a, b, at) * (1.0f - glm::smoothstep(e, f, at));
        }
        const float o = over_time(), ramp = std::max(rise - o, 0.05f), u = std::abs(at - cross_time());
        const float x = std::clamp((rise - u) / ramp, 0.0f, 1.0f);
        return x * x * (3.0f - 2.0f * x);
    }
    // The floor under the leap at time `at`, over the feet at `from`.
    float floor(float at) const { if (climbs()) return land * glm::smoothstep(lead + climb_take(climb).over1, lead + climb_take(climb).down2, at); const float x = std::clamp((at - take_off()) / (2.0f * rise), 0.0f, 1.0f); return land * x * x * (3.0f - 2.0f * x); }
    float lift(float at) const { if (climbs()) return floor(at); const float w = share(at), f = floor(at); return f + (top + kClear - f) * w; }
    // (a climb) The body this much higher or lower than the take has it, while neither foot is on the ground: the barrier is not as high as the take's.
    float raise(float at) const {
        if (!climbs()) return 0.0f;
        const ClimbTake& c = climb_take(climb);
        return (top - c.high) * glm::smoothstep(lead + c.off, lead + std::min(c.over1, c.over2), at) * (1.0f - glm::smoothstep(lead + std::max(c.over1, c.over2), lead + std::min(c.down1, c.down2), at));
    }
    // The clip's time: its crossing at ours, its leap as long as ours.
    float clip_time() const { return climbs() ? std::max(t - lead, 0.0f) : kClipCross + (t - cross_time()) * kClipAir / rise; }
};

// The body's centre at time `at` of the plan.
inline glm::vec3 vault_center(const VaultPlan& v, float at) {
    at = std::clamp(at, 0.0f, v.duration());
    const float s = v.way(at);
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

// Over it without a run-up. `push`: he has been walking straight against it for kPush seconds.
constexpr float kPush = 0.45f;
inline bool climb_choice(const Ahead& a, bool push, const OverRules& r = {}, const char** why = nullptr) {
    auto no = [&](const char* w) { if (why) *why = w; return false; };
    if (!a.jump && !push) return no("not meant");
    if (push && !a.jump && !a.bar) return no("not a road's rail");
    if (a.roofed) return no("indoors");
    if (!a.fixed) return no("moves");
    if (!a.level) return no("not level");
    const bool fence = a.top > r.climb_top;
    if (a.top < r.min_top || a.top > (a.jump ? r.fence_top : r.climb_top)) return no("height");
    if (a.depth > (fence ? r.fence_depth : r.climb_depth)) return no("depth");
    if (a.side < r.climb_side) return no("narrow");
    if (a.face > (a.jump ? r.climb_reach : r.push_reach)) return no("far");
    if (!a.room) return no("no room");
    if (a.landing < -0.45f || a.landing > 0.30f) return no("landing");
    if (a.runout < -r.max_drop) return no("a drop");
    if (why) *why = "ok";
    return true;
}

// What the engine knows and the boxes do not say.
struct VaultWorld {
    bool  (*roofed)(void*) = nullptr;                           // is he indoors
    float (*ground)(void*, float x, float z) = nullptr;         // the ground without the boxes
    void* user = nullptr;
    std::span<const collision::AABB> people;                    // whoever stands about: never leapt over, never landed on
    std::span<const Bar> bars;                                  // the rails and walls along the roads near by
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
inline glm::vec2 flat(glm::vec3 p) { return { p.x, p.z }; }
// Where the line from c along d crosses the bar: m to its middle line, and how far along it. False: not in its length, or never.
inline bool crosses(const Bar& b, glm::vec3 c, glm::vec2 d, float& at, float& along) {
    const glm::vec2 n = b.normal(), to = flat(b.foot) - flat(c);
    const float nd = glm::dot(n, d);
    if (std::abs(nd) < 0.2f) return false;
    at = glm::dot(to, n) / nd;
    along = glm::dot(d * at - to, b.along);
    return at > 0.0f && std::abs(along) < b.half + 0.05f;
}
// Is this box a piece of that bar (the walker's boxes of a wall that has both)?
inline bool piece_of(const Bar& b, const collision::AABB& a) {
    const glm::vec2 m(0.5f * (a.min.x + a.max.x) - b.foot.x, 0.5f * (a.min.z + a.max.z) - b.foot.z);
    return std::abs(glm::dot(m, b.normal())) < b.thick + 0.12f && std::abs(glm::dot(m, b.along)) < b.half + 0.3f && a.max.y < b.foot.y + b.high + 0.35f && a.max.x - a.min.x < 1.2f && a.max.z - a.min.z < 1.2f;
}
}  // namespace vault_detail

constexpr float kBarBody = 0.27f;       // how near his middle comes to a rail's face

// Off the rails he has walked into: along each one's own face. `was`: where he was the tick before.
inline void bars_push(glm::vec3& center, glm::vec3& vel, glm::vec3 was, float half_h, std::span<const Bar> bars, float dt) {
    for (const Bar& b : bars) {
        if (b.boxed) continue;
        const float feet = center.y - half_h;
        if (feet > b.foot.y + b.high - 0.04f || center.y + half_h < b.foot.y) continue;
        const float R = kBarBody + b.thick;
        auto off = [&](glm::vec3 p) {
            const glm::vec2 r = vault_detail::flat(p) - vault_detail::flat(b.foot);
            return r - b.along * std::clamp(glm::dot(r, b.along), -b.half, b.half);
        };
        const glm::vec2 o = off(center), o0 = off(was);
        float d = glm::length(o);
        const float d0 = glm::length(o0);
        if (d >= R) continue;
        // (to the side he was on; in the middle of it, out of a car's door or down onto it: eased off, never thrown)
        glm::vec2 n = d0 > 1e-3f ? o0 / d0 : b.normal();
        if (d > 1e-3f && glm::dot(o, n) > 0.0f) n = o / d; else d = glm::dot(o, n);
        const float push = R - d, most = d0 > R - 0.02f ? push : std::min(push, 2.5f * dt);
        center.x += n.x * most; center.z += n.y * most;
        const float into = vel.x * n.x + vel.z * n.y;
        if (into < 0.0f) { vel.x -= n.x * into; vel.z -= n.y * into; }
    }
}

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
    // (a road's rail before it, or the rail that box is a piece of)
    const std::span<const Bar> bars = world ? world->bars : std::span<const Bar>();
    const Bar* bar = nullptr;
    float bar_at = kReach, bar_along = 0.0f;
    for (const Bar& b : bars) {
        float at, along;
        if (b.foot.y + b.high < feet + 0.45f || b.foot.y > feet + 1.0f || !crosses(b, center, d, at, along) || at >= bar_at) continue;
        bar = &b; bar_at = at; bar_along = along;
    }
    if (bar && first < boxes.size() && bar_at - h > bn + 0.35f && !piece_of(*bar, boxes[first])) bar = nullptr;
    if (!bar && first == boxes.size()) return false;
    auto of_bar = [&](const collision::AABB& b) { return bar && piece_of(*bar, b); };
    a = Ahead{};
    a.speed = sp;
    a.bar = bar != nullptr;
    a.square = axis == 0 ? glm::vec2(d.x < 0.0f ? -1.0f : 1.0f, 0.0f) : glm::vec2(0.0f, d.y < 0.0f ? -1.0f : 1.0f);
    if (bar) a.square = bar->normal() * (glm::dot(bar->normal(), d) < 0.0f ? -1.0f : 1.0f);
    a.angle = glm::degrees(std::acos(std::clamp(std::abs(glm::dot(a.square, d)), 0.0f, 1.0f)));
    a.fixed = bar || first < fixed;
    a.level = bar || (!boxes[first].round && boxes[first].min.y <= feet + 0.30f);
    // ... and what stands against it: a wall of several boxes, a rim round a planter - one thing
    float nd = 0.0f, fd = 0.0f, top = bar ? bar->foot.y + bar->high : boxes[first].max.y, left = 0.0f, right = 0.0f;
    if (bar) {
        const float c = std::max(std::abs(glm::dot(a.square, d)), 0.2f);
        nd = bar_at - bar->thick / c; fd = bar_at + bar->thick / c;
        // (its pieces end to end are one rail)
        float lo = -bar->half - bar_along, hi = bar->half - bar_along;
        const glm::vec2 over = flat(center) + d * bar_at;
        for (bool more = true; more;) {
            more = false;
            for (const Bar& b : bars) {
                if (std::abs(glm::dot(b.along, bar->along)) < 0.9f) continue;
                const glm::vec2 q = flat(b.foot) - over;
                const float m = glm::dot(q, bar->along);
                if (std::abs(glm::dot(q, bar->normal())) > 0.6f || m - b.half > hi + 0.5f || m + b.half < lo - 0.5f) continue;
                if (m - b.half < lo - 0.01f) { lo = m - b.half; more = true; }
                if (m + b.half > hi + 0.01f) { hi = m + b.half; more = true; }
            }
        }
        left = -lo; right = hi;
    } else { int ax; float t0, t1; slab(boxes[first], center, d, h, t0, t1, ax); nd = t0 + h; fd = std::max(t1 - h, nd); }
    const glm::vec2 r(-d.y, d.x);
    auto across = [&](const collision::AABB& b) {
        const glm::vec2 m(0.5f * (b.min.x + b.max.x) - center.x, 0.5f * (b.min.z + b.max.z) - center.z), e(0.5f * (b.max.x - b.min.x), 0.5f * (b.max.z - b.min.z));
        const float c = glm::dot(m, r), w = std::abs(r.x) * e.x + std::abs(r.y) * e.y;
        left = std::max(left, w - c); right = std::max(right, w + c);
    };
    if (!bar) across(boxes[first]);
    for (bool grown = true; grown;) {
        grown = false;
        for (size_t i = 0; i < boxes.size(); ++i) {
            float t0, t1; int ax;
            if ((i == first && !bar) || !counts(boxes[i]) || of_bar(boxes[i]) || !slab(boxes[i], center, d, h, t0, t1, ax) || t1 < 0.0f) continue;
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
    a.face = nd;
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
        for (const Bar& b : bars) {
            float at, along;
            if (&b != bar && crosses(b, center, d, at, along) && at > fd + 0.25f && at - b.thick - kBarBody < end && b.foot.y + b.high > land_y + 0.45f) a.room = false;
        }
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

// He climbs over what is before him. `way`: where he walks, or faces when he stands (unit); `speed`: his pace along it; `go_on`: he means to walk on;
// `hurry`: he runs (from somebody, after somebody).
inline bool find_climb(glm::vec3 center, float half_h, glm::vec2 way, float speed, bool go_on, bool hurry, bool jump, bool push, std::span<const collision::AABB> boxes,
                       size_t fixed, const VaultWorld* world, VaultPlan& out, const char** why = nullptr, const OverRules& r = {}) {
    Ahead a; VaultPlan p;
    const auto no = [&](const char* w) { if (why) *why = w; return false; };
    if (!look_ahead(center, half_h, glm::vec3(way.x, 0.0f, way.y) * 1.5f, boxes, fixed, world, a, p)) return no("nothing");
    if (a.angle > r.climb_angle) return no("slanted");
    // (he turns square to it)
    if (!look_ahead(center, half_h, glm::vec3(a.square.x, 0.0f, a.square.y) * 1.5f, boxes, fixed, world, a, p)) return no("nothing");
    a.jump = jump;
    if (!climb_choice(a, push, r, why)) return false;
    if (world && world->roofed && world->roofed(world->user)) return no("indoors");
    p.climb = p.top > r.climb_top ? ClimbKind::Fence : hurry ? ClimbKind::Hurry : go_on ? ClimbKind::Walk : ClimbKind::Stand;
    const ClimbTake& c = climb_take(p.climb);
    const float mid = 0.5f * (p.near_d + p.far_d);
    p.speed = std::clamp(speed, 1.1f, 2.6f);
    p.deep = 0.5f * std::max(p.far_d - p.near_d - 0.10f, 0.0f);
    p.lead = std::max(mid - c.rail - p.deep, 0.0f) / p.speed;
    p.slack = std::max(c.rail + p.deep - mid, 0.0f);
    p.active = true;
    out = p;
    return true;
}

}  // namespace vibe::game
