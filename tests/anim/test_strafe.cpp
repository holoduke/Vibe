// The strafe set (2026-12-13, agent "strafe"; anim/offline/strafe_set.h, docs/animation/locomotion_data.md "The strafe set"): the
// take names, the facing turn, the loop finder, the database's rules for kTagStrafe (never mirrored, its own cruise speeds), and
// on the shipped asset: every direction there, and the animator plays the set only while a rifle is aimed.
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "fixtures.h"
#include "anim/character_animator.h"
#include "anim/offline/motion_build.h"
#include "anim/offline/strafe_set.h"

#include <cmath>
#include <random>
#include <string>

using namespace vibe::anim;
using namespace vibe::anim::offline;
using Catch::Matchers::WithinAbs;

TEST_CASE("strafe: which takes are the set's, their names, directions and tags", "[anim][strafe]") {
    StrafeTake t;
    REQUIRE(strafe_take("sw_walk_fr_s23", t));
    CHECK(t.name == "loco_strafe_walk_fr_s23");
    CHECK(t.kind == StrafeKind::Loop);
    CHECK(t.dir == 1);
    CHECK(t.gait == 0);
    CHECK(t.tags == (kTagLocomotion | kTagStrafe));
    REQUIRE(strafe_take("sw_jog_bl_s37", t));
    CHECK(t.dir == 5);
    CHECK(t.gait == 2);
    REQUIRE(strafe_take("sw_brisk_l_s51", t));
    CHECK(t.dir == 6);
    CHECK(t.gait == 1);
    REQUIRE(strafe_take("sw_start_r_s11", t));
    CHECK(t.kind == StrafeKind::Start);
    CHECK(t.tags == (kTagLocomotion | kTagStrafe | kTagTransition));
    REQUIRE(strafe_take("sw_stop_b_s11", t));
    CHECK(t.kind == StrafeKind::Stop);
    CHECK(t.dir == 4);
    REQUIRE(strafe_take("sw_plant_lr_s23", t));
    CHECK(t.kind == StrafeKind::Plant);
    CHECK(t.dir == 2);      // (the way it ends)
    // a clip the cook mirrored from the other side: its name says its own direction, a trailing "m"
    REQUIRE(strafe_take("sw_brisk_l_s51m", t));
    CHECK(t.name == "loco_strafe_brisk_l_s51m");
    CHECK(t.dir == 6);
    REQUIRE(strafe_take("sw_plant_rl_s23m", t));
    CHECK(t.dir == 6);
    for (const char* s : { "sw_walk_x_s11", "sw_walk_f", "sw_walk_f_sx", "sw_walk_f_sm", "sidewalk_left_s11", "sw_run_f_s11", "sw_plant_xy_s11", "walk_f_s11" })
        CHECK_FALSE(strafe_take(s, t));
    // the eight directions, clockwise from ahead
    CHECK_THAT(strafe_dir_angle(0), WithinAbs(0.0, 1e-6));
    CHECK_THAT(strafe_dir_angle(2), WithinAbs(1.5707963, 1e-5));
    CHECK_THAT(strafe_dir_angle(4), WithinAbs(3.1415927, 1e-5));
    CHECK_THAT(strafe_dir_angle(6), WithinAbs(-1.5707963, 1e-5));
    CHECK_THAT(strafe_dir_angle(7), WithinAbs(-0.7853982, 1e-5));
}

TEST_CASE("strafe: turning a clip's facing leaves the body where it is and turns the root", "[anim][strafe]") {
    const SkeletonDef s = fx::make_skeleton();
    RawClip c = fx::make_move_clip(s, "side", 60, 30.0f, { 1.0f, 0.0f }, kTagLocomotion);
    for (int f = 0; f < c.frames; ++f) c.at(f, 1).r = glm::angleAxis(0.2f * std::sin(0.3f * float(f)), glm::vec3(0, 1, 0));
    std::vector<glm::quat> r0, r1;
    std::vector<glm::vec3> p0, p1;
    RawClip t = c;
    turn_facing(t, 0.5f);
    for (int f : { 0, 17, 59 }) {
        clip_fk(s, c, f, r0, p0);
        clip_fk(s, t, f, r1, p1);
        for (size_t j = 1; j < p0.size(); ++j) CHECK(glm::length(p0[j] - p1[j]) < 1e-4f);
        // the root's facing is turned 0.5 rad to the right (toward +x)
        const glm::vec3 fw = t.at(f, 0).r * glm::vec3(0, 0, -1);
        CHECK_THAT(std::atan2(fw.x, -fw.z), WithinAbs(0.5, 1e-4));
    }
}

