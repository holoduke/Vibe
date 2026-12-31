#pragma once
// WHAT SOMEBODY HOLDS ON TO, AND WHERE THE FEET GO (2026-12-28; no engine types; tests/test_handholds.cpp)
//
// The owner: "Stepping in bus is still a bit off. Should people not use their arms to hold? Also stepping in airplane. People
// skip stairs". For a body at a place on the jet's stairs or in a bus's doorway or aisle: the places for its feet
// (anim/footholds.h) and what each hand can have hold of there. It asks nothing of who walks there - a passenger by the clock, a
// rider, a player - and remembers nothing: from the place and the way he faces alone.
//
// Both are in the thing's own metres: the jet's as npc/regional.h has them (its stairs lead out along +x at z -5), the bus's as
// npc/bus_ride.h (x to its right, z BACK). The measures are the models': tools/airfield/make_regional.py, tools/bus/make_bus.py.
#include "anim/footholds.h"
#include "npc/regional.h"
#include <glm/glm.hpp>

namespace vibe::npc {

struct Hold {
    enum Kind : uint8_t { None, Rail, Post, Bar };      // a hand rail beside one, a post, a bar across the way
    Kind kind = None;
    glm::vec3 at{0.f};                                  // on its axis
    float radius = .017f;
    float open = 0.f;                                   // 0 closed round it .. 1 on its way to the next hold
};
struct Aid {
    anim::Footholds feet;                               // n 0: an ordinary walk
    int before = 0;                                     // of a long stair: the places before the first of these (an even number)
    Hold hand[2];                                       // left, right
    bool any() const { return feet.n > 0 || hand[0].kind || hand[1].kind; }
};

namespace handholds {

// A hand that goes from hold to hold as a foot does: it keeps its place while the body passes, then takes the next one `pitch`
// further on. `s` the body along the way; the answer: where the hand is along it, and how far open.
struct Regrip { float at, open; };
inline Regrip regrip(float s, float pitch, float before, float swing) {
    const float c = std::floor((s + before) / pitch), in = (s + before) / pitch - c;      // (taken `before` ahead of the body)
    const float at = c * pitch, w = std::clamp((in - (1.f - swing)) / swing, 0.f, 1.f), e = w * w * (3.f - 2.f * w);
    return {at + pitch * e, std::sin(3.14159265f * w)};
}

// ---- the jet's stairs ----
constexpr float kRailOut = .48f, kRailFrom = 1.16f, kRailTo = 3.70f;                      // its rails: beside the middle, along x
inline float rail_y(float x) { return 2.39f - .4973f * (x - 1.13f); }                     // over the apron

// `d`: the body from the jet's own place; `yaw` as npc::View::yaw. `lead`: the hand that would rather hold (0, 1).
inline bool jet(glm::vec3 d, float yaw, int lead, Aid& o) {
    constexpr float kMid = -5.f, g = Regional::going;
    const float out = std::sin(yaw);
    if (std::abs(d.z - kMid) > .45f || d.x < -.2f || d.x > 5.3f || std::abs(out) < .55f) return false;
    const float way = out > 0.f ? 1.f : -1.f;
    auto& f = o.feet;
    f.way = {way, 0.f};
    glm::vec3 p[13];
    int n = 0;
    p[n++] = {.54f, Regional::deck, kMid};
    p[n++] = {.84f, Regional::deck, kMid};
    for (int k = 0; k < Regional::treads; ++k) p[n++] = {Regional::treadAt + g * (float(k) + .5f), 1.44f - Regional::riser * float(k), kMid};
    p[n++] = {3.98f, 0.f, kMid};
    p[n++] = {4.46f, 0.f, kMid};
    for (int k = 0; k < n; ++k) f.add(p[way > 0.f ? k : n - 1 - k]);
    f.u = f.where(d);
    const int h = lead;
    const float side = (h == 1 ? 1.f : -1.f) * way;                                       // (to the right going down is +z)
    float x, open = 0.f;
    if (way > 0.f) x = d.x + .10f;                                                        // down: it slides along, a little ahead
    else {                                                                                // up: it takes hold ahead and lets the body come past
        const auto r = regrip(-d.x, 2.f * g, .34f, .34f);
        x = -r.at; open = r.open;
    }
    const float ahead = (std::clamp(x, kRailFrom, kRailTo) - d.x) * way;
    if (ahead > -.16f && ahead < .40f) {
        x = std::clamp(x, kRailFrom, kRailTo);
        o.hand[h] = {Hold::Rail, {x, rail_y(x) + .035f * open, kMid + side * kRailOut}, .024f, open};
    }
    if (f.u < anim::footholds::kFrom || f.u > float(f.n) + anim::footholds::kPast) f.n = 0;
    return o.any();
}

// ---- a straight flight of stairs with a hand rail each side, perhaps one landing in it ----
// Whoever has such a stair and people on it tells people/hold_on.cpp of it (HoldOnSys::flight).
struct Flight {
    glm::vec3 top{0.f};                                 // the middle of its upper edge, on the floor above
    glm::vec2 down{0.f, -1.f};                          // (x, z), unit: the way down
    int treads = 0, landing = 0;                        // between the two floors; which of them (1 ..) is `land` longer, 0 none
    float going = .3f, riser = .17f, land = 0.f;
    float half = 1.f;                                   // its half width ...
    float rail = 1.f, rail_h = .95f;                    // ... and its rails: from the middle, over the treads' far edges

