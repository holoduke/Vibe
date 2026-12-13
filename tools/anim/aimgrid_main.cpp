// vibe_animaimgrid: the aim pose grid without the game (2026-12-12, agent "aimgrid"; docs/animation/aim_grid.md).
//
//   vibe_animaimgrid skeleton <asset.qanim> <out.json>
//       the player's skeleton (names, parents, rest positions, roles) for tools/anim/aim_grid.py - the Blender script that
//       authors the nine poses on it and writes src/anim/aim_grid_data.inc
//   vibe_animaimgrid hold <asset.qanim> <assets folder>
//       the hold test's bodies and guns (tests/anim/test_animator.cpp [hold]) as drawn: each wrist's bend, the worst per kind
//   vibe_animaimgrid sweep <asset.qanim>
//       the animation lab's aim_sweep without the game: the largest change of a joint's velocity per frame, with and without the grid
//   vibe_animaimgrid check <asset.qanim> <out_prefix>
//       the real controller (CharacterAnimator) standing, a rifle shouldered and aimed at each of the nine cells and a few
//       angles between and beyond, with the grid (aim_grid 1) and without it (0): numbers (the barrel off the aim point,
//       the butt from the shoulder, the eye off the line of sight, what the joint limits would still take away, the trunk's
//       and the head's share of the aim) and stick figures - <prefix>_{side,front,over}.png with the grid,
//       <prefix>_before_{side,front,over}.png without, <prefix>_between.png (angles between the cells, three views each).
//       With the grid, the same aim without it is drawn in light grey under the figure.
//       In each 3 x 3 sheet the rows are pitch +60 (top), 0, -60 and the columns yaw -60 (left), 0, +60 (right).
//   vibe_animaimgrid pistol <asset.qanim> <out_prefix>
//       the service pistol (anim/pistol_hold.h) on the same controller (2026-12-13, agent "pistol"): the pistol aim grid's nine
//       cells with and without it (<prefix>_{side,front,over}.png, <prefix>_before_*.png), the low ready, the hold over walk
//       and idle ACTION CLIPS with CharacterAnimationInput::arms_over_clip and without (wrist to grip; <prefix>_clip_<name>.png:
//       rows without / at the ready / aimed), the draw and the holstering (<prefix>_draw.png) and the reload (<prefix>_reload.png).
//   vibe_animaimgrid aimdown <asset.qanim>
//       the view swept +60 .. -90 in 0.5 degree steps for every gun, view, stance and readiness at yaw -60 / 0 / +60
//       (2026-12-13, agent "aimdown"; anim/aim_sweep.h): per case the largest step of a wrist, elbow or palm. AIMDOWN_CASE=<case>
//       every step; AIMDOWN_DUMP=<pitch> with it: every joint that moved over 1 cm there; AIMDOWN_LINE=<down>,<knee>,
//       AIMDOWN_NOBORE, AIMDOWN_FACE / _WELD / _SETTLE / _PDOWN=<value>: tuning to try.
//   vibe_animaimgrid reload <asset.qanim> <out_prefix>
//       the reload of the MR-7 and the pistol, third and first person (2026-12-13, agent "reload"): the phases, the support
//       palm's distances to the magazine, the pouch and the bolt; <prefix>_reload.png (side), <prefix>_reload_over.png.
#define _CRT_SECURE_NO_WARNINGS        // (fopen)
#include "anim/aim_grid.h"
#include "anim/aim_sweep.h"
#include "anim/asset.h"
#include "anim/character_animator.h"
#include "anim/joint_limits.h"
#include "anim/pistol_hold.h"
#include "anim/shoulder_girdle.h"
#include "engine/hold_probe.h"
#include "game/player.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

using namespace vibe;
using namespace vibe::anim;