TEST_CASE("strafe: the loop finder finds the take's own period", "[anim][strafe]") {
    const SkeletonDef s = fx::make_skeleton();
    // the thighs swing at 1.5 Hz: a stride every 20 frames at 30 Hz
    RawClip c = fx::make_move_clip(s, "side", 150, 30.0f, { 1.2f, 0.0f }, kTagLocomotion);
    // (the spine sways a quarter out of step with the thighs: a swing alone is the same pose at phase p and pi - p)
    const int sp = s.find("Spine");
    for (int f = 0; f < c.frames; ++f) c.at(f, sp).r = glm::angleAxis(0.1f * std::cos(6.2831853f * 1.5f * float(f) / 30.0f), glm::vec3(0, 0, 1));
    int at = -1;
    float seam = 99.0f;
    const int len = find_strafe_loop(s, c, 20, 140, 27, 90, &at, &seam);
    REQUIRE(len > 0);
    CHECK(len % 20 == 0);
    CHECK(at >= 20);
    CHECK(at + len < 140);
    CHECK(seam < 1.0f);
    // nothing in a range shorter than the shortest loop
    CHECK(find_strafe_loop(s, c, 20, 40, 27, 90, nullptr, nullptr) == 0);
}

TEST_CASE("strafe: a loop laid end to end goes on at its pace, its seam closed; a mirrored clip goes the other way", "[anim][strafe]") {
    const SkeletonDef s = fx::make_skeleton();
    RawClip c = fx::make_move_clip(s, "side", 150, 30.0f, { 1.2f, 0.0f }, kTagLocomotion);
    // a seam to close: the spine drifts over the take
    const int sp = s.find("Spine");
    for (int f = 0; f < c.frames; ++f) c.at(f, sp).r = glm::angleAxis(0.004f * float(f), glm::vec3(1, 0, 0));
    const int a = 30, len = 40, reps = 3;
    const RawClip u = unroll_loop(c, a, len, reps);
    REQUIRE(u.frames == reps * len + 1);
    CHECK_THAT(u.info.duration, WithinAbs(double(reps * len) / 30.0, 1e-4));
    // the travel: three times the loop's, at its pace
    CHECK_THAT(u.at(u.frames - 1, 0).t.x, WithinAbs(1.2 * double(reps * len) / 30.0, 0.01));
    // the seam: the frame after a loop is the loop's first again (the spine's drift spread over it)
    for (int r = 1; r < reps; ++r) {
        const float d = glm::degrees(2.0f * std::acos(std::min(1.0f, std::fabs(glm::dot(u.at(r * len, sp).r, u.at(0, sp).r)))));
        CHECK(d < 0.05f);
    }
    // between neighbouring frames no jump larger than the take's own
    for (int f = 1; f < u.frames; ++f) {
        const float d = glm::degrees(2.0f * std::acos(std::min(1.0f, std::fabs(glm::dot(u.at(f, sp).r, u.at(f - 1, sp).r)))));
        CHECK(d < 0.5f);
    }
    // the mirror image: travels left, the feet's contacts swapped
    const RawClip m = mirror_clip(s, c);
    CHECK_THAT(m.at(m.frames - 1, 0).t.x, WithinAbs(-c.at(c.frames - 1, 0).t.x, 1e-5));
    for (int f = 0; f < c.frames; f += 7) {
        CHECK(m.contact[size_t(f) * 2] == c.contact[size_t(f) * 2 + 1]);
        CHECK(m.contact[size_t(f) * 2 + 1] == c.contact[size_t(f) * 2]);
    }
}

