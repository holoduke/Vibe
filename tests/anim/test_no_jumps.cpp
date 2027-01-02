// NO JOINT JUMPS (docs/animation/movement_review.md). Every way of walking and every loop of somebody who stands, played through the animator as the crowd
// plays them, measured as the movement detector of the game does (src/engine/vk_engine/people/odd_moves.h "pop"): how much further a joint goes in one picture
// than in the one before and the one after. VIBE_TEST_JUMPS=1 prints every clip, the worst first.
#include <catch2/catch_test_macros.hpp>

#include "anim/character_animator.h"
#include "anim/pedestrian_motion.h"
#include "anim/stance.h"
#include "engine/hold_probe.h"
#include "fixtures.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace vibe;
using namespace vibe::anim;

namespace {

struct Jump { float by = 0.0f, at = 0.0f; const char* joint = ""; int over = 0; float kick = 0.0f, kick_at = 0.0f; const char* kicked = ""; };      // (kick: how much further a joint goes in one picture than in the one before)

// `body`: somebody's own joints at rest (empty: the skeleton the clips are made for)
Jump worst(const AnimationSet& set, ClipId clip, bool walks, uint32_t who, float limit, const std::vector<glm::vec3>& body) {
    static constexpr std::pair<Role, const char*> kJoints[] = { { Role::Head, "head" }, { Role::LeftForeArm, "left elbow" }, { Role::LeftHand, "left hand" }, { Role::RightForeArm, "right elbow" }, { Role::RightHand, "right hand" },
                                                               { Role::LeftLeg, "left knee" }, { Role::LeftFoot, "left foot" }, { Role::RightLeg, "right knee" }, { Role::RightFoot, "right foot" }, { Role::LeftToe, "left toes" }, { Role::RightToe, "right toes" } };
    const IAnimationRuntime& rt = *set.runtime; const Rig& rig = rt.rig();
    CharacterAnimator a(set); a.tuning.balance_walk = true; CharacterAnimationInput in; in.dt = 1.0f / 60.0f; in.held = HeldItem::None; in.aiming = false; in.variation = who; in.individuality = 1.0f; in.fidget_arms = 3;
    in.fidgets = 0.0f; in.grounded = true; in.body_rest = body; in.ground_height = [](void*, float, float) { return 0.0f; }; in.action_clip = clip; in.action_in_place = in.life_on_clip = true;
    const float dur = rt.clip(clip).duration;
    if (walks) {
        in.pedestrian_motion = true; in.walk_rate = 1.0f; float speed = 1.1f;
        { const auto ctx = rt.create_context(1); const glm::vec3 d = rt.root_motion(*ctx, clip, 0.0f, std::max(dur - 1e-3f, 0.1f)).t; if (dur > 0.2f) speed = std::clamp(glm::length(glm::vec2(d.x, d.z)) / dur, 0.3f, 2.2f); }
        in.velocity = in.desired_velocity = glm::vec3(0.0f, 0.0f, -speed); in.aim_pitch = pedestrian_pitch(speed, 0.26f);
    }
    Jump j; std::array<std::array<glm::vec3, std::size(kJoints)>, 4> p{}; const int n = std::min(int(60.0f * dur * 2.2f) + 90, 60 * 40);
    for (int i = 0; i < n; ++i) {
        in.position += in.velocity * in.dt; in.action_time = std::fmod(float(i) * in.dt, dur); a.update(in);
        for (size_t k = 3; k > 0; --k) p[k] = p[k - 1];
        const auto m = a.model(); std::vector<glm::vec3> J(m.size()); if (body.empty()) for (size_t b = 0; b < J.size(); ++b) J[b] = glm::vec3(m[b][3]); else J = hold_probe::drawn(set, a, body, false).P;      // (as drawn: fitted to his own arms and legs)
        const glm::vec3 chest = J[size_t(rig[Role::Spine2])];
        for (size_t k = 0; k < std::size(kJoints); ++k) p[0][k] = J[size_t(rig[kJoints[k].first])] + (k > 0 && k < 5 ? -chest : in.position);
        if (i < 80) continue;
        for (size_t k = 0; k < std::size(kJoints); ++k) {
            const float d0 = glm::distance(p[2][k], p[3][k]), d1 = glm::distance(p[1][k], p[2][k]), d2 = glm::distance(p[0][k], p[1][k]), over = 100.0f * (d1 - std::max(d0, d2));
            if (over > limit) ++j.over;
            if (over > j.by) { j.by = over; j.joint = kJoints[k].second; j.at = in.action_time; }
        }
    }
    return j;
}

// Somebody on foot without a clip of his own (the matcher's walk): `way` 0 straight on, 1 round a wide bend, 2 off and stopping again, 3 slower and quicker.
Jump on_foot(const AnimationSet& set, float speed, int way, WalkStyle style, uint32_t who, float limit, const std::vector<glm::vec3>& body, std::vector<std::string>* each) {
    static constexpr std::pair<Role, const char*> kJoints[] = { { Role::Head, "head" }, { Role::LeftForeArm, "left elbow" }, { Role::LeftHand, "left hand" }, { Role::RightForeArm, "right elbow" }, { Role::RightHand, "right hand" }, { Role::LeftLeg, "left knee" },
                                                               { Role::LeftFoot, "left foot" }, { Role::RightLeg, "right knee" }, { Role::RightFoot, "right foot" }, { Role::LeftToe, "left toes" }, { Role::RightToe, "right toes" } };
    const Rig& rig = set.runtime->rig(); CharacterAnimator a(set); a.tuning.balance_walk = true; CharacterAnimationInput in; in.dt = 1.0f / 60.0f; in.held = HeldItem::None; in.aiming = false; in.variation = who; in.individuality = 1.0f;
    in.fidget_arms = 3; in.fidgets = 0.0f; in.grounded = true; in.body_rest = body; in.ground_height = [](void*, float, float) { return 0.0f; }; in.walk_style = style; in.pedestrian_motion = true; in.life_on_clip = true;
    Jump j; std::array<std::array<glm::vec3, std::size(kJoints)>, 4> p{}; float yaw = 0.0f, v = 0.0f;
    for (int i = 0; i < 60 * 24; ++i) {
        const float T = float(i) / 60.0f, want = way == 2 ? (std::fmod(T, 6.0f) < 4.0f ? speed : 0.0f) : way == 3 ? speed * (1.0f + 0.4f * std::sin(0.9f * T)) : speed;
        v += std::clamp(want - v, -1.6f * in.dt, 1.3f * in.dt); if (way == 1) yaw += 0.5f * in.dt * std::min(1.0f, v);
        in.facing_yaw = yaw; in.velocity = v * glm::vec3(std::sin(yaw), 0.0f, -std::cos(yaw)); in.desired_velocity = want * glm::vec3(std::sin(yaw), 0.0f, -std::cos(yaw)); in.aim_pitch = pedestrian_pitch(v, 0.26f); in.position += in.velocity * in.dt;
        a.update(in);
        for (size_t k = 3; k > 0; --k) p[k] = p[k - 1];
        const auto m = a.model(); std::vector<glm::vec3> J(m.size()); if (body.empty()) for (size_t b = 0; b < J.size(); ++b) J[b] = glm::vec3(m[b][3]); else J = hold_probe::drawn(set, a, body, false).P;
        const glm::quat turn = glm::angleAxis(-yaw, glm::vec3(0.0f, 1.0f, 0.0f)); const glm::vec3 chest = J[size_t(rig[Role::Spine2])];
        for (size_t k = 0; k < std::size(kJoints); ++k) { const int b = rig[kJoints[k].first]; if (b < 0) continue; p[0][k] = turn * (J[size_t(b)] - (k > 0 && k < 5 ? chest : glm::vec3(0.0f))) + (k > 0 && k < 5 ? glm::vec3(0.0f) : in.position); }
        if (i < 80) continue;
        for (size_t k = 0; k < std::size(kJoints); ++k) {
            const float d0 = glm::distance(p[2][k], p[3][k]), d1 = glm::distance(p[1][k], p[2][k]), d2 = glm::distance(p[0][k], p[1][k]), over = 100.0f * (d1 - std::max(d0, d2));
            if (over > limit) { ++j.over; if (each) { char s[200]; std::snprintf(s, sizeof s, "   t %.3f v %.2f %s %.1f cm (%.1f %.1f %.1f) y %.3f mode %s clip %s", double(T), double(v), kJoints[k].second, double(over), double(100*d0), double(100*d1), double(100*d2), double(p[1][k].y), a.debug().mode, a.debug().clip >= 0 ? set.runtime->clip(a.debug().clip).name.c_str() : "-"); each->push_back(s); } }
            if (over > j.by) { j.by = over; j.joint = kJoints[k].second; j.at = T; }
        }
    }
    return j;
}

// Somebody who stands about, takes the posture `row` for `hold` seconds, and is back to standing (`off` 0) or walks off (1.1 m/s); then once more.
Jump taken_up(const AnimationSet& set, const stance::Stance& row, bool left, float hold, bool off, uint32_t who, float limit, const std::vector<glm::vec3>& body, std::vector<std::string>* each) {
    static constexpr std::pair<Role, const char*> kJoints[] = { { Role::Head, "head" }, { Role::LeftForeArm, "left elbow" }, { Role::LeftHand, "left hand" }, { Role::RightForeArm, "right elbow" }, { Role::RightHand, "right hand" }, { Role::LeftLeg, "left knee" },
                                                               { Role::LeftFoot, "left foot" }, { Role::RightLeg, "right knee" }, { Role::RightFoot, "right foot" } };
    const Rig& rig = set.runtime->rig(); CharacterAnimator a(set); a.tuning.balance_walk = true; CharacterAnimationInput in; in.dt = 1.0f / 60.0f; in.held = HeldItem::None; in.aiming = false; in.variation = who;
    in.individuality = 1.0f; in.fidget_arms = 3; in.fidgets = 0.0f; in.grounded = true; in.body_rest = body; in.ground_height = [](void*, float, float) { return 0.0f; }; in.pedestrian_motion = true; in.life_on_clip = true;
    const ClipId wait = set.runtime->find_clip("kimodo_live_wait_a"); const float dur = wait >= 0 ? set.runtime->clip(wait).duration : 1.0f;
    Jump j; std::array<std::array<glm::vec3, std::size(kJoints)>, 4> p{}; float v = 0.0f; const float turn = 2.0f + hold + 2.5f;
    for (int i = 0; i < int(60.0f * 2.0f * turn); ++i) {
        const float T = float(i) / 60.0f, u = std::fmod(T, turn); const bool stands = u >= 2.0f && u < 2.0f + hold; const float want = off && u >= 2.0f + hold && u < 2.0f + hold + 1.5f ? 1.1f : 0.0f;
        v += std::clamp(want - v, -1.6f * in.dt, 1.3f * in.dt); in.velocity = glm::vec3(0.0f, 0.0f, -v); in.desired_velocity = glm::vec3(0.0f, 0.0f, -want); in.aim_pitch = pedestrian_pitch(v, 0.26f); in.position += in.velocity * in.dt;
        in.stance = {}; in.action_clip = kNoClip; if (stands) { in.stance.row = &row; in.stance.left = left; in.stance.who = who; in.action_clip = wait; in.action_time = std::fmod(T, dur); }
        a.update(in);
        for (size_t k = 3; k > 0; --k) p[k] = p[k - 1];
        const auto m = a.model(); std::vector<glm::vec3> J(m.size()); if (body.empty()) for (size_t b = 0; b < J.size(); ++b) J[b] = glm::vec3(m[b][3]); else J = hold_probe::drawn(set, a, body, false).P;
        for (size_t k = 0; k < std::size(kJoints); ++k) p[0][k] = J[size_t(rig[kJoints[k].first])] + in.position;
        if (i < 80) continue;
        for (size_t k = 0; k < std::size(kJoints); ++k) {
            const float d0 = glm::distance(p[2][k], p[3][k]), d1 = glm::distance(p[1][k], p[2][k]), d2 = glm::distance(p[0][k], p[1][k]), over = 100.0f * (d1 - std::max(d0, d2));
            if (over > limit) { ++j.over; if (each) { char s[200]; std::snprintf(s, sizeof s, "   %.2f s after %s, %s %.1f cm (%.1f %.1f %.1f)", double(u < 2.0f ? u : u < 2.0f + hold ? u - 2.0f : u - 2.0f - hold), u < 2.0f ? "the round" : stands ? "taking it" : "leaving it", kJoints[k].second, double(over), double(100.0f * d0), double(100.0f * d1), double(100.0f * d2)); each->push_back(s); } }
            if (over > j.by) { j.by = over; j.joint = kJoints[k].second; j.at = u - 2.0f; }
            if (const float kick = 100.0f * std::abs(d2 - d1); kick > j.kick && k < 5) { j.kick = kick; j.kicked = kJoints[k].second; j.kick_at = u - 2.0f; }
        }
    }
    return j;
}

const AnimationSet* people() {
    static AnimationSet set; static int ok = -1;
    if (ok < 0) { const std::string dir = std::string(VIBE_SOURCE_DIR) + "/assets/character/"; std::string why; ok = set.load((dir + "soldier.qanim").c_str(), &why, (dir + "player_motion.qanim").c_str()) ? 1 : 0; if (!ok) WARN("the animation set is not there: " << why); }
    return ok ? &set : nullptr;
}

}  // namespace