namespace {

constexpr float kDeg = 57.29578f;

int skeleton_main(int, char** argv) {
    AnimAsset a;
    std::string why;
    if (!a.load(argv[2], &why)) { std::fprintf(stderr, "%s: %s\n", argv[2], why.c_str()); return 1; }
    const SkeletonDef& s = a.skeleton;
    const Rig rig = make_rig(s);
    FILE* f = std::fopen(argv[3], "wb");
    if (!f) { std::fprintf(stderr, "cannot write %s\n", argv[3]); return 1; }
    std::fprintf(f, "{\n  \"joints\": [\n");
    for (int j = 0; j < s.size(); ++j) {
        const glm::vec3 p = s.rest_pos[size_t(j)], t = size_t(j) < s.rest_tail.size() ? s.rest_tail[size_t(j)] : p;
        std::fprintf(f, "    {\"name\": \"%s\", \"parent\": %d, \"pos\": [%.6f, %.6f, %.6f], \"tail\": [%.6f, %.6f, %.6f]}%s\n", s.names[size_t(j)].c_str(),
                     s.parents[size_t(j)], double(p.x), double(p.y), double(p.z), double(t.x), double(t.y), double(t.z), j + 1 < s.size() ? "," : "");
    }
    std::fprintf(f, "  ],\n  \"roles\": {");
    for (int r = 0; r < int(Role::Count); ++r) std::fprintf(f, "%s\"%s\": %d", r ? ", " : "", role_name(Role(r)), rig[Role(r)]);
    std::fprintf(f, "}\n}\n");
    std::fclose(f);
    std::printf("%d joints -> %s\n", s.size(), argv[3]);
    return 0;
}

// ---------------------------------------------------------------------------------------------------------------------
struct Shot {
    std::vector<glm::vec3> P;          // joints, model space
    glm::vec3 butt{}, muzzle{}, dir{}, aim{}, eye{};
    float barrel_deg = 0, butt_cm = 0, eye_cm = 0, limit_deg = 0; const char* limit_what = "";
    float trunk_pitch = 0, trunk_yaw = 0, head_pitch = 0, head_yaw = 0;   // degrees: the chest against the hips, the head against the chest
    float grid_w = 0, eye_side = 0, eye_up = 0;
    float clav_up[2] = { 0, 0 }, clav_fwd[2] = { 0, 0 };   // degrees each collarbone is lifted / brought forward from rest, in the chest's frame
    float eye_over_shoulder = 0;                          // cm the right eye is over the right shoulder joint, along the chest's up
    float lift[2] = { 0, 0 };                             // degrees arms() lifted each collarbone over the pose's own (AnimDebug::clav_e0)
    float head_stage[5] = { 0, 0, 0, 0, 0 };             // (AnimDebug::head_stage)
    float face_world = 0, chest_world = 0;                // degrees: the head's and the chest's forward against the horizontal (+ up)
    float wtwist[2] = { 0, 0 }, wbend[2] = { 0, 0 };      // degrees: each hand's twist about the forearm and its bend, against the forearm
    float wg[2] = { 0, 0 };                               // m: each wrist joint from its grip point on the gun (left, right) - VIBE_LOG_NPC_HOLD's number
    float elbow[2] = { 0, 0 };                            // degrees: each elbow's angle (180: the arm straight)
};

Shot capture(const AnimationSet& set, const CharacterAnimator& an, glm::vec3 aim_point);

Shot aim_at(const AnimationSet& set, float pitch, float yaw, float grid) {
    CharacterAnimator an(set);
    an.tuning.aim_grid = grid;
    an.tuning.debug_head = true;
    if (std::getenv("AIMGRID_OLD")) { an.tuning.clav_lift_max = -1.0f; an.tuning.stock_weld = 0.0f; an.tuning.arm_settle = 0.0f; }
    if (const char* w = std::getenv("AIMGRID_WELD")) an.tuning.stock_weld = float(std::atof(w));      // (to try a weld)
    if (const char* w = std::getenv("AIMGRID_FACE")) an.tuning.face_below_line = float(std::atof(w));
    if (const char* w = std::getenv("AIMGRID_POCKETY")) an.weapon.shoulder_pocket.y = float(std::atof(w));
    if (std::getenv("AIMGRID_NOBORE")) an.tuning.bore_to_point = 0.0f;                               // (as before aimgrid3)      // (as before aimgrid2)
    {   // the third-person weapon style (tps.cpp tps_weapon_style)
        WeaponDef& w = an.weapon;
        w.ready_shift = glm::vec3(0.0f, -0.20f, -0.08f); w.ready_pitch = -0.52f; w.ready_yaw = 0.22f;
        w.hip_fire_hold = 0.4f; w.recoil_duration = 0.12f; w.eye_relief = 0.09f;
    }
    const float dt = 1.0f / 60.0f;
    CharacterAnimationInput in;
    for (int i = 0; i < 90; ++i) {
        in = CharacterAnimationInput{};
        in.dt = dt;
        in.eye_local = glm::vec3(0.0f, 0.9f + game::Player{}.eye_offset_y(), -0.11f) / game::Player::kBodyScale;
        in.stand_eye_height = game::Player::kBodyEyeHeight;
        in.first_person = false;
        in.sight_aim = true;
        in.aiming = true;
        in.aim_pitch = pitch;
        in.aim_yaw = yaw;
        const glm::vec3 d(std::sin(yaw) * std::cos(pitch), std::sin(pitch), -std::cos(yaw) * std::cos(pitch));
        in.has_aim_point = true;
        in.aim_point = in.eye_local + d * 30.0f;
        an.update(in);
    }
    return capture(set, an, in.aim_point);
}

// What a pose is, measured (and its joints, for the sheets).
Shot capture(const AnimationSet& set, const CharacterAnimator& an, glm::vec3 aim_point) {
    Shot s;
    const auto m = an.model();
    s.P.resize(m.size());
    for (size_t j = 0; j < m.size(); ++j) s.P[j] = glm::vec3(m[j][3]);
    const glm::mat4& W = an.weapon_frame();
    s.butt = glm::vec3(W * glm::vec4(an.weapon.butt, 1.0f));
    s.muzzle = an.muzzle_position();
    s.dir = an.muzzle_direction();
    s.aim = aim_point;
    const Rig& rig = set.runtime->rig();
    s.eye = set.face.eye[1] >= 0 ? s.P[size_t(set.face.eye[1])] : s.P[size_t(rig[Role::Head])];
    s.barrel_deg = std::acos(std::clamp(glm::dot(s.dir, glm::normalize(s.aim - s.muzzle)), -1.0f, 1.0f)) * kDeg;
    s.butt_cm = an.butt_to_shoulder() * 100.0f;
    s.eye_cm = an.eye_off_sight_line() * 100.0f; s.eye_side = an.eye_off_side() * 100.0f; s.eye_up = an.eye_off_up() * 100.0f;
    s.grid_w = an.aim_grid_weight();
    // what the run-time joint limits would still take away (player_body.cpp does this last on the drawn pose)
    {
        std::vector<glm::quat> R(m.size());
        std::vector<glm::vec3> P = s.P;
        for (size_t j = 0; j < m.size(); ++j) R[j] = glm::normalize(glm::quat_cast(glm::mat3(m[j])));
        limits::Scratch sc;
        limits::Stats st;
        const auto& par = set.runtime->skeleton().parents;
        limits::clamp_pose(R, P, std::span<const int>(par.data(), par.size()), limits::joints_of(rig), limits::runtime_table(), sc, &st);
        s.limit_deg = st.worst_deg; s.limit_what = st.worst;
    }
    auto rot = [&](Role r) { return glm::normalize(glm::quat_cast(glm::mat3(m[size_t(rig[r])]))); };
    float y, p, r;
    limits::to_ypr(glm::inverse(rot(Role::Hips)) * rot(Role::Spine2), y, p, r);
    s.trunk_yaw = y * kDeg; s.trunk_pitch = p * kDeg;
    limits::to_ypr(glm::inverse(rot(Role::Spine2)) * rot(Role::Head), y, p, r);
    s.head_yaw = y * kDeg; s.head_pitch = p * kDeg;
    {
        const glm::quat C = glm::inverse(rot(Role::Spine2));
        const SkeletonDef& sk = set.runtime->skeleton();
        for (int side = 0; side < 2; ++side) {
            const int c = rig[side ? Role::RightShoulder : Role::LeftShoulder], u = rig[side ? Role::RightArm : Role::LeftArm];
            const glm::vec3 v = C * (s.P[size_t(u)] - s.P[size_t(c)]), v0 = sk.rest_pos[size_t(u)] - sk.rest_pos[size_t(c)];
            auto el = [](glm::vec3 a) { return std::atan2(a.y, std::sqrt(a.x * a.x + a.z * a.z)) * kDeg; };
            auto fw = [](glm::vec3 a) { return std::atan2(-a.z, std::abs(a.x)) * kDeg; };
            s.clav_up[side] = el(v) - el(v0); s.clav_fwd[side] = fw(v) - fw(v0);
        }
        s.eye_over_shoulder = glm::dot(s.eye - s.P[size_t(rig[Role::RightArm])], glm::normalize(rot(Role::Spine2) * glm::vec3(0, 1, 0))) * 100.0f;
        for (int side = 0; side < 2; ++side) {
            const int c = rig[side ? Role::RightShoulder : Role::LeftShoulder], u = rig[side ? Role::RightArm : Role::LeftArm];
            for (int k = 0; k < 5; ++k) s.head_stage[k] = an.debug().head_stage[k];
            { const glm::vec3 hf = rot(Role::Head) * glm::vec3(0.0f, 0.0f, -1.0f), cf = rot(Role::Spine2) * glm::vec3(0.0f, 0.0f, -1.0f); s.face_world = std::asin(std::clamp(hf.y, -1.0f, 1.0f)) * kDeg; s.chest_world = std::asin(std::clamp(cf.y, -1.0f, 1.0f)) * kDeg; }
            s.lift[side] = (girdle::elevation(s.P[size_t(u)] - s.P[size_t(c)]) - an.debug().clav_e0[side]) * kDeg;
            const int f = rig[side ? Role::RightForeArm : Role::LeftForeArm], h = rig[side ? Role::RightHand : Role::LeftHand];
            const glm::quat Rf = glm::normalize(glm::quat_cast(glm::mat3(m[size_t(f)]))), Rh = glm::normalize(glm::quat_cast(glm::mat3(m[size_t(h)])));
            const glm::vec3 a = glm::normalize(glm::inverse(Rf) * (s.P[size_t(h)] - s.P[size_t(f)]));
            glm::quat q = glm::inverse(Rf) * Rh;
            if (q.w < 0.0f) q = -q;
            const float tw = 2.0f * std::atan2(glm::dot(glm::vec3(q.x, q.y, q.z), a), q.w);
            const glm::quat sw = q * glm::inverse(glm::angleAxis(tw, a));
            s.wtwist[side] = tw * kDeg;
            s.wbend[side] = 2.0f * std::acos(std::clamp(std::abs(sw.w), 0.0f, 1.0f)) * kDeg;
            const int ua = rig[side ? Role::RightArm : Role::LeftArm];
            s.wg[side] = glm::distance(s.P[size_t(h)], glm::vec3(an.weapon_frame() * glm::vec4(side ? an.weapon.grip_r : an.weapon.grip_l, 1.0f)));
            s.elbow[side] = std::acos(std::clamp(glm::dot(glm::normalize(s.P[size_t(ua)] - s.P[size_t(f)]), glm::normalize(s.P[size_t(h)] - s.P[size_t(f)])), -1.0f, 1.0f)) * kDeg;
        }
    }
    return s;
}

// ---------------------------------------------------------------------------------------------------------------------
struct Canvas {
    int W, H; std::vector<uint8_t> px;
    Canvas(int w, int h) : W(w), H(h), px(size_t(w) * size_t(h) * 3, 0) { for (size_t i = 0; i < px.size(); i += 3) { px[i] = 246; px[i + 1] = 244; px[i + 2] = 238; } }
    void put(int x, int y, const uint8_t* c) { if (x < 0 || y < 0 || x >= W || y >= H) return; uint8_t* p = &px[(size_t(y) * size_t(W) + size_t(x)) * 3]; p[0] = c[0]; p[1] = c[1]; p[2] = c[2]; }
    void line(float x0, float y0, float x1, float y1, const uint8_t* c, int th, int x_lo, int x_hi, int y_lo, int y_hi) {
        const int n = int(std::max(std::fabs(x1 - x0), std::fabs(y1 - y0))) + 1;
        if (n > 4000) return;
        for (int i = 0; i <= n; ++i) {
            const float t = float(i) / float(n);
            const int x = int(x0 + (x1 - x0) * t), y = int(y0 + (y1 - y0) * t);
            for (int a = -th; a <= th; ++a) for (int b = -th; b <= th; ++b)
                if (x + a >= x_lo && x + a < x_hi && y + b >= y_lo && y + b < y_hi) put(x + a, y + b, c);
        }
    }
};
const uint8_t kL[3] = { 40, 90, 200 }, kR[3] = { 200, 50, 40 }, kC[3] = { 40, 40, 40 }, kGun[3] = { 20, 20, 20 }, kAim[3] = { 40, 160, 60 },
              kTo[3] = { 230, 140, 20 }, kFloor[3] = { 160, 150, 130 }, kFrame[3] = { 210, 205, 195 };

// One panel: view 0 side (from the right), 1 front, 2 over the right shoulder along the aim.
void panel(Canvas& cv, int x0, int y0, int pw, int ph, const Shot& s, const SkeletonDef& sk, const std::vector<char>& skip, int view, float pitch, float yaw, const Shot* ghost = nullptr) {
    const glm::vec3 d(std::sin(yaw) * std::cos(pitch), std::sin(pitch), -std::cos(yaw) * std::cos(pitch));
    glm::vec3 r = glm::cross(d, glm::vec3(0, 1, 0));
    r = glm::length(r) > 1e-4f ? glm::normalize(r) : glm::vec3(1, 0, 0);
    const glm::vec3 u = glm::cross(r, d);
    const glm::vec3 cam = s.eye - d * 1.3f + r * 0.45f + u * 0.12f;
    const glm::mat4 Vw = glm::lookAt(cam, s.eye + d * 0.6f - u * 0.25f, glm::vec3(0, 1, 0));
    auto proj = [&](glm::vec3 p, float& X, float& Y) {
        if (view == 2) {
            const glm::vec3 v(Vw * glm::vec4(p, 1.0f));
            const float z = std::max(-v.z, 0.05f), f = float(pw) * 0.75f;
            X = float(x0) + 0.5f * float(pw) + f * v.x / z;
            Y = float(y0) + 0.5f * float(ph) - f * v.y / z;
            return;
        }
        const float sc = float(ph) / 2.3f;
        const float h = view == 0 ? p.z : -p.x;
        X = float(x0) + 0.5f * float(pw) + h * sc;
        Y = float(y0 + ph) - 12.0f - p.y * sc;
    };
    auto seg = [&](glm::vec3 a, glm::vec3 b, const uint8_t* c, int th) {
        float ax, ay, bx, by;
        proj(a, ax, ay); proj(b, bx, by);
        cv.line(ax, ay, bx, by, c, th, x0, x0 + pw, y0, y0 + ph);
    };
    if (view < 2) seg(glm::vec3(-0.5f, 0, -0.5f), glm::vec3(0.5f, 0, 0.5f), kFloor, 0);
    else for (int i = -3; i <= 3; ++i) { seg(glm::vec3(float(i) * 0.5f, 0, -3), glm::vec3(float(i) * 0.5f, 0, 2), kFloor, 0); seg(glm::vec3(-1.5f, 0, float(i) * 0.5f - 0.5f), glm::vec3(1.5f, 0, float(i) * 0.5f - 0.5f), kFloor, 0); }
    if (ghost) {           // (the same aim without the grid, light grey under it)
        static const uint8_t kGhost[3] = { 190, 186, 178 };
        for (int j = 0; j < sk.size(); ++j) {
            const int pa = sk.parents[size_t(j)];
            if (pa <= 0 || skip[size_t(j)] || skip[size_t(pa)]) continue;
            seg(ghost->P[size_t(pa)], ghost->P[size_t(j)], kGhost, 1);
        }
        seg(ghost->butt, ghost->muzzle, kGhost, 2);
    }
    // the line to the aim point (orange) under the bore's own line (green): one covers the other when the barrel is on it
    seg(s.muzzle, s.muzzle + glm::normalize(s.aim - s.muzzle) * 1.2f, kTo, 1);
    seg(s.muzzle, s.muzzle + s.dir * 1.2f, kAim, 0);
    for (int j = 0; j < sk.size(); ++j) {
        const int pa = sk.parents[size_t(j)];
        if (pa <= 0 || skip[size_t(j)] || skip[size_t(pa)]) continue;
        const std::string& n = sk.names[size_t(j)];
        const uint8_t* c = n.rfind("Left", 0) == 0 ? kL : n.rfind("Right", 0) == 0 ? kR : kC;
        seg(s.P[size_t(pa)], s.P[size_t(j)], c, 1);
    }
    seg(s.butt, s.muzzle, kGun, 2);
    // the eye: a small cross
    float ex, ey; proj(s.eye, ex, ey);
    cv.line(ex - 4, ey, ex + 4, ey, kAim, 0, x0, x0 + pw, y0, y0 + ph);
    cv.line(ex, ey - 4, ex, ey + 4, kAim, 0, x0, x0 + pw, y0, y0 + ph);
    cv.line(float(x0), float(y0), float(x0 + pw - 1), float(y0), kFrame, 0, 0, cv.W, 0, cv.H);
    cv.line(float(x0), float(y0), float(x0), float(y0 + ph - 1), kFrame, 0, 0, cv.W, 0, cv.H);
}

void row_out(const char* what, float pitch, float yaw, const Shot& s) {
    std::printf("| %s | %+.0f | %+.0f | %.2f | %.1f | %.1f (%+.1f, %+.1f) | %.1f %s | %+.0f / %+.0f | %+.0f / %+.0f | %+.0f, %+.0f / %+.0f, %+.0f | %.1f |\n", what, double(pitch * kDeg),
                double(yaw * kDeg), double(s.barrel_deg), double(s.butt_cm), double(s.eye_cm), double(s.eye_side), double(s.eye_up), double(s.limit_deg), s.limit_what, double(s.trunk_pitch),
                double(s.trunk_yaw), double(s.head_pitch), double(s.head_yaw), double(s.clav_up[0]), double(s.clav_fwd[0]), double(s.clav_up[1]),
                double(s.clav_fwd[1]), double(s.eye_over_shoulder));
    std::printf("|   | | | collarbone lift by arms(): L %+.0f R %+.0f | wrist L twist %+.0f bend %.0f, R twist %+.0f bend %.0f | | | | | | |\n", double(s.lift[0]), double(s.lift[1]),
                double(s.wtwist[0]), double(s.wbend[0]), double(s.wtwist[1]), double(s.wbend[1]));
    std::printf("|   | | | head on the chest (deg, + up): clip %+.0f, + captured aim %+.0f, + upper body %+.0f, + shouldered %+.0f, handed on %+.0f; the face %+.0f and the chest %+.0f against the horizontal | | | | | | | |\n",
                double(s.head_stage[0]), double(s.head_stage[1]), double(s.head_stage[2]), double(s.head_stage[3]), double(s.head_stage[4]), double(s.face_world), double(s.chest_world));
}

int check_main(int, char** argv) {
    AnimationSet set;
    std::string why;
    if (!set.load(argv[2], &why)) { std::fprintf(stderr, "%s: %s\n", argv[2], why.c_str()); return 1; }
    const std::string prefix = argv[3];
    const SkeletonDef& sk = set.runtime->skeleton();
    std::vector<char> skip(size_t(sk.size()), 0);
    for (int j = 0; j < sk.size(); ++j)
        for (const char* s : { "Index", "Middle", "Ring", "Pinky", "Thumb", "Lid", "Eye", "Brow", "Jaw", "Tongue", "Teeth" })
            if (sk.names[size_t(j)].find(s) != std::string::npos) skip[size_t(j)] = 1;
    const float g60 = aimgrid::kPitchMax;
    std::printf("| grid | pitch | yaw | barrel off aim (deg) | butt to pocket (cm) | eye off sight line (cm: right, up) | joint limits would take (deg) | trunk pitch / yaw (deg) | head on chest pitch / yaw (deg) | collarbones L / R up, fwd (deg) | eye over R shoulder (cm) |\n|---|---:|---:|---:|---:|---:|---|---|---|---|---:|\n");
    const int pw = 320, ph = 320;
    std::vector<Shot> before(9);
    for (int g = 0; g < 2; ++g) {
        Canvas cv[3] = { Canvas(pw * 3, ph * 3), Canvas(pw * 3, ph * 3), Canvas(pw * 3, ph * 3) };
        for (int row = 0; row < 3; ++row)
            for (int col = 0; col < 3; ++col) {
                const float pitch = g60 * float(1 - row), yaw = g60 * float(col - 1);
                const Shot s = aim_at(set, pitch, yaw, float(g));
                row_out(g ? "on" : "off", pitch, yaw, s);
                if (!g) before[size_t(row * 3 + col)] = s;
                for (int v = 0; v < 3; ++v) panel(cv[v], col * pw, row * ph, pw, ph, s, sk, skip, v, pitch, yaw, g ? &before[size_t(row * 3 + col)] : nullptr);
            }
        const char* names[3] = { "side", "front", "over" };
        for (int v = 0; v < 3; ++v) {
            const std::string out = prefix + (g ? "_" : "_before_") + names[v] + ".png";
            if (!stbi_write_png(out.c_str(), cv[v].W, cv[v].H, 3, cv[v].px.data(), cv[v].W * 3)) std::fprintf(stderr, "could not write %s\n", out.c_str());
        }
    }
    // between the cells and beyond them (the procedural spine's part), with the grid: one row each, side / front / over
    const float between[][2] = { { 30, 30 }, { -30, -45 }, { 45, -20 }, { -45, 50 }, { 75, 0 }, { -68, 20 } };
    const int nb = int(sizeof between / sizeof between[0]);
    Canvas cb(pw * 3, ph * nb);
    for (int i = 0; i < nb; ++i) {
        const float pitch = between[i][0] / kDeg, yaw = between[i][1] / kDeg;
        const Shot s = aim_at(set, pitch, yaw, 1.0f);
        row_out("on (between)", pitch, yaw, s);
        const Shot s0 = aim_at(set, pitch, yaw, 0.0f);
        for (int v = 0; v < 3; ++v) panel(cb, v * pw, i * ph, pw, ph, s, sk, skip, v, pitch, yaw, &s0);
    }
    const std::string out = prefix + "_between.png";
    if (!stbi_write_png(out.c_str(), cb.W, cb.H, 3, cb.px.data(), cb.W * 3)) std::fprintf(stderr, "could not write %s\n", out.c_str());
    return 0;
}

// The animation lab's aim_sweep offline (src/game/animlab_script.h): standing, aimed, pitch -60 .. +60 in 3 s, back in 1.5,
// then yaw 0 .. -90 .. +90 .. 0 (the hips take what is past 63 degrees, as tps.cpp turns them in place). Per frame the
// largest change of a joint's velocity (gait_metrics.h pop: the second difference in model space, cm at 60 Hz); every
// frame over 4 cm is printed with the joint and the aim.
int sweep_main(int, char** argv) {
    AnimationSet set;
    std::string why;
    if (!set.load(argv[2], &why)) { std::fprintf(stderr, "%s: %s\n", argv[2], why.c_str()); return 1; }
    const Rig& rig = set.runtime->rig();
    const Role watch[] = { Role::Spine1, Role::Spine2, Role::Neck, Role::Head, Role::LeftShoulder, Role::RightShoulder, Role::LeftArm, Role::RightArm,
                           Role::LeftForeArm, Role::RightForeArm, Role::LeftHand, Role::RightHand };
    for (int g = 0; g < 2; ++g) {
        CharacterAnimator an(set);
        an.tuning.aim_grid = float(g);
        if (std::getenv("AIMGRID_OLD")) { an.tuning.clav_lift_max = -1.0f; an.tuning.stock_weld = 0.0f; an.tuning.arm_settle = 0.0f; }
    if (const char* w = std::getenv("AIMGRID_WELD")) an.tuning.stock_weld = float(std::atof(w));      // (to try a weld)
    if (std::getenv("AIMGRID_NOBORE")) an.tuning.bore_to_point = 0.0f;                               // (as before aimgrid3)
        WeaponDef& w = an.weapon;
        w.ready_shift = glm::vec3(0.0f, -0.20f, -0.08f); w.ready_pitch = -0.52f; w.ready_yaw = 0.22f;
        w.hip_fire_hold = 0.4f; w.recoil_duration = 0.12f; w.eye_relief = 0.09f;
        const float dt = 1.0f / 60.0f;
        std::vector<glm::vec3> p0, p1;
        float worst = 0.0f; const char* wj = ""; float wt = 0.0f;
        float bsum = 0.0f, bworst = 0.0f, bt = 0.0f; int bn = 0;      // (the barrel against the way to the aim point, degrees)
        int n = 0;
        float sp = 0.0f, spv = 0.0f, sy = 0.0f, syv = 0.0f;      // (the aim through tps.cpp's springs, 0.035 s)
        for (float t = 0.0f; t < 14.0f; t += dt) {
            float pitch = 0.0f, yaw = 0.0f;
            const float k = 0.01745329f;
            if (t < 0.5f) {}
            else if (t < 1.0f) { if (!std::getenv("AIMGRID_SNAP")) pitch = -60.0f * (t - 0.5f) / 0.5f * k; }      // (the lab script eases into the sweep since aimgrid2; AIMGRID_SNAP=1: the jump it had)
            else if (t < 4.0f) pitch = (-60.0f + 120.0f * (t - 1.0f) / 3.0f) * k;
            else if (t < 5.5f) pitch = (60.0f - 60.0f * (t - 4.0f) / 1.5f) * k;
            else if (t < 7.5f) yaw = (-90.0f * (t - 5.5f) / 2.0f) * k;
            else if (t < 11.5f) yaw = (-90.0f + 180.0f * (t - 7.5f) / 4.0f) * k;
            else if (t < 13.5f) yaw = (90.0f - 90.0f * (t - 11.5f) / 2.0f) * k;
            spring_to(sp, spv, pitch, 0.035f, dt); spring_to(sy, syv, yaw, 0.035f, dt);
            if (!std::getenv("AIMGRID_NOSPRING")) { pitch = sp; yaw = sy; }
            CharacterAnimationInput in;
            in.dt = dt;
            in.eye_local = glm::vec3(0.0f, 0.9f + game::Player{}.eye_offset_y(), -0.11f) / game::Player::kBodyScale;
            in.stand_eye_height = game::Player::kBodyEyeHeight;
            in.first_person = false; in.sight_aim = true; in.aiming = true;
            in.aim_pitch = pitch;
            in.aim_yaw = std::clamp(yaw, -1.1f, 1.1f);
            in.facing_yaw = 0.0f;
            const glm::vec3 d(std::sin(in.aim_yaw) * std::cos(pitch), std::sin(pitch), -std::cos(in.aim_yaw) * std::cos(pitch));
            in.has_aim_point = true;
            // (the crosshair's point as the lab has it: the floor where the view looks down at it, else 30 m out; AIMGRID_FAR=1: always 30 m)
            const float dist = d.y < -0.02f && !std::getenv("AIMGRID_FAR") ? std::min(30.0f, in.eye_local.y / -d.y) : 30.0f;
            in.aim_point = in.eye_local + d * dist;
            an.update(in);
            const auto m = an.model();
            if (t > 1.0f) {
                const float be = std::acos(std::clamp(glm::dot(an.muzzle_direction(), glm::normalize(in.aim_point - an.muzzle_position())), -1.0f, 1.0f)) * 57.29578f;
                bsum += be; ++bn;
                if (be > bworst) { bworst = be; bt = t; }
                if (be > 1.0f && std::getenv("AIMGRID_TRACE")) std::printf("  grid %d  t %.2f  pitch %+.1f yaw %+.1f  barrel off %.2f deg, aim point %.2f m out, sight %.2f\n", g, double(t), double(pitch / k), double(yaw / k), double(be), double(dist), double(an.sight_weight()));
            }
            std::vector<glm::vec3> p;
            for (Role r : watch) p.push_back(glm::vec3(m[size_t(rig[r])][3]));
            if (n >= 2 && t > 0.6f)
                for (size_t i = 0; i < p.size(); ++i) {
                    const float pop = glm::length(p[i] - 2.0f * p1[i] + p0[i]) * 100.0f;
                    if (pop > 8.0f) std::printf("  grid %d  t %.2f  pitch %+.0f yaw %+.0f  %s %.1f cm\n", g, double(t), double(pitch / k), double(yaw / k), role_name(watch[i]), double(pop));
                    if (pop > worst) { worst = pop; wj = role_name(watch[i]); wt = t; }
                }
            p0 = p1; p1 = p; ++n;
        }
        std::printf("grid %d: worst pop %.1f cm (%s at %.2f s)\n", g, double(worst), wj, double(wt));
        std::printf("grid %d: barrel to the aim point %.2f deg mean, worst %.2f at %.2f s\n", g, double(bsum / float(std::max(bn, 1))), double(bworst), double(bt));
    }

    return 0;
}

// The hold test's bodies (tests/anim/test_animator.cpp "[hold]": the soldier and the cast's MetaHumans, both guns, the own
// view and outside, at the ready and aimed) as drawn on each body (engine/hold_probe.h): per case the support and trigger
// wrists' bend and the collarbones, and the worst per kind - to tune the shouldered pose against the 25 degree rule
// without a test build. AIMGRID_WELD / AIMGRID_* as for check.
int hold_main(int, char** argv) {
    AnimationSet set;
    std::string why;
    if (!set.load(argv[2], &why)) { std::fprintf(stderr, "%s: %s\n", argv[2], why.c_str()); return 1; }
    const std::string root = argv[3];      // the assets folder
    const SkeletonDef& sk = set.runtime->skeleton();
    const int hips = set.runtime->rig()[Role::Hips];
    std::vector<glm::vec3> sold;
    if (!hold_probe::read_joints(root + "/character/soldier_fp.qchar", 1.0f, sold) || hips < 0) { std::fprintf(stderr, "no soldier body\n"); return 1; }
    const float scale = sk.rest_pos[size_t(hips)].y / std::max(sold[size_t(hips)].y, 0.1f);
    std::vector<std::string> who{ "" };
    if (FILE* f = std::fopen((root + "/people_mh/cast.txt").c_str(), "rb")) {
        char line[256];
        while (std::fgets(line, sizeof(line), f)) { char w[64]; int id, tile; if (std::sscanf(line, "mh %d %63s %d", &id, w, &tile) == 3) who.push_back(w); }
        std::fclose(f);
    }
    const float S = game::Player::kBodyScale;
    float worst[2][2][2][2] = {};      // [view][aimed][side][gun]
    for (const std::string& w : who) {
        std::vector<glm::vec3> g;
        if (!w.empty() && (!hold_probe::read_joints(root + "/people_mh/mh_" + w + "_body_lod1.qchar", scale, g) || int(g.size()) < sk.size())) continue;
        g.resize(w.empty() ? 0 : size_t(sk.size()));
        for (int gun = 0; gun < 2; ++gun)
            for (int view = 0; view < 2; ++view)
                for (int aimed = 0; aimed < 2; ++aimed) {
                    CharacterAnimator a(set);
                    hold_probe::weapon_as_game(a.weapon, gun == 1, view == 1);
                    if (const char* e = std::getenv("AIMGRID_WELD")) a.tuning.stock_weld = float(std::atof(e));
                    if (const char* e = std::getenv("AIMGRID_FACE")) a.tuning.face_below_line = float(std::atof(e));
                    if (const char* e = std::getenv("AIMGRID_POCKETY")) a.weapon.shoulder_pocket.y = float(std::atof(e));
                    if (const char* e = std::getenv("AIMGRID_LTOP")) a.weapon.l_elbow_top = float(std::atof(e));         // (to try: the support elbow's top over the shoulder joint)
                    if (const char* e = std::getenv("AIMGRID_LALONG")) a.weapon.l_along_max = float(std::atof(e));
                    if (const char* e = std::getenv("AIMGRID_LROLL")) a.weapon.l_roll = float(std::atof(e));
                    if (const char* e = std::getenv("AIMGRID_GRIPDZ")) a.weapon.grip_l.z += float(std::atof(e));       // (+ back toward the butt)
                    if (const char* e = std::getenv("AIMGRID_LTWIST")) a.weapon.l_roll_twist = float(std::atof(e));
                    CharacterAnimationInput in;
                    in.dt = 1.0f / 60.0f;
                    in.eye_local = glm::vec3(0.0f, game::Player::kBodyEyeHeight, -(view == 0 ? 0.04f : 0.11f) / S);
                    in.held = HeldItem::Rifle;
                    in.first_person = view == 0;
                    in.aiming = aimed != 0;
                    in.sight_aim = view == 1;
                    in.body_rest = g;
                    if (view == 1 && aimed) { in.has_aim_point = true; in.aim_point = in.eye_local + glm::vec3(0.0f, 0.0f, -30.0f); }
                    for (int i = 0; i < 90; ++i) a.update(in);
                    const hold_probe::Out o = hold_probe::drawn(set, a, g, view == 0);
                    for (int s = 0; s < 2; ++s) worst[view][aimed][s][gun] = std::max(worst[view][aimed][s][gun], o.wrist_deg[s]);
                    if (view == 1 && aimed)
                        std::printf("%-12s %s outside aimed: wrists support %.2f trigger %.2f deg, collarbones %.1f / %.1f deg down, pron %.0f / %.0f\n",
                                    w.empty() ? "soldier" : w.c_str(), gun ? "machine gun" : "laser rifle", double(o.wrist_deg[0]), double(o.wrist_deg[1]),
                                    double(o.clav_drop_deg[0]), double(o.clav_drop_deg[1]), double(o.pron_deg[0]), double(o.pron_deg[1]));
                }
    }
    for (int view = 0; view < 2; ++view)
        for (int aimed = 0; aimed < 2; ++aimed)
            std::printf("worst %s %s: support %.2f / %.2f, trigger %.2f / %.2f deg (laser / machine gun; the rule: %s)\n", view ? "outside" : "own view",
                        aimed ? "aimed" : "ready", double(worst[view][aimed][0][0]), double(worst[view][aimed][0][1]), double(worst[view][aimed][1][0]),
                        double(worst[view][aimed][1][1]), aimed ? "25" : view == 0 ? "19" : "15");
    return 0;
}

// THE SERVICE PISTOL (2026-12-13, agent "pistol"; docs/animation/aim_grid.md "The pistol"): everything the game's armed
// officer does with it, without the game. The input is the NPC world's (npc_world.cpp npc_pose): seen from outside, the
// two-hand hold of anim/pistol_hold.h, sight_aim + the aim point when aiming.
CharacterAnimationInput pistol_input(bool aiming, float pitch = 0.0f, float yaw = 0.0f) {
    CharacterAnimationInput in;
    in.dt = 1.0f / 60.0f;
    in.eye_local = glm::vec3(0.0f, game::Player::kBodyEyeHeight, -0.11f / game::Player::kBodyScale);
    in.stand_eye_height = game::Player::kBodyEyeHeight;
    in.held = HeldItem::Rifle;
    in.first_person = false;
    in.aiming = aiming;
    in.aim_pitch = aiming ? pitch : 0.15f;      // (not aiming: the NPCs' "upright" pitch)
    in.aim_yaw = aiming ? yaw : 0.0f;
    if (aiming) {
        in.sight_aim = true;
        in.has_aim_point = true;
        in.aim_point = in.eye_local + glm::vec3(std::sin(yaw) * std::cos(pitch), std::sin(pitch), -std::cos(yaw) * std::cos(pitch)) * 30.0f;
    }
    return in;
}

// (to try a stance without a build: PISTOL_RELIEF=<m> the eye to the rear sight aimed, PISTOL_READY="x,y,z" the low ready's shift)
WeaponDef tuned_pistol() {
    WeaponDef w = pistol::def();
    if (const char* e = std::getenv("PISTOL_RELIEF")) w.eye_relief = float(std::atof(e));
    if (const char* e = std::getenv("PISTOL_READY")) std::sscanf(e, "%f,%f,%f", &w.ready_shift.x, &w.ready_shift.y, &w.ready_shift.z);
    return w;
}

void pistol_row(const char* what, const Shot& s) {
    std::printf("| %s | %.2f | %.3f / %.3f | %.0f / %.0f | %.0f / %.0f | %+.0f / %+.0f | %+.0f | %.1f | %.1f %s |\n", what, double(s.barrel_deg), double(s.wg[0]), double(s.wg[1]),
                double(s.wbend[0]), double(s.wbend[1]), double(s.elbow[0]), double(s.elbow[1]), double(s.trunk_pitch), double(s.trunk_yaw), double(s.face_world), double(s.eye_cm),
                double(s.limit_deg), s.limit_what);
}

int pistol_main(int, char** argv) {
    AnimationSet set;
    std::string why;
    if (!set.load(argv[2], &why)) { std::fprintf(stderr, "%s: %s\n", argv[2], why.c_str()); return 1; }
    const std::string prefix = argv[3];
    const IAnimationRuntime& rt = *set.runtime;
    const SkeletonDef& sk = rt.skeleton();
    const Rig& rig = rt.rig();
    std::vector<char> skip(size_t(sk.size()), 0);
    for (int j = 0; j < sk.size(); ++j)
        for (const char* s : { "Index", "Middle", "Ring", "Pinky", "Thumb", "Lid", "Eye", "Brow", "Jaw", "Tongue", "Teeth" })
            if (sk.names[size_t(j)].find(s) != std::string::npos) skip[size_t(j)] = 1;
    const int pw = 320, ph = 320;
    const char* head = "| | barrel off aim (deg) | wrist to grip L / R (m) | wrist bend L / R (deg) | elbow L / R (deg, 180 straight) | trunk pitch / yaw | face against the horizon | eye off the sight line (cm) | joint limits would take |\n|---|---:|---|---|---|---|---:|---:|---|\n";
    auto save = [&](Canvas& cv, const std::string& name) {
        const std::string out = prefix + name;
        if (!stbi_write_png(out.c_str(), cv.W, cv.H, 3, cv.px.data(), cv.W * 3)) std::fprintf(stderr, "could not write %s\n", out.c_str());
    };
    // ---- 1: the aim grid's nine cells, without it (the procedural spread) and with it ----
    std::printf("THE PISTOL AIM GRID (two hands, aimed; rows pitch +60, 0, -60 by yaw -60, 0, +60)\n%s", head);
    const float g60 = aimgrid::kPitchMax;
    std::vector<Shot> before(9);
    for (int g = 0; g < 2; ++g) {
        Canvas cv[3] = { Canvas(pw * 3, ph * 3), Canvas(pw * 3, ph * 3), Canvas(pw * 3, ph * 3) };
        for (int row = 0; row < 3; ++row)
            for (int col = 0; col < 3; ++col) {
                const float pitch = g60 * float(1 - row), yaw = g60 * float(col - 1);
                CharacterAnimator an(set);
                an.weapon = tuned_pistol();
                an.tuning.aim_grid = float(g);
                CharacterAnimationInput in = pistol_input(true, pitch, yaw);
                for (int i = 0; i < 90; ++i) an.update(in);
                const Shot s = capture(set, an, in.aim_point);
                char what[64];
                std::snprintf(what, sizeof what, "%s %+.0f / %+.0f", g ? "grid" : "no grid", double(pitch * kDeg), double(yaw * kDeg));
                pistol_row(what, s);
                if (!g) before[size_t(row * 3 + col)] = s;
                for (int v = 0; v < 3; ++v) panel(cv[v], col * pw, row * ph, pw, ph, s, sk, skip, v, pitch, yaw, g ? &before[size_t(row * 3 + col)] : nullptr);
            }
        const char* names[3] = { "side", "front", "over" };
        for (int v = 0; v < 3; ++v) save(cv[v], std::string(g ? "_" : "_before_") + names[v] + ".png");
    }
    // ---- 2: the low ready, standing (the animator's own stand) ----
    {
        CharacterAnimator an(set);
        an.weapon = tuned_pistol();
        CharacterAnimationInput in = pistol_input(false);
        for (int i = 0; i < 90; ++i) an.update(in);
        const Shot s = capture(set, an, in.eye_local + glm::vec3(0.0f, 0.0f, -30.0f));
        std::printf("\nTHE LOW READY (standing, no clip): muzzle %.0f degrees under the horizon\n%s", double(-std::asin(std::clamp(s.dir.y, -1.0f, 1.0f)) * kDeg), head);
        pistol_row("low ready", s);
    }
    // ---- 3: over an action clip - a walk loop, an idle - without arms_over_clip (as before) and with it, ready and aimed ----
    std::printf("\nOVER AN ACTION CLIP (the NPC world's walk / idle loops, in place): the worst wrist-to-grip over three seconds\n");
    std::printf("| clip | no arms_over_clip: L / R (m) | at the ready: L / R (m) | aimed: L / R (m) | aimed: barrel off aim, worst (deg) | aimed: grid weight |\n|---|---|---|---|---:|---:|\n");
    for (const char* nm : { "walk_brisk", "walk_relaxed", "walk_pockets", "look_around", "look_hips", "look_far", "st_scared" }) {
        const ClipId clip = rt.find_clip(nm);
        if (clip < 0) { std::printf("| %s | (not in this asset) | | | | |\n", nm); continue; }
        const float dur = std::max(rt.clip(clip).duration, 0.1f);
        float worst[3][2] = {}, barrel = 0.0f, gridw = 0.0f;
        Canvas cv(pw * 6, ph * 3);
        for (int mode = 0; mode < 3; ++mode) {      // 0 as before, 1 over the clip at the ready, 2 over the clip aimed
            CharacterAnimator an(set);
            an.weapon = pistol::def();
            int shot = 0;
            for (int i = 0; i < 180; ++i) {
                CharacterAnimationInput in = pistol_input(mode == 2);
                in.action_clip = clip;
                in.action_time = std::fmod(float(i) / 60.0f, dur);
                in.action_in_place = true;
                in.life_on_clip = true;
                in.arms_over_clip = mode > 0;
                an.update(in);
                if (i < 30) continue;
                const Shot s = capture(set, an, mode == 2 ? in.aim_point : in.eye_local + glm::vec3(0.0f, 0.0f, -30.0f));
                for (int k = 0; k < 2; ++k) worst[mode][k] = std::max(worst[mode][k], s.wg[k]);
                if (mode == 2) { barrel = std::max(barrel, s.barrel_deg); gridw = an.aim_grid_weight(); }
                if ((i - 30) % 25 == 0 && shot < 6) panel(cv, (shot++) * pw, mode * ph, pw, ph, s, sk, skip, 0, 0.0f, 0.0f);
            }
        }
        std::printf("| %s | %.3f / %.3f | %.3f / %.3f | %.3f / %.3f | %.2f | %.2f |\n", nm, double(worst[0][0]), double(worst[0][1]), double(worst[1][0]), double(worst[1][1]),
                    double(worst[2][0]), double(worst[2][1]), double(barrel), double(gridw));
        save(cv, std::string("_clip_") + nm + ".png");
    }
    // ---- 4: the draw and the holstering (over the walk loop when the asset has it, else the stand) ----
    {
        const ClipId clip = rt.find_clip("walk_relaxed");
        CharacterAnimator an(set);
        an.weapon = pistol::def();
        Canvas cv(pw * 8, ph * 4);
        const int hips = rig[Role::Hips], leg = rig[Role::RightUpLeg], hr = rig[Role::RightHand], hl = rig[Role::LeftHand];
        std::printf("\nTHE DRAW AND THE HOLSTERING (%s)\n| t (s) | drawn 0..1 | gun's grip from the holster's mouth (m) | wrist to grip L / R (m) | muzzle pitch (deg, - down) |\n|---:|---:|---:|---|---:|\n", clip >= 0 ? "walking: walk_relaxed" : "standing");
        int shot = 0;
        for (int i = 0; i < 200; ++i) {
            // 0 .. 0.5 s the hands free; then the gun is what is held (the draw); from 1.7 s holstered again
            CharacterAnimationInput in = pistol_input(false);
            if (clip >= 0) { in.action_clip = clip; in.action_time = std::fmod(float(i) / 60.0f, std::max(rt.clip(clip).duration, 0.1f)); in.action_in_place = true; in.life_on_clip = true; in.arms_over_clip = true; }
            if (i < 30) in.held = HeldItem::None;
            in.holstered = i >= 102;
            an.update(in);
            if (i < 24 || (i - 24) % 11 != 0 || shot >= 16) continue;
            Shot s = capture(set, an, in.eye_local + glm::vec3(0.0f, 0.0f, -30.0f));
            const auto m = an.model();
            const glm::vec3 mouth = glm::vec3(m[size_t(leg)][3]) + glm::mat3(m[size_t(hips)]) * an.weapon.holster_at;
            const glm::vec3 grip(an.weapon_frame() * glm::vec4(an.weapon.grip_r, 1.0f));
            if (in.held == HeldItem::None) { s.butt = s.muzzle = mouth; }      // (nothing drawn: the holster's place)
            std::printf("| %.2f | %.2f | %.3f | %.3f / %.3f | %+.0f |\n", double(float(i) / 60.0f), double(in.held == HeldItem::None ? 0.0f : an.draw_weight()), double(glm::distance(grip, mouth)),
                        double(glm::distance(glm::vec3(m[size_t(hl)][3]), glm::vec3(an.weapon_frame() * glm::vec4(an.weapon.grip_l, 1.0f)))), double(glm::distance(glm::vec3(m[size_t(hr)][3]), grip)),
                        double(std::asin(std::clamp(an.muzzle_direction().y, -1.0f, 1.0f)) * kDeg));
            for (int v = 0; v < 2; ++v) panel(cv, (shot % 8) * pw, (shot / 8 + 2 * v) * ph, pw, ph, s, sk, skip, v, 0.0f, 0.0f);      // (rows 1 - 2 from the side, 3 - 4 from the front)
            ++shot;
        }
        save(cv, "_draw.png");
    }
    // ---- 5: the reload (standing, aimed: the gun comes down from the eye, the support hand to the belt and the well) ----
    {
        CharacterAnimator an(set);
        an.weapon = pistol::def();
        Canvas cv(pw * 8, ph * 2);
        const int hips = rig[Role::Hips], leg = rig[Role::LeftUpLeg], hl = rig[Role::LeftHand];
        float to_belt = 1e9f, to_well = 1e9f, hand_speed = 0.0f;
        glm::vec3 prev(0.0f);
        int shot = 0;
        for (int i = 0; i < 60 + 150; ++i) {
            CharacterAnimationInput in = pistol_input(true);
            if (i >= 60) { in.reloading = true; in.reload_seq = 1; }
            an.update(in);
            const auto m = an.model();
            const glm::vec3 palm = an.debug().grip_point[0];
            if (i > 60) hand_speed = std::max(hand_speed, glm::distance(glm::vec3(m[size_t(hl)][3]), prev) * 60.0f);
            prev = glm::vec3(m[size_t(hl)][3]);
            if (i < 60) continue;
            to_belt = std::min(to_belt, glm::distance(palm, glm::vec3(m[size_t(leg)][3]) + glm::mat3(m[size_t(hips)]) * an.weapon.reload_belt));
            to_well = std::min(to_well, glm::distance(palm, glm::vec3(an.weapon_frame() * glm::vec4(an.weapon.mag_well, 1.0f))));
            if ((i - 60) % 18 == 0 && shot < 8) {
                const Shot s = capture(set, an, in.aim_point);
                for (int v = 0; v < 2; ++v) panel(cv, shot * pw, v * ph, pw, ph, s, sk, skip, v, 0.0f, 0.0f);      // (the side, the front)
                ++shot;
            }
        }
        std::printf("\nTHE RELOAD (%.1f s): the support palm comes within %.3f m of the belt pouch and %.3f m of the magazine well; the hand's top speed %.1f m/s\n",
                    double(an.weapon.reload_time), double(to_belt), double(to_well), double(hand_speed));
        save(cv, "_reload.png");
    }
    return 0;
}

}  // namespace