TEST_CASE("strafe: the database never mirrors the set, and keeps its paces apart", "[anim][strafe][motion]") {
    const SkeletonDef s = fx::make_skeleton();
    std::vector<RawClip> clips;
    clips.push_back(fx::make_move_clip(s, "plain_right", 300, 30.0f, { 1.6f, 0.0f }, kTagLocomotion));
    clips.push_back(fx::make_move_clip(s, "strafe_right", 300, 30.0f, { 1.2f, 0.0f }, kTagLocomotion | kTagStrafe));
    clips.push_back(fx::make_move_clip(s, "strafe_fwd", 300, 30.0f, { 0.0f, -2.4f }, kTagLocomotion | kTagStrafe));
    std::vector<uint8_t> blob;
    std::string why;
    REQUIRE(build_motion_database(s, clips, MotionBuildParams{}, blob, nullptr, &why));
    MotionDatabase db;
    REQUIRE(db.load(blob.data(), blob.size(), s.rig_id(), &why));
    CHECK(db.has_tag(kTagStrafe));
    CHECK(db.has_tag(kTagLocomotion | kTagStrafe));
    CHECK_FALSE(db.has_tag(kTagCrouch));
    // the paces: the strafe set's own, and the plain standing cruise without it
    CHECK_THAT(db.strafe_cruise(1), WithinAbs(1.2, 0.05));
    CHECK_THAT(db.strafe_cruise(0), WithinAbs(2.4, 0.05));
    CHECK_THAT(db.cruise_speed(false, 1), WithinAbs(1.6, 0.05));
    CHECK(db.cruise_speed(false, 0) == 0.0f);
    auto query = [](glm::vec2 vel, uint32_t req, uint32_t excl) {
        MotionQuery q;
        for (int h = 0; h < MotionSchema::kHorizons; ++h) {
            const float t = float(h + 1) / 3.0f;
            q.raw[15 + 2 * h] = vel.x * t; q.raw[16 + 2 * h] = vel.y * t;
            q.raw[21 + 2 * h] = 0.0f;      q.raw[22 + 2 * h] = -1.0f;
        }
        q.group_weight[kFootPos] = q.group_weight[kFootVel] = q.group_weight[kHipVel] = 0.0f;
        q.require_tags = req;
        q.exclude_tags = excl;
        return q;
    };
    auto clip_of = [&](const MotionMatch& m) { return m.frame < 0 ? std::string("none") : clips[size_t(db.range_of(uint32_t(m.frame)).clip)].info.name; };
    // going LEFT: the plain sidestep is found mirrored; the strafe set has no left - its right is never mirrored to stand in
    const MotionMatch plain = db.search(query({ -1.6f, 0.0f }, kTagLocomotion, kTagStrafe));
    CHECK(clip_of(plain) == "plain_right");
    CHECK(plain.mirrored);
    const MotionQuery ql = query({ -1.2f, 0.0f }, kTagLocomotion | kTagStrafe, 0);
    const MotionMatch left = db.search(ql);
    REQUIRE(left.frame >= 0);
    CHECK_FALSE(left.mirrored);
    CHECK(db.search_reference(ql).mirrored == false);
    // going right: the set's own sidestep, as captured
    const MotionMatch right = db.search(query({ 1.2f, 0.0f }, kTagLocomotion | kTagStrafe, 0));
    CHECK(clip_of(right) == "strafe_right");
    CHECK_FALSE(right.mirrored);
    // the fast search == the reference with the rule, on random queries
    std::mt19937 rng(13);
    std::uniform_real_distribution<float> u(-2.0f, 2.0f), w(0.0f, 2.0f);
    for (int it = 0; it < 40; ++it) {
        MotionQuery r;
        for (float& v : r.raw) v = u(rng);
        for (float& g : r.group_weight) g = w(rng);
        if (it % 2) r.require_tags |= kTagStrafe;
        const MotionMatch fast = db.search(r), ref = db.search_reference(r);
        REQUIRE(fast.frame >= 0);
        CHECK_THAT(fast.cost, WithinAbs(ref.cost, 1e-3f * std::max(1.0f, ref.cost)));
        if (db.range_of(uint32_t(fast.frame)).tags & kTagStrafe) CHECK_FALSE(fast.mirrored);
    }
}

namespace {
const AnimationSet* shipped_set() {
    static AnimationSet set;
    static bool tried = false, ok = false;
    if (!tried) {
        tried = true;
        std::string why;
        ok = set.load((std::string(VIBE_SOURCE_DIR) + "/assets/character/soldier.qanim").c_str(), &why);
    }
    return ok ? &set : nullptr;
}
}  // namespace

