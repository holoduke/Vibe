#pragma once
// WHAT FRIENDS DO TOGETHER ON THE BEACH (2026-12-22): the kinds of outing, their places (tools/beach/make_beach.py
// beach_life -> beach.nav), how they look on the wire, and the two GAMES with something in the air: beach volleyball, two
// against two, and a flying disc between two. As the tennis courts' (npc/sports.h): the players and what they play with
// all follow one clock, so that a hand is where the ball is on every machine and nothing but the clock is sent.
//
// A game's clips (assets/character/beach_motion.qanim, made from text with the hands' places given) last kLoop seconds and
// carry their own footwork; beach_paths.inl is the way their root goes and where the hands meet the ball, written from the
// cooked clips by tests/anim/test_beach_motion.cpp (which also holds the two together). The far side plays the same clips half
// a loop later: hitter A passes (T0), setter A sets (T1), hitter A hits (T2) - and half a loop on the ball is with side B.
// Pure: tests/test_beach.cpp [beach][beachlife]. Who goes along: npc_beach_life.cpp.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string_view>
#include <glm/glm.hpp>

#include "npc/npc.h"
#include "npc/sports.h"

namespace vibe::npc::beachlife {

enum Outing : int { Volley, Disc, Ring, Castle, Splash, Bathe, Stroll, kKinds };
constexpr int kMost = 4;

struct Rule {
    std::string_view spot;            // the spots' kind (Volley: the two that begin with it)
    int places, least;                // how many stand together, how many it takes
    bool strangers;                   // others than friends are asked along
    float weight, from, to, fair;     // how often; the hours; the weather it needs (0..1)
    float from_s, to_s;               // seconds it lasts
};
constexpr Rule kRules[kKinds] = {
    { "vball",  4, 4, true,  2.2f,  9.5f, 19.0f, 0.45f, 120.0f, 240.0f },
    { "disc",   2, 2, false, 1.3f,  9.5f, 19.0f, 0.40f,  70.0f, 150.0f },
    { "ring",   4, 2, false, 1.6f,  9.0f, 20.0f, 0.50f, 110.0f, 260.0f },
    { "castle", 2, 2, false, 1.1f, 10.0f, 18.0f, 0.55f,  90.0f, 180.0f },
    { "splash", 3, 2, false, 1.4f, 10.5f, 18.5f, 0.55f,  45.0f,  90.0f },
    { "bathe",  3, 2, false, 1.2f, 10.5f, 18.5f, 0.55f,  60.0f, 130.0f },
    { "stroll", 3, 2, false, 1.1f,  9.0f, 20.0f, 0.40f, 400.0f, 400.0f },      // (ends when they are back)
};
constexpr bool belongs(int kind, std::string_view spot) { return kind == Volley ? spot.starts_with("vball") : spot == kRules[kind].spot; }

constexpr float kWait = 75.0f;                  // whoever has not come by then is not waited for
constexpr int kBusy = 11;                       // with so many of the guests at something, nobody proposes anything more
constexpr float kStrollPace = 1.05f, kTurn = 1.1f;

// ON THE WIRE. A game: Pose::Stand with one of three styles (View::aim the player's base, View::act_t the clock). On the
// sand and in the shallows: Pose::Work with a style of its own (3 .. 5 are the harbour's trades, npc.h).
constexpr uint8_t kHit = 18, kSet = 19, kDisc = 20;
constexpr uint8_t kSplash = 6, kCastle = 7, kCream = 8, kRing = 9;
constexpr bool game(int style) { return style >= kHit && style <= kDisc; }
constexpr bool down(int style) { return style == kCastle || style == kRing; }
constexpr uint8_t style_of(int kind, std::string_view spot) {
    switch (kind) {
    case Volley: return spot == "vball_set" ? kSet : kHit;
    case Disc:   return kDisc;
    case Ring:   return kRing;
    case Castle: return kCastle;
    case Splash: return kSplash;
    default:     return 6;            // (standing in the sea to the chest, talking)
    }
}
constexpr Pose pose_of(int kind) { return kind == Ring || kind == Castle || kind == Splash ? Pose::Work : Pose::Stand; }
// Down on the sand View::act_t is: 0 .. kDown on the way down, then the stay; from kRise on the way up.
constexpr float kDown = 2.4f, kUp = 2.4f, kRise = 9.0f;

// THE GAMES' CLOCK. View::act_t is sports::phase of the world's clock x kClockRate: 12 units a loop, as the tennis courts'.
constexpr float kLoop = 8.0f, kClockRate = sports::loop / kLoop;
inline float wrap(float t) { return t - kLoop * std::floor(t / kLoop); }
inline float side(float yaw) { return std::cos(yaw) > 0.0f ? 1.0f : -1.0f; }
// Where in his clip a player is; the side that faces +z plays half a loop later.
inline float time(float yaw, float phase) { return wrap(phase / kClockRate + (side(yaw) > 0.0f ? 0.0f : 0.5f * kLoop)); }

#include "npc/beach_paths.inl"

// The clip's root at time t: metres to his right, metres forward, and how far he has turned (radians, to the right).
inline glm::vec3 path(int style, float t) {
    const float (&P)[kPathN][3] = kPath[style - kHit];
    const float u = wrap(t) / kLoop * float(kPathN);
    const int i = int(u) % kPathN, j = (i + 1) % kPathN;
    const float f = u - std::floor(u);
    return glm::vec3(P[i][0] + (P[j][0] - P[i][0]) * f, P[i][1] + (P[j][1] - P[i][1]) * f, P[i][2] + (P[j][2] - P[i][2]) * f);
}
inline glm::vec2 root(int style, float t) { return glm::vec2(path(style, t)); }
// From a player's own frame (right, up, forward) at his base to the world's.
inline glm::vec3 from_base(glm::vec3 base, float yaw, glm::vec3 p) {
    const float s = std::sin(yaw), c = std::cos(yaw);
    return base + glm::vec3(c * p.x + s * p.z, p.y, s * p.x - c * p.z);
}
inline glm::vec3 position(glm::vec3 base, float yaw, int style, float phase) {
    const glm::vec2 r = root(style, time(yaw, phase));
    return from_base(base, yaw, glm::vec3(r.x, 0.0f, r.y));
}
inline float heading(float yaw, int style, float phase) { return yaw + path(style, time(yaw, phase)).z; }

// THE BALL. The court (beach.nav): a side's hitter 1.5 m right of the middle and 4.5 m from the net, the setter 1.5 m left
// and 3.5 m. Local: x to the right of the side that faces -z, y up, z toward that side; the net at z = 0.
constexpr float kBall = 0.105f, kNet = 2.43f, kGravity = 9.81f;
constexpr glm::vec2 kHitBase{ 1.5f, 4.5f }, kSetBase{ -1.5f, 3.5f };
inline glm::vec3 court_centre(glm::vec3 base, float yaw, int style) {
    const glm::vec2 b = style == kSet ? kSetBase : kHitBase;
    return from_base(base, yaw, glm::vec3(-b.x, 0.0f, b.y));
}
struct Touch { float t; glm::vec3 p; };
inline Touch touch(int i) {
    const int n = (i % 6 + 6) % 6, k = n % 3;
    const glm::vec3 h = kTouch[k];                      // (right, up, forward of that player's base)
    const glm::vec2 b = k == 1 ? kSetBase : kHitBase;
    glm::vec3 p(b.x + h.x, h.y, b.y - h.z);
    if (n >= 3) { p.x = -p.x; p.z = -p.z; }
    return { kTouchT[k] + (n >= 3 ? 0.5f * kLoop : 0.0f) + kLoop * std::floor(float(i) / 6.0f), p };
}
// The ball at a phase of the clock, in the court's frame: one flight after the other, each from hand to hand.
inline glm::vec3 ball(float phase) {
    float t = wrap(phase / kClockRate);
    if (t < touch(0).t) t += kLoop;
    int i = 0;
    while (i < 5 && t >= touch(i + 1).t) ++i;
    const Touch a = touch(i), b = touch(i + 1);
    const float T = b.t - a.t, x = t - a.t;
    glm::vec3 p = glm::mix(a.p, b.p, x / T);
    p.y += 0.5f * kGravity * x * (T - x);
    return p;
}

// THE DISC between two who stand kDiscApart from each other: thrown at kThrowT of the thrower's clip, caught at kCatchT of
// the other's - in the hand the rest of the time (held: the renderer has the hand). It sails: no parabola, a flat bow.
constexpr float kDiscApart = 11.0f;
constexpr float kDiscFlight = kCatchT - kThrowT - 0.5f * kLoop;
// Of the player at `yaw`: does he hold it now? (between his catch and his throw)
inline bool holds(float t) { t = wrap(t); return t >= kCatchT || t < kThrowT; }
// 0..1 along its flight away from this player, or -1.
inline float flight(float t) { t = wrap(t); return t >= kThrowT && t < kThrowT + kDiscFlight ? (t - kThrowT) / kDiscFlight : -1.0f; }

}  // namespace vibe::npc::beachlife