// THE RELOAD, BOTH GUNS (2026-12-13, agent "reload"; docs/animation/reload.md): the MR-7 as the game gives it (weapon_as_game)
// and the service pistol, each in third and first person, at the ready - rows rifle 3rd / rifle 1st / pistol 3rd / pistol 1st,
// ten moments each from the side (and <prefix>_reload_over.png over the shoulder), and the phases with the palm's distances.
int reload_main(int, char** argv) {
    AnimationSet set;
    std::string why;
    if (!set.load(argv[2], &why)) { std::fprintf(stderr, "%s: %s\n", argv[2], why.c_str()); return 1; }
    const std::string prefix = argv[3];
    const SkeletonDef& sk = set.runtime->skeleton();
    const Rig& rig = set.runtime->rig();
    std::vector<char> skip(size_t(sk.size()), 0);
    for (int j = 0; j < sk.size(); ++j)
        for (const char* s : { "Index", "Middle", "Ring", "Pinky", "Thumb", "Lid", "Eye", "Brow", "Jaw", "Tongue", "Teeth" })
            if (sk.names[size_t(j)].find(s) != std::string::npos) skip[size_t(j)] = 1;
    const int pw = 260, ph = 300, cols = 10;
    Canvas side(pw * cols, ph * 4), over(pw * cols, ph * 4);
    const int hips = rig[Role::Hips], leg = rig[Role::LeftUpLeg];
    static const char* const kPhase[] = { "none", "mag out", "fetch", "mag in", "chamber", "done" };
    for (int row = 0; row < 4; ++row) {
        const bool pistol_gun = row >= 2, fp = row % 2 == 1;
        CharacterAnimator an(set);
        if (pistol_gun) an.weapon = pistol::def(); else hold_probe::weapon_as_game(an.weapon, true, !fp);
        CharacterAnimationInput in = pistol_input(false);
        in.first_person = fp;
        for (int i = 0; i < 60; ++i) an.update(in);
        in.reload_seq = 1; in.reloading = true;
        const int frames = int(an.weapon.reload_time * 60.0f);
        std::printf("\n%s, %s person (%.1f s)\n| t | phase | palm to well / pouch / bolt (m) | magazine in hand |\n|---|---|---|---|\n", pistol_gun ? "PISTOL" : "MR-7", fp ? "first" : "third", double(an.weapon.reload_time));
        int shot = 0;
        for (int i = 0; i <= frames; ++i) {
            an.update(in);
            if (i * (cols - 1) < shot * frames) continue;
            const auto m = an.model();
            const glm::vec3 palm = an.debug().grip_point[0];
            const glm::vec3 belt = glm::vec3(m[size_t(leg)][3]) + glm::mat3(m[size_t(hips)]) * an.weapon.reload_belt;
            std::printf("| %.2f | %s | %.3f / %.3f / %.3f | %s |\n", double(an.reload_progress()), kPhase[int(an.reload_phase())],
                        double(glm::distance(palm, glm::vec3(an.weapon_frame() * glm::vec4(an.weapon.mag_well, 1.0f)))), double(glm::distance(palm, belt)),
                        double(glm::distance(palm, glm::vec3(an.weapon_frame() * glm::vec4(an.weapon.reload_bolt, 1.0f)))), an.magazine_in_hand() ? "yes" : "");
            const Shot s = capture(set, an, in.eye_local + glm::vec3(0.0f, 0.0f, -30.0f));
            panel(side, shot * pw, row * ph, pw, ph, s, sk, skip, 0, 0.0f, 0.0f);
            panel(over, shot * pw, row * ph, pw, ph, s, sk, skip, 2, 0.0f, 0.0f);
            ++shot;
        }
    }
    for (auto [cv, name] : { std::pair{ &side, "_reload.png" }, std::pair{ &over, "_reload_over.png" } }) {
        const std::string out = prefix + name;
        if (!stbi_write_png(out.c_str(), cv->W, cv->H, 3, cv->px.data(), cv->W * 3)) std::fprintf(stderr, "could not write %s\n", out.c_str());
    }
    return 0;
}

