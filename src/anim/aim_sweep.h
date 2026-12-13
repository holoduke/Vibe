#pragma once
// THE AIM SWEEP DOWN (2026-12-13, agent "aimdown"; docs/animation/aim_grid.md "Aiming down"). The owner: "when aiming down,
// suddenly the arm position gets in a weird position". One case - a gun, a view, a stance, aimed or at the ready, a yaw -
// is swept in pitch from +60 to -90 degrees in 0.5 degree steps on the real controller, and each step's arms are measured:
// each wrist (the Hand joint), elbow (ForeArm) and palm (AnimDebug::grip_point), the elbow's swivel about the shoulder-wrist
// line, the support hand's place round the fore-end (AnimDebug::l_roll), what the run-time joint limits would take, the
// grid's weight and the barrel off the aim point. The jump per step is what the test [aimgrid] bounds and
// `vibe_animaimgrid aimdown` prints. Standing, each step is held a few frames (the springs settle: a jump is the pose's,
// not time's); walking, one frame a step (30 degrees a second, as a player turns the view) and the arms are measured in
// the chest's frame (the gait's own sway is not a jump).
#include "anim/character_animator.h"
#include "anim/joint_limits.h"

#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <span>
#include <vector>

namespace vibe::anim::aimsweep {

struct Case {
    const char* name = "";
    WeaponDef weapon;
    AnimTuning tuning;
    bool first_person = false, walking = false, aimed = true;
    float yaw = 0.0f;                    // radians, from the body
    glm::vec3 eye_local{0.0f, 1.6f, -0.11f};
    float stand_eye_height = 1.6f;
};

struct Step {
    float pitch = 0.0f;                  // radians
    glm::vec3 wrist[2]{}, elbow[2]{}, palm[2]{};      // model space, or the chest's frame walking
    float bend[2] = { 0, 0 };            // degrees: each elbow (180 straight)
    float swivel[2] = { 0, 0 };          // radians: the elbow round the shoulder-wrist line, from down-and-back (+ out)
    float l_roll = 0.0f, l_roll_best = 0.0f;
    float limit_deg = 0.0f; const char* limit_what = "";
    float grid_w = 0.0f, barrel_deg = 0.0f;
    glm::vec3 butt{}, muzzle{}, head{}, neck{}, rsh{};      // model space (the chest's frame walking)
    std::vector<glm::vec3> all;           // every joint (model space), kept only when asked (run(..., keep_all))
};

struct Jump {                            // the worst step-to-step move of a case
    float cm = 0.0f; float pitch = 0.0f; const char* what = ""; int side = 0;
    float swivel_deg = 0.0f; float swivel_pitch = 0.0f;
};

inline float swivel_of(glm::vec3 s, glm::vec3 e, glm::vec3 w, float side_sign) {
    glm::vec3 a = w - s;
    if (glm::dot(a, a) < 1e-8f) return 0.0f;
    a = glm::normalize(a);
    const glm::vec3 ref = glm::normalize(glm::vec3(0.0f, -1.0f, 1.0f));      // (down and back: an arm never reaches that way, so it never lines up with it)
    glm::vec3 down = ref - a * glm::dot(ref, a);
    if (glm::dot(down, down) < 1e-6f) down = glm::vec3(0, 0, 1) - a * glm::dot(glm::vec3(0, 0, 1), a);
    down = glm::normalize(down);
    const glm::vec3 out = glm::cross(a, down);
    glm::vec3 v = e - s; v -= a * glm::dot(v, a);
    return std::atan2(glm::dot(v, out) * side_sign, glm::dot(v, down));
}

// Sweeps `c` from +60 down to -90 degrees in steps of `step` radians.
inline std::vector<Step> run(const AnimationSet& set, const Case& c, float step = 0.5f * 0.01745329f, bool keep_all = false) {
    CharacterAnimator an(set);
    an.weapon = c.weapon;
    an.tuning = c.tuning;
    const Rig& rig = set.runtime->rig();
    const auto& par = set.runtime->skeleton().parents;
    const float dt = 1.0f / 60.0f;
    glm::vec3 pos(0.0f);
    const glm::vec3 vel = c.walking ? glm::vec3(0.0f, 0.0f, -1.5f) : glm::vec3(0.0f);
    auto input = [&](float pitch) {
        CharacterAnimationInput in;
        in.dt = dt;
        in.position = pos; in.velocity = vel; in.desired_velocity = vel; in.grounded = true;
        in.eye_local = c.eye_local; in.stand_eye_height = c.stand_eye_height;
        in.held = HeldItem::Rifle;
        in.first_person = c.first_person;
        in.aiming = c.aimed;
        in.sight_aim = c.aimed && !c.first_person;
        in.aim_pitch = pitch; in.aim_yaw = c.yaw;
        const glm::vec3 d(std::sin(c.yaw) * std::cos(pitch), std::sin(pitch), -std::cos(c.yaw) * std::cos(pitch));
        // (the crosshair's point: the floor where the view looks down at it, else 30 m out - as the lab and the game)
        const float dist = d.y < -0.02f ? std::min(30.0f, c.eye_local.y / -d.y) : 30.0f;
        in.has_aim_point = true;
        in.aim_point = c.eye_local + d * dist;
        return in;
    };
    const float p0 = 60.0f * 0.01745329f, p1 = -90.0f * 0.01745329f;
    for (int i = 0; i < 90; ++i) { an.update(input(p0)); pos += vel * dt; }
    const int hold = c.walking ? 1 : 10;
    std::vector<Step> out;
    std::vector<glm::quat> R; std::vector<glm::vec3> P; limits::Scratch sc;
    for (float pitch = p0; pitch >= p1 - 1e-5f; pitch -= step) {
        CharacterAnimationInput in;
        for (int h = 0; h < hold; ++h) { in = input(pitch); an.update(in); pos += vel * dt; }
        const auto m = an.model();
        auto at = [&](Role r) { return glm::vec3(m[size_t(rig[r])][3]); };
        glm::mat4 C(1.0f);      // (walking: into the chest's frame)
        if (c.walking) C = glm::inverse(m[size_t(rig[Role::Spine2])]);
        auto loc = [&](glm::vec3 p) { return glm::vec3(C * glm::vec4(p, 1.0f)); };
        Step s;
        s.pitch = pitch;
        for (int side = 0; side < 2; ++side) {
            const glm::vec3 sh = at(side ? Role::RightArm : Role::LeftArm), el = at(side ? Role::RightForeArm : Role::LeftForeArm), wr = at(side ? Role::RightHand : Role::LeftHand);
            s.wrist[side] = loc(wr); s.elbow[side] = loc(el); s.palm[side] = loc(an.debug().grip_point[side]);
            s.swivel[side] = swivel_of(sh, el, wr, side ? 1.0f : -1.0f);
            s.bend[side] = std::acos(std::clamp(glm::dot(glm::normalize(sh - el), glm::normalize(wr - el)), -1.0f, 1.0f)) * 57.29578f;
        }
        if (keep_all) for (const auto& mj : m) s.all.push_back(glm::vec3(mj[3]));
        s.l_roll = an.debug().l_roll; s.l_roll_best = an.debug().l_roll_best;
        s.grid_w = an.aim_grid_weight();
        s.butt = loc(glm::vec3(an.weapon_frame() * glm::vec4(c.weapon.butt, 1.0f))); s.muzzle = loc(an.muzzle_position()); s.head = loc(at(Role::Head)); s.neck = loc(at(Role::Neck)); s.rsh = loc(at(Role::RightArm));
        s.barrel_deg = std::acos(std::clamp(glm::dot(an.muzzle_direction(), glm::normalize(in.aim_point - an.muzzle_position())), -1.0f, 1.0f)) * 57.29578f;
        R.resize(m.size()); P.resize(m.size());
        for (size_t j = 0; j < m.size(); ++j) { R[j] = glm::normalize(glm::quat_cast(glm::mat3(m[j]))); P[j] = glm::vec3(m[j][3]); }
        limits::Stats st;
        limits::clamp_pose(R, P, std::span<const int>(par.data(), par.size()), limits::joints_of(rig), limits::runtime_table(), sc, &st);
        s.limit_deg = st.worst_deg; s.limit_what = st.worst;
        out.push_back(s);
    }
    return out;
}

// The worst step-to-step move of a wrist, an elbow or a palm (cm) and of a swivel (degrees). Only the steps with a pitch in [lo, hi]
// (radians) are counted.
inline Jump worst(const std::vector<Step>& v, float lo = -10.0f, float hi = 10.0f) {
    Jump j;
    for (size_t i = 1; i < v.size(); ++i) {
        if (v[i].pitch < lo || v[i].pitch > hi) continue;
        for (int side = 0; side < 2; ++side) {
            const struct { const char* n; float d; } m[3] = {
                { side ? "R wrist" : "L wrist", glm::distance(v[i].wrist[side], v[i - 1].wrist[side]) },
                { side ? "R elbow" : "L elbow", glm::distance(v[i].elbow[side], v[i - 1].elbow[side]) },
                { side ? "R palm" : "L palm", glm::distance(v[i].palm[side], v[i - 1].palm[side]) } };
            for (const auto& k : m) if (k.d * 100.0f > j.cm) { j.cm = k.d * 100.0f; j.pitch = v[i].pitch; j.what = k.n; j.side = side; }
            float ds = std::abs(v[i].swivel[side] - v[i - 1].swivel[side]);
            ds = std::min(ds, 6.2831853f - ds) * 57.29578f;
            if (ds > j.swivel_deg) { j.swivel_deg = ds; j.swivel_pitch = v[i].pitch; }
        }
    }
    return j;
}

}  // namespace vibe::anim::aimsweep
