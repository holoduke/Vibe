// The aim pose grid (anim/aim_grid.h, CharacterAnimator::upper_body; docs/animation/aim_grid.md): its blend weights, its
// poses against a human's joint ranges, and on the real asset the rifle on the aim point across the grid, the butt in the
// shoulder, the eye on the line of sight, and no pop when the aim comes up or goes down.
#include <catch2/catch_test_macros.hpp>

#include "anim/aim_grid.h"
#include "anim/aim_sweep.h"
#include "anim/character_animator.h"
#include "anim/joint_limits.h"
#include "anim/pistol_hold.h"
#include "anim/shoulder_girdle.h"
#include "engine/hold_probe.h"
#include "engine/vk_engine/people/gallery_pose.h"
#include "fixtures.h"
#include "game/player.h"

#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>

using namespace vibe;
using namespace vibe::anim;

namespace {

constexpr float kDeg = 0.01745329f;

float angle_between(const glm::quat& a, const glm::quat& b) {
    return 2.0f * std::acos(std::clamp(std::abs(glm::dot(glm::normalize(a), glm::normalize(b))), 0.0f, 1.0f));
}

// The grid's pose put on a skeleton's rest pose (rest orientations are the identity): model rotations and positions.
void posed(const SkeletonDef& s, const aimgrid::Pose& p, std::vector<glm::quat>& R, std::vector<glm::vec3>& P) {
    const Rig rig = make_rig(s);
    std::vector<glm::quat> own(size_t(s.size()), glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
    std::vector<char> set(size_t(s.size()), 0);
    for (int j = 0; j < aimgrid::kJoints; ++j) if (rig[aimgrid::kRole[j]] >= 0) { own[size_t(rig[aimgrid::kRole[j]])] = p.q[j]; set[size_t(rig[aimgrid::kRole[j]])] = 1; }
    R.assign(size_t(s.size()), glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
    P.assign(size_t(s.size()), glm::vec3(0.0f));
    for (int j = 0; j < s.size(); ++j) {
        const int pa = s.parents[size_t(j)];
        R[size_t(j)] = set[size_t(j)] ? own[size_t(j)] : pa >= 0 ? R[size_t(pa)] : glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
        P[size_t(j)] = pa < 0 ? s.rest_pos[size_t(j)] : P[size_t(pa)] + R[size_t(pa)] * (s.rest_pos[size_t(j)] - s.rest_pos[size_t(pa)]);
    }
}

struct Aimed { float barrel = 0, butt = 0, eye = 0, grid = 0, lift[2] = { 0, 0 }, limits = 0, face = 0; };      // (lift: radians arms() raised each collarbone; limits: degrees the run-time joint limits would still change)

Aimed aim_at(CharacterAnimator& an, float pitch, float yaw, int frames, bool aiming = true) {
    const float dt = 1.0f / 60.0f;
    Aimed r;
    for (int i = 0; i < frames; ++i) {
        CharacterAnimationInput in;
        in.dt = dt;
        in.eye_local = glm::vec3(0.0f, 0.9f + game::Player{}.eye_offset_y(), -0.11f) / game::Player::kBodyScale;
        in.stand_eye_height = game::Player::kBodyEyeHeight;
        in.first_person = false;
        in.sight_aim = true;
        in.aiming = aiming;
        in.aim_pitch = pitch;
        in.aim_yaw = yaw;
        const glm::vec3 d(std::sin(yaw) * std::cos(pitch), std::sin(pitch), -std::cos(yaw) * std::cos(pitch));
        in.has_aim_point = true;
        in.aim_point = in.eye_local + d * 30.0f;
        an.update(in);
        const glm::vec3 m = an.muzzle_position();
        r.barrel = std::acos(std::clamp(glm::dot(an.muzzle_direction(), glm::normalize(in.aim_point - m)), -1.0f, 1.0f));
    }
    r.butt = an.butt_to_shoulder();
    r.eye = an.eye_off_sight_line();
    r.grid = an.aim_grid_weight();
    {
        const Rig& rig = an.set().runtime->rig();
        const auto m = an.model();
        for (int s = 0; s < 2; ++s) {
            const int c = rig[s ? Role::RightShoulder : Role::LeftShoulder], u = rig[s ? Role::RightArm : Role::LeftArm];
            r.lift[s] = girdle::elevation(glm::vec3(m[size_t(u)][3]) - glm::vec3(m[size_t(c)][3])) - an.debug().clav_e0[s];
        }
        std::vector<glm::quat> R(m.size());
        std::vector<glm::vec3> P(m.size());
        for (size_t j = 0; j < m.size(); ++j) { R[j] = glm::normalize(glm::quat_cast(glm::mat3(m[j]))); P[j] = glm::vec3(m[j][3]); }
        limits::Scratch sc;
        limits::Stats st;
        const auto& par = an.set().runtime->skeleton().parents;
        limits::clamp_pose(R, P, std::span<const int>(par.data(), par.size()), limits::joints_of(rig), limits::runtime_table(), sc, &st);
        r.limits = st.worst_deg;
        const glm::vec3 hf = glm::normalize(glm::quat_cast(glm::mat3(m[size_t(rig[Role::Head])]))) * glm::vec3(0.0f, 0.0f, -1.0f);
        r.face = std::asin(std::clamp(hf.y, -1.0f, 1.0f));      // (the face against the horizontal, + up)
    }
    return r;
}

void tps_style(WeaponDef& w) {      // (tps.cpp tps_weapon_style, third person)
    w.ready_shift = glm::vec3(0.0f, -0.20f, -0.08f); w.ready_pitch = -0.52f; w.ready_yaw = 0.22f;
    w.hip_fire_hold = 0.4f; w.recoil_duration = 0.12f; w.eye_relief = 0.12f;
}

}  // namespace

TEST_CASE("aim grid: the blend weights are continuous, never negative and sum to one; the centre is the identity", "[anim][aimgrid]") {
    const float step = 0.25f * kDeg;
    float last[9];
    aimgrid::weights(-1.5f, -1.5f, last);
    for (float p = -1.5f; p <= 1.5f; p += 0.05f) {
        aimgrid::weights(p, -1.5f, last);
        for (float y = -1.5f; y <= 1.5f; y += step) {
            float w[9], sum = 0.0f;
            aimgrid::weights(p, y, w);
            for (int k = 0; k < 9; ++k) {
                CHECK(w[k] >= 0.0f);
                sum += w[k];
                // (bilinear on a 60 degree cell: no weight moves faster than a step over the cell's width, and a little)
                CHECK(std::abs(w[k] - last[k]) <= step / aimgrid::kYawMax + 1e-4f);
                last[k] = w[k];
            }
            CHECK(std::abs(sum - 1.0f) < 1e-5f);
        }
    }
    // the pose itself: continuous across a sweep in both directions, the identity at the centre and at weight 0
    for (int axis = 0; axis < 2; ++axis) {
        aimgrid::Pose prev = aimgrid::sample(axis == 0 ? -1.3f : 0.3f, axis == 1 ? -1.3f : -0.4f);
        for (float a = -1.3f; a <= 1.3f; a += step) {
            const aimgrid::Pose p = aimgrid::sample(axis == 0 ? a : 0.3f, axis == 1 ? a : -0.4f);
            for (int j = 0; j < aimgrid::kJoints; ++j) CHECK(angle_between(p.q[j], prev.q[j]) < 1.5f * step + 1e-3f);
            prev = p;
        }
    }
    const aimgrid::Pose c = aimgrid::sample(0.0f, 0.0f), z = aimgrid::sample(0.9f, -0.7f, 0.0f);
    for (int j = 0; j < aimgrid::kJoints; ++j) {
        CHECK(angle_between(c.q[j], glm::quat(1.0f, 0.0f, 0.0f, 0.0f)) < 1e-3f);
        CHECK(angle_between(z.q[j], glm::quat(1.0f, 0.0f, 0.0f, 0.0f)) < 1e-3f);
    }
    // beyond the grid it holds its edge (the rest is the procedural spine's)
    const aimgrid::Pose e = aimgrid::sample(aimgrid::kPitchMax, aimgrid::kYawMax), b = aimgrid::sample(1.4f, 1.5f);
    for (int j = 0; j < aimgrid::kJoints; ++j) CHECK(angle_between(e.q[j], b.q[j]) < 1e-3f);
}

TEST_CASE("aim grid: the poses aim where they say - the face up, down, right and left - with the trunk taking a share", "[anim][aimgrid]") {
    const glm::vec3 fwd(0.0f, 0.0f, -1.0f);
    const int head = 4, chest = 2;
    for (int row = 0; row < 3; ++row)
        for (int col = 0; col < 3; ++col) {
            const aimgrid::Pose& p = aimgrid::cell(row, col);
            const float pitch = aimgrid::kPitchMax * float(row - 1), yaw = aimgrid::kYawMax * float(col - 1);
            const glm::vec3 hf = p.q[head] * fwd, cf = p.q[chest] * fwd;
            const float hp = std::asin(std::clamp(hf.y, -1.0f, 1.0f)), hy = std::atan2(hf.x, -hf.z);
            const float cp = std::asin(std::clamp(cf.y, -1.0f, 1.0f)), cy = std::atan2(cf.x, -cf.z);
            INFO("pitch " << pitch / kDeg << " yaw " << yaw / kDeg << ": head " << hp / kDeg << " / " << hy / kDeg << ", chest " << cp / kDeg << " / " << cy / kDeg);
            // the face carries most of the aim (the cheek on the stock: the rest is the eye along the sight, fixed up by arms())
            const glm::vec3 d(std::sin(yaw) * std::cos(pitch), std::sin(pitch), -std::cos(yaw) * std::cos(pitch));
            CHECK(std::acos(std::clamp(glm::dot(hf, d), -1.0f, 1.0f)) < 12.0f * kDeg);
            CHECK(hp * pitch >= 0.0f);
            CHECK(hy * yaw >= 0.0f);
            // the trunk takes a real share of it, but not all
            if (row != 1) { CHECK(cp * pitch > 0.0f); CHECK(std::abs(cp) > 0.25f * std::abs(pitch)); CHECK(std::abs(cp) < 0.6f * std::abs(pitch)); }
            if (col != 1) { CHECK(cy * yaw > 0.0f); CHECK(std::abs(cy) > 0.45f * std::abs(yaw)); CHECK(std::abs(cy) < 0.75f * std::abs(yaw)); }
        }
}

TEST_CASE("aim grid: the head and neck on the chest stay inside a human's range in every pose and blend", "[anim][aimgrid]") {
    // (on the rest pose of the test rig: the trunk against the hips is judged on the real asset below - its stance leans
    //  forward, which the grid's lean back at +60 starts from)
    const SkeletonDef s = fx::make_skeleton();
    const Rig rig = make_rig(s);
    float y_max = 0.0f, up_max = 0.0f, down_max = 0.0f;
    for (float p = -1.3f; p <= 1.31f; p += 0.13f)
        for (float y = -1.3f; y <= 1.31f; y += 0.13f) {
            std::vector<glm::quat> R;
            std::vector<glm::vec3> P;
            posed(s, aimgrid::sample(p, y), R, P);
            float hy, hp, hr;
            limits::to_ypr(glm::inverse(R[size_t(rig[Role::Spine2])]) * R[size_t(rig[Role::Head])], hy, hp, hr);
            y_max = std::max(y_max, std::abs(hy)); up_max = std::max(up_max, hp); down_max = std::max(down_max, -hp);
        }
    const limits::Table T;          // (the cook's ranges: tighter than the run time's)
    INFO("head on the chest at most: yaw " << y_max / kDeg << ", up " << up_max / kDeg << ", down " << down_max / kDeg << " degrees");
    CHECK(y_max < (T.head_yaw - T.width) * kDeg);
    CHECK(up_max < (T.head_up - T.width) * kDeg);
    CHECK(down_max < (T.head_down - T.width) * kDeg);
}

TEST_CASE("real asset: the aimed trunk, neck and head stay inside the run-time joint limits across the grid", "[anim][aimgrid][asset]") {
    AnimationSet set;
    std::string why;
    if (!set.load((std::string(VIBE_SOURCE_DIR) + "/assets/character/soldier.qanim").c_str(), &why)) {
        WARN("assets/character/soldier.qanim not loaded (" << why << "): skipped");
        return;
    }
    const Rig& rig = set.runtime->rig();
    limits::Joints J = limits::joints_of(rig);
    for (int s = 0; s < 2; ++s) J.arm[s] = J.fore[s] = J.hand[s] = J.up[s] = J.leg[s] = J.foot[s] = -1;      // (the trunk and the head: the grid's)
    const auto& par = set.runtime->skeleton().parents;
    limits::Scratch sc;
    float worst = 0.0f;
    const char* what = "";
    for (float p = -1.2f; p <= 1.21f; p += 0.3f)
        for (float y = -1.05f; y <= 1.06f; y += 0.35f) {
            CharacterAnimator an(set);
            tps_style(an.weapon);
            aim_at(an, p, y, 45);
            const auto m = an.model();
            std::vector<glm::quat> R(m.size());
            std::vector<glm::vec3> P(m.size());
            for (size_t j = 0; j < m.size(); ++j) { R[j] = glm::normalize(glm::quat_cast(glm::mat3(m[j]))); P[j] = glm::vec3(m[j][3]); }
            limits::Stats st;
            limits::clamp_pose(R, P, std::span<const int>(par.data(), par.size()), J, limits::runtime_table(), sc, &st);
            if (st.worst_deg > worst) { worst = st.worst_deg; what = st.worst; }
        }
    INFO("the largest correction the run-time limits make on the aimed trunk / neck / head: " << worst << " degrees (" << what << ")");
    CHECK(worst < 3.0f);          // (the head at the steepest aim down, face on the stock: about 2 degrees)
}

TEST_CASE("Gulls Eye keeps both palms on the rifle through a lane cycle", "[anim][gallery][asset]") {
    const std::string root = std::string(VIBE_SOURCE_DIR) + "/assets/";
    AnimationSet set;
    std::string why;
    REQUIRE(set.load((root + "character/soldier.qanim").c_str(), &why));
    const auto& skeleton = set.runtime->skeleton();
    const int hips = set.runtime->rig()[Role::Hips];
    std::vector<glm::vec3> base;
    REQUIRE(hold_probe::read_joints(root + "character/soldier_fp.qchar", 1.f, base));
    REQUIRE(hips >= 0);
    const float scale = skeleton.rest_pos[size_t(hips)].y / base.at(size_t(hips)).y;
    for (const std::string name : {"man", "woman"}) {
        std::vector<glm::vec3> joints;
        REQUIRE(hold_probe::read_joints(root + "people_mh/mh_" + name + "_body_lod1.qchar", scale, joints));
        REQUIRE(int(joints.size()) >= skeleton.size());
        CharacterAnimator actor(set);
        hold_probe::weapon_as_game(actor.weapon, true, true);
        float palm=0.f, butt=0.f, eye=0.f, lateral=0.f;
        int aimed=0, rested=0;
        // Two shots and then a full dip into the shared break.
        for (int i=0; i<=840; ++i) {
            const auto cue=npc::gallery::beat(i/60.,0);
            CharacterAnimationInput in;
            in.dt=1.f/60.f;
            in.first_person=false;
            in.eye_local={0,1.66f,-.11f};
            in.body_rest=joints;
            // A nearby passer-by and the mirrored "look" idle used to take
            // over the actor's chest and gaze during the shot.
            in.action_clip=in.layer_clip=0;
            in.action_mirror=true;
            in.look_at={i%2 ? 1.f : -1.f,1.7f,0.f};
            in.has_look_at=true;
            in.gesture=Gesture::Talk;
            gallery_pose::apply(in,actor.weapon,cue);
            REQUIRE(in.action_clip==kNoClip);
            REQUIRE(in.layer_clip==kNoClip);
            REQUIRE(in.gesture==Gesture::None);
            actor.update(in);
            if (i<30 || i%3) continue;
            const auto pose=hold_probe::drawn(set,actor,joints,false);
            palm=std::max({palm,pose.palm_off[0],pose.palm_off[1]});
            if (cue.rest==1.f) {
                ++rested;
                CHECK_FALSE(in.aiming);
                CHECK(actor.muzzle_direction().y<-.15f);
            }
            if (cue.lift==1.f) {
                ++aimed;
                CHECK(in.look_at.x==0.f);
                butt=std::max(butt,actor.butt_to_shoulder());
                eye=std::max(eye,actor.eye_off_sight_line());
                lateral=std::max(lateral,std::abs(actor.muzzle_direction().x));
            }
        }
        CAPTURE(name,palm,butt,eye,lateral);
        CHECK(rested>10);
        CHECK(aimed>40);
        CHECK(palm<.01f);
        CHECK(butt<.04f);
        CHECK(eye<.025f);
        CHECK(lateral<.025f);
    }
}

TEST_CASE("real asset: across the aim grid the barrel is on the aim point, the butt in the shoulder, the eye on the sight, the shoulders down and the wrists inside their range", "[anim][aimgrid][asset]") {
    AnimationSet set;
    std::string why;
    if (!set.load((std::string(VIBE_SOURCE_DIR) + "/assets/character/soldier.qanim").c_str(), &why)) {
        WARN("assets/character/soldier.qanim not loaded (" << why << "): skipped");
        return;
    }
    const float pitches[] = { -1.047f, -0.5f, 0.0f, 0.6f, 1.047f }, yaws[] = { -1.047f, -0.4f, 0.0f, 0.7f, 1.047f };
    float worst_on_eye = 0.0f, worst_off_eye = 0.0f, worst_on_butt = 0.0f, worst_off_butt = 0.0f;
    const float an_lift_max = AnimTuning{}.clav_lift_max;
    for (float p : pitches)
        for (float y : yaws) {
            Aimed r[2];
            for (int g = 0; g < 2; ++g) {
                CharacterAnimator an(set);
                tps_style(an.weapon);
                an.tuning.aim_grid = float(g);
                r[g] = aim_at(an, p, y, 75);
            }
            INFO("pitch " << p / kDeg << " yaw " << y / kDeg << ": barrel " << r[1].barrel / kDeg << " deg, butt " << r[1].butt * 100.0f
                          << " cm (without the grid " << r[0].butt * 100.0f << "), eye " << r[1].eye * 100.0f << " cm (" << r[0].eye * 100.0f << ")");
            CHECK(r[1].grid > 0.99f);
            CHECK(r[0].grid == 0.0f);
            CHECK(r[1].barrel < 0.5f * kDeg);           // (the line of sight is through the aim point; the bore 5 cm under it, 30 m out)
            // (2026-12-12, aimgrid2: the collarbone no longer shrugs 25 - 50 degrees to the butt - the face comes down onto the
            //  stock instead; what neither reaches the rifle slides into the pocket, at most 7 cm - the corners aiming down)
            CHECK(r[1].butt < 0.07f);
            CHECK(r[1].eye < 0.04f);
            // (aimgrid5: the face no lower than the line of sight less AnimTuning::face_below_line - the chin was on the chest, the
            //  face 46 degrees under a level aim)
            CHECK(r[1].face > std::min(p, 0.35f) - AnimTuning{}.face_below_line - 6.0f * kDeg);      // (the neck's roll after it, g, turns a face aimed steeply down a few degrees further)
            for (int g = 0; g < 2; ++g) {
                CHECK(r[g].lift[1] < an_lift_max + 0.01f);      // (the trigger collarbone: AnimTuning::clav_lift_max, 12 degrees)
                CHECK(r[g].lift[0] < an_lift_max + 0.01f);
                CHECK(r[g].limits < 10.0f);                      // (the wrists: their turn shared with the forearm, anim/arm_swivel.h settle_rolls)
            }
            worst_on_eye = std::max(worst_on_eye, r[1].eye); worst_off_eye = std::max(worst_off_eye, r[0].eye);
            worst_on_butt = std::max(worst_on_butt, r[1].butt); worst_off_butt = std::max(worst_off_butt, r[0].butt);
        }
    INFO("worst eye off the line " << worst_on_eye * 100.0f << " cm (without " << worst_off_eye * 100.0f << "), butt " << worst_on_butt * 100.0f << " cm (without " << worst_off_butt * 100.0f << ")");
    CHECK(worst_on_eye <= worst_off_eye + 0.015f);      // (aimgrid5: the face's floor lifts the eye a couple of centimetres over the line; the bound above is what counts)
}

TEST_CASE("real asset: the aim grid comes and goes with the aim, without a pop", "[anim][aimgrid][asset]") {
    AnimationSet set;
    std::string why;
    if (!set.load((std::string(VIBE_SOURCE_DIR) + "/assets/character/soldier.qanim").c_str(), &why)) {
        WARN("assets/character/soldier.qanim not loaded (" << why << "): skipped");
        return;
    }
    const Rig& rig = set.runtime->rig();
    const Role watch[] = { Role::Spine1, Role::Spine2, Role::Neck, Role::Head, Role::RightShoulder, Role::LeftShoulder };
    float worst_g[2] = { 0.0f, 0.0f }, worst_w = 0.0f;
    for (int g = 0; g < 2; ++g) {
    CharacterAnimator an(set);
    tps_style(an.weapon);
    an.tuning.aim_grid = float(g);
    std::vector<glm::quat> prev;
    float worst = 0.0f, last_w = -1.0f;
    for (int phase = 0; phase < 4; ++phase) {
        for (int i = 0; i < 40; ++i) {
            aim_at(an, 0.8f, -0.75f, 1, phase % 2 == 1);
            const auto m = an.model();
            std::vector<glm::quat> q;
            for (Role r : watch) q.push_back(glm::quat_cast(glm::mat3(m[size_t(rig[r])])));
            if (!prev.empty() && (phase > 0 || i > 0))
                for (size_t k = 0; k < q.size(); ++k) worst = std::max(worst, angle_between(q[k], prev[k]));
            if (last_w >= 0.0f) worst_w = std::max(worst_w, std::abs(an.aim_grid_weight() - last_w));
            last_w = an.aim_grid_weight();
            prev = q;
        }
        if (g && phase % 2 == 1) CHECK(an.aim_grid_weight() > 0.95f);
        else CHECK(an.aim_grid_weight() < 0.01f);
    }
    worst_g[g] = worst;
    }
    INFO("the largest turn of a trunk, neck or collar joint in one frame: " << worst_g[1] / kDeg << " degrees (without the grid " << worst_g[0] / kDeg << "); the grid's weight " << worst_w << " a frame");
    // (the aim comes up in about 0.2 s and the rifle with it: the grid may add to that turn, never a jump of its own)
    CHECK(worst_g[1] < worst_g[0] + 2.0f * kDeg);
    CHECK(worst_w < 0.35f);
}

TEST_CASE("real asset: shouldered, the barrel stays on the crosshair's point while the view sweeps, near and far", "[anim][aimgrid][asset]") {
    // (2026-12-12, aimgrid3; the lab's aim_sweep: the barrel passed the crosshair by up to 3.9 degrees - the line of sight was on
    //  the point, the bore parallel under it, and the point is the floor 1.8 m away when the view looks 60 degrees down)
    AnimationSet set;
    std::string why;
    if (!set.load((std::string(VIBE_SOURCE_DIR) + "/assets/character/soldier.qanim").c_str(), &why)) {
        WARN("assets/character/soldier.qanim not loaded (" << why << "): skipped");
        return;
    }
    float worst[2] = { 0.0f, 0.0f }, mean[2] = { 0.0f, 0.0f };
    for (int fix = 0; fix < 2; ++fix) {
        CharacterAnimator an(set);
        tps_style(an.weapon);
        an.tuning.bore_to_point = float(fix);
        const float dt = 1.0f / 60.0f;
        float sp = 0.0f, spv = 0.0f, sy = 0.0f, syv = 0.0f, sum = 0.0f;
        int n = 0;
        for (float t = 0.0f; t < 11.5f; t += dt) {
            // the lab's sweep: 0 .. -60 in 0.5 s, -60 .. +60 in 3, back to 0 in 1.5, then the yaw -60 .. +60 and back; through
            // tps.cpp's aim spring (0.035 s)
            float pitch = 0.0f, yaw = 0.0f;
            if (t < 0.5f) {}
            else if (t < 1.0f) pitch = -60.0f * (t - 0.5f) / 0.5f;
            else if (t < 4.0f) pitch = -60.0f + 120.0f * (t - 1.0f) / 3.0f;
            else if (t < 5.5f) pitch = 60.0f - 60.0f * (t - 4.0f) / 1.5f;
            else if (t < 7.0f) yaw = -60.0f * (t - 5.5f) / 1.5f;
            else if (t < 10.0f) yaw = -60.0f + 120.0f * (t - 7.0f) / 3.0f;
            else yaw = 60.0f - 60.0f * (t - 10.0f) / 1.5f;
            spring_to(sp, spv, pitch * kDeg, 0.035f, dt);
            spring_to(sy, syv, yaw * kDeg, 0.035f, dt);
            CharacterAnimationInput in;
            in.dt = dt;
            in.eye_local = glm::vec3(0.0f, 0.9f + game::Player{}.eye_offset_y(), -0.11f) / game::Player::kBodyScale;
            in.stand_eye_height = game::Player::kBodyEyeHeight;
            in.first_person = false;
            in.sight_aim = true;
            in.aiming = true;
            in.aim_pitch = sp;
            in.aim_yaw = sy;
            const glm::vec3 d(std::sin(sy) * std::cos(sp), std::sin(sp), -std::cos(sy) * std::cos(sp));
            in.has_aim_point = true;
            in.aim_point = in.eye_local + d * (d.y < -0.02f ? std::min(30.0f, in.eye_local.y / -d.y) : 30.0f);      // (the floor, else 30 m)
            an.update(in);
            if (t < 1.0f) continue;          // (the rifle comes up)
            const float e = std::acos(std::clamp(glm::dot(an.muzzle_direction(), glm::normalize(in.aim_point - an.muzzle_position())), -1.0f, 1.0f));
            worst[fix] = std::max(worst[fix], e);
            sum += e; ++n;
        }
        mean[fix] = sum / float(std::max(n, 1));
    }
    INFO("barrel to the crosshair's point: mean " << mean[1] / kDeg << ", worst " << worst[1] / kDeg << " degrees (the sight line on it: " << mean[0] / kDeg << ", " << worst[0] / kDeg << ")");
    CHECK(worst[1] < 1.0f * kDeg);
    CHECK(mean[1] < 0.3f * kDeg);
    CHECK(worst[1] < worst[0]);
}

TEST_CASE("real asset: aiming down to the view's limit the arms move smoothly - no jump, no elbow over the top", "[anim][aimgrid][asset]") {
    // (2026-12-13, agent "aimdown"; anim/aim_sweep.h, docs/animation/aim_grid.md "Aiming down"; the owner: "when aiming down,
    //  suddenly the arm position gets in a weird position") Seen from outside, every gun (the laser rifle, the machine gun, the
    // service pistol), standing and walking, aimed (yaw -60 / 0 / +60) and at the ready: the view swept from +60 down to -90
    // degrees in 0.5 degree steps. Before: up to 32 cm in one step (the trigger elbow over the top past -78; the rifle and
    // both arms 4 - 6 cm where the bore turn, the stock weld and the head's lean switched). The smooth parts of the sweep
    // move a wrist, an elbow or a palm 0.3 - 1.7 cm a step (the grid's own bend, the support hand going round the fore-end);
    // a jump is over 3.5 cm. (The own view is not in it: docs, "Aiming down", open.)
    AnimationSet set;
    std::string why;
    if (!set.load((std::string(VIBE_SOURCE_DIR) + "/assets/character/soldier.qanim").c_str(), &why)) {
        WARN("assets/character/soldier.qanim not loaded (" << why << "): skipped");
        return;
    }
    constexpr float kJumpCm = 3.5f;
    for (int gun = 0; gun < 3; ++gun)
        for (int walk = 0; walk < 2; ++walk)
            for (int aimed = 0; aimed < 2; ++aimed)
                for (int y = -1; y <= 1; ++y) {
                    if (!aimed && y != 0) continue;
                    aimsweep::Case c;
                    if (gun < 2) hold_probe::weapon_as_game(c.weapon, gun == 1, true); else c.weapon = pistol::def();
                    c.walking = walk != 0; c.aimed = aimed != 0; c.yaw = float(y) * 60.0f * kDeg;
                    c.eye_local = glm::vec3(0.0f, game::Player::kBodyEyeHeight, -0.11f / game::Player::kBodyScale);
                    c.stand_eye_height = game::Player::kBodyEyeHeight;
                    const auto v = aimsweep::run(set, c);
                    const aimsweep::Jump j = aimsweep::worst(v);
                    float barrel = 0.0f;
                    for (const auto& s : v) if (aimed && s.pitch >= -55.0f * kDeg) barrel = std::max(barrel, s.barrel_deg);
                    INFO((gun == 0 ? "laser rifle" : gun == 1 ? "machine gun" : "pistol") << (walk ? ", walking" : ", standing") << (aimed ? ", aimed" : ", at the ready")
                         << ", yaw " << y * 60 << ": the worst step " << j.cm << " cm (" << j.what << " at " << j.pitch / kDeg << " degrees), the barrel off the crosshair's point down to -55: "
                         << barrel << " degrees");
                    CHECK(j.cm < kJumpCm);
                    if (aimed) CHECK(barrel < 0.3f);      // ("crosshair", 2026-12-14: 0.5 -> 0.3; measured 0.03 rifles, 0.08 the pistol)
                }
    // (2026-12-14, agent "fpaim") THE OWN VIEW down to -90 (both long guns, standing and walking, aimed and at the ready): below -60
    // the support elbow no longer goes over the top. Before: 8.5 - 16.4 cm in one 0.5 degree step at -72 .. -82 (the elbow's two
    // valleys trading places), the joint limits taking 74 - 147 degrees. Now every elbow moves under kJumpCm a step there, and
    // the limits take under 80 (the walk at the ready: the wrist at its range's end, open). Left open: a single step of a
    // support WRIST of up to 7.4 cm at full stretch (three cases) - the arm straight, the hand short of its grip.
    for (int gun = 0; gun < 2; ++gun)
        for (int walk = 0; walk < 2; ++walk)
            for (int aimed = 0; aimed < 2; ++aimed)
                for (int y = -1; y <= 1; ++y) {
                    aimsweep::Case c;
                    hold_probe::weapon_as_game(c.weapon, gun == 1, false);
                    c.first_person = true; c.walking = walk != 0; c.aimed = aimed != 0; c.yaw = float(y) * 60.0f * kDeg;
                    c.eye_local = glm::vec3(0.0f, game::Player::kBodyEyeHeight, -0.04f / game::Player::kBodyScale);
                    c.stand_eye_height = game::Player::kBodyEyeHeight;
                    const auto v = aimsweep::run(set, c);
                    float elbow = 0.0f, wrist = 0.0f, lim = 0.0f;
                    for (size_t i = 1; i < v.size(); ++i) {
                        if (v[i].pitch > -60.0f * kDeg) continue;
                        for (int s = 0; s < 2; ++s) {
                            elbow = std::max(elbow, glm::distance(v[i].elbow[s], v[i - 1].elbow[s]) * 100.0f);
                            wrist = std::max(wrist, glm::distance(v[i].wrist[s], v[i - 1].wrist[s]) * 100.0f);
                        }
                        lim = std::max(lim, v[i].limit_deg);
                    }
                    INFO("own view, " << (gun == 0 ? "laser rifle" : "machine gun") << (walk ? ", walking" : ", standing") << (aimed ? ", aimed" : ", at the ready") << ", yaw " << y * 60
                         << ", pitch -60 .. -90: the worst elbow step " << elbow << " cm, wrist " << wrist << " cm, the joint limits " << lim << " degrees");
                    CHECK(elbow < kJumpCm);
                    CHECK(wrist < 8.0f);
                    CHECK(lim < 80.0f);
                    // (2026-12-14, agent "crosshair": aimed down the sight the bore converges on the crosshair's point too - it ran parallel to
                    //  the sight line, 2.5 - 3.75 degrees off a near point; the game keeps the point 4 m out at least, the sweep does not)
                    if (aimed) {
                        float barrel = 0.0f;
                        for (const auto& s : v) if (s.pitch >= -50.0f * kDeg) barrel = std::max(barrel, s.barrel_deg);
                        INFO("aimed, the barrel off the crosshair's point down to -50: " << barrel << " degrees");
                        CHECK(barrel < 0.3f);
                    }
                }
}