// THE AIM SWEEP DOWN (2026-12-13, agent "aimdown"; anim/aim_sweep.h): every gun, view, stance and readiness at yaw -60 / 0 /
// +60, pitch +60 .. -90 in 0.5 degree steps. Per case the worst step of a wrist, elbow or palm and of a swivel; AIMDOWN_CASE=<name>
// prints that case's every step (pitch, wrists, elbows, swivels, l_roll, limits, grid weight, barrel).
std::vector<aimsweep::Case> aimdown_cases() {
    std::vector<aimsweep::Case> v;
    const float S = game::Player::kBodyScale;
    static char names[256][64];
    int n = 0;
    for (int gun = 0; gun < 3; ++gun)
        for (int fp = 0; fp < 2; ++fp)
            for (int walk = 0; walk < 2; ++walk)
                for (int aimed = 0; aimed < 2; ++aimed)
                    for (int y = -1; y <= 1; ++y) {
                        if (gun == 2 && fp) continue;       // (the pistol: an NPC's, seen from outside)
                        aimsweep::Case c;
                        if (gun < 2) hold_probe::weapon_as_game(c.weapon, gun == 1, !fp); else c.weapon = pistol::def();
                        if (const char* e = std::getenv("AIMDOWN_PDOWN")) c.tuning.aim_pitch_down = float(std::atof(e));
                        if (std::getenv("AIMDOWN_NOBORE")) c.tuning.bore_to_point = 0.0f;
                        if (const char* e = std::getenv("AIMDOWN_LINE")) std::sscanf(e, "%f,%f", &c.tuning.aim_line_down, &c.tuning.aim_line_knee);
                        if (const char* e = std::getenv("AIMDOWN_FACE")) c.tuning.face_below_line = float(std::atof(e));
                        if (const char* e = std::getenv("AIMDOWN_WELD")) c.tuning.stock_weld = float(std::atof(e));
                        if (const char* e = std::getenv("AIMDOWN_SETTLE")) c.tuning.arm_settle = float(std::atof(e));
                        c.first_person = fp; c.walking = walk; c.aimed = aimed; c.yaw = float(y) * 1.0471976f;
                        c.eye_local = glm::vec3(0.0f, game::Player::kBodyEyeHeight, -(fp ? 0.04f : 0.11f) / S);
                        c.stand_eye_height = game::Player::kBodyEyeHeight;
                        std::snprintf(names[n], 64, "%s_%s_%s_%s_y%+d", gun == 0 ? "lr9" : gun == 1 ? "mr7" : "pistol", fp ? "fp" : "tp", walk ? "walk" : "stand", aimed ? "aim" : "ready", y * 60);
                        c.name = names[n++];
                        v.push_back(c);
                    }
    return v;
}

