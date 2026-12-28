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