TEST_CASE("real asset: no joint jumps in a way of walking or a loop of somebody who stands", "[anim][animator][asset][nojumps]") {
    const AnimationSet* set = people(); if (!set) return;
    const IAnimationRuntime& rt = *set->runtime; const bool say = std::getenv("VIBE_TEST_JUMPS") != nullptr;      // VIBE_TEST_JUMPS=1: every clip and its worst jump, printed
    struct Row { std::string name, on; Jump j; }; std::vector<Row> rows; std::vector<std::pair<std::string, std::vector<glm::vec3>>> bodies{ { "-", {} } };
    for (const char* who : { "ruben", "grace", "theo", "ilse", "magnus", "asha", "trey", "nadia" }) { std::vector<glm::vec3> g; if (hold_probe::read_joints(std::string(VIBE_SOURCE_DIR) + "/assets/people_mh/mh_" + who + "_body_lod2.qchar", 1.0f, g) && g.size() >= size_t(rt.skeleton().size())) bodies.push_back({ who, std::move(g) }); }
    for (int c = 0; c < rt.num_clips(); ++c) {
        const std::string name = rt.clip(ClipId(c)).name; const bool walks = name.rfind("kimodo_walk_", 0) == 0, stands = name.rfind("kimodo_live_", 0) == 0;
        if (!walks && !stands) continue;
        for (const auto& [who, g] : bodies) rows.push_back({ name, who, worst(*set, ClipId(c), walks, 7919u * 41u, 1.2f, g) });
    }
    std::sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) { return a.j.by > b.j.by; });
    if (say) for (const Row& r : rows) std::printf("%-30s %-7s %5.1f cm  %-12s at %.2f s, %d over 1.2\n", r.name.c_str(), r.on.c_str(), double(r.j.by), r.j.joint, double(r.j.at), r.j.over);
    CHECK(rows.size() > 15); CHECK(bodies.size() > 4);
    for (const Row& r : rows) { CAPTURE(r.name, r.on, r.j.joint, r.j.at); CHECK(r.j.by < 0.8f); }      // (2027-01-02: 6.1 before the knees and the loops were put right)
}