TEST_CASE("strafe: the shipped set has every direction, each going its own way", "[anim][strafe][asset]") {
    const AnimationSet* set = shipped_set();
    REQUIRE(set);
    const IAnimationRuntime& rt = *set->runtime;
    bool dir_seen[8] = {};
    int clips = 0;
    for (int id = 0; id < rt.num_clips(); ++id) {
        const ClipInfo& ci = rt.clip(id);
        if (ci.name.rfind("loco_strafe_", 0) != 0) continue;
        ++clips;
        CHECK((ci.tags & (kTagLocomotion | kTagStrafe)) == (kTagLocomotion | kTagStrafe));
        CHECK_FALSE(ci.provenance.empty());
        CHECK_FALSE(ci.licence.empty());
        StrafeTake t;
        // loco_strafe_<a>_<b>_s<seed> is sw_<a>_<b>_s<seed>
        REQUIRE(strafe_take("sw_" + ci.name.substr(12), t));
        if (t.kind != StrafeKind::Loop) continue;
        dir_seen[t.dir] = true;
        // its travel (the database's root velocity, its own frame: x right, z back, over the range) is its direction within 12
        // degrees, seen from its facing
        glm::vec2 d(0.0f);
        for (const MotionRange& r : set->db.ranges())
            if (r.clip == id)
                for (uint32_t f = r.first; f < r.first + r.count; ++f) d += glm::vec2(set->db.info(f).root_vel_x, set->db.info(f).root_vel_z);
        REQUIRE(glm::length(d) > 0.0f);
        const float ang = std::atan2(d.x, -d.y), want = strafe_dir_angle(t.dir);
        float err = std::fabs(ang - want);
        if (err > 3.14159265f) err = 6.28318531f - err;
        CAPTURE(ci.name, ang, want);
        CHECK(err < 0.21f);
    }
    CHECK(clips >= 16);
    for (int d = 0; d < 8; ++d) { CAPTURE(d); CHECK(dir_seen[d]); }
    CHECK(set->db.has_tag(kTagStrafe));
    CHECK(set->db.strafe_cruise(1) > 0.0f);
}

TEST_CASE("strafe: the animator plays the set only while a rifle is aimed, never mirrored", "[anim][strafe][asset]") {
    const AnimationSet* set = shipped_set();
    REQUIRE(set);
    auto run = [&](bool aiming, glm::vec2 vel_local, int* strafe_frames, int* mirrored_strafe) {
        CharacterAnimator an(*set);
        CharacterAnimationInput in;
        in.dt = 1.0f / 60.0f;
        in.grounded = true;
        in.aiming = aiming;
        in.held = HeldItem::Rifle;
        in.facing_yaw = 0.0f;
        in.face_travel = false;      // (the body faces the aim, as tps.cpp has it while aiming)
        // (facing -z: the local (x right, y back) is the world's x, z)
        in.velocity = glm::vec3(vel_local.x, 0.0f, vel_local.y);
        in.desired_velocity = in.velocity;
        glm::vec3 pos(0.0f);
        *strafe_frames = *mirrored_strafe = 0;
        const IAnimationRuntime& rt = *set->runtime;
        for (int f = 0; f < 240; ++f) {
            pos += in.velocity * in.dt;
            in.position = pos;
            an.update(in);
            if (f < 60) continue;
            const AnimDebug& dbg = an.debug();
            if (dbg.clip < 0) continue;
            if (rt.clip(dbg.clip).name.rfind("loco_strafe_", 0) == 0) {
                ++*strafe_frames;
                if (dbg.mirrored) ++*mirrored_strafe;
            }
        }
    };
    int sf = 0, mf = 0;
    for (glm::vec2 v : { glm::vec2(1.6f, 0.0f), glm::vec2(-1.6f, 0.0f), glm::vec2(0.0f, 1.4f), glm::vec2(1.1f, -1.1f), glm::vec2(-1.1f, 1.1f) }) {
        CAPTURE(v.x, v.y);
        run(true, v, &sf, &mf);
        CHECK(sf == 180);
        CHECK(mf == 0);
        run(false, v, &sf, &mf);
        CHECK(sf == 0);
    }
}
