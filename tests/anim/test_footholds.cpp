// The game's own body over the jet's stairs and through a bus's door (anim/footholds_layer.cpp): the drawn feet stand on the treads
// they are given, the drawn hand is on the rail, and no joint is thrown about when the pattern takes over or lets go.
#include "anim/character_animator.h"
#include "npc/bus_ride.h"
#include "npc/handholds.h"

#include <catch2/catch_test_macros.hpp>

#include <cstdio>
#include <functional>
#include <string>

using namespace vibe;
using npc::Regional;

namespace {
const anim::AnimationSet* game_set() {
    static anim::AnimationSet set;
    static const std::string dir = std::string(VIBE_SOURCE_DIR) + "/assets/character/";
    static const bool ok = set.load((dir + "soldier.qanim").c_str(), nullptr, (dir + "player_motion.qanim").c_str());
    return ok ? &set : nullptr;
}
struct Ground { std::function<float(float, float)> at; };
float ground_fn(void* u, float x, float z) { return static_cast<Ground*>(u)->at(x, z); }

struct Seen { float foot_off = 0, foot_slide = 0, hand_off = 0, hand_mean = 0, knee_rate = 0, knee_at = 0, foot_fast = 0, arm_rate = 0, arm_at = 0; int hand_n = 0, stands = 0; };
float turn_rate(glm::quat a, glm::quat b, float dt) { return 2.f * std::acos(std::min(1.f, std::abs(glm::dot(a, b)))) / dt; }

using Aidf = std::function<bool(glm::vec3, float, npc::Aid&)>;
Seen walk(const npc::TimedWay& w, bool back, bool aids, const Aidf& aid, const Ground& ground, int lod = 0) {
    constexpr float dt = 1.f / 60.f, pi = 3.14159265f;
    const auto& set = *game_set();
    anim::CharacterAnimator a(set);
    const auto& rig = set.runtime->rig();
    using R = anim::Role;
    const int up[2] = {rig[R::LeftUpLeg], rig[R::RightUpLeg]}, knee[2] = {rig[R::LeftLeg], rig[R::RightLeg]}, foot[2] = {rig[R::LeftFoot], rig[R::RightFoot]},
              toe[2] = {rig[R::LeftToe], rig[R::RightToe]}, hand[2] = {rig[R::LeftHand], rig[R::RightHand]}, fore[2] = {rig[R::LeftForeArm], rig[R::RightForeArm]};
    Seen o;
    glm::vec3 was_foot[2]{};
    glm::quat was_knee[2]{}, was_arm[2]{};
    int held = 0;
    bool on = false;
    float hold_t[2] = {0, 0};
    static const bool print = std::getenv("HOLDS_PRINT") != nullptr;
    for (float t = -1.5f; t < w.total(); t += dt) {
        const float at = std::max(t, 0.f), q = back ? w.total() - at : at;
        const auto s = w.step(q);
        anim::CharacterAnimationInput in;
        in.dt = dt;
        in.position = s.pos;
        in.facing_yaw = w.facing(q) + (back ? pi : 0.f);
        const glm::vec2 v = (t < 0 ? glm::vec2(0) : s.velocity) * (back ? -1.f : 1.f);
        in.velocity = in.desired_velocity = {v.x, 0, v.y};
        in.held = anim::HeldItem::None;
        in.aiming = false;
        in.lod = lod;
        in.ground_height = ground_fn; in.ground_user = const_cast<Ground*>(&ground);
        npc::Aid help;
        const bool there = aids && aid(s.pos, in.facing_yaw, help);
        const float cy = std::cos(in.facing_yaw), sy = std::sin(in.facing_yaw);
        const auto to_model = [&](glm::vec3 p) { p -= s.pos; return glm::vec3(cy * p.x + sy * p.z, p.y, -sy * p.x + cy * p.z); };
        const auto to_world = [&](glm::vec3 m) { return s.pos + glm::vec3(cy * m.x - sy * m.z, m.y, sy * m.x + cy * m.z); };
        for (int h = 0; h < 2; ++h) {
            const bool hold = there && help.hand[h].kind;
            hold_t[h] = hold ? hold_t[h] + dt : 0.f;
            if (!hold) continue;
            const auto p = npc::handholds::palm(help.hand[h], h, to_model(help.hand[h].at));
            in.hold_hands |= uint8_t(1 << h); in.hold_halflife = .15f;
            in.hold_grip[h] = p.grip; in.hold_fingers[h] = p.fingers; in.hold_palm[h] = p.palm; in.hold_curl[h] = p.curl; in.hold_elbow[h] = p.elbow;
        }
        if (there) in.footholds = help.feet;
        a.update(in);
        const auto m = a.model();
        const auto pose = a.local();
        for (int h = 0; h < 2; ++h) {
            const glm::vec3 f = to_world(glm::vec3(m[size_t(foot[h])][3])), b = to_world(glm::vec3(m[size_t(toe[h])][3]));
            const glm::quat kq = pose[size_t(knee[h])].r, uq = pose[size_t(up[h])].r;
            if (on) {
                const float r = turn_rate(was_knee[h], kq, dt);
                if (r > o.knee_rate) { o.knee_rate = r; o.knee_at = s.pos.x; }
                if (const float ar = turn_rate(was_arm[h], pose[size_t(fore[h])].r, dt); ar > o.arm_rate) { o.arm_rate = ar; o.arm_at = s.pos.x; }
                o.foot_fast = std::max(o.foot_fast, glm::length(f - was_foot[h]) / dt);
            }
            (void)uq;
            if (there && help.feet.n && a.debug().locked[h] && help.feet.u > .2f && help.feet.u < float(help.feet.n) - 1.2f) {
                // (the ball of the foot over the nearest place)
                float best = 9.f;
                for (int k = 0; k < help.feet.n; ++k) {
                    const glm::vec3 p = help.feet.at[k];
                    best = std::min(best, std::max(std::abs((b.x - p.x) * help.feet.way.x + (b.z - p.z) * help.feet.way.y) - .10f, std::abs(b.y - p.y) - .035f));
                }
                o.foot_off = std::max(o.foot_off, best);
                ++o.stands;
            }
            if (there && help.hand[h].kind && help.hand[h].open < .05f && hold_t[h] > .5f) {
                const glm::vec3 grip = to_world(glm::vec3(m[size_t(hand[h])] * glm::vec4(0, 0, 0, 1)));
                const float d = std::abs(glm::distance(grip, help.hand[h].at) - .075f);
                o.hand_off = std::max(o.hand_off, d);
                o.hand_mean += d; ++o.hand_n;
                if (print && held++ % 10 == 0) std::printf("hand %d at %.2f %.2f wrist to rail %.3f\n", h, double(s.pos.x), double(s.pos.y), double(glm::distance(grip, help.hand[h].at)));
            }
            was_foot[h] = f; was_knee[h] = kq; was_arm[h] = pose[size_t(fore[h])].r;
        }
        if (print && there && help.feet.n) {
            const auto f0 = to_world(glm::vec3(m[size_t(toe[0])][3])), f1 = to_world(glm::vec3(m[size_t(toe[1])][3])), hp = to_world(glm::vec3(m[size_t(rig[R::Hips])][3]));
            std::printf("u %.2f body %.2f %.2f hips %.2f | L %.2f %.2f %d | R %.2f %.2f %d\n", double(help.feet.u), double(s.pos.x), double(s.pos.y), double(hp.y), double(f0.x), double(f0.y), int(a.debug().locked[0]), double(f1.x), double(f1.y), int(a.debug().locked[1]));
        }
        on = t > -.5f;
    }
    if (o.hand_n) o.hand_mean /= float(o.hand_n);
    return o;
}
void tell(const char* what, const Seen& s) {
    std::printf("[treads] %-14s feet off %.3f m (%d), fastest %.1f m/s, knees %.1f rad/s at %.2f, forearms %.1f at %.2f, hand off %.3f mean %.3f (%d)\n", what, double(s.foot_off), s.stands, double(s.foot_fast),
                double(s.knee_rate), double(s.knee_at), double(s.arm_rate), double(s.arm_at), double(s.hand_off), double(s.hand_mean), s.hand_n);
}
}  // namespace