TEST_CASE("real asset: no joint jumps in somebody who walks, turns, stops and sets off", "[anim][animator][asset][nojumps]") {
    const AnimationSet* set = people(); if (!set) return;
    const bool say = std::getenv("VIBE_TEST_JUMPS") != nullptr;
    const std::pair<const char*, WalkStyle> styles[] = { { "natural", WalkStyle::Natural }, { "stroll", WalkStyle::Stroll }, { "purposeful", WalkStyle::Purposeful }, { "compact", WalkStyle::Compact }, { "loose", WalkStyle::Loose } };
    const char* ways[] = { "straight", "bend", "stop and go", "slower, quicker" };
    for (const float v : { 0.5f, 0.85f, 1.1f, 1.35f, 1.7f }) for (int way = 0; way < 4; ++way) for (const auto& s : styles) {
        std::vector<std::string> each; const Jump j = on_foot(*set, v, way, s.second, 7919u * 57u, 1.2f, {}, say ? &each : nullptr);
        if (say) { std::printf("%.2f m/s %-16s %-11s %5.1f cm  %-12s at %.2f s, %d over 1.2\n", double(v), ways[way], s.first, double(j.by), j.joint, double(j.at), j.over); for (size_t k = 0; k < std::min<size_t>(each.size(), 4); ++k) std::printf("%s\n", each[k].c_str()); }
        CAPTURE(v, ways[way], s.first, j.joint, j.at); CHECK(j.by < 4.0f);      // (2027-01-02: 3.2 at worst; 6.2 before, and at half a metre a second the head twitched seven times a second)
    }
}