int aimdown_main(int, char** argv) {
    AnimationSet set;
    std::string why;
    if (!set.load(argv[2], &why)) { std::fprintf(stderr, "%s: %s\n", argv[2], why.c_str()); return 1; }
    const char* only = std::getenv("AIMDOWN_CASE");
    std::printf("| case | worst move (cm) | at pitch | joint | worst swivel step (deg) | at pitch | worst barrel (deg) | worst limits (deg) | worst move, pitch -60 .. +60 (cm) | worst barrel, pitch -60 .. +60 (deg) |\n|---|---:|---:|---|---:|---:|---:|---:|---:|---:|\n");
    for (const aimsweep::Case& c : aimdown_cases()) {
        if (only && std::strcmp(only, c.name)) continue;
        const char* dump = only ? std::getenv("AIMDOWN_DUMP") : nullptr;      // (a pitch, degrees: every joint that moved over 1 cm in that step)
        const auto v = aimsweep::run(set, c, 0.5f / kDeg, dump != nullptr);
        if (dump)
            for (size_t i = 1; i < v.size(); ++i)
                if (std::abs(v[i].pitch * kDeg - float(std::atof(dump))) < 0.01f)
                    for (size_t jn = 0; jn < v[i].all.size(); ++jn)
                        if (glm::distance(v[i].all[jn], v[i - 1].all[jn]) > 0.01f) std::printf("  %s %.2f cm\n", set.runtime->skeleton().names[jn].c_str(), double(glm::distance(v[i].all[jn], v[i - 1].all[jn]) * 100));
        const aimsweep::Jump j = aimsweep::worst(v);
        float bw = 0, lw = 0;
        for (const auto& s : v) { bw = std::max(bw, s.barrel_deg); lw = std::max(lw, s.limit_deg); }
        const aimsweep::Jump j60 = aimsweep::worst(v, -60.01f / kDeg, 60.01f / kDeg);
        float bw60 = 0;
        for (const auto& s : v) if (s.pitch >= -60.01f / kDeg) bw60 = std::max(bw60, s.barrel_deg);
        std::printf("| %s | %.2f | %+.1f | %s | %.1f | %+.1f | %.2f | %.1f | %.2f | %.2f |\n", c.name, double(j.cm), double(j.pitch * kDeg), j.what, double(j.swivel_deg), double(j.swivel_pitch * kDeg), double(bw), double(lw), double(j60.cm), double(bw60));
        if (only)
            for (size_t i = 0; i < v.size(); ++i) {
                const auto& s = v[i];
                const auto& p = v[i ? i - 1 : 0];
                std::printf("  %+6.1f  Lw %5.2f Le %5.2f Lp %5.2f  Rw %5.2f Re %5.2f Rp %5.2f cm | swivel L %+6.1f R %+6.1f elbows %.0f %.0f | l_roll %+5.2f (best %+5.2f) | limits %4.1f %s | grid %.2f | barrel %.2f | butt %+.3f %+.3f %+.3f muzzle %+.3f %+.3f %+.3f head %+.3f %+.3f %+.3f\n",
                            double(s.pitch * kDeg), double(glm::distance(s.wrist[0], p.wrist[0]) * 100), double(glm::distance(s.elbow[0], p.elbow[0]) * 100), double(glm::distance(s.palm[0], p.palm[0]) * 100),
                            double(glm::distance(s.wrist[1], p.wrist[1]) * 100), double(glm::distance(s.elbow[1], p.elbow[1]) * 100), double(glm::distance(s.palm[1], p.palm[1]) * 100),
                            double(s.swivel[0] * kDeg), double(s.swivel[1] * kDeg), double(s.bend[0]), double(s.bend[1]), double(s.l_roll), double(s.l_roll_best), double(s.limit_deg), s.limit_what, double(s.grid_w), double(s.barrel_deg), double(s.butt.x), double(s.butt.y), double(s.butt.z), double(s.neck.x), double(s.neck.y), double(s.neck.z), double(s.rsh.x), double(s.rsh.y), double(s.rsh.z), double(s.head.x), double(s.head.y), double(s.head.z));
            }
    }
    return 0;
}

int main(int argc, char** argv) {
    if (argc > 2 && !std::strcmp(argv[1], "aimdown")) return aimdown_main(argc, argv);
    if (argc > 3 && !std::strcmp(argv[1], "reload")) return reload_main(argc, argv);
    if (argc > 3 && !std::strcmp(argv[1], "hold")) return hold_main(argc, argv);
    if (argc > 2 && !std::strcmp(argv[1], "sweep")) return sweep_main(argc, argv);
    if (argc > 3 && !std::strcmp(argv[1], "skeleton")) return skeleton_main(argc, argv);
    if (argc > 3 && !std::strcmp(argv[1], "check")) return check_main(argc, argv);
    if (argc > 3 && !std::strcmp(argv[1], "pistol")) return pistol_main(argc, argv);
    std::fprintf(stderr, "usage: vibe_animaimgrid skeleton <asset.qanim> <out.json>\n       vibe_animaimgrid check <asset.qanim> <out_prefix>\n       vibe_animaimgrid sweep <asset.qanim>\n       vibe_animaimgrid hold <asset.qanim> <assets folder>\n");
    return 2;
}
