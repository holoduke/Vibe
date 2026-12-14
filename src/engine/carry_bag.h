#pragma once
// CARRYING A BAG IN ONE HAND (2026-12-13, agent "duffel"; the story's `act t carry duffel` / `put_down` / `pick_up`:
// game/story_seq.h carry_at). The duffel (tools/props/make_duffel.py -> assets/props/duffel/: its origin on the floor under
// its middle, x along it, y up, its handles' grip 0.415 m up) hangs from the RIGHT hand: the arm nearly straight down at the
// side, a little out from the thigh, the palm towards the leg, the fingers down round the handles - the animator's hold layer
// (anim/hold_layer.cpp) takes the arm there after everything else, so the walk's legs and the free arm's swing stay the
// walk's. The trunk leans kLean away from the weight (CharacterAnimationInput::hold_lean). Putting it down: the knees bend
// (the crouch, deeper than the clips by the eye's drop), the grip goes to the floor spot, the hand lets go, he straightens.
// The bag is drawn from the posed hand while held (story.cpp story_body_after_pose), at its spot when set down.
// All model space of the body (+x right, +y up, -z forward, the model's units).
#include "anim/character_animator.h"

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>

namespace vibe::carry_bag {

constexpr glm::vec3 kGrip{ 0.0f, 0.415f, 0.0f };     // the handles' grip in the bag's frame (duffel.txt `grip`)
constexpr float kLean = 0.05f;                        // radians the trunk leans away (about 2.9 degrees)
constexpr float kOut = 0.20f;                         // the wrist this far out to the side of the shoulder (clear of the thigh)
constexpr float kReach = 0.95f;                       // shoulder to wrist: this share of the arm (the elbow a touch bent)
constexpr float kCrouch = 0.45f;                      // bent fully: the crouch input (under 0.5: the standing takes, see apply)
constexpr float kDrop = 0.80f;                       // bent fully: the eye this much lower than standing (the hips follow)

struct Hold { glm::vec3 grip{0.0f}, fingers{0.0f, -1.0f, 0.0f}, palm{-1.0f, 0.0f, 0.0f}; };

inline float smooth(float a, float b, float x) { const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }

// Where the palm's middle is for a wrist (the hold layer's own rule, anim/hold_layer.cpp: the wrist a palm's length back
// along the fingers and off the surface).
inline glm::vec3 grip_of_wrist(glm::vec3 wrist, const Hold& h, float palm_len) { return wrist + h.fingers * (palm_len * 0.80f) + h.palm * 0.028f; }
inline glm::vec3 wrist_of_grip(glm::vec3 grip, const Hold& h, float palm_len) { return grip - h.fingers * (palm_len * 0.80f) - h.palm * 0.028f; }

// The right hand at the side with the bag: from this body's own rest skeleton (its shoulder and arm's length).
inline Hold side_hold(const anim::AnimationSet& set) {
    Hold h;
    h.fingers = glm::normalize(glm::vec3(-0.12f, -1.0f, -0.10f));
    h.palm = glm::normalize(glm::vec3(-1.0f, 0.0f, 0.0f) - h.fingers * glm::dot(glm::vec3(-1.0f, 0.0f, 0.0f), h.fingers));
    const anim::IAnimationRuntime& rt = *set.runtime;
    const int ua = rt.rig()[anim::Role::RightArm], fa = rt.rig()[anim::Role::RightForeArm], hd = rt.rig()[anim::Role::RightHand];
    glm::vec3 sh(0.18f, 1.42f, 0.0f); float L = 0.56f;
    if (ua >= 0 && fa >= 0 && hd >= 0) {
        const auto& rp = rt.skeleton().rest_pos;
        sh = rp[size_t(ua)];
        L = glm::length(rp[size_t(fa)] - sh) + glm::length(rp[size_t(hd)] - rp[size_t(fa)]);
    }
    const float r = kReach * L;
    const glm::vec3 wrist = sh + glm::vec3(kOut, -std::sqrt(std::max(r * r - kOut * kOut - 0.0049f, 0.01f)), -0.07f);
    h.grip = grip_of_wrist(wrist, h, set.hand[1].ok ? set.hand[1].palm : 0.08f);
    return h;
}

// What a put-down or a pick-up does at u (0 .. 1): how far bent (0 standing .. 1 down), how far the grip is from the carry
// (0) to the floor spot (1), whether the hand holds the bag.
struct Motion { float bend = 0.0f, reach = 0.0f; bool held = true; };
inline Motion put_down(float u) {
    Motion m;
    m.bend = smooth(0.0f, 0.42f, u) * (1.0f - smooth(0.62f, 1.0f, u));
    m.reach = smooth(0.08f, 0.45f, u);
    m.held = u < 0.55f;
    return m;
}
inline Motion pick_up(float u) {
    Motion m;
    m.bend = smooth(0.0f, 0.40f, u) * (1.0f - smooth(0.55f, 1.0f, u));
    m.reach = 1.0f - smooth(0.50f, 0.92f, u);
    m.held = true;                   // (the hand goes to the bag from the start; it is the bag's from `attached`)
    return m;
}
inline bool attached_pick(float u) { return u >= 0.45f; }

// Into the animator's input: the hand on the grip (between the carry and floor_grip by the motion's reach), the lean, the bend.
inline void apply(anim::CharacterAnimationInput& in, const Hold& carry, glm::vec3 floor_grip, const Motion& m, float arm_fore = 0.0f) {
    if (m.held) {
        in.hold_hands = uint8_t(in.hold_hands | 2u);
        in.hold_grip[1] = glm::mix(carry.grip + glm::vec3(0.0f, 0.0f, arm_fore), floor_grip, m.reach);      // (arm_fore: the arm's swing with the stride, below)
        in.hold_fingers[1] = carry.fingers;
        in.hold_palm[1] = carry.palm;
        in.hold_curl[1] = 1.0f;
        in.hold_halflife = 0.15f;
        in.hold_lean = kLean * (1.0f - m.reach);      // (+: to his left, away from the right hand's weight)
    }
    if (m.bend > 1e-3f) {
        // (duffel2: never past half a crouch. At crouch > 0.5 the matcher goes to the crouch takes (Crouched_ID); rising,
        //  its search from that crouched pose found the best standing match in a LaFAN run take (lafan_run1_s2_id00) and
        //  held it 2.7 s after he was up - both forearms forward. Below 0.5 it stays on the standing idle; the depth is the
        //  eye's drop - the knees - and the crouch's own forward bend of the back.)
        in.crouch = kCrouch * m.bend;
        in.eye_local.y = std::min(in.eye_local.y, in.stand_eye_height - kDrop * m.bend);
        in.velocity = in.desired_velocity = glm::vec3(0.0f);
    }
}

// THE ARM'S SWING WITH THE STRIDE (duffel3): the carrying (right) hand goes forward as the left foot does - model-space z
// of the two feet (-z forward), last frame's pose. Metres along z to add to the grip (negative: forward).
constexpr float kArmSwing = 0.15f, kArmSwingMax = 0.045f;
inline float arm_fore(float left_foot_z, float right_foot_z) {
    return std::clamp(kArmSwing * (left_foot_z - right_foot_z), -kArmSwingMax, kArmSwingMax);
}

// THE BAG SWINGS (duffel3; the owner: "the bag is completely level at all times"). A pendulum hung from the handles: its
// body under the grip, tipped by the hand's acceleration, pulled back by gravity, damped - two small angles in the body's
// frame (`fwd`: the bottom forward, `out`: the bottom out to the side, away from the body) and a twist about the vertical,
// driven by the body's turning. No physics engine: a damped spring per angle, stepped in fixed 1/240 s substeps (the same
// result at 30, 60 or 144 frames a second). The inward swing is stopped where the bag's inner edge would reach the leg
// (a capsule kLegOut out from the body's middle line): the bag rests against the leg there, it never goes into it.
constexpr float kPendL = 0.27f;          // the grip to the bag's middle (m): its pendulum length - about one swing a second
constexpr float kZeta = 0.40f;           // damping: a stop's overshoot settles within about 1.5 s
constexpr float kTwistW = 5.0f, kTwistZeta = 0.35f, kTwistGain = 0.35f, kTwistMax = 0.30f;
constexpr float kMaxSwing = 0.45f;       // radians, either way (a hard start, a fall: it does not fly up)
constexpr float kHalfAcross = 0.15f, kBottom = 0.415f, kTopEdge = 0.115f;      // the bag: half its width, the grip over its bottom and over its top
constexpr float kLegOut = 0.19f;         // the leg's outer surface, out from the body's middle line (m)
constexpr float kSubstep = 1.0f / 240.0f;

// (The state is the bag's middle's flat place and velocity in the world and its own yaw, each pulled by a damped spring
//  towards where it would hang at rest - under the grip, the body's yaw - with the grip moved between the last frame's place
//  and this one's within the frame. Driven by the grip's PLACE, not a twice-differenced acceleration: a frame's
//  acceleration lagged it by half a frame, 2 degrees apart between 30 and 144 Hz.)
struct Swing {
    float fwd = 0.0f, out = 0.0f, twist = 0.0f;           // radians, as drawn (from the state below)
    glm::vec2 b{0.0f}, vb{0.0f};                           // the bag's middle, flat (world x, z), and its velocity
    float beta = 0.0f, vbeta = 0.0f;                       // the bag's own yaw and its rate
    glm::vec3 p_prev{0.0f}; float yaw_prev = 0.0f;
    bool seen = false;
    void reset() { *this = Swing{}; }
};
// How far in the bag may swing (radians of `out`, negative) before its inner edge - the bottom's or the top's - touches the
// leg, for a grip `side` metres out from the body's middle line.
inline float inward_limit(float side) {
    // (the inner edge at height d under the grip, tipped by `out`: x = side - kHalfAcross cos + d sin; clear when >= kLegOut)
    auto clear = [&](float o) {
        for (float d : { kTopEdge, kBottom }) if (side - kHalfAcross * std::cos(o) + d * std::sin(o) < kLegOut) return false;
        return true;
    };
    if (!clear(0.0f)) {                                     // (the hand so close in that it would hang in the leg: pushed out off it)
        float a = 0.0f, b = kMaxSwing;
        if (!clear(b)) return b;
        for (int i = 0; i < 24; ++i) { const float m = 0.5f * (a + b); (clear(m) ? b : a) = m; }
        return b;
    }
    float a = -kMaxSwing, b = 0.0f;                         // (a: not clear or the end, b: clear)
    if (clear(a)) return a;
    for (int i = 0; i < 24; ++i) { const float m = 0.5f * (a + b); (clear(m) ? b : a) = m; }
    return b;
}
// One frame: the grip's place (world), the body's yaw, how far out from the body's middle the grip is (m), the frame's dt.
// settle: 0 .. 1, how far the swing is let die (bending to the floor: the bag comes to rest as it goes down).
inline void step(Swing& s, glm::vec3 grip, float yaw, float side, float dt, float settle = 0.0f) {
    const glm::vec2 g(grip.x, grip.z);
    if (!s.seen) { s = Swing{}; s.b = g; s.beta = yaw; s.p_prev = grip; s.yaw_prev = yaw; s.seen = true; return; }
    if (dt <= 1e-5f) return;
    const glm::vec2 g0(s.p_prev.x, s.p_prev.z), vg = (g - g0) / dt;
    const float y0 = s.yaw_prev, dy = std::remainder(yaw - y0, 6.2831853f), vy = dy / dt;
    s.p_prev = grip; s.yaw_prev = yaw;
    const glm::vec2 f(std::sin(yaw), -std::cos(yaw)), r(std::cos(yaw), std::sin(yaw));
    const float w = std::sqrt(9.81f / kPendL), lo = std::sin(inward_limit(side)) * kPendL, hi = std::sin(kMaxSwing) * kPendL;
    const float zeta = kZeta + settle * 2.0f, tz = kTwistZeta + settle * 2.0f;
    float done = 0.0f;
    for (float left = dt; left > 1e-6f; left -= kSubstep) {
        const float h = std::min(kSubstep, left);
        done += h;
        const float k = done / dt;
        const glm::vec2 gs = g0 + (g - g0) * k;               // (the grip within the frame)
        const float ys = y0 + dy * k;
        // (semi-implicit Euler at 240 Hz: pulled to under the grip, damped against the grip's own motion)
        s.vb += h * (-w * w * (s.b - gs) - 2.0f * zeta * w * (s.vb - vg));
        s.b += h * s.vb;
        s.vbeta += h * (-kTwistW * kTwistW * std::remainder(s.beta - ys, 6.2831853f) - 2.0f * tz * kTwistW * (s.vbeta - vy));
        s.beta += h * s.vbeta;
        // (no further than kMaxSwing either way; inward only to the leg: there it rests against it)
        glm::vec2 d = s.b - gs;
        float df = glm::dot(d, f), dr = glm::dot(d, r);
        const float df_c = std::clamp(df, -hi, hi), dr_c = std::clamp(dr, lo, hi);
        if (df_c != df || dr_c != dr) {
            const glm::vec2 rel = s.vb - vg;
            float vf = glm::dot(rel, f), vr = glm::dot(rel, r);
            if (df_c != df && vf * df > 0.0f) vf = 0.0f;
            if (dr_c != dr && vr * dr > 0.0f) vr = 0.0f;
            s.b = gs + f * df_c + r * dr_c; s.vb = vg + f * vf + r * vr;
        }
    }
    if (settle > 0.0f) {      // (bending to the floor: let it die away with the reach)
        const float k = 1.0f - settle;
        s.b = g + (s.b - g) * k; s.vb = vg + (s.vb - vg) * k;
        s.beta = yaw + std::remainder(s.beta - yaw, 6.2831853f) * k; s.vbeta = vy + (s.vbeta - vy) * k;
    }
    const glm::vec2 d = s.b - g;
    s.fwd = std::asin(std::clamp(glm::dot(d, f) / kPendL, -1.0f, 1.0f));
    s.out = std::asin(std::clamp(glm::dot(d, r) / kPendL, -1.0f, 1.0f));
    s.twist = std::clamp(kTwistGain * std::remainder(s.beta - yaw, 6.2831853f), -kTwistMax, kTwistMax);
}

// The bag's frame in the world, swung: its grip at `grip`, its length along the yaw turned by the twist, its bottom tipped
// forward by `fwd` and out by `out` - for the RIGHT hand (out = +x of the body).
inline glm::mat4 bag_frame_swung(glm::vec3 grip, float yaw, const Swing& s) {
    const glm::vec3 f(std::sin(yaw), 0.0f, -std::cos(yaw)), r(std::cos(yaw), 0.0f, std::sin(yaw));
    const glm::mat4 R = glm::mat4_cast(glm::angleAxis(s.fwd, r) * glm::angleAxis(s.out, -f) * glm::angleAxis(-s.twist, glm::vec3(0.0f, 1.0f, 0.0f)));
    const glm::vec3 up(0.0f, 1.0f, 0.0f), z = glm::cross(f, up);
    const glm::mat4 B(glm::vec4(f, 0.0f), glm::vec4(up, 0.0f), glm::vec4(z, 0.0f), glm::vec4(0.0f, 0.0f, 0.0f, 1.0f));
    const glm::mat4 M = R * B;
    return glm::translate(glm::mat4(1.0f), grip) * M * glm::translate(glm::mat4(1.0f), -kGrip);
}
// Where the bag's bottom middle is, swung (tests: hanging, the leg).
inline glm::vec3 bag_point(glm::vec3 grip, float yaw, const Swing& s, glm::vec3 local) { return glm::vec3(bag_frame_swung(grip, yaw, s) * glm::vec4(local, 1.0f)); }

// The bag's frame in the world: its grip at `grip`, hanging upright, its length along the yaw (0 looks down -z).
inline glm::mat4 bag_frame(glm::vec3 grip, float yaw) {
    const glm::vec3 f(std::sin(yaw), 0.0f, -std::cos(yaw)), up(0.0f, 1.0f, 0.0f), z = glm::cross(f, up);
    return glm::mat4(glm::vec4(f, 0.0f), glm::vec4(up, 0.0f), glm::vec4(z, 0.0f), glm::vec4(grip - kGrip, 1.0f));
}
// ... standing on the floor at `base` (its bottom's middle)
inline glm::mat4 bag_on_floor(glm::vec3 base, float yaw) { return bag_frame(base + kGrip, yaw); }

}  // namespace vibe::carry_bag