    float before(int tread) const { return going * float(tread) + (landing && tread >= landing ? land : 0.f); }      // from the upper edge to that tread's far one
    // (the rails of the party centre's stair are straight from one tread's far edge to that of the fourth after it: near enough for a hand)
    float rail_y(float a) const {
        const auto h = [&](int t) { return top.y - riser * float(t < treads ? t : treads + 1) + rail_h; };
        if (a < before(1)) return glm::mix(top.y + rail_h, h(1), std::clamp((a + .1f) / (before(1) + .1f), 0.f, 1.f));
        int k = 1;
        while (k + 4 < treads && before(k + 4) < a) k += 4;
        const int e = std::min(k + 4, treads);
        return glm::mix(h(k), h(e), std::clamp((a - before(k)) / (before(e) - before(k)), 0.f, 1.f));
    }
};
inline bool flight(const Flight& s, glm::vec3 p, float yaw, Aid& o) {
    const glm::vec2 r(p.x - s.top.x, p.z - s.top.z), right(-s.down.y, s.down.x);      // (to the right of who goes down)
    const float a = glm::dot(r, s.down), b = glm::dot(r, right), all = s.before(s.treads), bottom = -s.riser * float(s.treads + 1);
    if (std::abs(b) > s.half || a < -1.2f || a > all + 1.2f || p.y > s.top.y + .4f || p.y < s.top.y + bottom - .4f) return false;
    const float out = std::sin(yaw) * s.down.x - std::cos(yaw) * s.down.y;
    if (std::abs(out) < .55f) return false;
    const float way = out > 0.f ? 1.f : -1.f;
    // every place for a foot from the floor above to the floor below: two on each, one to a tread, some more on the landing
    constexpr int kMost = 96;
    glm::vec2 q[kMost];                                 // (along, height)
    int n = 0;
    const auto put = [&](float along, float y) { if (n < kMost) q[n++] = {along, y}; };
    put(-.15f - s.going, 0.f); put(-.15f, 0.f);
    for (int k = 1; k <= s.treads; ++k) {
        const float y = -s.riser * float(k), from = s.before(k - 1) + .5f * s.going;
        put(from, y);
        if (k == s.landing) { const int more = std::max(1, int(std::lround(s.land / .45f))); for (int j = 1; j <= more; ++j) put(from + s.land * float(j) / float(more), y); }
    }
    put(all + .5f * s.going + .05f, bottom); put(all + .5f * s.going + .50f, bottom);
    if (way < 0.f) for (int k = 0; k < n / 2; ++k) std::swap(q[k], q[n - 1 - k]);
    // Those about the body: the first of them an even number from the beginning, so a foot keeps its places as they move on.
    int at = 0;
    while (at < n - 2 && (q[at + 1].x - a) * way < 0.f) ++at;
    const int first = std::clamp(2 * ((at - 6) / 2), 0, std::max(0, 2 * ((n - anim::Footholds::kMax + 1) / 2)));
    auto& f = o.feet;
    o.before = first;
    f.way = s.down * way;
    for (int k = first; k < n; ++k) f.add({s.top.x + s.down.x * q[k].x + right.x * b, s.top.y + q[k].y, s.top.z + s.down.y * q[k].x + right.y * b});
    f.u = f.where(p);
    f.arms = .28f;
    if (f.u < anim::footholds::kFrom && first == 0) f.n = 0;
    if (f.u > float(f.n) + anim::footholds::kPast && first + f.n >= n) f.n = 0;
    // the rail he walks beside: the hand slides down it a little ahead; going up it takes hold ahead and lets the body come past
    const int side = b > 0.f ? 1 : -1;
    if (std::abs(s.rail - std::abs(b)) < .62f && std::abs(b) < s.rail) {
        const int h = float(side) * way > 0.f ? 1 : 0;
        float x, open = 0.f;
        if (way > 0.f) x = a + .10f;
        else { const auto g = regrip(-a, 2.f * s.going, .34f, .34f); x = -g.at; open = g.open; }
        const float on = std::clamp(x, 0.f, all), ahead = (on - a) * way;
        if (ahead > -.16f && ahead < .40f)
            o.hand[h] = {Hold::Rail, {s.top.x + s.down.x * on + right.x * s.rail * float(side), s.rail_y(on) + .035f * open, s.top.z + s.down.y * on + right.y * s.rail * float(side)}, .022f, open};
    }
    return o.any();
}

// ---- a bus: its doorway and its aisle ----
constexpr float kDoorAt = -2.65f, kStepX = .955f, kInX = .46f, kRoadX = 1.43f;
constexpr float kFloorY = .62f, kStepY = .40f;
constexpr glm::vec2 kFrontRail{1.10f, -3.20f}, kRearRail{1.10f, -2.10f}, kPole{.62f, -1.98f};      // (x, z)
constexpr float kHandle = 1.66f, kHandleX = .31f;                                                  // the bar on a seat's back
inline float handle_z(int row) { return -(2.2f - .8f * float(row)) + .385f; }

// `d`: the body in the bus's metres, `yaw` from its heading, `road` the road's height over its wheels.
inline bool bus(glm::vec3 d, float yaw, float road, Aid& o) {
    const float right = std::sin(yaw), ahead = -std::cos(yaw);                                     // the way he faces: x, z
    if (d.x > 2.4f || d.x < -.35f || std::abs(d.z) > 3.6f) return false;
    // in the doorway
    if (std::abs(d.z - kDoorAt) < .55f && std::abs(right) > .5f) {
        const bool in = right < 0.f;
        auto& f = o.feet;
        f.way = {in ? -1.f : 1.f, 0.f};
        const glm::vec3 p[3] = {{kRoadX, road, kDoorAt}, {kStepX, kStepY, kDoorAt}, {kInX, kFloorY, kDoorAt}};
        for (int k = 0; k < 3; ++k) f.add(p[in ? k : 2 - k]);
        f.u = f.where(d);
        if (f.u < anim::footholds::kFrom || f.u > 3.f + anim::footholds::kPast) f.n = 0;
        if (in) {      // the front rail with the right hand from the road, then the pole with the left one, round which he turns into the aisle
            if (d.x > 1.03f && d.x < 1.56f) o.hand[1] = {Hold::Post, {kFrontRail.x, 1.34f, kFrontRail.y}, .017f, 0.f};
            if (d.x < .97f && d.x > .16f) o.hand[0] = {Hold::Post, {kPole.x, 1.62f, kPole.y}, .018f, 0.f};
        } else {       // the pole with the right hand, and down with the left one on the front rail
            if (d.x > .16f && d.x < .88f) o.hand[1] = {Hold::Post, {kPole.x, 1.62f, kPole.y}, .018f, 0.f};
            if (d.x > .84f && d.x < 1.56f) o.hand[0] = {Hold::Post, {kFrontRail.x, 1.50f, kFrontRail.y}, .017f, 0.f};
        }
        return o.any();
    }
    // along the aisle: from seat back to seat back, a hand on every other one
    if (std::abs(d.x) < .2f && d.y > .5f && std::abs(ahead) > .7f) {
        const float way = ahead > 0.f ? 1.f : -1.f;                                                // (toward the back: +z)
        for (int side = 0; side < 2; ++side) {                                                     // the seats left (0) and right of it
            const int hand = (side == 1) == (way < 0.f) ? 1 : 0;
            for (int row = side; row < 6; row += 2) {
                if (row == 0 && side == 1) continue;
                const float on = (handle_z(row) - d.z) * way;
                if (on < -.12f || on > .40f) continue;
                o.hand[hand] = {Hold::Bar, {side ? kHandleX : -kHandleX, kHandle, handle_z(row)}, .013f, 0.f};
                break;
            }
        }
    }
    return o.any();
}

// From the thing's own metres (it stands at `at`, looking `yaw`) into the world.
inline void put(Aid& o, glm::vec3 at, float yaw) {
    const float s = std::sin(yaw), c = std::cos(yaw);
    const auto w = [&](glm::vec3 p) { return at + glm::vec3(p.x * c - p.z * s, p.y, p.x * s + p.z * c); };
    for (int k = 0; k < o.feet.n; ++k) o.feet.at[k] = w(o.feet.at[k]);
    o.feet.way = {o.feet.way.x * c - o.feet.way.y * s, o.feet.way.x * s + o.feet.way.y * c};
    for (auto& h : o.hand) h.at = w(h.at);
}
inline glm::vec3 own(glm::vec3 p, glm::vec3 at, float yaw) {
    const glm::vec3 d = p - at;
    const float s = std::sin(yaw), c = std::cos(yaw);
    return {d.x * c + d.z * s, d.y, -d.x * s + d.z * c};
}
// The jet at the stand and its shuttle.
inline bool airfield(const Regional& r, glm::vec3 p, float yaw, int lead, Aid& o) {
    if (r.phase != Regional::Stand) return false;
    if (r.stairs() && jet(p - r.p, yaw, lead, o)) { put(o, r.p, 0.f); return true; }
    if (!r.doors()) return false;
    const glm::vec3 at = r.shuttle();
    const float look = Regional::pi - r.shuttle_angle();
    if (!bus(own(p, at, look), yaw - look, 0.f, o)) return false;
    put(o, at, look);
    return true;
}

// ---- a hand round it, in the body's own space (x right, y up, -z ahead; as anim::CharacterAnimationInput::hold_*) ----
struct Palm { glm::vec3 grip, fingers, palm; float curl; bool ok; glm::vec3 elbow{0.f}; };
inline Palm palm(const Hold& h, int hand, glm::vec3 at) {
    const float s = hand ? 1.f : -1.f;
    const glm::vec3 shoulder(.19f * s, 1.42f, 0.f);
    Palm o{at, {0, 0, -1}, {0, -1, 0}, .7f, glm::distance(at, shoulder) < .86f};
    switch (h.kind) {
        case Hold::Rail:      // over the top of it, the fingers down its far side
            o.fingers = glm::normalize(glm::vec3(.55f * s, -.12f, -.85f));
            o.palm = glm::vec3(.12f * s, -1.f, 0.f);
            o.elbow = {.55f * s, 0.f, 1.f};
            break;
        case Hold::Bar:
            o.fingers = glm::normalize(glm::vec3(0.f, -.22f, -1.f));
            o.palm = glm::vec3(0.f, -1.f, 0.f);
            o.elbow = {.7f * s, -.3f, .8f};
            break;
        default: {            // from this side of it, the thumb up, the fingers round its outer side
            glm::vec2 to(at.x - shoulder.x, at.z - shoulder.z);
            to = glm::length(to) > 1e-3f ? glm::normalize(to) : glm::vec2(0.f, -1.f);
            const glm::vec2 round = glm::vec2(-to.y, to.x) * s;
            const glm::vec2 f = glm::normalize(to * .50f + round * .86f), n = glm::normalize(to * .86f - round * .50f);
            o.fingers = {f.x, .10f, f.y};
            o.palm = {n.x, 0.f, n.y};
        }
    }
    o.palm = glm::normalize(o.palm - o.fingers * glm::dot(o.palm, o.fingers) / glm::dot(o.fingers, o.fingers));
    o.grip = at - o.palm * h.radius;
    o.curl = glm::mix(.72f, .15f, h.open);
    return o;
}

}  // namespace handholds
}  // namespace vibe::npc