TEST_CASE("real asset: no joint jumps in somebody who takes up a posture and leaves it again", "[anim][animator][asset][nojumps]") {
    const AnimationSet* set = people(); if (!set) return;
    const bool say = std::getenv("VIBE_TEST_JUMPS") != nullptr;
    stance::Table table; std::string why; { std::ifstream f(std::string(VIBE_SOURCE_DIR) + "/assets/character/stances.txt", std::ios::binary); std::stringstream b; b << f.rdbuf(); REQUIRE(stance::parse(b.str(), table, &why)); }
    std::vector<glm::vec3> body; REQUIRE(hold_probe::read_joints(std::string(VIBE_SOURCE_DIR) + "/assets/people_mh/mh_ruben_body_lod2.qchar", 1.0f, body));
    struct Row { std::string name; Jump j; std::vector<std::string> each; }; std::vector<Row> rows;
    for (size_t r = 0; r < table.rows.size(); r += say ? 1 : 3) for (const float hold : { 0.3f, 0.8f, 3.0f }) for (const bool off : { false, true }) {
        Row o; char n[120]; std::snprintf(n, sizeof n, "%-18s %.1f s, %s", table.rows[r].name.c_str(), double(hold), off ? "walks off" : "stands on");
        o.j = taken_up(*set, table.rows[r], (r & 1) != 0, hold, off, uint32_t(7919u * (r + 3u)), 1.2f, body, &o.each); o.name = n; rows.push_back(std::move(o));
    }
    std::sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) { return a.j.by > b.j.by; });
    if (say) for (const Row& r : rows) { std::printf("%s %5.1f cm  %-12s %d over 1.2, kick %.1f cm %s at %.2f s\n", r.name.c_str(), double(r.j.by), r.j.joint, r.j.over, double(r.j.kick), r.j.kicked, double(r.j.kick_at)); for (size_t k = 0; k < std::min<size_t>(r.each.size(), 4); ++k) std::printf("%s\n", r.each[k].c_str()); }
    CHECK(rows.size() > 50);
    for (const Row& r : rows) { CAPTURE(r.name, r.j.joint, r.j.at); CHECK(r.j.by < 1.5f); }
}