TEST_CASE("the drawn feet stand on the jet's treads and the drawn hand is on its rail", "[anim][handholds][treads]") {
    REQUIRE(game_set());
    Regional r;
    r.phase = Regional::Stand; r.p = {0, 0, 0}; r.t = 20;
    const Ground ground{[&](float x, float z) { return r.floor(x, z, 9.f, 0.f); }};
    const auto aid = [&](glm::vec3 p, float yaw, npc::Aid& a) { return npc::handholds::jet(p, yaw, 1, a); };
    const auto trip = r.apron_trip(1);
    for (const bool up : {false, true}) {
        const auto plain = walk(trip.way, up, false, aid, ground), s = walk(trip.way, up, true, aid, ground);
        tell(up ? "jet up, before" : "down, before", plain);
        tell(up ? "jet up" : "jet down", s);
        CHECK(s.stands > 300);
        CHECK(s.foot_off < .03f);
        CHECK(s.hand_n > 150);
        CHECK(s.hand_mean < .03f);
        CHECK(s.knee_rate < 20.5f);      // (18.3 on the flat before the stairs until 2027-01-01; the leg folds as far as recorded people's now)
        CHECK(s.arm_rate < 16.f);
    }
}

TEST_CASE("into a bus and out of it: the drawn feet on the step, a hand on the rail", "[anim][handholds][treads]") {
    REQUIRE(game_set());
    const npc::busride::Kerb kerb;
    const Ground ground{[&](float x, float z) { return x < .70f ? npc::busride::kFloor : x < 1.21f && std::abs(z + 2.65f) < .6f ? npc::busride::kStepTop : x > 2.4f ? kerb.top : 0.f; }};
    const auto aid = [](glm::vec3 p, float yaw, npc::Aid& a) { return npc::handholds::bus(p, yaw, 0.f, a); };
    for (const bool in : {true, false}) {
        const auto ride = in ? npc::busride::way_in(9, npc::busride::queue(0, kerb), kerb) : npc::busride::way_out(9, kerb);
        const auto plain = walk(ride.trip.way, false, false, aid, ground), s = walk(ride.trip.way, false, true, aid, ground);
        tell(in ? "in, before" : "out, before", plain);
        tell(in ? "bus in" : "bus out", s);
        CHECK(s.stands > 60);
        CHECK(s.foot_off < .03f);
        CHECK(s.hand_n > 60);
        CHECK(s.hand_mean < .055f);
        CHECK(s.knee_rate < 19.f);
        CHECK(s.arm_rate < 18.f);
    }
}
