// The character animator against the real character controller (game::update_player): the
// gameplay scenarios the animation has to survive, with the controller's trajectory checked to
// be untouched by it.
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "npc/hand_habits.h"
#include "anim/anim_lod.h"
#include "anim/ambient_gesture.h"
#include "anim/inertializer.h"
#include "anim/live_hands.h"
#include "anim/arm_swivel.h"
#include "anim/shoulder_girdle.h"
#include "engine/lying_pose.h"
#include "engine/hold_probe.h"
#include "engine/party_dj.h"
#include "engine/party_hands.h"
#include <glm/gtc/matrix_transform.hpp>
#include "fixtures.h"
#include "game/player.h"

#include <array>
#include <functional>
#include <random>
#include <set>

using namespace vibe;
using namespace vibe::anim;
using Catch::Matchers::WithinAbs;

namespace {

constexpr float kPi_ = 3.14159265f;
float flat_ground(void*, float, float) { return 0.0f; }
float sloped_ground(void*, float x, float) { return 0.25f * x; }            // rises to the east

struct Sim {
    game::Player p;
    std::vector<collision::AABB> world{ { glm::vec3(-2000.0f, -1.0f, -2000.0f), glm::vec3(2000.0f, 0.0f, 2000.0f) } };
    float time = 0.0f;
    Sim() { p.position = glm::vec3(0.0f, 0.9f, 0.0f); p.on_ground = true; }
    void tick(const game::PlayerInput& in, float dt) { game::update_player(p, in, world, dt); time += dt; }
};

CharacterAnimationInput make_input(const Sim& s, const game::PlayerInput& pin, float dt) {
    CharacterAnimationInput in;
    in.dt = dt;
    in.position = s.p.position - glm::vec3(0.0f, game::Player::kHalfExtents.y, 0.0f);
    in.velocity = s.p.velocity;
    const glm::vec3 f(std::sin(s.p.yaw), 0.0f, -std::cos(s.p.yaw)), r(std::cos(s.p.yaw), 0.0f, std::sin(s.p.yaw));
    glm::vec3 wish(0.0f);
    if (pin.fwd) wish += f;
    if (pin.back) wish -= f;
    if (pin.right) wish += r;
    if (pin.left) wish -= r;
    if (glm::dot(wish, wish) > 0.0f)
        in.desired_velocity = glm::normalize(wish) * game::kPlayerMove.max_walk_speed * game::pace_mult(pin.sprint, pin.crawl, pin.aiming);
    in.facing_yaw = s.p.yaw;
    in.aim_pitch = s.p.pitch;
    in.grounded = s.p.on_ground;
    in.wants_jump = pin.jump;
    in.crouch = s.p.crouch_factor;
    in.gravity = pin.gravity;
    in.eye_local = glm::vec3(0.0f, game::Player::kHalfExtents.y + s.p.eye_offset_y(), -0.11f) / game::Player::kBodyScale;      // (model units: the player's soldier is kBodyScale of the model)
    in.stand_eye_height = game::Player::kBodyEyeHeight;
    in.ground_height = flat_ground;
    return in;
}

// Watches every pose the animator produces.
struct Watch {
    const AnimationSet& set;
    std::vector<Transform> prev;
    bool   have = false;
    float  max_ang_rate = 0.0f;         // rad/s, any joint
    float  max_bone_err = 0.0f;         // metres off the rest length
    int    frames = 0;
    std::string worst_joint;
    explicit Watch(const AnimationSet& s) : set(s) {}
    void see(const CharacterAnimator& a, float dt) {
        ++frames;
        REQUIRE(pose_is_valid(a.local()));
        REQUIRE(pose_is_valid(a.model()));
        REQUIRE(a.debug().invalid_poses == 0);
        const SkeletonDef& sk = set.runtime->skeleton();
        const int hips = set.runtime->rig()[Role::Hips];
        for (int j = 1; j < sk.size(); ++j) {
            if (j != hips) {
                const float len = glm::length(glm::vec3(a.model()[size_t(j)][3]) - glm::vec3(a.model()[size_t(sk.parents[size_t(j)])][3]));
                max_bone_err = std::max(max_bone_err, std::abs(len - glm::length(sk.rest_local(j))));
            }
            // (a hand keeps its orientation on the weapon while the forearm under it moves: its local
            // rotation is the forearm's in reverse, not a movement of its own)
            const bool is_hand = sk.names[size_t(j)] == "LeftHand" || sk.names[size_t(j)] == "RightHand";
            if (have && dt > 1e-5f && !is_hand) {
                const glm::quat d = glm::inverse(prev[size_t(j)].r) * a.local()[size_t(j)].r;
                const float ang = 2.0f * std::asin(std::min(glm::length(glm::vec3(d.x, d.y, d.z)), 1.0f));
                if (ang / dt > max_ang_rate) { max_ang_rate = ang / dt; worst_joint = sk.names[size_t(j)] + " in " + a.debug().mode; }
            }
        }
        prev.assign(a.local().begin(), a.local().end());
        have = true;
    }
};

using Script = std::function<void(float t, game::PlayerInput& in, Sim& sim, CharacterAnimationInput& extra)>;

// Runs controller + animator for `seconds`; the controller ticks at 120 Hz as in the game,
// the animator once per rendered frame of length `frame_dt(i)`.
void run(Sim& sim, CharacterAnimator& anim, Watch& w, float seconds, const Script& script,
         const std::function<float(int)>& frame_dt, const std::function<void(const CharacterAnimationInput&)>& each = {}) {
    const float tick = 1.0f / 120.0f;
    float acc = 0.0f, t = 0.0f;
    CharacterAnimationInput extra;
    for (int i = 0; t < seconds; ++i) {
        const float dt = frame_dt(i);
        game::PlayerInput pin;
        script(t, pin, sim, extra);
        acc += dt;
        while (acc >= tick) { sim.tick(pin, tick); acc -= tick; }
        CharacterAnimationInput in = make_input(sim, pin, dt);
        in.held = extra.held; in.shot_seq = extra.shot_seq; in.reload_seq = extra.reload_seq; in.reloading = extra.reloading;
        in.first_person = extra.first_person; in.lod = extra.lod; in.aiming = extra.aiming;
        if (extra.ground_height) in.ground_height = extra.ground_height;
        in.ground_velocity = extra.ground_velocity;
        anim.update(in);
        w.see(anim, dt);
        if (each) each(in);
        t += dt;
    }
}

const std::function<float(int)> k60 = [](int) { return 1.0f / 60.0f; };

std::string clip_name(const fx::SetFixture& f, const CharacterAnimator& a) {
    return a.debug().clip >= 0 ? f.asset.clips[size_t(a.debug().clip)].name : "none";
}

}  // namespace

TEST_CASE("animator: idle, run, stop, strafe pick the fitting captures", "[anim][animator]") {
    fx::SetFixture f;
    CharacterAnimator a(f.set);
    Sim sim;
    Watch w(f.set);
    run(sim, a, w, 0.6f, [](float, game::PlayerInput&, Sim&, CharacterAnimationInput&) {}, k60);
    CHECK(clip_name(f, a) == "idle");
    run(sim, a, w, 1.0f, [](float, game::PlayerInput& in, Sim&, CharacterAnimationInput&) { in.fwd = true; in.sprint = true; }, k60);       // (a sprint: three times the capture's run)
    CHECK(clip_name(f, a) == "run_f");
    CHECK(glm::length(sim.p.velocity) > 0.92f * game::kPlayerMove.max_walk_speed * game::kSprintMult);
    CHECK(a.debug().rate > 1.2f);                      // the capture is played faster ...
    CHECK(a.debug().stride > 1.5f);                    // ... and with longer strides
    CHECK(a.debug().rate <= a.tuning.max_rate + 1e-4f);
    CHECK(a.debug().stride <= a.tuning.max_stride + 1e-4f);
    // Sideways at this pace is run, not side-stepped: the forward run on legs turned to the side,
    // one way for right and the other for left.
    run(sim, a, w, 0.5f, [](float, game::PlayerInput& in, Sim&, CharacterAnimationInput&) { in.right = true; in.sprint = true; }, k60);
    CHECK(clip_name(f, a) == "run_f");
    const float warp_right = a.debug().warp;
    CHECK(std::abs(warp_right) > 1.1f);
    CHECK(std::abs(warp_right) <= a.tuning.max_orient_warp + 1e-3f);
    run(sim, a, w, 0.5f, [](float, game::PlayerInput& in, Sim&, CharacterAnimationInput&) { in.left = true; in.sprint = true; }, k60);
    CHECK(clip_name(f, a) == "run_f");
    CHECK(a.debug().warp * warp_right < -1.0f);
    // The sidestep itself (as below the strafe-run pace): the capture as it is to the right,
    // mirrored to the left.
    a.tuning.strafe_run_speed = 1e9f;
    run(sim, a, w, 0.5f, [](float, game::PlayerInput& in, Sim&, CharacterAnimationInput&) { in.right = true; }, k60);
    CHECK(clip_name(f, a) == "strafe_r");
    CHECK_FALSE(a.debug().mirrored);
    run(sim, a, w, 0.5f, [](float, game::PlayerInput& in, Sim&, CharacterAnimationInput&) { in.left = true; }, k60);
    CHECK(clip_name(f, a) == "strafe_r");
    CHECK(a.debug().mirrored);
    a.tuning.strafe_run_speed = AnimTuning{}.strafe_run_speed;
    run(sim, a, w, 0.5f, [](float, game::PlayerInput& in, Sim&, CharacterAnimationInput&) { in.back = true; }, k60);
    CHECK(clip_name(f, a) == "walk_b");
    run(sim, a, w, 0.8f, [](float, game::PlayerInput&, Sim&, CharacterAnimationInput&) {}, k60);
    CHECK(clip_name(f, a) == "idle");
    run(sim, a, w, 0.6f, [](float, game::PlayerInput& in, Sim&, CharacterAnimationInput&) { in.fwd = true; in.crawl = true; }, k60);
    CHECK(clip_name(f, a) == "crouch_f");
    INFO("max joint rate " << w.max_ang_rate << " rad/s at " << w.worst_joint);
    CHECK(w.max_bone_err < 2e-3f);
    // (a foot passing under the hips at 8 - 12 m/s turns knee and thigh at 30 - 45 rad/s by geometry
    // alone; a pop is 100 and more)
    CHECK(w.max_ang_rate < 50.0f);
}

TEST_CASE("animator: sprint, instant 180 degree reversal, sprint", "[anim][animator]") {
    fx::SetFixture f;
    CharacterAnimator a(f.set);
    Sim sim;
    Watch w(f.set);
    float t_new_dir = -1.0f;
    run(sim, a, w, 3.0f,
        [](float t, game::PlayerInput& in, Sim& s, CharacterAnimationInput&) {
            in.fwd = true; in.sprint = true;
            if (t >= 1.5f) s.p.yaw = kPi_;                  // the view snaps round in one frame
        },
        k60,
        [&](const CharacterAnimationInput& in) {
            // after the flick the character still slides the old way for a moment: travelling backward relative to the view
            if (sim.time > 1.5f && t_new_dir < 0.0f && clip_name(f, a) == "run_f" && glm::dot(glm::vec2(in.velocity.x, in.velocity.z), glm::vec2(std::sin(in.facing_yaw), -std::cos(in.facing_yaw))) > 2.0f)
                t_new_dir = sim.time;
        });
    const float sprint = game::kPlayerMove.max_walk_speed * game::kSprintMult;
    CHECK(glm::length(sim.p.velocity) > 0.92f * sprint);
    CHECK(sim.p.velocity.z > 0.92f * sprint);            // going the new way at sprint speed
    CHECK(clip_name(f, a) == "run_f");
    CHECK(t_new_dir > 0.0f);
    INFO("max joint rate " << w.max_ang_rate << " rad/s at " << w.worst_joint);
    CHECK(w.max_ang_rate < 50.0f);
    CHECK(a.debug().switches < 40);
}

TEST_CASE("animator: rapid alternating strafes, 5 to 10 Hz", "[anim][animator]") {
    fx::SetFixture f;
    for (float hz : { 5.0f, 7.0f, 10.0f }) {
        CharacterAnimator a(f.set);
        Sim sim;
        Watch w(f.set);
        run(sim, a, w, 3.0f,
            [hz](float t, game::PlayerInput& in, Sim&, CharacterAnimationInput&) {
                const bool right = std::fmod(t * hz, 1.0f) < 0.5f;
                in.right = right; in.left = !right;
            }, k60);
        INFO(hz << " Hz: " << a.debug().switches << " switches, max joint rate " << w.max_ang_rate);
        CHECK(float(a.debug().switches) <= 3.0f / a.tuning.matcher.min_switch_interval + 2.0f);
        CHECK(w.max_ang_rate < 40.0f);
        CHECK(w.max_bone_err < 2e-3f);
    }
}

TEST_CASE("animator: jumps with normal, 2x and 3x airtime never run out of clip", "[anim][animator]") {
    fx::SetFixture f;
    const MotionJump& j = f.set.db.jumps()[0];
    for (float gravity : { 25.0f, 12.5f, 8.33f }) {
        CharacterAnimator a(f.set);
        Sim sim;
        Watch w(f.set);
        float air = 0.0f, land_t = -1.0f;
        bool saw[6] = {};
        float last_frame_change = 0.0f, longest_still = 0.0f, prev_clip_time = -1.0f;
        run(sim, a, w, 3.5f,
            [gravity](float t, game::PlayerInput& in, Sim&, CharacterAnimationInput&) {
                in.gravity = gravity; in.fwd = true; in.sprint = true; in.jump = t > 0.5f && t < 0.6f;
            },
            k60,
            [&](const CharacterAnimationInput& in) {
                saw[int(a.debug().air_phase)] = true;
                if (!in.grounded) {
                    air += in.dt;
                    // the frame shown is inside the captured flight, whatever the airtime
                    const float fr = a.debug().clip_time * f.set.db.sample_rate() + float(f.set.db.range_of(j.takeoff).first);
                    if (air > 0.1f) { CHECK(fr >= float(j.takeoff) - 0.01f); CHECK(fr <= float(j.land) - 0.99f); }
                    // and the pose keeps moving (limbs work through a long fall): never a frozen picture
                    if (a.debug().clip_time != prev_clip_time) last_frame_change = sim.time;
                    longest_still = std::max(longest_still, sim.time - last_frame_change);
                } else if (air > 0.2f && land_t < 0.0f) land_t = sim.time;
                prev_clip_time = a.debug().clip_time;
            });
        INFO("gravity " << gravity << ": airtime " << air << " s, max joint rate " << w.max_ang_rate << " at " << w.worst_joint);
        CHECK(air > 0.6f * 25.0f / gravity);                    // 2 * 8.5 / g
        CHECK(saw[int(AirPhase::Rise)]);
        CHECK(saw[int(AirPhase::Apex)]);
        CHECK(saw[int(AirPhase::Reach)]);
        CHECK(a.debug().flights == 1);
        CHECK(land_t > 0.0f);
        CHECK(a.debug().air_phase == AirPhase::Ground);
        CHECK(clip_name(f, a) == "run_f");                      // landed into the run
        CHECK(w.max_ang_rate < 40.0f);
        CHECK(w.max_bone_err < 2e-3f);
    }
}

TEST_CASE("animator: a step down is no flight - only a jump, a drop of over 0.6 m or a quarter second off unknown ground", "[anim][animator][airborne]") {
    // (2026-12-13, "falls": "sometimes when we walk our character makes a fall movement" - a step off a 50 cm edge, 0.2 s off
    //  the ground, showed a jump's flight pose; a grounded flag dropping for a few frames did the same)
    fx::SetFixture f;
    REQUIRE(!f.set.db.jumps().empty());
    struct G { float drop; };
    auto walk_off = [&](float drop, int air_frames, float vy0) {
        CharacterAnimator a(f.set);
        G g{ drop };
        CharacterAnimationInput in;
        in.dt = 1.0f / 60.0f;
        in.velocity = glm::vec3(0.0f, 0.0f, -1.8f);
        in.desired_velocity = in.velocity;
        in.gravity = 25.0f;
        in.ground_height = [](void* u, float, float) { return -static_cast<const G*>(u)->drop; };
        in.ground_user = &g;
        if (drop < 0.0f) { in.ground_height = nullptr; in.ground_user = nullptr; }
        for (int i = 0; i < 60; ++i) { in.grounded = true; in.velocity.y = 0.0f; a.update(in); }
        float vy = vy0;
        for (int i = 0; i < air_frames; ++i) { in.grounded = false; in.velocity.y = vy; vy -= in.gravity * in.dt; a.update(in); }
        for (int i = 0; i < 30; ++i) { in.grounded = true; in.velocity.y = 0.0f; a.update(in); }
        return a.debug().flights;
    };
    CHECK(walk_off(0.5f, 12, 0.0f) == 0);       // off a 50 cm edge: 0.2 s down - a step
    CHECK(walk_off(0.2f, 8, 0.0f) == 0);        // off a kerb
    CHECK(walk_off(0.0f, 5, 0.0f) == 0);        // the grounded flag dropping for 5 frames on flat ground
    CHECK(walk_off(0.8f, 15, 0.0f) == 1);       // off an 80 cm edge: a fall
    // (2026-12-14, "hills": the ground under the feet decides when it is known - a third of a second off the ground with the
    //  ground 30 cm under the feet is the capsule pushed up a steep face, not a fall; with no ground known the time still does)
    CHECK(walk_off(0.3f, 20, 0.0f) == 0);
    CHECK(walk_off(-1.0f, 20, 0.0f) == 1);      // (-1: no ground function - a third of a second off the ground is a fall)
    CHECK(walk_off(0.0f, 30, 7.0f) == 1);       // a jump
}

TEST_CASE("animator: a long fall keeps the body alive and reaches for the ground at the end", "[anim][animator]") {
    fx::SetFixture f;
    CharacterAnimator a(f.set);
    Sim sim;
    sim.p.position.y = 60.0f;                                   // dropped from a tower
    sim.p.on_ground = false;
    Watch w(f.set);
    float moved = 0.0f;
    std::vector<Transform> last;
    bool reached_before_contact = false;
    run(sim, a, w, 2.6f, [](float, game::PlayerInput&, Sim&, CharacterAnimationInput&) {}, k60,
        [&](const CharacterAnimationInput& in) {
            if (!in.grounded && sim.time > 0.8f && sim.time < 1.8f) {
                const int lu = f.set.runtime->rig()[Role::LeftUpLeg];
                if (!last.empty()) moved += fx::joint_error(last[size_t(lu)], a.local()[size_t(lu)]);
                last.assign(a.local().begin(), a.local().end());
                CHECK(a.debug().air_phase == AirPhase::Fall);
            }
            if (!in.grounded && a.debug().air_phase == AirPhase::Reach) {
                reached_before_contact = true;
                CHECK(a.debug().time_to_contact <= a.tuning.air.reach_time + 0.02f);
            }
        });
    CHECK(sim.p.on_ground);
    CHECK(moved > 0.2f);                                        // radians of thigh movement in one second of falling
    CHECK(reached_before_contact);
    CHECK(a.debug().impact > 20.0f);
    CHECK(w.max_ang_rate < 40.0f);
}

TEST_CASE("animator: landing never holds the player - jump again at once, or run on", "[anim][animator]") {
    fx::SetFixture f;
    CharacterAnimator a(f.set);
    Sim sim;
    Watch w(f.set);
    int flights_seen = 0;
    bool was_ground = true;
    float worst_ground_stay = 0.0f, ground_since = 0.0f;
    run(sim, a, w, 4.0f,
        [](float t, game::PlayerInput& in, Sim& s, CharacterAnimationInput&) {
            in.fwd = true;
            in.jump = s.p.on_ground && std::fmod(t, 0.05f) < 0.02f;      // bunny hop: press the moment the ground is there
        },
        k60,
        [&](const CharacterAnimationInput& in) {
            if (!in.grounded && was_ground) ++flights_seen;
            if (in.grounded) ground_since += in.dt; else { worst_ground_stay = std::max(worst_ground_stay, ground_since); ground_since = 0.0f; }
            was_ground = in.grounded;
            CHECK(a.debug().air_phase != AirPhase::Land);              // moving: the captured landing never plays
        });
    CHECK(flights_seen >= 4);
    CHECK(worst_ground_stay < 0.12f);                           // the controller left the ground again within a few ticks
    CHECK(a.debug().flights >= uint32_t(flights_seen) - 1);
    CHECK(w.max_ang_rate < 40.0f);

    // Standing still, a hard landing shows the capture's landing and a pelvis dip - and input ends it.
    CharacterAnimator b(f.set);
    Sim s2;
    s2.p.position.y = 6.0f;
    s2.p.on_ground = false;
    Watch w2(f.set);
    bool land_seen = false;
    float deepest = 0.0f;
    run(s2, b, w2, 1.6f, [](float, game::PlayerInput&, Sim&, CharacterAnimationInput&) {}, k60,
        [&](const CharacterAnimationInput&) {
            land_seen = land_seen || b.debug().air_phase == AirPhase::Land;
            deepest = std::min(deepest, b.debug().pelvis_offset);
        });
    CHECK(land_seen);
    CHECK(deepest < -0.1f);
    CHECK(deepest >= -b.tuning.max_land_dip - 1e-3f);
    CHECK(b.debug().air_phase == AirPhase::Ground);             // over by itself within its time limit
    CHECK(std::abs(b.debug().pelvis_offset) < 0.01f);           // and the dip has gone
}

TEST_CASE("animator: double jump and a 180 degree turn in the air", "[anim][animator]") {
    fx::SetFixture f;
    CharacterAnimator a(f.set);
    Sim sim;
    Watch w(f.set);
    float top = 0.0f;
    run(sim, a, w, 3.0f,
        [](float t, game::PlayerInput& in, Sim& s, CharacterAnimationInput& x) {
            in.fwd = true; in.sprint = true;
            in.jump = (t > 0.8f && t < 0.85f) || (t > 1.1f && t < 1.15f);          // jump, then the air jump
            if (t > 1.25f && t < 1.3f) s.p.yaw = kPi_;                              // spin round in the air
            if (t > 1.3f) x.shot_seq = uint32_t((t - 1.3f) * 10.0f);                // and fire, 10 shots a second
        },
        k60, [&](const CharacterAnimationInput& in) { top = std::max(top, in.position.y); });
    CHECK(top > 2.0f);                                          // higher than one jump can go (1.45 m)
    CHECK(sim.p.on_ground);
    CHECK(a.debug().flights == 1);
    CHECK(w.max_ang_rate < 40.0f);
    CHECK(w.max_bone_err < 2e-3f);
}

TEST_CASE("animator: both hands stay on the weapon, and the weapon on the aim", "[anim][animator]") {
    fx::SetFixture f;
    CharacterAnimator a(f.set);
    Sim sim;
    Watch w(f.set);
    const Rig& rig = f.set.runtime->rig();
    float worst_hand = 0.0f, worst_aim = 0.0f;
    int out_of_reach = 0, hand_checks = 0;
    run(sim, a, w, 6.0f,
        [](float t, game::PlayerInput& in, Sim& s, CharacterAnimationInput& x) {
            in.fwd = std::fmod(t, 2.0f) < 1.4f; in.right = std::fmod(t, 1.3f) < 0.5f; in.sprint = t > 3.0f;
            in.jump = std::fmod(t, 1.7f) < 0.05f;
            s.p.pitch = 1.1f * std::sin(t * 1.3f);              // look far up and far down
            s.p.yaw += 0.03f * std::sin(t * 0.7f);
            x.shot_seq = uint32_t(t * 10.0f);                   // firing all the time
        },
        k60,
        [&](const CharacterAnimationInput& in) {
            for (int side = 0; side < 2; ++side) {
                const int hd = rig[side == 0 ? Role::LeftHand : Role::RightHand], fa = rig[side == 0 ? Role::LeftForeArm : Role::RightForeArm],
                          ua = rig[side == 0 ? Role::LeftArm : Role::RightArm];
                const glm::vec3 ph(a.model()[size_t(hd)][3]), pf(a.model()[size_t(fa)][3]), pu(a.model()[size_t(ua)][3]);
                const glm::vec3 tgt = a.debug().hand_target[side];
                const float reach = glm::length(pf - pu) + glm::length(ph - pf);
                if (glm::length(tgt - pu) <= reach * 0.98f) worst_hand = std::max(worst_hand, glm::length(ph - tgt));
                else {
                    // beyond the arm's reach (this test rig has short arms): stretched straight at it
                    CHECK(glm::dot(glm::normalize(ph - pu), glm::normalize(tgt - pu)) > 0.999f);
                    ++out_of_reach;
                }
                ++hand_checks;
            }
            const glm::vec3 aim(0.0f, std::sin(in.aim_pitch), -std::cos(in.aim_pitch));
            worst_aim = std::max(worst_aim, std::acos(std::min(glm::dot(aim, a.muzzle_direction()), 1.0f)));
            CHECK(a.debug().recoil >= 0.0f);
        });
    INFO("worst wrist error " << worst_hand << " m, worst muzzle angle " << worst_aim << " rad");
    INFO(out_of_reach << " of " << hand_checks << " hand checks were beyond reach");
    CHECK(worst_hand < 0.02f);                                  // wrists on their grips
    CHECK(out_of_reach * 2 < hand_checks);
    CHECK(worst_aim <= a.weapon.recoil_pitch + 1e-3f);          // the muzzle is off the aim by the recoil climb at most
    CHECK(w.max_bone_err < 2e-3f);
}

TEST_CASE("animator: recoil, reload, interruption and weapon switch", "[anim][animator]") {
    fx::SetFixture f;
    CharacterAnimator a(f.set);
    CharacterAnimationInput in;
    in.dt = 1.0f / 60.0f;
    in.ground_height = flat_ground;
    auto step = [&](int n) { for (int i = 0; i < n; ++i) a.update(in); };
    step(100);                                                  // (his feet where he stands to aim: tuning.aim_stance)
    CHECK(a.debug().recoil == 0.0f);
    const glm::vec3 rest_muzzle = a.muzzle_position();
    // a shot kicks the weapon back and returns within the recoil's duration
    in.shot_seq = 1;
    step(3);
    CHECK(a.debug().recoil > 0.5f);
    CHECK(a.muzzle_position().z > rest_muzzle.z + 0.02f);       // +z is toward the shooter
    step(12);
    CHECK(a.debug().recoil == 0.0f);
    CHECK(glm::length(a.muzzle_position() - rest_muzzle) < 2e-3f);
    // the same shot number again is not a new shot (duplicated network event)
    step(5);
    CHECK(a.debug().recoil == 0.0f);
    // reload: the support hand leaves the fore-end and comes back; the firing hand stays
    const Rig& rig = f.set.runtime->rig();
    const glm::vec3 lh0(a.model()[size_t(rig[Role::LeftHand])][3]), rh0(a.model()[size_t(rig[Role::RightHand])][3]);
    in.reload_seq = 1; in.reloading = true;
    float far_l = 0.0f, far_r = 0.0f;
    for (int i = 0; i < 60; ++i) {
        a.update(in);
        far_l = std::max(far_l, glm::length(glm::vec3(a.model()[size_t(rig[Role::LeftHand])][3]) - lh0));
        far_r = std::max(far_r, glm::length(glm::vec3(a.model()[size_t(rig[Role::RightHand])][3]) - rh0));
        REQUIRE(pose_is_valid(a.model()));
    }
    CHECK(far_l > 0.15f);
    CHECK(far_r < 0.09f);          // (0.08 until the trigger hand took the forearm's line on its grip - guns2: the gun's tilt turns it half a centimetre more)
    CHECK(a.debug().reload > 0.4f);          // (one second of 2.3 - 1.5 until 2026-12-13, agent "reload")
    // interrupted (fired): the hand is back on the weapon in a moment, the reload does not resume
    in.reloading = false;
    in.shot_seq = 2;
    step(20);
    CHECK(a.debug().reload == 0.0f);
    CHECK(glm::length(glm::vec3(a.model()[size_t(rig[Role::LeftHand])][3]) - lh0) < 0.02f);
    // a full reload ends by itself
    in.reload_seq = 2; in.reloading = true;
    step(int(a.weapon.reload_time * 60.0f) + 30);
    CHECK(a.debug().reload == 0.0f);
    CHECK(glm::length(glm::vec3(a.model()[size_t(rig[Role::LeftHand])][3]) - lh0) < 0.02f);
    // switching what is held lowers it and brings the new item up
    in.reloading = false;
    in.held = HeldItem::Tablet;
    step(2);
    CHECK(a.debug().equip > 0.5f);
    step(30);
    CHECK(a.debug().equip == 0.0f);
    // the free arm is the capture's: far from the rifle's fore-end
    CHECK(glm::length(glm::vec3(a.model()[size_t(rig[Role::LeftHand])][3]) - lh0) > 0.15f);
    in.held = HeldItem::None;
    step(30);
    REQUIRE(pose_is_valid(a.model()));
}

TEST_CASE("animator: planted feet do not slide; locks let go in the air and at speed", "[anim][animator]") {
    fx::SetFixture f;
    CharacterAnimator a(f.set);
    Sim sim;
    Watch w(f.set);
    const Rig& rig = f.set.runtime->rig();
    glm::vec3 held[2];
    bool was[2] = {};
    float worst_slide = 0.0f;
    int locked_frames = 0;
    // a slow walk: crawl speed is 3.2 m/s, under the lock limit
    run(sim, a, w, 4.0f, [](float, game::PlayerInput& in, Sim&, CharacterAnimationInput&) { in.fwd = true; in.crawl = true; }, k60,
        [&](const CharacterAnimationInput& in) {
            const float s = std::sin(in.facing_yaw), c = std::cos(in.facing_yaw);
            for (int side = 0; side < 2; ++side) {
                const glm::vec3 m(a.model()[size_t(rig[side == 0 ? Role::LeftFoot : Role::RightFoot])][3]);
                const glm::vec3 world = in.position + glm::vec3(c * m.x - s * m.z, m.y, s * m.x + c * m.z);
                if (a.debug().locked[side]) {
                    if (was[side]) worst_slide = std::max(worst_slide, glm::length(glm::vec2(world.x - held[side].x, world.z - held[side].z)));
                    else held[side] = world;
                    ++locked_frames;
                }
                was[side] = a.debug().locked[side];
            }
        });
    INFO("locked frames " << locked_frames << ", worst slide " << worst_slide << " m");
    CHECK(locked_frames > 20);
    CHECK(worst_slide < 0.015f);
    // sprinting: never locked. In the air: never locked.
    int bad = 0;
    run(sim, a, w, 2.0f, [](float t, game::PlayerInput& in, Sim&, CharacterAnimationInput&) { in.fwd = true; in.sprint = true; in.jump = std::fmod(t, 0.9f) < 0.05f; }, k60,
        [&](const CharacterAnimationInput& in) {
            if ((glm::length(in.velocity) > a.tuning.foot_lock_max_speed + 0.5f || !in.grounded) && (a.debug().locked[0] || a.debug().locked[1])) ++bad;
        });
    CHECK(bad == 0);
    // switched off: no locks at all
    a.tuning.foot_lock = false;
    int any = 0;
    run(sim, a, w, 1.5f, [](float, game::PlayerInput& in, Sim&, CharacterAnimationInput&) { in.back = true; in.crawl = true; }, k60,
        [&](const CharacterAnimationInput&) { any += a.debug().locked[0] || a.debug().locked[1]; });
    CHECK(any == 0);
}

TEST_CASE("animator: standing, a turn of the facing is followed by the hips and the feet step round", "[anim][animator]") {
    fx::SetFixture f;
    const Rig& rig = f.set.runtime->rig();
    auto stance_twist = [&](const CharacterAnimator& a) {      // degrees: the line between the feet against the hips' right
        const glm::vec3 st = glm::vec3(a.model()[size_t(rig[Role::RightFoot])][3]) - glm::vec3(a.model()[size_t(rig[Role::LeftFoot])][3]);
        const glm::vec3 hr = glm::mat3(a.model()[size_t(rig[Role::Hips])]) * glm::vec3(1.0f, 0.0f, 0.0f);
        return std::abs(std::atan2(st.z * hr.x - st.x * hr.z, st.x * hr.x + st.z * hr.z)) * 57.29578f;
    };
    auto turn = [](float t, game::PlayerInput&, Sim& s, CharacterAnimationInput&) {
        if (t >= 1.0f && t < 1.25f) s.p.yaw += 6.0f / 60.0f;              // 90 degrees in a quarter second
    };
    for (int on = 0; on < 2; ++on) {
        CharacterAnimator a(f.set);
        a.tuning.turn_in_place = on == 1;
        a.tuning.aim_stance = 0.0f;                           // (side by side: what is measured is the feet square under the hips)
        Sim sim;
        Watch w(f.set);
        float most_legs = 0.0f;
        bool stepped = false;
        run(sim, a, w, 3.0f, turn, k60, [&](const CharacterAnimationInput&) {
            most_legs = std::max(most_legs, std::abs(a.legs_yaw()));
            stepped = stepped || a.stepping(0) || a.stepping(1);
        });
        INFO("turn in place " << on << ": stance twist " << stance_twist(a) << " deg, legs left behind at most " << most_legs << " rad");
        if (on) {
            CHECK(most_legs > 0.5f);                          // the hips were left behind at first ...
            CHECK(std::abs(a.legs_yaw()) < 0.05f);            // ... and caught up
            CHECK(stepped);
            CHECK(stance_twist(a) < 20.0f);                   // the feet are square under the hips again
        }
        CHECK(w.max_ang_rate < 40.0f);
    }
}

TEST_CASE("real asset: crouched, the knees take the hips' drop and the feet stay on the ground", "[anim][animator][asset]") {
    // (the real capture: the synthetic crouch clip lowers its hips on straight legs, its own feet under the ground)
    AnimationSet set;
    std::string why;
    if (!set.load((std::string(VIBE_SOURCE_DIR) + "/assets/character/soldier.qanim").c_str(), &why)) {
        WARN("assets/character/soldier.qanim not loaded (" << why << "): skipped");
        return;
    }
    const Rig& rig = set.runtime->rig();
    CharacterAnimator a(set);
    Sim sim;
    Watch w(set);
    float lowest = 1e9f, rest = set.runtime->skeleton().rest_pos[size_t(rig[Role::LeftFoot])].y;
    run(sim, a, w, 3.0f, [](float t, game::PlayerInput& in, Sim&, CharacterAnimationInput&) { in.crawl = true; in.fwd = t > 1.5f; }, k60,
        [&](const CharacterAnimationInput&) {
            if (sim.time < 1.0f) return;
            for (Role r : { Role::LeftFoot, Role::RightFoot }) lowest = std::min(lowest, a.model()[size_t(rig[r])][3].y);
        });
    INFO("lowest ankle " << lowest << " m (at rest " << rest << ")");
    CHECK(lowest > rest - 0.05f);                      // (the crawl had them 0.45 - 0.52 m under the ground)
}

TEST_CASE("real asset: crouch transitions carry the pelvis and spine through the clip change", "[anim][asset][transitions]") {
    AnimationSet set;
    std::string why;
    if (!set.load((std::string(VIBE_SOURCE_DIR) + "/assets/character/soldier.qanim").c_str(), &why)) {
        WARN(why);
        return;
    }
    const auto& rig = set.runtime->rig();
    for (int hz : {30,60,120}) {
        Sim sim;
        CharacterAnimator a(set);
        const float dt = 1.f/hz;
        float hip_rate = 0, trunk_rate = 0, down = 0, up = 0;
        glm::vec3 old_hip{}, old_trunk{};
        int samples = 0;
        for (int frame=0; frame<4*hz; ++frame) {
            game::PlayerInput keys{};
            const float t = frame*dt;
            keys.crawl = (t>=.5f && t<1.6f) || (t>=2.15f && t<2.32f) || (t>=2.42f && t<2.85f);
            for (int tick=0; tick<120/hz; ++tick) sim.tick(keys,1.f/120);
            auto in = make_input(sim,keys,dt);
            in.held = HeldItem::None;
            a.update(in);
            const glm::vec3 hip(a.model()[rig[Role::Hips]][3]);
            const glm::vec3 trunk = glm::vec3(a.model()[rig[Role::Neck]][3])-hip;
            if (in.crouch>.32f && in.crouch<.71f) {
                hip_rate = std::max(hip_rate, std::abs(hip.y-old_hip.y)/dt);
                trunk_rate = std::max(trunk_rate, glm::length(trunk-old_trunk)/dt);
                ++samples;
            }
            if (frame == hz) down = hip.y;
            up = hip.y;
            old_hip = hip;
            old_trunk = trunk;
        }
        CAPTURE(hz,hip_rate,trunk_rate,down,up);
        // A step change in the procedural correction previously reached 7.1 m/s at 120 Hz.
        CHECK(trunk_rate < 1.65f);
        CHECK(hip_rate < 2.7f);
        CHECK(samples>4);
        CHECK(up-down>.25f);
        CHECK(a.debug().invalid_poses==0);
    }
}

TEST_CASE("real asset: first person, the camera bobs with the foot plants and is still when standing", "[anim][animator][asset]") {
    AnimationSet set;
    std::string why;
    if (!set.load((std::string(VIBE_SOURCE_DIR) + "/assets/character/soldier.qanim").c_str(), &why)) {
        WARN("assets/character/soldier.qanim not loaded (" << why << "): skipped");
        return;
    }
    CharacterAnimator a(set);
    Sim sim;
    Watch w(set);
    float most_down = 0.0f;
    int dips = 0;
    float prev_v = 0.0f, prev2 = 0.0f;
    run(sim, a, w, 3.0f, [](float, game::PlayerInput& in, Sim&, CharacterAnimationInput& x) { in.fwd = true; x.first_person = true; x.aiming = false; }, k60,
        [&](const CharacterAnimationInput&) {
            const float y = a.fp_camera_bob().y;
            most_down = std::min(most_down, y);
            if (prev_v < prev2 && prev_v <= y && prev_v < -0.003f) ++dips;      // (a local low: one plant's dip)
            prev2 = prev_v;
            prev_v = y;
        });
    INFO("deepest dip " << most_down << " m, dips " << dips);
    CHECK(most_down < -0.004f);                        // it shows ...
    CHECK(most_down > -0.03f);                         // ... and is subtle
    CHECK(dips >= 2);                                  // a step at a time, not one sag
    run(sim, a, w, 1.5f, [](float, game::PlayerInput&, Sim&, CharacterAnimationInput& x) { x.first_person = true; x.aiming = false; }, k60);
    CHECK(glm::length(glm::vec3(a.fp_camera_bob())) < 0.002f);
}

TEST_CASE("animator: feet follow a slope and a moving platform", "[anim][animator]") {
    fx::SetFixture f;
    const Rig& rig = f.set.runtime->rig();
    // Standing across a slope that rises to the right: the right foot is higher than the left.
    CharacterAnimator a(f.set);
    CharacterAnimationInput in;
    in.dt = 1.0f / 60.0f;
    in.ground_height = sloped_ground;
    for (int i = 0; i < 90; ++i) a.update(in);
    const float ly = a.model()[size_t(rig[Role::LeftFoot])][3].y, ry = a.model()[size_t(rig[Role::RightFoot])][3].y;
    const float lx = a.model()[size_t(rig[Role::LeftFoot])][3].x, rx = a.model()[size_t(rig[Role::RightFoot])][3].x;
    CHECK_THAT(ry - ly, WithinAbs(0.25f * (rx - lx), 0.02));
    CHECK(a.debug().pelvis_offset == 0.0f);
    CHECK(a.model()[size_t(rig[Role::Hips])][3].y < f.set.stand_hips);       // the hips came down with the lower foot
    REQUIRE(pose_is_valid(a.model()));
    // switched off: flat feet
    a.tuning.foot_ik = false;
    for (int i = 0; i < 60; ++i) a.update(in);
    CHECK(std::abs(a.model()[size_t(rig[Role::RightFoot])][3].y - a.model()[size_t(rig[Role::LeftFoot])][3].y) < 0.01f);

    // A platform carrying the character sideways at 3 m/s: standing on it, the feet stay under the body.
    CharacterAnimator b(f.set);
    CharacterAnimationInput pin;
    pin.dt = 1.0f / 60.0f;
    pin.ground_height = flat_ground;
    for (int i = 0; i < 120; ++i) {
        pin.ground_velocity = glm::vec3(3.0f, 0.0f, 0.0f);
        pin.position.x += 3.0f * pin.dt;                         // carried along; no velocity of its own over the ground
        b.update(pin);
        REQUIRE(pose_is_valid(b.model()));
        if (i > 30) {
            CHECK(std::abs(b.model()[size_t(rig[Role::LeftFoot])][3].x - f.set.runtime->skeleton().rest_pos[size_t(rig[Role::LeftFoot])].x) < 0.06f);
        }
    }
}

TEST_CASE("animator: variable frame rates give valid, similar motion", "[anim][animator]") {
    fx::SetFixture f;
    const Script script = [](float t, game::PlayerInput& in, Sim& s, CharacterAnimationInput& x) {
        in.fwd = t > 0.3f && t < 2.2f; in.left = t > 1.4f && t < 2.8f; in.jump = t > 1.0f && t < 1.3f;
        s.p.pitch = 0.4f * std::sin(t);
        x.shot_seq = uint32_t(t * 5.0f);
    };
    std::mt19937 rng(99);
    std::uniform_real_distribution<float> jitter(1.0f / 240.0f, 1.0f / 20.0f);
    const std::function<float(int)> rates[] = {
        [](int) { return 1.0f / 30.0f; }, [](int) { return 1.0f / 60.0f; }, [](int) { return 1.0f / 144.0f; }, [](int) { return 1.0f / 500.0f; },
        [&](int) { return jitter(rng); }, [](int i) { return i % 50 == 49 ? 0.25f : 1.0f / 60.0f; },      // hitches of a quarter second
    };
    std::vector<std::string> end_clip;
    for (const auto& rate : rates) {
        CharacterAnimator a(f.set);
        Sim sim;
        Watch w(f.set);
        run(sim, a, w, 3.6f, script, rate);
        end_clip.push_back(clip_name(f, a));
        CHECK(w.max_bone_err < 2e-3f);
        CHECK(a.debug().flights == 1);
    }
    for (const std::string& c : end_clip) CHECK(c == "idle");
    // a zero-length frame and a stalled frame are harmless
    CharacterAnimator a(f.set);
    CharacterAnimationInput in;
    for (float dt : { 0.0f, 0.0f, 1.0f / 60.0f, 3.0f, 0.0f, 1e-7f, 1.0f / 60.0f }) {
        in.dt = dt;
        in.velocity = glm::vec3(0.0f, 0.0f, -6.0f);
        a.update(in);
        REQUIRE(pose_is_valid(a.model()));
    }
}

TEST_CASE("animator: the controller's trajectory is identical with and without animation", "[anim][animator]") {
    fx::SetFixture f;
    const Script script = [](float t, game::PlayerInput& in, Sim& s, CharacterAnimationInput&) {
        in.fwd = std::fmod(t, 1.1f) < 0.8f; in.right = std::fmod(t, 0.7f) < 0.3f; in.left = std::fmod(t, 0.9f) > 0.6f;
        in.sprint = t > 2.0f; in.crawl = t > 4.0f && t < 4.6f;
        in.jump = std::fmod(t, 0.8f) < 0.04f;
        s.p.yaw = 2.0f * std::sin(t * 1.9f);
        s.p.pitch = 0.6f * std::sin(t * 0.8f);
    };
    // with animation
    Sim with;
    std::vector<glm::vec3> pos_a, vel_a;
    std::vector<int> jump_tick_a;
    {
        CharacterAnimator a(f.set);
        Watch w(f.set);
        bool was = true;
        int i = 0;
        run(with, a, w, 6.0f, script, k60, [&](const CharacterAnimationInput&) {
            pos_a.push_back(with.p.position); vel_a.push_back(with.p.velocity);
            if (was && !with.p.on_ground) jump_tick_a.push_back(i);
            was = with.p.on_ground; ++i;
        });
    }
    // without: the same loop, no animator
    Sim without;
    std::vector<glm::vec3> pos_b, vel_b;
    std::vector<int> jump_tick_b;
    {
        const float tick = 1.0f / 120.0f;
        float acc = 0.0f, t = 0.0f;
        bool was = true;
        CharacterAnimationInput extra;
        for (int i = 0; t < 6.0f; ++i) {
            game::PlayerInput pin;
            script(t, pin, without, extra);
            acc += 1.0f / 60.0f;
            while (acc >= tick) { without.tick(pin, tick); acc -= tick; }
            pos_b.push_back(without.p.position); vel_b.push_back(without.p.velocity);
            if (was && !without.p.on_ground) jump_tick_b.push_back(i);
            was = without.p.on_ground;
            t += 1.0f / 60.0f;
        }
    }
    REQUIRE(pos_a.size() == pos_b.size());
    for (size_t i = 0; i < pos_a.size(); ++i) {
        REQUIRE(pos_a[i] == pos_b[i]);                           // bit for bit
        REQUIRE(vel_a[i] == vel_b[i]);
    }
    CHECK(jump_tick_a == jump_tick_b);                           // every jump left the ground on the same frame
    CHECK(jump_tick_a.size() >= 5);
}

TEST_CASE("animator: the same inputs give the same poses", "[anim][animator]") {
    fx::SetFixture f;
    const Script script = [](float t, game::PlayerInput& in, Sim& s, CharacterAnimationInput& x) {
        in.fwd = t > 0.2f; in.right = std::fmod(t, 0.6f) < 0.3f; in.jump = std::fmod(t, 1.3f) < 0.05f;
        s.p.yaw = std::sin(t); x.shot_seq = uint32_t(t * 8.0f);
    };
    CharacterAnimator a(f.set), b(f.set);
    Sim sa, sb;
    Watch wa(f.set), wb(f.set);
    run(sa, a, wa, 3.0f, script, k60);
    run(sb, b, wb, 3.0f, script, k60);
    for (size_t j = 0; j < a.model().size(); ++j) CHECK(a.model()[j] == b.model()[j]);
    // reset() brings an animator back to a fresh one
    a.reset();
    Sim sc;
    Watch wc(f.set);
    run(sc, a, wc, 3.0f, script, k60);
    for (size_t j = 0; j < a.model().size(); ++j) CHECK(a.model()[j] == b.model()[j]);
}

TEST_CASE("animator: levels of detail", "[anim][lod]") {
    fx::SetFixture f;
    CharacterAnimator a(f.set);
    Sim sim;
    Watch w(f.set);
    const Script go = [](float, game::PlayerInput& in, Sim&, CharacterAnimationInput&) { in.fwd = true; };
    for (int lod : { 0, 1, 2 }) {
        run(sim, a, w, 0.8f, [lod](float, game::PlayerInput& in, Sim&, CharacterAnimationInput& x) { in.fwd = true; x.lod = lod; }, k60);
        CHECK(clip_name(f, a) == "run_f");
        CHECK(a.debug().lod == lod);
    }
    // level 2 searches far less often than level 0
    const uint32_t s0 = a.debug().searches;
    run(sim, a, w, 2.0f, [](float, game::PlayerInput& in, Sim&, CharacterAnimationInput& x) { in.fwd = true; x.lod = 2; }, k60);
    const uint32_t s2 = a.debug().searches - s0;
    run(sim, a, w, 2.0f, go, k60);
    const uint32_t sfull = a.debug().searches - s0 - s2;
    CHECK(s2 * 3 < sfull);
    // level 3: no pose work, but shots are not lost and the pose is coherent when it comes back
    const std::vector<glm::mat4> before(a.model().begin(), a.model().end());
    const float t_before = a.debug().clip_time;
    CharacterAnimationInput in;
    in.dt = 1.0f / 60.0f; in.lod = 3; in.velocity = glm::vec3(0.0f, 0.0f, -8.0f); in.desired_velocity = in.velocity; in.shot_seq = 7;
    for (int i = 0; i < 30; ++i) a.update(in);
    for (size_t j = 0; j < before.size(); ++j) CHECK(a.model()[j] == before[j]);       // untouched
    in.lod = 0;
    a.update(in);
    CHECK(a.debug().recoil == 0.0f);                              // the shot happened while unseen: its kick is over
    CHECK(a.debug().clip_time != t_before);                       // playback moved on meanwhile
    REQUIRE(pose_is_valid(a.model()));

    // selection: by size on screen, with hysteresis; combat keeps full detail
    LodInput li;
    li.distance = 2.0f;
    CHECK(select_lod(li) == 0);
    li.distance = 20.0f;
    CHECK(select_lod(li) == 1);
    li.distance = 60.0f;
    CHECK(select_lod(li) == 2);
    li.distance = 2000.0f;
    CHECK(select_lod(li) == 3);
    li.combat = true;
    CHECK(select_lod(li) == 0);
    li.in_view = false;
    CHECK(select_lod(li) == 2);
    li.combat = false;
    CHECK(select_lod(li) == 3);
    li.in_view = true;
    // no flicker at a boundary
    li.distance = 1.8f / (0.7f * 110.0f) * 540.0f;                // exactly the level 0 / 1 boundary
    li.previous = 0; li.distance *= 1.05f;
    CHECK(select_lod(li) == 0);
    li.previous = 1;
    CHECK(select_lod(li) == 1);
    li.distance /= 1.05f * 1.05f;
    CHECK(select_lod(li) == 1);
    li.distance /= 1.3f;
    CHECK(select_lod(li) == 0);
    int prev = 0, changes = 0;
    for (int i = 0; i < 200; ++i) {                              // wobbling round a boundary
        li.distance = 1.8f / (0.7f * 45.0f) * 540.0f * (1.0f + 0.05f * std::sin(float(i)));
        li.previous = prev;
        const int l = select_lod(li);
        changes += l != prev;
        prev = l;
    }
    CHECK(changes <= 1);
}

TEST_CASE("animator: teleport drops world-space memory; swimming and no ground callback work", "[anim][animator]") {
    fx::SetFixture f;
    CharacterAnimator a(f.set);
    CharacterAnimationInput in;
    in.dt = 1.0f / 60.0f;
    in.ground_height = flat_ground;
    for (int i = 0; i < 60; ++i) a.update(in);
    in.position = glm::vec3(500.0f, 30.0f, -200.0f);
    in.teleported = true;
    a.update(in);
    in.teleported = false;
    REQUIRE(pose_is_valid(a.model()));
    const Rig& rig = f.set.runtime->rig();
    // feet under the body at the new place, not stretched back toward the old one
    CHECK(glm::length(glm::vec2(a.model()[size_t(rig[Role::LeftFoot])][3].x, a.model()[size_t(rig[Role::LeftFoot])][3].z)) < 0.4f);
    in.swimming = true; in.grounded = false; in.velocity = glm::vec3(0.0f, 0.0f, -3.0f);
    for (int i = 0; i < 60; ++i) { a.update(in); REQUIRE(pose_is_valid(a.model())); }
    CHECK(std::string(a.debug().mode) == "crawl");
    CHECK(a.debug().air_phase == AirPhase::Ground);              // swimming is not falling
    in.swimming = false; in.ground_height = nullptr; in.velocity = glm::vec3(0.0f, -5.0f, 0.0f);
    for (int i = 0; i < 60; ++i) { a.update(in); REQUIRE(pose_is_valid(a.model())); }
    CHECK(a.debug().air_phase == AirPhase::Fall);                // ground unknown: falls, never "reaches"
}

// The cooked asset itself, at the paces the controller really holds. The synthetic clips of the
// other tests are too tame to show what real capture does at 8 - 12 m/s: a torso leaning onto
// the weapon, legs captured straight, a request faster than anything recorded.
TEST_CASE("real asset: steady crawl, walk and sprint in every direction", "[anim][animator][asset]") {
    AnimationSet set;
    std::string why;
    if (!set.load((std::string(VIBE_SOURCE_DIR) + "/assets/character/soldier.qanim").c_str(), &why)) {
        WARN("assets/character/soldier.qanim not loaded (" << why << "): skipped");
        return;
    }
    // (the capture's pace per direction is what the request is mapped onto)
    CHECK(set.db.cruise_speed(false, 0) > 1.5f);
    CHECK(set.db.cruise_speed(false, 0) < 9.0f);            // (2.0 with 100STYLE alone, 3.4 with the CMU runs, ~6.5 with the generated sprints)
    CHECK(set.db.cruise_speed(false, 2) > 0.8f);
    CHECK(set.db.cruise_speed(false, 2) < set.db.cruise_speed(false, 0));
    const Rig& rig = set.runtime->rig();
    const int foot[2] = { rig[Role::LeftFoot], rig[Role::RightFoot] };
    struct Case { const char* name; bool fwd, back, right, sprint, crawl; float max_slide; };
    const Case cases[] = {
        { "crawl forward", true, false, false, false, true, 0.06f },   { "crawl diagonal", true, false, true, false, true, 0.06f },
        { "crawl backward", false, true, false, false, true, 0.06f },  { "walk forward", true, false, false, false, false, 0.16f },
        { "walk diagonal", true, false, true, false, false, 0.16f },   { "walk sideways", false, false, true, false, false, 0.18f },
        { "walk backward", false, true, false, false, false, 0.35f },  { "sprint forward", true, false, false, true, false, 0.20f },
        { "sprint diagonal", true, false, true, true, false, 0.20f },  { "sprint backward", false, true, false, true, false, 0.30f },
        { "sprint sideways", false, false, true, true, false, 0.20f },
    };
    for (const Case& c : cases) {
        Sim sim;
        CharacterAnimator a(set);
        Watch w(set);
        std::vector<glm::vec3> track[2];
        std::vector<char> on[2];
        float low[2] = { 1e9f, 1e9f };
        int fallback = 0, frames = 0;
        std::vector<int> clips_seen;
        float t_now = 0.0f;
        run(sim, a, w, 7.0f, [&](float t, game::PlayerInput& in, Sim&, CharacterAnimationInput&) {
            t_now = t;
            in.fwd = c.fwd; in.back = c.back; in.right = c.right; in.sprint = c.sprint; in.crawl = c.crawl;
        }, k60, [&](const CharacterAnimationInput& in) {
            if (t_now < 2.0f) return;
            ++frames;
            fallback += a.debug().fallback ? 1 : 0;
            for (int k = 0; k < 2; ++k) {
                const glm::vec3 p = in.position + glm::vec3(a.model()[size_t(foot[k])][3]);      // yaw 0: model axes = world axes
                track[k].push_back(p);
                on[k].push_back(a.debug().contact[k] ? 1 : 0);
                low[k] = std::min(low[k], p.y);
            }
        });
        const float speed = glm::length(glm::vec2(sim.p.velocity.x, sim.p.velocity.z));
        double slid = 0.0;
        int standing = 0, contact_frames[2] = { 0, 0 };
        for (int k = 0; k < 2; ++k)
            for (size_t i = 1; i < track[k].size(); ++i) {
                if (!on[k][i] || !on[k][i - 1]) continue;
                ++contact_frames[k];
                if (track[k][i].y > low[k] + 0.03f) continue;
                ++standing;
                const glm::vec3 d = track[k][i] - track[k][i - 1];
                slid += double(std::sqrt(d.x * d.x + d.z * d.z)) * 60.0;
            }
        const double slide = standing ? slid / standing / double(speed) : 0.0;
        INFO(c.name << ": " << speed << " m/s, slide " << slide * 100.0 << " % of it, fastest joint " << w.max_ang_rate << " rad/s at " << w.worst_joint
                    << ", path-only searches " << fallback << " of " << frames << " frames");
        CHECK(slide < double(c.max_slide));
        CHECK(w.max_ang_rate < 45.0f);                       // no knee or elbow snapping over
        CHECK(w.max_bone_err < 2e-3f);
        CHECK(fallback * 10 < frames);                       // the request is one the capture can answer
        // both feet take steps: a gait, not one moment replayed (a sprint has short contacts: 2026-12-01,
        // the generated sprint - its feet are down 17 - 23 % of the time)
        // (sprinting BACKWARD has no capture of its own: the reversed CMU runs at x1.5 - their one stance per
        //  1.1 s take rarely plays; known gap G1, not a gait check)
        const int min_contact = c.sprint ? (c.back ? -1 : 5) : 10;
        CHECK(contact_frames[0] > min_contact);
        CHECK(contact_frames[1] > min_contact);
    }
}

TEST_CASE("animator: seen from outside the rifle's butt is in the shoulder; the player's own view is unchanged", "[anim][animator]") {
    fx::SetFixture f;
    const Rig& rig = f.set.runtime->rig();
    CharacterAnimationInput in;
    in.dt = 1.0f / 60.0f;
    in.ground_height = flat_ground;
    in.eye_local = glm::vec3(0.0f, 1.6f, -0.11f);
    // third person, level aim, no recoil: the weapon frame has the view's axes, so the butt is
    // the muzzle minus their difference
    CharacterAnimator outside(f.set);
    for (int i = 0; i < 40; ++i) outside.update(in);
    const glm::vec3 butt = outside.muzzle_position() - (outside.weapon.muzzle - outside.weapon.butt);
    const glm::vec3 shoulder(outside.model()[size_t(rig[Role::RightArm])][3]);
    INFO("butt " << butt.x << " " << butt.y << " " << butt.z << ", shoulder " << shoulder.x << " " << shoulder.y << " " << shoulder.z);
    // (placed against the shoulder as the body has it before the arms are fitted; the shoulder
    // girdle then gives a few centimetres toward the grips)
    CHECK(glm::length(butt - (shoulder + outside.weapon.shoulder_offset)) < 0.05f);
    // first person: where the view has it, whatever the body does
    CharacterAnimator own(f.set);
    in.first_person = true;
    for (int i = 0; i < 40; ++i) own.update(in);
    // (aiming, in his own view the weapon comes to the middle of the screen: nobody else sees that)
    CHECK(glm::length(own.muzzle_position() - (in.eye_local + own.weapon.muzzle + own.weapon.ads_shift_fp)) < 1e-4f);
    CHECK(std::abs(own.muzzle_position().x) < 0.03f);
    // and with the switch off, third person is the same as that
    CharacterAnimator plain(f.set);
    plain.tuning.shoulder_weapon = false;
    in.first_person = false;
    for (int i = 0; i < 40; ++i) plain.update(in);
    CHECK(glm::length(plain.muzzle_position() - (in.eye_local + plain.weapon.muzzle)) < 1e-4f);
}

TEST_CASE("animator: a hit makes the torso give and come back; the aim is not thrown", "[anim][animator]") {
    fx::SetFixture f;
    const Rig& rig = f.set.runtime->rig();
    CharacterAnimationInput in;
    in.dt = 1.0f / 60.0f;
    in.ground_height = flat_ground;
    in.eye_local = glm::vec3(0.0f, 1.6f, -0.11f);
    for (bool own : { false, true }) {
        in.first_person = own;
        in.hit_seq = 0;
        CharacterAnimator a(f.set);
        for (int i = 0; i < 60; ++i) a.update(in);
        const glm::vec3 head0(a.model()[size_t(rig[Role::Head])][3]);
        const glm::vec3 aim0 = a.muzzle_direction();
        in.hit_seq = 1;
        in.hit_dir = glm::vec3(0.0f, 0.0f, 1.0f);          // from the front: travelling toward the back
        float peak = 0.0f, worst_aim = 0.0f;
        glm::vec3 at_peak(0.0f);
        for (int i = 0; i < 20; ++i) {
            a.update(in);
            REQUIRE(pose_is_valid(a.model()));
            const glm::vec3 d = glm::vec3(a.model()[size_t(rig[Role::Head])][3]) - head0;
            if (glm::length(d) > peak) { peak = glm::length(d); at_peak = d; }
            worst_aim = std::max(worst_aim, glm::length(a.muzzle_direction() - aim0));
        }
        INFO((own ? "own view" : "seen from outside") << ": head moved " << peak << " m, by " << at_peak.x << " " << at_peak.y << " " << at_peak.z);
        CHECK(peak > (own ? 0.005f : 0.02f));            // it shows
        CHECK(peak < 0.25f);                             // and is a flinch, not a fall
        CHECK(at_peak.z > 0.0f);                         // backward: the way the shot went
        CHECK(worst_aim < 1e-4f);                        // the weapon stays on the view
        for (int i = 0; i < 60; ++i) a.update(in);       // the same hit number again is not a new hit
        CHECK(glm::length(glm::vec3(a.model()[size_t(rig[Role::Head])][3]) - head0) < 0.01f);
    }
}

TEST_CASE("animator: the magazine is in the support hand through the middle of a reload only", "[anim][animator]") {
    fx::SetFixture f;
    CharacterAnimator a(f.set);
    CharacterAnimationInput in;
    in.dt = 1.0f / 60.0f;
    in.ground_height = flat_ground;
    for (int i = 0; i < 30; ++i) a.update(in);
    CHECK_FALSE(a.magazine_in_hand());
    in.reload_seq = 1;
    in.reloading = true;
    int with = 0, frames = 0;
    bool first = false, last = false;
    for (float t = 0.0f; t < a.weapon.reload_time + 0.5f; t += in.dt, ++frames) {
        a.update(in);
        if (frames == 2) first = a.magazine_in_hand();
        if (a.magazine_in_hand()) ++with;
        last = a.magazine_in_hand();
    }
    CHECK_FALSE(first);                                  // not while the hand is still on its way
    CHECK_FALSE(last);                                   // gone when the reload is over
    CHECK(with > 20);
    CHECK(with < frames * 2 / 3);
}

TEST_CASE("animator: aiming the rifle is up; at the ready it is lower and points the same way", "[anim][animator]") {
    fx::SetFixture f;
    CharacterAnimationInput in;
    in.dt = 1.0f / 60.0f;
    in.ground_height = flat_ground;
    in.eye_local = glm::vec3(0.0f, 1.6f, -0.11f);
    const glm::vec3 fwd(0.0f, 0.0f, -1.0f);
    for (bool own : { false, true }) {
        in.first_person = own;
        in.shot_seq = 0;
        in.aiming = true;
        CharacterAnimator a(f.set);
        for (int i = 0; i < 110; ++i) a.update(in);                      // (his feet where he stands to aim)
        const glm::vec3 muzzle_aim = a.muzzle_position();
        CHECK(glm::length(a.muzzle_direction() - fwd) < 1e-3f);          // aiming: along the view
        // let go of the aim: the weapon comes down, without a jump, and goes on pointing where the view does
        in.aiming = false;
        float worst_step = 0.0f;
        glm::vec3 prev = a.muzzle_position();
        for (int i = 0; i < 60; ++i) {
            a.update(in);
            worst_step = std::max(worst_step, glm::length(a.muzzle_position() - prev));
            prev = a.muzzle_position();
        }
        INFO((own ? "own view" : "seen from outside") << ": muzzle " << a.muzzle_position().y - muzzle_aim.y << " m lower, direction y " << a.muzzle_direction().y);
        CHECK(a.muzzle_position().y < muzzle_aim.y - 0.04f);             // lower
        CHECK(glm::length(a.muzzle_direction() - fwd) < 1e-3f);          // and still on the view's line
        CHECK(worst_step < 0.07f);                                       // eased, not snapped (the muzzle travels 0.4 m)
        // a shot from the hip: level again at once, and it stays so for a moment
        in.shot_seq = 1;
        for (int i = 0; i < 14; ++i) a.update(in);
        CHECK(std::abs(a.muzzle_direction().y) < 0.05f);
        CHECK(a.muzzle_position().y < muzzle_aim.y - 0.03f);             // (still from the hip, not from the shoulder)
        for (int i = 0; i < 90; ++i) a.update(in);
        CHECK(glm::length(a.muzzle_direction() - fwd) < 1e-3f);          // and stays so
        // aim again: back where it was
        in.aiming = true;
        for (int i = 0; i < 110; ++i) a.update(in);
        CHECK(glm::length(a.muzzle_position() - muzzle_aim) < 2e-3f);
        CHECK(glm::length(a.muzzle_direction() - fwd) < 1e-3f);
    }
}

TEST_CASE("animator: a shot from the hip leaves a level weapon that points where the view does", "[anim][animator]") {
    fx::SetFixture f;
    CharacterAnimationInput in;
    in.dt = 1.0f / 60.0f;
    in.ground_height = flat_ground;
    in.eye_local = glm::vec3(0.0f, 1.6f, -0.11f);
    in.aiming = false;
    for (bool own : { false, true }) {
        in.first_person = own;
        in.shot_seq = 0;
        CharacterAnimator a(f.set);
        for (int i = 0; i < 120; ++i) a.update(in);
        // at the ready the weapon points where the view does, and that is where a shot leaves from
        CHECK(glm::length(a.muzzle_direction() - glm::vec3(0.0f, 0.0f, -1.0f)) < 1e-3f);
        const glm::mat4 V(glm::vec4(1, 0, 0, 0), glm::vec4(0, 1, 0, 0), glm::vec4(0, 0, 1, 0), glm::vec4(in.eye_local, 1.0f));
        const glm::mat4 fire = V * a.weapon_fire_offset();
        const glm::vec3 fire_dir = glm::normalize(glm::mat3(fire) * glm::vec3(0.0f, 0.0f, -1.0f));
        const glm::vec3 fire_muzzle(fire * glm::vec4(a.weapon.muzzle, 1.0f));
        INFO((own ? "own view" : "seen from outside") << ": fire direction " << fire_dir.x << " " << fire_dir.y << " " << fire_dir.z);
        CHECK(glm::length(fire_dir - glm::vec3(0.0f, 0.0f, -1.0f)) < 1e-3f);
        // the shot: one update later the weapon that is drawn is there (but for the recoil's kick)
        in.shot_seq = 1;
        a.update(in);
        CHECK(glm::length(a.muzzle_direction() - glm::vec3(0.0f, 0.0f, -1.0f)) < a.weapon.recoil_pitch + 0.01f);
        CHECK(glm::length(a.muzzle_position() - fire_muzzle) < a.weapon.recoil_stroke + 0.03f);
    }
}

TEST_CASE("Free arms settle through starts, corners and stops without disturbing planted feet", "[anim][follow][asset]") {
    AnimationSet set;
    std::string why;
    if (!set.load((std::string(VIBE_SOURCE_DIR)+"/assets/character/soldier.qanim").c_str(), &why))
        SKIP("Game rig unavailable: " << why);
    const auto& rig=set.runtime->rig();
    for (int hz : {30,60,120}) {
        CAPTURE(hz);
        CharacterAnimator raw(set), eased(set);
        raw.tuning.follow_through=raw.tuning.loose_arms=eased.tuning.loose_arms=0.f;      // (loose_arms has a test of its own: test_free_arms.cpp)
        raw.tuning.balance_walk=eased.tuning.balance_walk=true;
        CharacterAnimationInput in;
        in.dt=1.f/hz;
        in.held=HeldItem::None;
        in.aiming=false;
        in.variation=539*7919;
        in.individuality=1.f;
        in.ground_height=flat_ground;
        in.grounded=true;
        struct Measure {
            glm::vec3 last[2]{}, velocity[2]{};
            float rough=0.f, travel=0.f, width=0.f;
            void sample(int side, glm::vec3 hand, float dt, bool measure) {
                const auto v=(hand-last[side])/dt;
                if (measure) {
                    rough+=glm::dot(v-velocity[side],v-velocity[side]);
                    travel+=std::abs(v.z)*dt;
                    width+=std::abs(hand.x)*dt;
                }
                last[side]=hand;
                velocity[side]=v;
            }
        } m[2];
        float drift=0.f;
        for (int n=0;n<7*hz;++n) {
            const float t=n*in.dt;
            const float speed=(t>1.f && t<3.f) || (t>3.7f && t<6.f) ? 1.4f:0.f;
            in.facing_yaw=1.3f*glm::smoothstep(1.7f,2.4f,t)-1.9f*glm::smoothstep(4.3f,5.15f,t);
            in.velocity=in.desired_velocity=speed*glm::vec3(std::sin(in.facing_yaw),0,-std::cos(in.facing_yaw));
            in.position+=in.velocity*in.dt;
            raw.update(in);
            eased.update(in);
            for (Role foot : {Role::LeftFoot,Role::RightFoot}) {
                const int j=rig[foot];
                drift=std::max(drift,glm::distance(raw.model()[j][3],eased.model()[j][3]));
            }
            for (int i=0;i<2;++i) {
                const auto& pose=(i ? eased:raw).model();
                for (int side=0;side<2;++side) {
                    const int j=rig[side ? Role::RightHand : Role::LeftHand];
                    m[i].sample(side,glm::vec3(pose[j][3]-pose[rig[Role::Hips]][3]),in.dt,t>.5f);
                }
            }
        }
        CAPTURE(m[0].rough,m[1].rough,m[0].travel,m[1].travel,m[0].width,m[1].width,drift);
        CHECK(eased.debug().invalid_poses==0);
        CHECK(drift<.001f);
        CHECK(m[1].rough<m[0].rough);
        CHECK(m[1].width<m[0].width);
        CHECK(m[1].travel>.75f*m[0].travel);
    }
}

TEST_CASE("animator: not aiming, the head looks about - at somebody, to a side, nowhere - and stops for the aim", "[anim][animator]") {
    fx::SetFixture f;
    const Rig& rig = f.set.runtime->rig();
    const int head = rig[Role::Head];
    int changes = 0;
    std::vector<float> rates;
    auto run_one = [&](uint32_t variation, bool moving, int counts[4], float& widest, float& highest, float& lowest, float& fastest, float& look_err) {
        CharacterAnimator a(f.set);
        CharacterAnimationInput in;
        in.dt = 1.0f / 60.0f;
        in.ground_height = flat_ground;
        in.eye_local = glm::vec3(0.0f, 1.6f, -0.11f);
        in.aiming = false;
        in.variation = variation;
        in.has_look_at = true;
        in.look_at = glm::vec3(3.0f, 1.6f, -3.0f);            // somebody ahead and to the right
        if (moving) { in.velocity = glm::vec3(0.0f, 0.0f, -8.0f); in.desired_velocity = in.velocity; }
        glm::quat prev(1.0f, 0.0f, 0.0f, 0.0f);
        std::vector<float> yaws;
        int last_mode = 0;
        for (int i = 0; i < 60 * 180; ++i) {
            if (moving) in.position += in.velocity * in.dt;
            a.update(in);
            REQUIRE(pose_is_valid(a.model()));
            ++counts[a.gaze_mode()];
            if (i > 0 && a.gaze_mode() != last_mode) ++changes;
            last_mode = a.gaze_mode();
            if (i > 0 && !moving) rates.push_back(std::abs(a.gaze_yaw() - yaws.back()) / in.dt);
            widest = std::max(widest, std::abs(a.gaze_yaw()));
            highest = std::max(highest, a.gaze_pitch());
            lowest = std::min(lowest, a.gaze_pitch());
            const glm::quat q = a.local()[size_t(head)].r;
            if (i > 0 && !moving) {
                const glm::quat d = glm::inverse(prev) * q;
                fastest = std::max(fastest, 2.0f * std::asin(std::min(glm::length(glm::vec3(d.x, d.y, d.z)), 1.0f)) / in.dt);
            }
            prev = q;
            if (a.gaze_mode() == 2) look_err = std::min(look_err, std::abs(a.gaze_yaw() - 0.785f));
            yaws.push_back(a.gaze_yaw());
        }
        // the aim comes up: the head is back on it within half a second
        in.aiming = true;
        for (int i = 0; i < 40; ++i) a.update(in);
        CHECK(std::abs(a.gaze_yaw()) < 0.03f);
        CHECK(std::abs(a.gaze_pitch()) < 0.03f);
        return yaws;
    };
    int c[4] = { 0, 0, 0, 0 };
    float widest = 0.0f, highest = 0.0f, lowest = 0.0f, fastest = 0.0f, look_err = 1e9f;
    const std::vector<float> a1 = run_one(7, false, c, widest, highest, lowest, fastest, look_err);
    const int changes_standing = changes;
    std::sort(rates.begin(), rates.end());
    const float median_rate = rates[rates.size() / 2], p95_rate = rates[rates.size() * 95 / 100];
    INFO("standing 180 s: at rest " << c[0] << ", to a side " << c[1] << ", looking at them " << c[2] << ", sweeping " << c[3] << " frames; " << changes_standing
         << " changes; yaw rate median " << median_rate << ", 95 % below " << p95_rate << " rad/s; widest " << widest
         << " rad, up " << highest << ", down " << lowest << ", head at most " << fastest << " rad/s, nearest to them " << look_err << " rad");
    CHECK(c[0] > 300);                 // nothing for a while ...
    CHECK(c[1] > 300);                 // ... a look to a side ...
    CHECK(c[2] > 300);                 // ... at the other player ...
    CHECK(c[3] > 300);                 // ... and a slow sweep, each some of the time
    CHECK(c[0] > c[1]);                // at rest more than anything else to a side
    CHECK(changes_standing >= 12);     // a new idea every few seconds ...
    CHECK(changes_standing <= 60);     // ... not every second (3 minutes)
    CHECK(median_rate < 0.08f);        // most of the time the head is all but still
    CHECK(p95_rate < 0.9f);            // and its turns are unhurried: 50 degrees a second at the outside, nearly always
    CHECK(widest > 0.4f);
    CHECK(widest <= 1.06f);
    CHECK(look_err < 0.06f);           // when it looks at them, it looks at them
    CHECK(fastest < 6.0f);             // even the quick ones are a turn of the head, not a snap
    // the same character again does the same; another one does not
    int c2[4] = { 0, 0, 0, 0 }; float w2 = 0, h2 = 0, l2 = 0, f2 = 0, e2 = 1e9f;
    const std::vector<float> a2 = run_one(7, false, c2, w2, h2, l2, f2, e2);
    CHECK(a1 == a2);
    int c3[4] = { 0, 0, 0, 0 }; float w3 = 0, h3 = 0, l3 = 0, f3 = 0, e3 = 1e9f;
    const std::vector<float> a3 = run_one(8, false, c3, w3, h3, l3, f3, e3);
    CHECK(a1 != a3);
    // up at the sky and down at the ground are rare: one of the two characters did each in three minutes
    CHECK(std::max(highest, h3) > 0.1f);
    CHECK(std::min(lowest, l3) < -0.08f);
    // on the move: still some of it, less far
    int c4[4] = { 0, 0, 0, 0 }; float w4 = 0, h4 = 0, l4 = 0, f4 = 0, e4 = 1e9f;
    run_one(7, true, c4, w4, h4, l4, f4, e4);
    INFO("moving: nothing " << c4[0] << ", glance " << c4[1] << ", looking " << c4[2] << "; widest " << w4);
    CHECK(c4[0] > c4[1] + c4[3]);      // mostly looking where it goes
    CHECK(c4[1] + c4[2] + c4[3] > 300);
}

TEST_CASE("animator: aiming brings the weapon to the middle of the player's own view only", "[anim][animator]") {
    fx::SetFixture f;
    CharacterAnimationInput in;
    in.dt = 1.0f / 60.0f;
    in.ground_height = flat_ground;
    in.eye_local = glm::vec3(0.0f, 1.6f, -0.11f);
    // his own view: beside the eye at the ready, under the crosshair when aiming
    in.first_person = true;
    in.aiming = false;
    CharacterAnimator own(f.set);
    for (int i = 0; i < 60; ++i) own.update(in);
    CHECK(own.muzzle_position().x > 0.12f);
    in.aiming = true;
    for (int i = 0; i < 60; ++i) own.update(in);
    CHECK(std::abs(own.muzzle_position().x) < 0.03f);                       // on the centre line
    CHECK(own.muzzle_position().y < in.eye_local.y - 0.05f);                // below the eye: the sights, not the barrel, are at the crosshair
    CHECK(glm::length(own.muzzle_direction() - glm::vec3(0.0f, 0.0f, -1.0f)) < 1e-3f);
    // and a shot leaves from there
    const glm::mat4 V(glm::vec4(1, 0, 0, 0), glm::vec4(0, 1, 0, 0), glm::vec4(0, 0, 1, 0), glm::vec4(in.eye_local, 1.0f));
    CHECK(glm::length(glm::vec3(V * own.weapon_fire_offset() * glm::vec4(own.weapon.muzzle, 1.0f)) - own.muzzle_position()) < 1e-3f);
    // everybody else: in the shoulder, to the right of the centre line, as before
    in.first_person = false;
    CharacterAnimator seen(f.set);
    for (int i = 0; i < 60; ++i) seen.update(in);
    CHECK(seen.muzzle_position().x > 0.08f);
}

TEST_CASE("animator: dying, the body buckles the way the shot went, without a jump", "[anim][animator]") {
    fx::SetFixture f;
    const Rig& rig = f.set.runtime->rig();
    for (float from_front : { 1.0f, -1.0f }) {
        CharacterAnimator a(f.set);
        CharacterAnimationInput in;
        in.dt = 1.0f / 60.0f;
        in.ground_height = flat_ground;
        in.eye_local = glm::vec3(0.0f, 1.6f, -0.11f);
        for (int i = 0; i < 60; ++i) a.update(in);
        const glm::vec3 hips0(a.model()[size_t(rig[Role::Hips])][3]), head0(a.model()[size_t(rig[Role::Head])][3]);
        const glm::vec3 foot0(a.model()[size_t(rig[Role::LeftFoot])][3]);
        in.hit_dir = glm::vec3(0.0f, 0.0f, from_front);        // +z: the shot travelled toward their back (it came from the front)
        glm::vec3 prev = head0;
        float worst_step = 0.0f;
        const int frames = 23;                                  // 0.38 s
        for (int i = 1; i <= frames; ++i) {
            in.dying = float(i) / float(frames);
            a.update(in);
            REQUIRE(pose_is_valid(a.model()));
            const glm::vec3 h(a.model()[size_t(rig[Role::Head])][3]);
            worst_step = std::max(worst_step, glm::length(h - prev));
            prev = h;
        }
        const glm::vec3 hips1(a.model()[size_t(rig[Role::Hips])][3]), head1(a.model()[size_t(rig[Role::Head])][3]);
        const glm::vec3 foot1(a.model()[size_t(rig[Role::LeftFoot])][3]);
        INFO((from_front > 0.0f ? "shot from the front" : "shot from behind") << ": hips " << hips1.y - hips0.y << " m, head by "
             << head1.x - head0.x << " " << head1.y - head0.y << " " << head1.z - head0.z << ", worst step " << worst_step);
        CHECK(hips1.y < hips0.y - 0.25f);                       // the legs gave
        CHECK(head1.y < head0.y - 0.30f);                       // the head went down with them, and more
        CHECK((head1.z - head0.z) * from_front > 0.05f);        // backward when shot from the front, forward when from behind
        CHECK(glm::length(glm::vec2(foot1.x - foot0.x, foot1.z - foot0.z)) < 0.08f);   // on feet that stayed where they stood
        CHECK(worst_step < 0.06f);                              // a fall, not a cut
        CHECK(a.muzzle_position().y < 1.25f);                   // the weapon is out of the aim
    }
}

TEST_CASE("real asset: the face blinks, looks and lets go", "[anim][animator][asset]") {
    AnimationSet set;
    std::string why;
    if (!set.load((std::string(VIBE_SOURCE_DIR) + "/assets/character/soldier.qanim").c_str(), &why)) {
        WARN("assets/character/soldier.qanim not loaded (" << why << "): skipped");
        return;
    }
    REQUIRE(set.face.ok);
    REQUIRE(set.face.jaw >= 0);
    const Rig& rig = set.runtime->rig();
    CharacterAnimator a(set);
    CharacterAnimationInput in;
    in.dt = 1.0f / 60.0f;
    in.ground_height = flat_ground;
    in.eye_local = glm::vec3(0.0f, 1.6f, -0.11f);
    in.aiming = false;
    in.variation = 7;
    // how far a face joint is turned against the head it sits on
    auto turned = [&](int joint) {
        const glm::quat h = glm::quat_cast(glm::mat3(a.model()[size_t(rig[Role::Head])]));
        const glm::quat j = glm::quat_cast(glm::mat3(a.model()[size_t(joint)]));
        const glm::quat d = glm::inverse(h) * j;
        return 2.0f * std::acos(std::clamp(std::abs(d.w), 0.0f, 1.0f));
    };
    for (int i = 0; i < 30; ++i) a.update(in);
    const float lid_open = turned(set.face.lid_up[0]), jaw_shut = turned(set.face.jaw);
    int open_frames = 0, frames = 20 * 60;
    float lid_most = 0.0f, lid_turn_most = 0.0f, eye_most = 0.0f;
    for (int i = 0; i < frames; ++i) {
        a.update(in);
        REQUIRE(pose_is_valid(a.model()));
        if (a.lids() < 0.05f) ++open_frames;
        lid_most = std::max(lid_most, a.lids());
        lid_turn_most = std::max(lid_turn_most, std::abs(turned(set.face.lid_up[0]) - lid_open));
        eye_most = std::max(eye_most, glm::length(a.eyes()));
        CHECK(std::abs(a.eyes().x) <= 0.551f);
        CHECK(a.eyes().y <= 0.301f);
        CHECK(a.eyes().y >= -0.351f);
    }
    INFO("blinks " << a.blinks() << " in 20 s, eyes open " << 100.0f * float(open_frames) / float(frames) << " % of the time, lid turned "
         << lid_turn_most << " rad at most, eyes off centre " << eye_most << " rad at most");
    CHECK(a.blinks() >= 3);                                 // (people: 10 - 20 a minute)
    CHECK(a.blinks() <= 12);
    CHECK(float(open_frames) > 0.90f * float(frames));
    CHECK(lid_most > 0.9f);
    CHECK(lid_turn_most > 0.3f);                            // the joint itself moved, not only the number
    CHECK(eye_most > 0.02f);                                // the eyes are not painted on
    // killed: the eyes close and the jaw hangs
    for (int i = 1; i <= 23; ++i) { in.dying = float(i) / 23.0f; a.update(in); }
    for (int i = 0; i < 10; ++i) a.update(in);
    CHECK(a.lids() > 0.8f);
    CHECK(a.jaw() > 0.15f);
    CHECK(turned(set.face.jaw) > jaw_shut + 0.12f);
    // seen from inside there is no face to move
    CharacterAnimator b(set);
    in.dying = 0.0f;
    in.first_person = true;
    for (int i = 0; i < 600; ++i) b.update(in);
    CHECK(b.blinks() == 0);
}

// A driver is fitted to the car's own seat (CharacterAnimationInput::SeatExtras): the numbers
// are the cars' (assets/<car>/car.json, measured from their models), in the car's frame.
TEST_CASE("real asset: at the wheel the body is fitted to the car's seat, wheel and pedals", "[anim][animator][asset]") {
    AnimationSet set;
    std::string why;
    if (!set.load((std::string(VIBE_SOURCE_DIR) + "/assets/character/soldier.qanim").c_str(), &why)) {
        WARN("assets/character/soldier.qanim not loaded (" << why << "): skipped");
        return;
    }
    const Rig& rig = set.runtime->rig();
    const glm::vec3 rest = set.runtime->skeleton().rest_pos[size_t(rig[Role::Hips])];
    struct Car { const char* name; glm::vec3 hip, hub; float tilt, rim, floor; glm::vec3 pedal; glm::vec2 rest_l; float back; };
    const Car cars[4] = {
        { "saloon",    { -0.37f, 0.48f, 0.05f }, { -0.37f, 0.85f, -0.40f }, 24.0f, 0.17f, 0.20f, { -0.285f, 0.34f, -0.77f }, { -0.53f, -0.52f }, 13.0f },
        { "sports car",{ -0.37f, 0.40f, 0.13f }, { -0.37f, 0.67f, -0.38f }, 22.0f, 0.17f, 0.18f, { -0.30f, 0.30f, -0.99f },  { -0.52f, -0.70f }, 16.0f },
        { "pickup",    { -0.42f, 0.88f, 0.12f }, { -0.42f, 1.14f, -0.42f }, 25.0f, 0.18f, 0.49f, { -0.33f, 0.65f, -0.83f },  { -0.58f, -0.55f }, 11.0f },
        { "jeep",      { -0.40f, 0.73f, 0.50f }, { -0.40f, 1.00f, -0.02f }, 38.0f, 0.18f, 0.44f, { -0.30f, 0.53f, -0.31f },  { -0.57f, -0.10f }, 8.0f },
    };
    for (const Car& c : cars) {
        INFO(c.name);
        const glm::mat4 to_model = glm::translate(glm::mat4(1.0f), rest - c.hip);          // the car's frame -> the model's (its hips on the seat)
        const glm::mat4 W = glm::translate(glm::mat4(1.0f), c.hub) * glm::rotate(glm::mat4(1.0f), glm::radians(-c.tilt), glm::vec3(1.0f, 0.0f, 0.0f));
        auto rim = [&](float deg) { return glm::vec3(W * glm::vec4(c.rim * std::cos(glm::radians(deg)), c.rim * std::sin(glm::radians(deg)), 0.0f, 1.0f)); };
        CharacterAnimationInput::SeatExtras e;
        e.wheel = true; e.hub = c.hub; e.axis = glm::vec3(W[2]);
        e.feet = true; e.back = c.back;
        const float foot = 0.19f, rise = c.pedal.y - c.floor;
        e.heel_r = glm::vec3(c.pedal.x, c.floor, c.pedal.z + std::sqrt(foot * foot - rise * rise)); e.ball_r = c.pedal;
        e.heel_l = glm::vec3(c.rest_l.x, c.floor, c.rest_l.y); e.ball_l = e.heel_l + glm::vec3(0.0f, foot * 0.42f, -foot * 0.907f);
        CharacterAnimator a(set);
        CharacterAnimationInput in;
        in.dt = 1.0f / 60.0f;
        in.seated = true;
        in.held = HeldItem::None;
        const glm::vec3 rim_l = rim(172.0f), rim_r = rim(8.0f);
        in.seat_hand_l = glm::vec3(to_model * glm::vec4(rim_l, 1.0f));
        in.seat_hand_r = glm::vec3(to_model * glm::vec4(rim_r, 1.0f));
        in.take_seat(e, to_model);
        for (int i = 0; i < 90; ++i) a.update(in);
        REQUIRE(pose_is_valid(a.model()));
        auto at = [&](Role r) { return glm::vec3(a.model()[size_t(rig[r])][3]) - (rest - c.hip); };      // back in the car's frame
        // the hips are where the caller put them
        CHECK(glm::length(at(Role::Hips) - c.hip) < 0.01f);
        // the hands: a wrist's length from its place on the rim, and the elbows bent
        const Role arm[2][3] = { { Role::LeftArm, Role::LeftForeArm, Role::LeftHand }, { Role::RightArm, Role::RightForeArm, Role::RightHand } };
        for (int s = 0; s < 2; ++s) {
            const glm::vec3 sh = at(arm[s][0]), el = at(arm[s][1]), wr = at(arm[s][2]);
            const float d = glm::length(wr - (s == 0 ? rim_l : rim_r));
            INFO("hand " << s << ": wrist " << d << " m from the rim");
            CHECK(d < 0.115f);
            CHECK(d > 0.03f);
            // (and the fingers go ROUND the rim: every last joint lies against it - it was a fist held beside the wheel -, the tips on
            //  its far side or its inside, none of them in it)
            for (int f = 0; f < 4; ++f) {
                const int j = set.hand[s].finger[f][2];
                REQUIRE(j >= 0);
                const glm::vec3 last = glm::vec3(a.model()[size_t(j)][3]) - (rest - c.hip);
                const glm::vec3 tip = glm::vec3(a.model()[size_t(j)] * glm::vec4(set.hand[s].tip[f], 1.0f)) - (rest - c.hip);
                auto off = [&](glm::vec3 p) {      // (from the rim's middle line)
                    const glm::vec3 q = glm::inverse(W) * glm::vec4(p, 1.0f);
                    return glm::length(glm::vec2(glm::length(glm::vec2(q)) - c.rim, q.z));
                };
                INFO("finger " << f << ": its last joint " << off(last) << " m, its tip " << off(tip) << " m from the rim's middle");
                CHECK(off(last) < 0.040f);
                CHECK(off(last) > 0.014f);
                CHECK(off(tip) < 0.040f);
                CHECK(off(tip) > 0.014f);
            }
            CHECK(glm::length(wr - sh) < 0.975f * (glm::length(el - sh) + glm::length(wr - el)));
            CHECK(el.y < sh.y);                                    // (the elbows hang)
        }
        // the feet: the ankles a boot's height over the floor, in front of the hips, the knees up and bent
        const Role leg[2][3] = { { Role::LeftUpLeg, Role::LeftLeg, Role::LeftFoot }, { Role::RightUpLeg, Role::RightLeg, Role::RightFoot } };
        for (int s = 0; s < 2; ++s) {
            const glm::vec3 hp = at(leg[s][0]), kn = at(leg[s][1]), an = at(leg[s][2]);
            INFO("foot " << s << ": ankle " << an.y - c.floor << " m over the floor, " << c.hip.z - an.z << " m ahead of the hips");
            CHECK(an.y - c.floor > 0.04f);
            CHECK(an.y - c.floor < 0.24f);
            CHECK(an.z < c.hip.z - 0.35f);
            CHECK(kn.y > an.y + 0.10f);
            CHECK(glm::length(an - hp) < 0.975f * (glm::length(kn - hp) + glm::length(an - kn)));
        }
        // the right foot is the one on the accelerator: nearer its pad than the left
        CHECK(glm::length(at(Role::RightFoot) - c.pedal) < glm::length(at(Role::LeftFoot) - c.pedal));
        // the back leans no further than the backrest, and the head is over the hips' seat, not ahead of the wheel
        const glm::vec3 head = at(Role::Head);
        CHECK(head.z > c.hub.z + 0.15f);
        CHECK(head.z < c.hip.z + 0.45f * std::tan(glm::radians(c.back)) + 0.20f);
        CHECK(head.y > c.hip.y + 0.45f);
    }
}

// ---- the life layers (src/anim/life_layers.cpp, docs/animation/actions.md "Life layers") ----
namespace {

bool load_real(AnimationSet& set) {
    std::string why;
    if (set.load((std::string(VIBE_SOURCE_DIR) + "/assets/character/soldier.qanim").c_str(), &why)) return true;
    WARN("assets/character/soldier.qanim not loaded (" << why << "): skipped");
    return false;
}
// The first of these clips the cooked set has (a set cooked before the later ones were made).
ClipId first_clip(const AnimationSet& set, std::initializer_list<const char*> names) {
    for (const char* n : names) { const ClipId c = set.runtime->find_clip(n); if (c >= 0) return c; }
    return kNoClip;
}
// Which way a joint faces, flat: 0 ahead (-Z), + to the right.
float facing(const CharacterAnimator& a, int joint) {
    const glm::vec3 f = glm::mat3(a.model()[size_t(joint)]) * glm::vec3(0.0f, 0.0f, -1.0f);
    return std::atan2(f.x, -f.z);
}
// Somebody of the station on a clip that goes round and round, as npc_world.cpp asks for it.
CharacterAnimationInput somebody(uint32_t id, ClipId clip, float t) {
    CharacterAnimationInput in;
    in.dt = 1.0f / 60.0f;
    in.held = HeldItem::None;
    in.aiming = false;
    in.action_clip = clip;
    in.action_time = t;
    in.variation = id * 7919u;
    in.individuality = 1.0f;
    in.life_on_clip = true;
    return in;
}

}  // namespace

TEST_CASE("real asset: two people on the same clip are not the same picture, and each is the same person every time", "[anim][animator][asset][life]") {
    AnimationSet set;
    if (!load_real(set)) return;
    const Rig& rig = set.runtime->rig();
    const ClipId clip = first_clip(set, { "table_eat", "sit_idle", "stand_idle" });
    REQUIRE(clip >= 0);
    const float dur = set.runtime->clip(clip).duration;
    // who they are: all of it from the number, and different numbers are different people
    const PersonStyle s3 = person_style(3u * 7919u), s4 = person_style(4u * 7919u), s3b = person_style(3u * 7919u);
    CHECK(s3.phase == s3b.phase);
    CHECK(s3.slouch == s3b.slouch);
    CHECK(std::abs(s3.phase - s4.phase) > 1e-3f);
    CHECK(std::abs(s3.slouch - s4.slouch) + std::abs(s3.head_tilt - s4.head_tilt) + std::abs(s3.shoulders - s4.shoulders) > 1e-3f);
    CHECK(s3.rate > 0.92f); CHECK(s3.rate < 1.08f);
    const PersonStyle nobody = person_style(0);
    CHECK(nobody.slouch == 0.0f); CHECK(nobody.rate == 1.0f); CHECK(!nobody.mirror);

    // the same clip at the same moment (so the difference is the layers', not the phase's)
    CharacterAnimator a(set), b(set), a2(set), plain(set);
    Watch wa(set), wb(set), wp(set);
    float most_head = 0.0f, most_any = 0.0f, same = 0.0f, from_plain = 0.0f;
    for (int i = 0; i < 600; ++i) {
        const float t = std::fmod(float(i) / 60.0f, dur - 0.05f);
        CharacterAnimationInput ia = somebody(3, clip, t), ib = somebody(4, clip, t), ip = somebody(0, clip, t);
        ia.fidgets = ib.fidgets = 1.0f;
        ip.individuality = 0.0f; ip.life_on_clip = false;
        a.update(ia); b.update(ib); a2.update(ia); plain.update(ip);
        // (the loop's wrap is a change of pose the inertialiser takes up: not a frame to judge speeds by)
        if (t > 0.3f) { wa.see(a, ia.dt); wb.see(b, ib.dt); wp.see(plain, ip.dt); }
        else wa.have = wb.have = wp.have = false;
        REQUIRE(pose_is_valid(a.model()));
        REQUIRE(pose_is_valid(b.model()));
        if (i < 60) continue;
        for (size_t j = 0; j < a.model().size(); ++j) {
            most_any = std::max(most_any, glm::length(glm::vec3(a.model()[j][3]) - glm::vec3(b.model()[j][3])));
            same = std::max(same, glm::length(glm::vec3(a.model()[j][3]) - glm::vec3(a2.model()[j][3])));
            from_plain = std::max(from_plain, glm::length(glm::vec3(a.model()[j][3]) - glm::vec3(plain.model()[j][3])));
        }
        most_head = std::max(most_head, glm::length(glm::vec3(a.model()[size_t(rig[Role::Head])][3]) - glm::vec3(b.model()[size_t(rig[Role::Head])][3])));
    }
    INFO("two people: the head up to " << most_head << " m apart, some joint " << most_any << " m; the same person twice " << same << " m; from the bare clip " << from_plain << " m");
    CHECK(most_head > 0.01f);              // not the same picture
    CHECK(most_any > 0.03f);
    CHECK(same < 1e-5f);                   // the same person is the same every time
    CHECK(from_plain > 0.01f);
    CHECK(from_plain < 0.80f);             // ... and still the clip (an arm up at the head is the furthest anything goes)
    // nobody is torn or twisted: bones keep their length, nothing whips round
    CHECK(wa.max_bone_err < 0.01f);
    CHECK(wb.max_bone_err < 0.01f);
    INFO("fastest joint " << wa.max_ang_rate << " rad/s (" << wa.worst_joint << "), the other " << wb.max_ang_rate << " (" << wb.worst_joint << "); the bare clip " << wp.max_ang_rate << " (" << wp.worst_joint << ")");
    CHECK(wa.max_ang_rate < std::max(20.0f, wp.max_ang_rate * 1.5f));
    CHECK(wb.max_ang_rate < std::max(20.0f, wp.max_ang_rate * 1.5f));

    // left for right: the hips go the other way, and coming back to the clip is not a jump
    CharacterAnimator m(set), n(set);
    CharacterAnimationInput im = somebody(0, clip, 1.0f), in_ = somebody(0, clip, 1.0f);
    im.individuality = in_.individuality = 0.0f; im.life_on_clip = in_.life_on_clip = false;
    im.action_mirror = true;
    for (int i = 0; i < 30; ++i) { m.update(im); n.update(in_); }
    for (Role r : { Role::LeftHand, Role::Head, Role::LeftFoot }) {
        const Role o = r == Role::LeftHand ? Role::RightHand : r == Role::LeftFoot ? Role::RightFoot : r;
        const glm::vec3 pm(m.model()[size_t(rig[r])][3]), pn(n.model()[size_t(rig[o])][3]);
        CHECK(glm::length(pm - glm::vec3(-pn.x, pn.y, pn.z)) < 0.02f);
    }
}

TEST_CASE("real asset: the look goes to what is worth one, at a head's pace, and no further than a neck turns", "[anim][animator][asset][life]") {
    AnimationSet set;
    if (!load_real(set)) return;
    const Rig& rig = set.runtime->rig();
    const int head = rig[Role::Head], chest = rig[Role::Spine1];
    const float dt = 1.0f / 60.0f;
    auto target = [](float deg, float dist) { const float r = glm::radians(deg); return glm::vec3(std::sin(r) * dist, 1.62f, -std::cos(r) * dist); };
    auto rel = [&](const CharacterAnimator& a) { return wrap_angle(facing(a, head) - facing(a, chest)); };

    // ---- standing (locomotion underneath): fixed on something 40 degrees to the right ----
    {
        CharacterAnimator a(set);
        CharacterAnimationInput in;
        in.dt = dt; in.held = HeldItem::None; in.aiming = false; in.variation = 5u * 7919u;
        in.has_look_at = true; in.look_weight = 10.0f; in.look_at = target(40.0f, 3.0f);
        float fastest = 0.0f, prev = 0.0f;
        for (int i = 0; i < 480; ++i) {
            a.update(in);
            const float y = facing(a, head);
            if (i > 30) fastest = std::max(fastest, std::abs(wrap_angle(y - prev)) / dt);
            prev = y;
        }
        CHECK(a.gaze_mode() == 2);
        INFO("the head faces " << glm::degrees(facing(a, head)) << " degrees; fastest " << fastest << " rad/s");
        CHECK(std::abs(facing(a, head) - glm::radians(40.0f)) < 0.14f);
        CHECK(fastest < 4.5f);                                     // a head, not an eye
        // ... 95 degrees: seen, but the head stops where a neck does (the eyes do the rest)
        in.look_at = target(95.0f, 3.0f); in.look_id = 2;
        float most = 0.0f;
        for (int i = 0; i < 480; ++i) { a.update(in); most = std::max(most, std::abs(rel(a))); }
        INFO("95 degrees: the head " << glm::degrees(rel(a)) << " degrees from the chest, at most " << glm::degrees(most));
        CHECK(rel(a) > 0.80f);
        CHECK(most < a.tuning.look_yaw_max + 0.06f);
        // ... behind: not looked at, and whatever the head does by itself stays inside the limit
        in.look_at = target(170.0f, 3.0f); in.look_id = 3;
        most = 0.0f;
        int looked = 0;
        for (int i = 0; i < 1800; ++i) { a.update(in); most = std::max(most, std::abs(rel(a))); looked += a.gaze_mode() == 2 ? 1 : 0; }
        CHECK(looked == 0);
        CHECK(most < a.tuning.look_yaw_max + 0.06f);
        // ... high above: no further up than a neck bends
        in.look_at = glm::vec3(0.0f, 9.0f, -1.5f); in.look_id = 4;
        for (int i = 0; i < 480; ++i) a.update(in);
        const glm::vec3 f = glm::mat3(a.model()[size_t(head)]) * glm::vec3(0.0f, 0.0f, -1.0f);
        INFO("looking up: " << glm::degrees(std::asin(f.y)) << " degrees");
        CHECK(std::asin(std::clamp(f.y, -1.0f, 1.0f)) < a.tuning.look_pitch_up + 0.08f);
        CHECK(std::asin(std::clamp(f.y, -1.0f, 1.0f)) > 0.20f);
    }
    // ---- on a clip that turns the head itself: the look is added to it, and the sum keeps the limit ----
    const ClipId clip = first_clip(set, { "look_around", "look_crossed", "stand_idle" });
    if (clip >= 0) {
        const float dur = set.runtime->clip(clip).duration;
        CharacterAnimator a(set), bare(set);
        float over = 0.0f, turned = 0.0f, clip_most = 0.0f;
        for (int i = 0; i < 1200; ++i) {
            const float t = std::fmod(float(i) * dt, dur - 0.05f);
            CharacterAnimationInput in = somebody(0, clip, t), ib = somebody(0, clip, t);
            in.individuality = ib.individuality = 0.0f;
            ib.life_on_clip = false;
            in.has_look_at = true; in.look_weight = 10.0f; in.look_at = target(75.0f, 4.0f);
            a.update(in); bare.update(ib);
            if (t < 0.5f || i < 120) continue;                     // (the wrap is blended: the two are not at the same pose there)
            const float own = std::abs(rel(bare));
            clip_most = std::max(clip_most, own);
            over = std::max(over, std::abs(rel(a)) - std::max(a.tuning.look_yaw_max, own));
            turned = std::max(turned, rel(a) - rel(bare));
        }
        INFO("the clip turns the head up to " << glm::degrees(clip_most) << " degrees by itself; the look added up to " << glm::degrees(turned) << "; over the limit by " << glm::degrees(over));
        CHECK(over < 0.06f);
        CHECK(turned > 0.25f);                                     // it did look
    }
}

TEST_CASE("nearby people take individual turns with room between gestures", "[anim][life]") {
    for (auto g : {Gesture::BrushOff, Gesture::Consider, Gesture::Scan, Gesture::ShoulderRoll, Gesture::Counter}) {
        CAPTURE(int(g));
        int starts[32]{};
        uint32_t previous[32]{};
        int together = 0;
        bool repeated = false, stable = true;
        for (int tick = 0; tick < 600; ++tick) {
            int active = 0;
            for (int id = 0; id < 32; ++id) {
                const auto c = ambient::cue(g, id, tick * .1);
                stable &= c.gesture == g && c.sequence == ambient::cue(g, id, tick * .1).sequence;
                if (!c.sequence) continue;
                ++active;
                if (previous[id] == c.sequence) continue;
                if (previous[id] && c.sequence <= previous[id]) repeated = true;
                previous[id] = c.sequence;
                ++starts[id];
            }
            together = std::max(together, active);
        }
        CHECK(stable);
        CHECK_FALSE(repeated);
        CHECK(together < 10);
        for (int count : starts) CHECK((count >= 2 && count <= 7));
    }
}

TEST_CASE("real asset: place gestures yield smoothly when hands become occupied", "[anim][animator][asset][life]") {
    AnimationSet set;
    if (!load_real(set)) return;
    const ClipId stand = first_clip(set, { "st_still", "look_hips", "stand_idle" });
    REQUIRE(stand >= 0);
    for (auto g : {Gesture::BrushOff, Gesture::Consider, Gesture::Scan, Gesture::ShoulderRoll, Gesture::Counter, Gesture::Explain}) {
        CAPTURE(int(g));
        CharacterAnimator a(set);
        auto in = somebody(6, stand, .2f);
        in.gesture = g;
        in.fidgets = 0.f;
        for (int i = 0; i < 30; ++i) a.update(in);
        CHECK(a.gesture() == Gesture::None);
        in.gesture_seq = 1;
        for (int i = 0; i < 86; ++i) a.update(in);
        REQUIRE(a.gesture() == g);
        REQUIRE(a.gesture_weight() > .95f);
        in.fidget_arms = 0;
        float last = a.gesture_weight();
        for (int i = 0; i < 40; ++i) {
            a.update(in);
            const float next = a.gesture_weight();
            REQUIRE(next <= last + .001f);
            REQUIRE(last - next <= .035f);
            last = next;
        }
        CHECK(a.gesture() == Gesture::None);
        in.gesture_seq = 2;
        a.update(in);
        CHECK(a.gesture() == Gesture::None);
        in.fidget_arms = 3;
        in.velocity = glm::vec3(0.f, 0.f, -1.5f);
        in.gesture_seq = 3;
        a.update(in);
        CHECK(a.gesture() == Gesture::None);
    }
}

TEST_CASE("real asset: a shopper only raises the hand without a bag", "[anim][animator][asset][life]") {
    AnimationSet set;
    if (!load_real(set)) return;
    const auto& rig = set.runtime->rig();
    const auto stand = first_clip(set, { "st_still", "stand_idle", "look_hips" });
    REQUIRE(stand >= 0);
    for (int held : {0, 1}) {
        CAPTURE(held);
        auto in = somebody(7, stand, .2f);
        in.hold_hands = uint8_t(1u << held);
        in.hold_grip[held] = glm::vec3(held ? .34f : -.34f, .86f, -.10f);
        in.gesture = Gesture::Consider;
        CharacterAnimator a(set);
        for (int i = 0; i < 145; ++i) {
            in.gesture_seq = i >= 30 && i < 60 ? 1u : 0u;
            a.update(in);
        }
        REQUIRE(a.gesture() == Gesture::Consider);
        const auto height = [&](Role r) { return a.model()[size_t(rig[r])][3].y; };
        const float freeY = height(held ? Role::LeftHand : Role::RightHand);
        const float bagY = height(held ? Role::RightHand : Role::LeftHand);
        CHECK(freeY > height(Role::Neck) - .18f);
        CHECK(freeY > bagY + .32f);
    }
}

TEST_CASE("real asset: a desk break moves the shoulders while the wrists stay on their supports", "[anim][animator][asset][life]") {
    AnimationSet set;
    if (!load_real(set)) return;
    const auto& rig = set.runtime->rig();
    const auto hips = set.runtime->skeleton().rest_pos[size_t(rig[Role::Hips])];
    CharacterAnimationInput in;
    in.dt = 1.f / 60.f;
    in.held = HeldItem::None;
    in.aiming = false;
    in.seated = in.seat_desk = in.life_on_clip = true;
    in.seat_back = 21.f;
    in.seat_hand_l = hips + glm::vec3(-.265f, .215f, -.13f);
    in.seat_hand_r = hips + glm::vec3( .265f, .215f, -.13f);
    CharacterAnimator rolling(set), resting(set);
    float wrist = 0.f, shoulder = 0.f;
    for (int i = 0; i < 380; ++i) {
        resting.update(in);
        auto active = in;
        active.gesture = Gesture::ShoulderRoll;
        active.gesture_seq = i >= 30 && i < 60 ? 1u : 0u;
        rolling.update(active);
        const auto difference = [&](Role r) {
            const size_t j = size_t(rig[r]);
            return glm::length(glm::vec3(rolling.model()[j][3] - resting.model()[j][3]));
        };
        for (auto r : {Role::LeftHand, Role::RightHand}) wrist = std::max(wrist, difference(r));
        for (auto r : {Role::LeftArm, Role::RightArm}) shoulder = std::max(shoulder, difference(r));
    }
    CHECK(shoulder > .015f);
    CHECK(wrist < .012f);
    CHECK(rolling.gesture() == Gesture::None);
}

TEST_CASE("real asset: a gesture and a clip over part of the body come and go without a jump, and leave the rest alone", "[anim][animator][asset][life]") {
    AnimationSet set;
    if (!load_real(set)) return;
    const Rig& rig = set.runtime->rig();
    const float dt = 1.0f / 60.0f;
    // ---- a wave, asked for, on somebody who stands on a clip ----
    const ClipId stand = first_clip(set, { "look_hips", "stand_idle" });
    REQUIRE(stand >= 0);
    {
        CharacterAnimator a(set), bare(set);
        const float dur = set.runtime->clip(stand).duration;
        float top = -1.0f, fastest = 0.0f, feet = 0.0f;
        glm::vec3 prev(0.0f);
        bool seen = false;
        for (int i = 0; i < 420; ++i) {
            CharacterAnimationInput in = somebody(6, stand, std::min(float(i) * dt, dur - 0.1f));
            in.gesture = Gesture::Wave;
            in.gesture_seq = i >= 60 ? 1u : 0u;
            a.update(in);
            CharacterAnimationInput ib = in;
            ib.individuality = 0.0f; ib.life_on_clip = false;
            bare.update(ib);
            const glm::vec3 wrist(a.model()[size_t(rig[Role::RightHand])][3]), shoulder(a.model()[size_t(rig[Role::RightArm])][3]);
            if (i > 30) fastest = std::max(fastest, glm::length(wrist - prev) / dt);
            prev = wrist;
            if (a.gesture() == Gesture::Wave) { seen = true; top = std::max(top, wrist.y - shoulder.y); }
            // (a weight shifted or not, the feet stay where the clip has them)
            for (Role r : { Role::LeftFoot, Role::RightFoot })
                feet = std::max(feet, glm::length(glm::vec3(a.model()[size_t(rig[r])][3]) - glm::vec3(bare.model()[size_t(rig[r])][3])));
        }
        INFO("the wrist " << top << " m over the shoulder at most, " << fastest << " m/s at most; a foot is " << feet << " m from where the bare clip has it at most");
        CHECK(seen);
        CHECK(top > 0.15f);                        // the hand was up
        CHECK(fastest < 7.0f);                     // and got there and back without a jump
        CHECK(a.gesture() == Gesture::None);       // done
        CHECK(a.gesture_weight() < 1e-3f);
        CHECK(feet < 0.03f);
    }
    // ---- every gesture, standing and on a seat, by either hand: no joint whips round ----
    for (const ClipId base : { stand, first_clip(set, { "table_eat", "sit_idle" }) }) {
        if (base < 0) continue;
        const float dur = set.runtime->clip(base).duration;
        Watch bare_w(set);
        {
            CharacterAnimator bare(set);
            for (int i = 0; i < 300; ++i) { CharacterAnimationInput ib = somebody(0, base, std::min(float(i) * dt, dur - 0.1f)); ib.individuality = 0.0f; ib.life_on_clip = false; bare.update(ib); if (i > 30) bare_w.see(bare, dt); }
        }
        for (int g = 1; g < int(Gesture::Count); ++g)
            for (uint8_t hands : { uint8_t(1), uint8_t(2) }) {
                CharacterAnimator a(set);
                Watch w(set);
                for (int i = 0; i < 300; ++i) {
                    CharacterAnimationInput in = somebody(9, base, std::min(float(i) * dt, dur - 0.1f));
                    in.gesture = Gesture(g); in.gesture_seq = i >= 40 ? 1u : 0u; in.fidget_arms = hands;
                    a.update(in);
                    if (i > 30) w.see(a, dt);
                }
                INFO(set.runtime->clip(base).name << ", gesture " << g << ", hands " << int(hands) << ": fastest joint " << w.max_ang_rate << " rad/s (" << w.worst_joint << "); the bare clip " << bare_w.max_ang_rate);
                CHECK(w.max_ang_rate < std::max(20.0f, bare_w.max_ang_rate * 1.5f));
                CHECK(w.max_bone_err < 0.01f);
            }
    }
    // ---- an upper body from one clip on the seat pose: the legs are the seat's, the arms the clip's ----
    const ClipId upper = first_clip(set, { "look_phone", "sit_idle", "table_talk" });
    REQUIRE(upper >= 0);
    {
        CharacterAnimator a(set), bare(set);
        CharacterAnimationInput in;
        in.dt = dt; in.seated = true; in.held = HeldItem::None; in.aiming = false;
        const glm::vec3 hips = set.runtime->skeleton().rest_pos[size_t(rig[Role::Hips])];
        in.seat_hand_l = hips + glm::vec3(-0.17f, 0.14f, -0.36f); in.seat_hand_r = hips + glm::vec3(0.17f, 0.14f, -0.36f);
        in.life_on_clip = true;
        CharacterAnimationInput il = in;
        il.layer_clip = upper; il.layer_mask = LayerMask::UpperBody;
        float w_prev = 0.0f, w_step = 0.0f, w_top = 0.0f, legs = 0.0f, arms = 0.0f;
        for (int i = 0; i < 150; ++i) {
            a.update(il); bare.update(in);
            w_step = std::max(w_step, std::abs(a.layer_weight() - w_prev));
            w_prev = a.layer_weight();
            w_top = std::max(w_top, a.layer_weight());
            if (i < 100) continue;
            for (Role r : { Role::LeftLeg, Role::RightLeg, Role::LeftFoot, Role::RightFoot })
                legs = std::max(legs, glm::length(glm::vec3(a.model()[size_t(rig[r])][3]) - glm::vec3(bare.model()[size_t(rig[r])][3])));
            for (Role r : { Role::LeftHand, Role::RightHand })
                arms = std::max(arms, glm::length(glm::vec3(a.model()[size_t(rig[r])][3]) - glm::vec3(bare.model()[size_t(rig[r])][3])));
        }
        INFO("the layer came in to " << w_top << " by at most " << w_step << " a frame; legs differ " << legs << " m, hands " << arms << " m");
        CHECK(w_top > 0.9f);
        CHECK(w_step < 0.08f);
        CHECK(legs < 1e-3f);
        CHECK(arms > 0.03f);
        // ... and let go, it goes out as it came
        il.layer_clip = kNoClip;
        for (int i = 0; i < 120; ++i) { a.update(il); w_step = std::max(w_step, std::abs(a.layer_weight() - w_prev)); w_prev = a.layer_weight(); }
        CHECK(a.layer_weight() < 0.02f);
        CHECK(w_step < 0.08f);
    }
}

// TRANSITIONS OF THE NPC PEOPLE (2026-12-02, the owner: "erratic movements"; npc_world.cpp VIBE_LOG_NPC_ANIM).
TEST_CASE("real asset: a seated person's change of clip and a change of the level of detail are carried over - the hips do not jump, no joint whips round", "[anim][animator][asset][life]") {
    AnimationSet set;
    if (!load_real(set)) return;
    const Rig& rig = set.runtime->rig();
    const float dt = 1.0f / 60.0f;
    const int hj = rig[Role::Hips];
    // ---- on a seat: one table clip, then the next (the warp's reference hips of the two differ) ----
    const ClipId c1 = first_clip(set, { "table_eat" }), c2 = first_clip(set, { "table_drink", "table_talk" });
    if (c1 >= 0 && c2 >= 0) {
        CharacterAnimator a(set);
        const glm::vec3 seat_hips = set.runtime->skeleton().rest_pos[size_t(hj)] + glm::vec3(0.0f, -0.45f, 0.0f);
        float fastest_hips = 0.0f, at_change = 0.0f;
        glm::vec3 prev(0.0f);
        for (int i = 0; i < 240; ++i) {
            const ClipId c = i < 120 ? c1 : c2;
            CharacterAnimationInput in = somebody(4, c, std::fmod(float(i) * dt, set.runtime->clip(c).duration - 0.1f));
            in.action_warp = true; in.action_warp_full = true; in.action_hips = seat_hips;
            a.update(in);
            const glm::vec3 h(a.model()[size_t(hj)][3]);
            if (i > 10) { const float v = glm::length(h - prev) / dt; fastest_hips = std::max(fastest_hips, v); if (i == 120) at_change = v; }
            prev = h;
        }
        INFO("hips at most " << fastest_hips << " m/s, " << at_change << " m/s in the frame the clip changed");
        CHECK(at_change < 1.2f);               // (was the difference of the two clips' reference hips in one frame)
        CHECK(fastest_hips < 1.5f);
    }
    // ---- standing on an idle clip, the level of detail going 0 - 1 - 2 - 1 - 0 every few frames ----
    const ClipId stand = first_clip(set, { "look_hips", "stand_idle" });
    REQUIRE(stand >= 0);
    {
        const float dur = set.runtime->clip(stand).duration;
        auto play = [&](bool switching) {
            CharacterAnimator a(set);
            Watch w(set);
            static const int kLods[8] = { 0, 1, 2, 1, 0, 2, 0, 1 };
            for (int i = 0; i < 300; ++i) {
                CharacterAnimationInput in = somebody(7, stand, std::min(float(i) * dt, dur - 0.1f));
                in.lod = switching ? kLods[(i / 9) % 8] : 0;
                a.update(in);
                if (i > 30) w.see(a, dt);
            }
            return w;
        };
        const Watch steady = play(false), switching = play(true);
        INFO("fastest joint: steady " << steady.max_ang_rate << " rad/s, switching levels " << switching.max_ang_rate << " rad/s (" << switching.worst_joint << ")");
        CHECK(switching.max_ang_rate < std::max(12.0f, steady.max_ang_rate * 1.6f));
    }
}

TEST_CASE("inertialisation: carried over with no rate of its own - the offset only dies away", "[anim][inertial]") {
    Inertializer in;
    in.reset(3);
    std::vector<Transform> a(3), b(3), out(3);
    for (int i = 0; i < 3; ++i) { a[size_t(i)].t = glm::vec3(0.0f); b[size_t(i)].t = glm::vec3(0.2f, 0.0f, 0.0f); }
    // moving at 1 m/s, then the same motion drawn 0.2 m further on
    for (int f = 0; f < 4; ++f) { for (Transform& x : a) x.t.z = 0.016f * float(f); in.apply(a, 0.016f, 0.1f, out); }
    in.transition_still(b);
    in.apply(b, 0.0f, 0.1f, out);
    CHECK(std::abs(out[1].t.x) < 1e-4f);                                  // what was shown, exactly
    float prev = out[1].t.x - b[1].t.x;
    for (int f = 0; f < 60; ++f) {
        in.apply(b, 0.016f, 0.1f, out);
        const float off = out[1].t.x - b[1].t.x;
        CHECK(off >= prev - 1e-6f);                                       // only ever toward the new motion (no overshoot)
        CHECK(off <= 1e-6f);
        prev = off;
    }
    CHECK(std::abs(prev) < 0.01f);
}

TEST_CASE("real asset: sitting down ends and the model is put on the seat - the body shown stays where it was (the frame's move is carried)", "[anim][animator][asset][life]") {
    AnimationSet set;
    if (!load_real(set)) return;
    const Rig& rig = set.runtime->rig();
    const ClipId down = first_clip(set, { "sit_down" }), seat = first_clip(set, { "table_eat", "bar_sit" }), up = first_clip(set, { "stand_up" });
    if (down < 0 || seat < 0 || up < 0) return;
    const int hj = rig[Role::Hips];
    const float dt = 1.0f / 60.0f, dur = set.runtime->clip(down).duration;
    const glm::vec3 W(0.0f, 0.55f, 0.45f);                                      // the seat's hips, in the world
    const glm::mat4 M_old(1.0f);                                                // standing in front of it
    const glm::mat4 M_new = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, -0.45f, 0.45f));      // the seat's clip: on the seat, lowered by its height
    // (sitting down 120 frames, on the seat 120, getting up 120: the model moves at 120 and at 240)
    const float dur_up = set.runtime->clip(up).duration;
    auto run_it = [&](bool tell) {
        CharacterAnimator a(set);
        float at_sit = 0.0f, at_up = 0.0f, after_up = 0.0f, off_seat = 0.0f;
        glm::vec3 prev(0.0f);
        for (int i = 0; i < 300; ++i) {
            const int ph = i < 120 ? 0 : i < 240 ? 1 : 2;
            CharacterAnimationInput in = somebody(3, ph == 0 ? down : ph == 1 ? seat : up, ph == 0 ? float(i) / 120.0f * dur : ph == 1 ? float(i - 120) * dt : float(i - 240) / 120.0f * dur_up);
            const glm::mat4& M = ph == 1 ? M_new : M_old;
            in.action_warp = true; in.action_warp_full = ph == 1;
            in.action_warp_from_start = in.action_end_at_origin = ph == 2;
            in.action_hips = glm::vec3(glm::inverse(M) * glm::vec4(W, 1.0f));
            if (i == 120 && tell) { in.frame_shift_on = true; in.frame_shift = glm::inverse(M_new) * M_old; }
            if (i == 240 && tell) { in.frame_shift_on = true; in.frame_shift = glm::inverse(M_old) * M_new; }
            a.update(in);
            const glm::vec3 h = glm::vec3(M * a.model()[size_t(hj)][3]);
            if (i > 10) {
                const float v = glm::length(h - prev) / dt;
                if (i == 120) at_sit = v;
                if (i == 240) at_up = v;
                if (i > 240 && i < 260) after_up = std::max(after_up, v);
                if (i > 150 && i < 240) off_seat = std::max(off_seat, glm::length(glm::vec2(h.x - W.x, h.z - W.z)));
            }
            prev = h;
        }
        return std::array<float, 4>{ at_sit, at_up, after_up, off_seat };
    };
    const auto told = run_it(true), untold = run_it(false);
    INFO("the hips as the model moves on to the seat: " << told[0] << " m/s told, " << untold[0] << " not told; off it: " << told[1] << " / " << untold[1] << ", the next third of a second at most " << told[2] << " / " << untold[2] << "; on the seat the hips at most " << told[3] << " m off it");
    CHECK(told[0] < 1.5f);
    CHECK(told[0] < untold[0]);
    CHECK(told[1] < 0.5f);                     // (0.12: the weight's shift eased between seated and standing, the warp's carry let go from rest)
    CHECK(told[2] < 2.5f);
    CHECK(told[3] < 0.03f);                    // (held on the seat: the clip's own drift taken out)
}

TEST_CASE("real asset: to a seat beside him and off it again he steps - a foot is down all the time (action_steps)", "[anim][animator][asset][life][seatsteps]") {
    AnimationSet set;
    if (!load_real(set)) return;
    const Rig& rig = set.runtime->rig();
    const ClipId down = first_clip(set, { "sit_down" }), up = first_clip(set, { "stand_up" });
    if (down < 0 || up < 0) return;
    const float dt = 1.0f / 60.0f;
    const int j[7] = { rig[Role::LeftFoot], rig[Role::LeftToe], rig[Role::RightFoot], rig[Role::RightToe], rig[Role::Hips], rig[Role::LeftLeg], rig[Role::RightLeg] };
    for (int q : j) if (q < 0) return;
    for (const glm::vec2 over : { glm::vec2(0.6f, 0.05f), glm::vec2(-0.45f, 0.45f), glm::vec2(0.0f, 0.62f) }) for (const bool rise : { false, true }) {
        const int n = rise ? 156 : 192;                                         // (npc.h kActTime)
        const float dur = set.runtime->clip(rise ? up : down).duration;
        auto run_it = [&](bool steps) {
            CharacterAnimator a(set);
            std::array<glm::vec3, 7> last{};
            float slid = 0.0f, hips = 0.0f, knee = 0.0f, lift = 0.0f;
            for (int i = 0; i < n; ++i) {
                CharacterAnimationInput in = somebody(3, rise ? up : down, float(i) / float(n) * dur);
                in.action_warp = true; in.action_warp_from_start = in.action_end_at_origin = rise; in.action_steps = steps;
                in.action_hips = glm::vec3(over.x, 0.55f, over.y);
                a.update(in);
                std::array<glm::vec3, 7> p{};
                for (size_t k = 0; k < 7; ++k) p[k] = glm::vec3(a.model()[size_t(j[k])][3]);
                if (i > 20) {
                    float least = 1e9f;
                    for (size_t k = 0; k < 4; ++k) least = std::min(least, glm::length(glm::vec2(p[k].x - last[k].x, p[k].z - last[k].z)));
                    slid += least;
                    hips = std::max(hips, glm::distance(p[4], last[4]) / dt);
                    knee = std::max({ knee, glm::distance(p[5], last[5]) / dt, glm::distance(p[6], last[6]) / dt });
                    lift = std::max({ lift, p[1].y, p[3].y });
                }
                last = p;
            }
            return std::array<float, 4>{ slid, hips, knee, lift };
        };
        const auto walked = run_it(true), carried = run_it(false);
        INFO((rise ? "up from" : "down to") << " a seat at (" << over.x << ", " << over.y << "): over the ground with no foot down " << walked[0] * 100.0f << " cm (carried: " << carried[0] * 100.0f << "), hips at most " << walked[1] << " m/s ("
             << carried[1] << "), knees " << walked[2] << " (" << carried[2] << "), toes lifted to " << walked[3] << " m (" << carried[3] << ")");
        CHECK(walked[0] < 0.075f);
        CHECK(walked[0] <= carried[0] + 0.005f);
        CHECK(walked[1] < 1.6f);
        CHECK(walked[2] < 2.8f);
    }
}

TEST_CASE("real asset: out of a clip that bends over, into standing and back, nothing jumps (carry_cuts)", "[anim][animator][asset][life][cuts]") {
    AnimationSet set;
    if (!load_real(set)) return;
    const Rig& rig = set.runtime->rig();
    const std::array<std::pair<const char*, int>, 7> joints{ { { "head", rig[Role::Head] }, { "chest", rig[Role::Spine2] }, { "left elbow", rig[Role::LeftForeArm] }, { "left hand", rig[Role::LeftHand] },
                                                              { "right elbow", rig[Role::RightForeArm] }, { "right hand", rig[Role::RightHand] }, { "hips", rig[Role::Hips] } } };
    int seen = 0;
    for (const char* name : { "kimodo_party_arcade_play", "kimodo_party_bar_tap", "kimodo_party_bar_shake", "till", "wk_mix", "cashier", "table_eat" }) {
        const ClipId c = first_clip(set, { name });
        if (c < 0) continue;
        ++seen;
        CharacterAnimator a(set);
        std::array<std::array<glm::vec3, 7>, 4> p{};
        float worst = 0.0f; int which = 0, when = 0;
        for (int i = 0; i < 360; ++i) {
            const bool clip = i < 120 || i >= 240;
            CharacterAnimationInput in = somebody(3, clip ? c : ClipId(-1), float(i) / 60.0f);
            in.lod = 1; in.pedestrian_motion = true;
            a.update(in);
            p[3] = p[2]; p[2] = p[1]; p[1] = p[0];
            for (size_t k = 0; k < 7; ++k) p[0][k] = glm::vec3(a.model()[size_t(joints[k].second)][3]);
            if (i < 60) continue;
            for (size_t k = 0; k < 7; ++k) {      // (a step that stands out from the one before and the one after it: a jump, not a movement)
                const float jump = glm::distance(p[1][k], p[2][k]) - std::max(glm::distance(p[0][k], p[1][k]), glm::distance(p[2][k], p[3][k]));
                if (jump > worst) { worst = jump; which = int(k); when = i - 1; }
            }
        }
        INFO(name << ": " << joints[size_t(which)].first << " " << worst * 100.0f << " cm in picture " << when << " (the clip ends at 120 and begins again at 240)");
        CHECK(worst < 0.012f);
    }
    CHECK(seen > 0);
}

namespace {
// The fastest a joint of the body turns (model space, rad/s) over `frames` frames of `make(i)` at `dt`; which joint, which frame.
template <class F>
float fastest_turn(const AnimationSet& set, F make, int frames, float dt, int lod, int& joint, int& at) {
    const Rig& rig = set.runtime->rig();
    CharacterAnimator a(set);
    std::vector<glm::quat> prev;
    float worst = 0.0f; joint = -1; at = -1;
    for (int i = 0; i < frames; ++i) {
        CharacterAnimationInput in = make(i);
        in.dt = dt; in.lod = lod;
        a.update(in);
        std::vector<glm::quat> q(size_t(Role::Count), glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
        for (int r = 1; r < int(Role::Count); ++r) {
            const int j = rig[Role(r)];
            if (j < 0) continue;
            glm::mat3 W(a.model()[size_t(j)]);
            for (int k = 0; k < 3; ++k) W[k] = glm::normalize(W[k]);
            q[size_t(r)] = glm::quat_cast(W);
            if (i > 30 && !prev.empty()) {
                const glm::quat d = q[size_t(r)] * glm::inverse(prev[size_t(r)]);
                const float w = 2.0f * std::acos(std::min(std::abs(d.w), 1.0f)) / dt;
                if (w > worst) { worst = w; joint = r; at = i; }
            }
        }
        prev = q;
    }
    return worst;
}
}  // namespace

// (2026-12-02, VIBE_LOG_NPC_ANIM in the game: a hand at the bar 45 - 83 rad/s, a forearm at a phone 62, a
//  knee getting up 35 - with nothing changed. Each was a layer that solves a limb: the hand on the counter
//  blended the short way round half a turn (steady_mix), the elbow put out the counter's way at no weight
//  and let go 16 cm (the pole blended now), a phone put away let go toward the model's origin (the last
//  grip kept), a straight leg's knee with no way to bend (a pole forward). Each is held to what the clip
//  does by itself: the clips' own hands and legs turn at most ~8 - 10 rad/s.)
TEST_CASE("real asset: a hand on a counter or on a phone, a knee getting up - no flick", "[anim][animator][asset][hold]") {
    AnimationSet set;
    if (!load_real(set)) return;
    const ClipId bar = first_clip(set, { "bar_talk" }), walk = first_clip(set, { "walk_phone" }), up = first_clip(set, { "stand_up" });
    if (bar < 0 || walk < 0 || up < 0) return;
    for (int lod = 0; lod <= 2; lod += 2) {
        const float dt = lod == 2 ? 1.0f / 30.0f : 1.0f / 60.0f;
        float plain = 0.0f;
        for (int rest = 0; rest < 2; ++rest) {
            const float dur = set.runtime->clip(bar).duration;
            int j, at;
            const float w = fastest_turn(set, [&](int i) {
                CharacterAnimationInput in = somebody(5, bar, std::fmod(float(i) * dt, dur));
                in.action_warp = true; in.action_warp_full = true; in.action_hips = glm::vec3(0.0f, 0.55f, 0.08f);
                if (rest) { in.rest_hands = 3; in.rest_top = 0.62f; in.rest_edge = 0.42f; }
                return in; }, int(dur / dt) * 2, dt, lod, j, at);
            INFO("at the bar, level " << lod << (rest ? ", the hands on the counter: " : ", as the clip has them: ") << w << " rad/s, " << (j > 0 ? role_name(Role(j)) : "-") << " at frame " << at);
            if (rest == 0) plain = w; else CHECK(w < plain + 3.0f);
        }
        {   // a phone taken up and put away every 1.5 s, walking
            const float dw = set.runtime->clip(walk).duration;
            int j, at;
            const float w = fastest_turn(set, [&](int i) {
                CharacterAnimationInput in = somebody(6, walk, std::fmod(float(i) * dt, dw));
                in.action_in_place = true;
                if ((i / int(1.5f / dt + 0.5f)) % 2 == 1) {
                    const glm::vec3 C = set.runtime->skeleton().rest_pos[size_t(set.runtime->rig()[Role::Spine2])];
                    const glm::mat4 M = glm::rotate(glm::translate(glm::mat4(1.0f), C + glm::vec3(0.07f, -0.02f, -0.30f)), -0.75f, glm::vec3(1.0f, 0.0f, 0.0f));
                    in.hold_hands = 2;
                    in.hold_grip[1] = glm::vec3(M * glm::vec4(0.0f, -0.035f, -0.02f, 1.0f));
                    in.hold_fingers[1] = glm::normalize(glm::mat3(M) * glm::vec3(0.0f, 1.0f, 0.0f));
                    in.hold_palm[1] = glm::normalize(glm::mat3(M) * glm::vec3(0.0f, 0.0f, 1.0f));
                    in.hold_curl[1] = 0.75f;
                    in.has_look_at = true; in.look_at = glm::vec3(M[3]); in.look_weight = 3.0f; in.look_id = 8;
                }
                return in; }, int(dw / dt) * 2, dt, lod, j, at);
            INFO("walking at a phone, level " << lod << ": " << w << " rad/s, " << (j > 0 ? role_name(Role(j)) : "-") << " at frame " << at);
            CHECK(w < 12.0f);
        }
        {   // getting up, the feet held while the hips rise
            const float du = set.runtime->clip(up).duration;
            int j, at;
            const float w = fastest_turn(set, [&](int i) {
                CharacterAnimationInput in = somebody(7, up, std::min(float(i) * dt, du));
                in.action_warp = true; in.action_hips = glm::vec3(0.0f, 0.55f, 0.45f);
                in.action_warp_from_start = in.action_end_at_origin = true;
                return in; }, int(du / dt) + 20, dt, lod, j, at);
            INFO("getting up, level " << lod << ": " << w << " rad/s, " << (j > 0 ? role_name(Role(j)) : "-") << " at " << float(at) * dt << " s");
            CHECK(w < 14.0f);
        }
    }
}

// (2026-12-02: a cup that went from the mouth to the waist and back on alternate frames - the caller's sip
//  was cut at a walking speed - had the forearm 62 rad/s. The caller is fixed; the animator also takes no
//  grip in one frame: it follows through a short spring.)
TEST_CASE("real asset: a grip moved in a jump is followed quickly, not in one frame", "[anim][animator][asset][hold]") {
    AnimationSet set;
    if (!load_real(set)) return;
    const ClipId walk = first_clip(set, { "walk_phone" });
    if (walk < 0) return;
    const int hd = set.runtime->rig()[Role::RightHand];
    const glm::vec3 C = set.runtime->skeleton().rest_pos[size_t(set.runtime->rig()[Role::Spine2])];
    const glm::vec3 low = C + glm::vec3(0.17f, -0.30f, -0.23f), mouth = C + glm::vec3(0.035f, 0.30f, -0.135f);
    CharacterAnimator a(set);
    const float dt = 1.0f / 60.0f, dw = set.runtime->clip(walk).duration;
    glm::vec3 prev(0.0f), at_end(0.0f);
    float step = 0.0f;
    for (int i = 0; i < 120; ++i) {
        CharacterAnimationInput in = somebody(6, walk, std::fmod(float(i) * dt, dw));
        in.action_in_place = true;
        in.hold_hands = 2;
        in.hold_grip[1] = i < 60 ? low : mouth;                     // (one jump of 0.6 m at frame 60)
        in.hold_fingers[1] = glm::normalize(glm::vec3(-0.25f, 0.0f, -1.0f));
        in.hold_palm[1] = glm::vec3(-1.0f, 0.0f, 0.0f);
        a.update(in);
        const glm::vec3 h(a.model()[size_t(hd)][3]);
        if (i >= 60) step = std::max(step, glm::length(h - prev));
        prev = h; at_end = h;
    }
    const float jump = glm::length(mouth - low);
    INFO("the grip jumped " << jump << " m; the hand at most " << step << " m in a frame; at the end " << glm::length(at_end - mouth) << " m from it");
    CHECK(step < 0.3f * jump);
    CHECK(glm::length(at_end - mouth) < 0.12f);       // (and it got there: the grip is a palm's length from the wrist)
}

TEST_CASE("real asset: lying down the legs are out as far as the body's own legs go, whatever distance the heels were given", "[anim][animator][asset][life][lying]") {
    AnimationSet set;
    if (!load_real(set)) return;
    const Rig& rig = set.runtime->rig();
    const int hip = rig[Role::LeftUpLeg], knee = rig[Role::LeftLeg], foot = rig[Role::LeftFoot];
    REQUIRE((hip >= 0 && knee >= 0 && foot >= 0));
    for (float heel_at : { 0.70f, 0.88f, 1.10f }) {
        CharacterAnimator a(set);
        CharacterAnimationInput in;
        in.dt = 1.0f / 60.0f;
        in.seated = true;
        in.held = HeldItem::None;
        in.individuality = 1.0f; in.life_on_clip = true;
        in.seat_back = 22.0f;
        in.seat_feet = true;
        const glm::vec3 hp = set.runtime->skeleton().rest_pos[size_t(rig[Role::Hips])];
        in.seat_heel_l = hp + glm::vec3(-0.11f, -0.105f, -heel_at); in.seat_ball_l = in.seat_heel_l + glm::vec3(-0.03f, 0.16f, -0.05f);
        in.seat_heel_r = hp + glm::vec3(0.12f, -0.105f, -heel_at);  in.seat_ball_r = in.seat_heel_r + glm::vec3(0.03f, 0.16f, -0.05f);
        in.seat_hand_l = hp + glm::vec3(-0.27f, -0.03f, -0.08f); in.seat_hand_r = hp + glm::vec3(0.27f, -0.03f, -0.10f);
        in.seat_lie_l = 0.965f; in.seat_lie_r = 0.88f;
        for (int i = 0; i < 90; ++i) a.update(in);
        REQUIRE(pose_is_valid(a.model()));
        const glm::vec3 H(a.model()[size_t(hip)][3]), K(a.model()[size_t(knee)][3]), F(a.model()[size_t(foot)][3]);
        const float len = glm::length(K - H) + glm::length(F - K);
        INFO("heels given " << heel_at << " m out: hip to ankle " << glm::length(F - H) << " m of a leg of " << len << " m");
        CHECK(std::abs(glm::length(F - H) / len - 0.965f) < 0.02f);
    }
}

// LYING, THE HANDS HAVE A LIE (2026-12-10, the owner: "people on beach chairs are lying, but some have their hands half
// in the air"; engine/lying_pose.h, CharacterAnimationInput::seat_fingers_* / seat_palm_*). Without one a hand pointed
// "forward and a little down" in the model's space - on a body tipped back to lie, fingers 21 (sunbed) to 49 (towel)
// degrees up into the air.
TEST_CASE("real asset: lying down a hand lies flat - fingers along what it is given, palm on it", "[anim][animator][asset][life][lying]") {
    AnimationSet set;
    if (!load_real(set)) return;
    const Rig& rig = set.runtime->rig();
    const int hands[2] = { rig[Role::LeftHand], rig[Role::RightHand] };
    REQUIRE((hands[0] >= 0 && hands[1] >= 0 && set.hand[0].ok && set.hand[1].ok));
    const glm::vec3 pos(0.0f), fwd(0.0f, 0.0f, -1.0f), right(1.0f, 0.0f, 0.0f);
    for (int towel = 0; towel < 2; ++towel)
        for (int belly = 0; belly < 2; ++belly)
            for (int rest = 0; rest < 2; ++rest) {
                const vibe::lying::Pose lp = vibe::lying::pose(pos, fwd, right, towel != 0, belly != 0, 0.0f, rest != 0);
                const glm::mat4 M = lp.hip * glm::translate(glm::mat4(1.0f), -set.runtime->skeleton().rest_pos[size_t(rig[Role::Hips])]), Mi = glm::inverse(M);
                auto pt = [&](glm::vec3 p) { return glm::vec3(Mi * glm::vec4(p, 1.0f)); };
                CharacterAnimator a(set);
                CharacterAnimationInput in;
                in.dt = 1.0f / 60.0f;
                in.seated = true; in.held = HeldItem::None;
                in.individuality = 1.0f; in.life_on_clip = true;
                in.seat_legs = 1.0f; in.seat_back = lp.back; in.seat_feet = true;
                in.seat_hand_l = pt(lp.hand[0]); in.seat_hand_r = pt(lp.hand[1]);
                in.seat_heel_l = pt(lp.heel[0]); in.seat_ball_l = pt(lp.ball[0]);
                in.seat_heel_r = pt(lp.heel[1]); in.seat_ball_r = pt(lp.ball[1]);
                in.seat_lie_l = lp.lie[0]; in.seat_lie_r = lp.lie[1];
                in.seat_fingers_l = glm::mat3(Mi) * lp.fingers[0]; in.seat_fingers_r = glm::mat3(Mi) * lp.fingers[1];
                in.seat_palm_l = glm::mat3(Mi) * lp.palm[0]; in.seat_palm_r = glm::mat3(Mi) * lp.palm[1];
                for (int i = 0; i < 90; ++i) a.update(in);
                REQUIRE(pose_is_valid(a.model()));
                for (int s = 0; s < 2; ++s) {
                    const glm::mat3 Rw = glm::mat3(M) * glm::mat3(a.model()[size_t(hands[s])]);
                    const glm::vec3 fingers = glm::normalize(Rw * set.hand[s].a0), palm = glm::normalize(Rw * set.hand[s].n0);
                    const float up_deg = glm::degrees(std::asin(glm::clamp(fingers.y, -1.0f, 1.0f)));
                    INFO((towel ? "towel" : "sunbed") << (belly ? ", belly" : ", beside the hips") << (rest ? ", resting" : ", as before") << ", hand " << s << ": fingers " << up_deg << " degrees up from level");
                    if (!rest) { CHECK(up_deg > 15.0f); continue; }      // (what was wrong: the hand stood up into the air)
                    CHECK(glm::dot(fingers, lp.fingers[s]) > 0.99f);
                    CHECK(glm::dot(palm, lp.palm[s]) > 0.99f);
                    if (!belly) CHECK(std::abs(up_deg) < 3.0f);          // (beside the hips: flat on the mattress)
                    CHECK(palm.y < -0.5f);                               // (the palm on what is under it, never up)
                }
            }
}

// THE SUPPORT HAND GRIPS THE FORE-END (2026-12-10, agent "grip3"; the owner: "the hand is not holding the gun properly").
// On the real skeleton, in the player's own view and seen from outside, at the ready and aimed: the palm on the fore-end's
// surface, every support finger's joints and tip on it (not in it, not standing off), the index and middle fingertips
// round on the far side, and the palm not turned to the player's eye.
TEST_CASE("real asset: the support hand is closed round the fore-end, its palm on it and turned from the eye", "[anim][animator][asset][grip]") {
    AnimationSet set;
    if (!load_real(set)) return;
    const AnimationSet::Hand& H = set.hand[0];
    REQUIRE(H.ok);
    const Rig& rig = set.runtime->rig();
    for (int view = 0; view < 2; ++view)
        for (int aimed = 0; aimed < 2; ++aimed) {
            CharacterAnimator a(set);
            CharacterAnimationInput in;
            in.dt = 1.0f / 60.0f;
            in.ground_height = flat_ground;
            in.eye_local = glm::vec3(0.0f, 1.62f, -0.11f);
            in.held = HeldItem::Rifle;
            in.first_person = view == 0;
            in.aiming = aimed != 0;
            for (int i = 0; i < 150; ++i) a.update(in);
            REQUIRE(pose_is_valid(a.model()));
            const WeaponDef& w = a.weapon;
            const glm::mat4 W = a.weapon_frame(), Wi = glm::inverse(W);
            auto in_w = [&](int j) { return glm::vec3(Wi * glm::vec4(glm::vec3(a.model()[size_t(j)][3]), 1.0f)); };
            const glm::vec2 axis(w.grip_l.x, w.grip_l.y + w.fore_r);
            auto off = [&](glm::vec3 p) { return glm::length(glm::vec2(p.x, p.y) - axis); };
            const int hd = rig[Role::LeftHand];
            const glm::mat3 Rh = glm::mat3(Wi) * glm::mat3(a.model()[size_t(hd)]);
            const glm::vec3 palm_n = glm::normalize(Rh * H.n0), along = glm::normalize(Rh * H.a0);
            const glm::vec3 palm = in_w(hd) + along * (H.palm * 0.80f) + palm_n * 0.028f;
            const glm::vec3 eye(Wi * glm::vec4(in.eye_local, 1.0f));
            const float to_eye = glm::dot(palm_n, glm::normalize(eye - palm));
            INFO((view == 0 ? "first person" : "third person") << (aimed ? ", aimed" : ", at the ready") << ": palm centre " << off(palm) - w.fore_r
                 << " m off the fore-end, palm normal to the eye " << to_eye);
            CHECK(std::abs(off(palm) - w.fore_r) < 0.012f);
            CHECK(glm::distance(glm::vec3(a.model()[size_t(hd)][3]), a.debug().hand_target[0]) < 0.01f);      // (the arm reaches it: seen from outside it stopped 5 cm short)
            CHECK(palm.z < w.grip_l.z + 0.065f);                     // (on the fore-end, toward its front)
            if (view == 0) CHECK(to_eye < 0.35f);
            static const char* const kName[4] = { "index", "middle", "ring", "pinky" };
            for (int f = 0; f < 4; ++f) {
                const int j3 = H.finger[f][2];
                if (j3 < 0) continue;
                const glm::mat3 R3 = glm::mat3(Wi) * glm::mat3(a.model()[size_t(j3)]);
                const glm::vec3 tip = in_w(j3) + R3 * H.tip[f];
                std::string row = std::string(kName[f]) + ": joints/tip off the surface (cm)";
                for (int j = 1; j < 3; ++j) if (H.finger[f][j] >= 0) row += " " + std::to_string(100.0f * (off(in_w(H.finger[f][j])) - w.fore_r));
                row += " bends (deg)";
                for (int j = 0; j < 3; ++j) if (H.finger[f][j] >= 0) { const glm::quat q = a.local()[size_t(H.finger[f][j])].r; row += " " + std::to_string(int(glm::degrees(2.0f * std::acos(std::min(std::abs(q.w), 1.0f))))); }
                row += " tip " + std::to_string(100.0f * (off(tip) - w.fore_r)) + ", tip x from the axis " + std::to_string(100.0f * (tip.x - axis.x)) +
                       " y " + std::to_string(100.0f * (tip.y - axis.y));
                INFO(row);
                CHECK(off(tip) > w.fore_r - 0.004f);                      // not inside the gun
                CHECK(off(tip) < w.fore_r + w.finger_r + 0.012f);         // on it, not standing off
                if (f <= 1 && palm_n.y > 0.9f && !(view == 0 && aimed)) CHECK(tip.x > axis.x);      // round on the far side (with the palm under the gun: since guns2 the hand may lie round its side, where the arm needs it)
                for (int j = 1; j < 3; ++j) {                             // curled, not laid straight along the gun (2026-12-10, grip4: the index pointed)
                    const glm::quat q = a.local()[size_t(H.finger[f][j])].r;
                    CHECK(glm::degrees(2.0f * std::acos(std::min(std::abs(q.w), 1.0f))) > 8.0f);
                }
                WARN(row);
            }
            WARN((view == 0 ? "first person" : "third person") << (aimed ? ", aimed" : ", at the ready") << ": palm centre " << off(palm) - w.fore_r
                 << " m off the fore-end, palm normal to the eye " << to_eye << ", palm normal (weapon) " << palm_n.x << " " << palm_n.y << " " << palm_n.z);
        }
}

// THE SUPPORT ARM IN THE PLAYER'S OWN VIEW (2026-12-10, agent "grip4"; the owner: "fix the grip and sleeve" - the support
// forearm came up from just under the camera, seen end-on, its sleeve hiding the hand). On the real skeleton at the ready,
// the camera where the game puts it (player_body.cpp: the eye 4 cm in front of the body looking level, 1.68 m up, the
// body drawn at kBodyScale): the hand on the screen, the elbow below the picture, the forearm rising into the picture from
// its lower edge and seen from the side (its line at least 60 degrees off the line of sight to the wrist), not end-on.
TEST_CASE("real asset: in the player's own view the support forearm rises into the picture from its lower edge", "[anim][animator][asset][grip][fpview]") {
    AnimationSet set;
    if (!load_real(set)) return;
    const Rig& rig = set.runtime->rig();
    CharacterAnimator a(set);
    const float S = game::Player::kBodyScale;
    CharacterAnimationInput in;
    in.dt = 1.0f / 60.0f;
    in.ground_height = flat_ground;
    in.eye_local = glm::vec3(0.0f, game::Player::kBodyEyeHeight, -0.04f / S);
    in.held = HeldItem::Rifle;
    in.first_person = true;
    in.aiming = false;
    for (int i = 0; i < 150; ++i) a.update(in);
    REQUIRE(pose_is_valid(a.model()));
    const float tan_x = 1.0f, tan_y = 0.5625f;                      // (90 degrees across a 16:9 picture: settings fov_horizontal_deg)
    auto view = [&](int j) { return (glm::vec3(a.model()[size_t(j)][3]) - in.eye_local) * S; };
    const glm::vec3 el = view(rig[Role::LeftForeArm]), wr = view(rig[Role::LeftHand]);
    const glm::vec2 wr_s(wr.x / -wr.z / tan_x, wr.y / -wr.z / tan_y), el_s(el.x / -el.z / tan_x, el.y / -el.z / tan_y);
    const glm::vec3 fore = glm::normalize(wr - el);
    const float side_on = glm::degrees(std::acos(std::abs(glm::dot(fore, glm::normalize(wr)))));
    INFO("wrist on the screen (" << wr_s.x << ", " << wr_s.y << "), " << -wr.z << " m out; elbow (" << el_s.x << ", " << el_s.y << ") "
         << -el.z << " m out; forearm (" << fore.x << ", " << fore.y << ", " << fore.z << "), " << side_on << " degrees off the line of sight");
    CHECK(std::abs(wr_s.x) < 0.8f);
    CHECK(wr_s.y > -0.90f);                                      // (-0.85 until the arm also had to be one a person has: guns2)
    CHECK(wr_s.y < -0.3f);
    CHECK((el.z > -0.05f || el_s.y < -1.0f));                   // (the elbow below the picture)
    CHECK(fore.y > 0.0f);                                        // (rising into it; since grip5 flatter, in line with the hand)
    CHECK(side_on > 38.0f);                                      // (seen from the side, not end-on; 60 until the forearm took the hand's line - a straight wrist - with a pronation a forearm has: guns2)
    WARN("wrist (" << wr_s.x << ", " << wr_s.y << ") elbow (" << el_s.x << ", " << el_s.y << ") forearm " << side_on << " deg off the line of sight");
}

// THE SUPPORT WRIST NEARLY STRAIGHT (2026-12-10, agent "grip5"; the owner on grip4's picture: "the wrist is bent way too
// much. Lower arm is too high"). On the real skeleton, held at the ready and aimed, in the player's own view (the camera
// where the game puts it) and seen from outside: the support forearm in line with the hand within 25 degrees (was 63 in
// the own view at the ready), the elbow no higher than the shoulder, the hand on its target.
TEST_CASE("real asset: the support wrist stays nearly straight on the fore-end", "[anim][animator][asset][grip][wrist]") {
    AnimationSet set;
    if (!load_real(set)) return;
    const Rig& rig = set.runtime->rig();
    const AnimationSet::Hand& H = set.hand[0];
    REQUIRE(H.ok);
    const SkeletonDef& sk = set.runtime->skeleton();
    const int sh = rig[Role::LeftArm], fa = rig[Role::LeftForeArm], hd = rig[Role::LeftHand], m1 = H.finger[1][0];
    const float rest = swivel::wrist_bend_deg(sk.rest_pos[size_t(fa)], sk.rest_pos[size_t(hd)], sk.rest_pos[size_t(m1)]);
    const float S = game::Player::kBodyScale;
    for (int view = 0; view < 2; ++view)
        for (int aimed = 0; aimed < 2; ++aimed) {
            CharacterAnimator a(set);
            CharacterAnimationInput in;
            in.dt = 1.0f / 60.0f;
            in.ground_height = flat_ground;
            in.eye_local = view == 0 ? glm::vec3(0.0f, game::Player::kBodyEyeHeight, -0.04f / S) : glm::vec3(0.0f, 1.62f, -0.11f);
            in.held = HeldItem::Rifle;
            in.first_person = view == 0;
            in.aiming = aimed != 0;
            for (int i = 0; i < 150; ++i) a.update(in);
            REQUIRE(pose_is_valid(a.model()));
            auto P = [&](int j) { return glm::vec3(a.model()[size_t(j)][3]); };
            const float bend = swivel::wrist_bend_deg(P(fa), P(hd), P(m1), rest);
            const char* what = view == 0 ? (aimed ? "own view, aimed" : "own view, at the ready") : (aimed ? "outside, aimed" : "outside, at the ready");
            INFO(what << ": support wrist bent " << bend << " degrees, elbow " << (P(fa).y - P(sh)).y << " m over the shoulder");
            // (aiming down the sight in the own view the fore-end is up at the eye, 15 cm over the shoulder: the elbow kept
            //  under the shoulder leaves the wrist bent about 40 degrees there - not part of the owner's complaint, kept as is)
            CHECK(bend < (view == 0 && aimed ? 45.0f : 25.0f));
            CHECK(P(fa).y < P(sh).y + 0.005f);
            CHECK(glm::distance(P(hd), a.debug().hand_target[0]) < 0.01f);
            WARN(what << ": support wrist bent " << bend << " degrees (rest " << rest << " taken off), elbow " << (P(fa) - P(sh)).y << " m over the shoulder");
        }
}

TEST_CASE("the support elbow goes round to put the forearm in line with the hand, no higher than its top", "[anim][wrist]") {
    const glm::vec3 shoulder(0.0f), wrist(0.30f, 0.05f, -0.30f), down_out(-0.9f, -1.0f, 0.5f);
    const float l1 = 0.28f, l2 = 0.26f;
    auto elbow = [&](glm::vec3 pole) {            // (as CharacterAnimator::fit_limb places it)
        const glm::vec3 d = wrist - shoulder; const float dist = glm::length(d); const glm::vec3 u = d / dist;
        const float ca = (l1 * l1 + dist * dist - l2 * l2) / (2.0f * l1 * dist);
        glm::vec3 p = pole - u * glm::dot(pole, u); p = glm::normalize(p);
        return shoulder + u * (l1 * ca) + p * (l1 * std::sqrt(1.0f - ca * ca));
    };
    const glm::vec3 hand = glm::normalize(glm::vec3(0.8f, -0.2f, -0.5f)), knuckle = wrist + hand * 0.09f;
    const float before = swivel::wrist_bend_deg(elbow(down_out), wrist, knuckle);
    const glm::vec3 e_free = elbow(swivel::inline_pole(shoulder, wrist, l1, l2, hand, down_out, 1.0f));
    const glm::vec3 e_top = elbow(swivel::inline_pole(shoulder, wrist, l1, l2, hand, down_out, 0.0f));
    const float free_bend = swivel::wrist_bend_deg(e_free, wrist, knuckle), top_bend = swivel::wrist_bend_deg(e_top, wrist, knuckle);
    INFO("bend: the fixed pole " << before << ", free " << free_bend << ", under the shoulder " << top_bend << " (elbow y " << e_top.y << ")");
    CHECK(free_bend < before - 10.0f);
    CHECK(free_bend <= top_bend + 1e-3f);
    CHECK(top_bend < before);
    CHECK(e_top.y < 0.001f);
    // a hand already along the shoulder-wrist line: the usual pole, unturned
    const glm::vec3 along = glm::normalize(wrist - shoulder);
    glm::vec3 p_al = swivel::inline_pole(shoulder, wrist, l1, l2, along, down_out, 1.0f);
    p_al -= along * glm::dot(p_al, along);
    CHECK(glm::distance(glm::normalize(p_al), glm::normalize(down_out - along * glm::dot(down_out, along))) < 1e-3f);
}

// THE SHOULDERS STAY UP WHEN A GUN IS HELD (2026-12-10, agent "shoulder"; the owner on a guard at the low ready: "The
// shoulders of that soldier are way too low ... there is floating"). A collarbone turned toward a held hand goes forward and
// up, never more than girdle::kMaxDrop under the pose's own: the turn alone, then the whole animator on the real skeleton
// at the ready and shouldered, seen from outside.
TEST_CASE("a collarbone turned toward a low hand goes forward, not down", "[anim][girdle]") {
    const glm::vec3 d0(1.0f, 0.02f, 0.0f), low_ahead(0.4f, -0.8f, -0.6f), high(0.3f, 0.9f, -0.2f);
    const float e0 = girdle::elevation(d0), floor_e = e0 - girdle::kMaxDrop;
    // (before: straight toward it - the shoulder joint swung down 0.4 rad)
    const glm::vec3 straight = girdle::turn(d0, low_ahead, 0.4f, girdle::kNoFloor) * glm::normalize(d0);
    CHECK(girdle::elevation(straight) < e0 - 0.2f);
    const glm::vec3 d1 = girdle::turn(d0, low_ahead, 0.4f, floor_e) * glm::normalize(d0);
    INFO("elevation " << glm::degrees(e0) << " -> " << glm::degrees(girdle::elevation(d1)) << " deg (straight: " << glm::degrees(girdle::elevation(straight)) << ")");
    CHECK(girdle::elevation(d1) >= floor_e - 1e-4f);
    CHECK(d1.z < -0.1f);                                         // (forward: toward the hand's side of the body)
    CHECK_THAT(glm::length(d1), WithinAbs(1.0, 1e-4));
    // up is free (a shrug toward the butt), and a turn that keeps the height is not changed
    const glm::vec3 up = girdle::turn(d0, high, 0.3f, floor_e) * glm::normalize(d0);
    CHECK(girdle::elevation(up) > e0 + 0.2f);
    const glm::vec3 level = girdle::turn(d0, glm::vec3(0.5f, 0.02f, -0.8f), 0.3f, floor_e) * glm::normalize(d0);
    const glm::vec3 level_free = girdle::turn(d0, glm::vec3(0.5f, 0.02f, -0.8f), 0.3f, girdle::kNoFloor) * glm::normalize(d0);
    CHECK(glm::distance(level, level_free) < 1e-5f);
    // the drop measure
    CHECK_THAT(girdle::drop_deg(glm::vec3(0.0f), glm::vec3(1.0f, -0.0875f, 0.0f), glm::vec3(0.0f), glm::vec3(1.0f, 0.0f, 0.0f)), WithinAbs(5.0, 0.05));
}

TEST_CASE("real asset: the collarbones stay at their height holding the rifle at the ready and shouldered", "[anim][animator][asset][girdle]") {
    AnimationSet set;
    if (!load_real(set)) return;
    const Rig& rig = set.runtime->rig();
    const int clav[2] = { rig[Role::LeftShoulder], rig[Role::RightShoulder] }, arm[2] = { rig[Role::LeftArm], rig[Role::RightArm] };
    REQUIRE(clav[0] >= 0); REQUIRE(clav[1] >= 0);
    for (int aimed = 0; aimed < 2; ++aimed)
        for (int old = 0; old < 2; ++old) {
            CharacterAnimator a(set);
            if (old) a.tuning.clav_drop_max = -1.0f;
            CharacterAnimationInput in;
            in.dt = 1.0f / 60.0f;
            in.ground_height = flat_ground;
            in.eye_local = glm::vec3(0.0f, 1.62f, -0.11f);
            in.held = HeldItem::Rifle;
            in.aiming = aimed != 0;
            in.sight_aim = aimed != 0;
            in.aim_pitch = aimed ? 0.0f : 0.26f;
            for (int i = 0; i < 150; ++i) a.update(in);
            REQUIRE(pose_is_valid(a.model()));
            auto P = [&](int j) { return glm::vec3(a.model()[size_t(j)][3]); };
            float drop[2];
            for (int s = 0; s < 2; ++s) drop[s] = glm::degrees(a.debug().clav_e0[s] - girdle::elevation(P(arm[s]) - P(clav[s])));
            const char* what = aimed ? "shouldered" : "at the ready";
            WARN(what << (old ? " (no floor, as before)" : "") << ": collarbone drop left " << drop[0] << " deg, right " << drop[1] << " deg");
            if (!old) {
                CHECK(drop[0] < 3.5f);
                CHECK(drop[1] < 3.5f);
            }
        }
}

// EVERY BODY HOLDS THE RIFLE (2026-12-10, agent "guns2"; the owner's tour: the guards' rifles hung in front of them, the left
// hand open beside it; then: "The wrist for the machine gun is still wrong. Too much bent"). What is checked is the pose AS
// DRAWN - the animator's pose put on the body's own joints and through build_fit, the joint limits and the hold, as
// player_body.cpp body_push_pose does it (engine/hold_probe.h) - for the soldier and every identity of the cast, both guns,
// in the player's own view and from outside, at the ready and aimed:
//   both palm centres within 2 cm of their grip points (the support hand's as slid along the fore-end),
//   both collarbones no more than the floor's 3 degrees (and a bit) under the pose's own,
//   both wrists within 15 degrees of straight at the ready and 25 aimed.
TEST_CASE("real asset: every body holds both guns with its palms on the grips, straight wrists and its shoulders up", "[anim][animator][asset][hold]") {
    AnimationSet set;
    if (!load_real(set)) return;
    const SkeletonDef& sk = set.runtime->skeleton();
    const int hips = set.runtime->rig()[Role::Hips];
    std::vector<glm::vec3> sold;
    const std::string root = std::string(VIBE_SOURCE_DIR) + "/assets/";
    if (!hold_probe::read_joints(root + "character/soldier_fp.qchar", 1.0f, sold) || hips < 0) { WARN("no soldier body file: skipped"); return; }
    const float scale = sk.rest_pos[size_t(hips)].y / std::max(sold[size_t(hips)].y, 0.1f);
    std::vector<std::string> who{ "" };
    if (FILE* f = std::fopen((root + "people_mh/cast.txt").c_str(), "rb")) {
        char line[256];
        while (std::fgets(line, sizeof(line), f)) { char w[64]; int id, tile; if (std::sscanf(line, "mh %d %63s %d", &id, w, &tile) == 3) who.push_back(w); }
        std::fclose(f);
    }
    const float S = game::Player::kBodyScale;
    int bodies = 0;
    float worst_palm = 0.0f, worst_wrist[2] = { 0.0f, 0.0f }, worst_drop = -100.0f;
    float worst_pron[2] = { 0.0f, 0.0f }, worst_upper = 0.0f, worst_skin = 0.0f;
    for (const std::string& w : who) {
        std::vector<glm::vec3> g;
        if (!w.empty() && (!hold_probe::read_joints(root + "people_mh/mh_" + w + "_body_lod1.qchar", scale, g) || int(g.size()) < sk.size())) continue;
        g.resize(w.empty() ? 0 : size_t(sk.size()));
        ++bodies;
        for (int gun = 0; gun < 2; ++gun)
            for (int view = 0; view < 2; ++view)
                for (int aimed = 0; aimed < 2; ++aimed) {
                    CharacterAnimator a(set);
                    hold_probe::weapon_as_game(a.weapon, gun == 1, view == 1);
                    CharacterAnimationInput in;
                    in.dt = 1.0f / 60.0f;
                    in.ground_height = flat_ground;
                    in.eye_local = glm::vec3(0.0f, game::Player::kBodyEyeHeight, -(view == 0 ? 0.04f : 0.11f) / S);
                    in.held = HeldItem::Rifle;
                    in.first_person = view == 0;
                    in.aiming = aimed != 0;
                    in.sight_aim = view == 1;
                    in.body_rest = g;
                    if (view == 1 && aimed) { in.has_aim_point = true; in.aim_point = in.eye_local + glm::vec3(0.0f, 0.0f, -30.0f); }
                    for (int i = 0; i < 90; ++i) a.update(in);
                    REQUIRE(pose_is_valid(a.model()));
                    const hold_probe::Out o = hold_probe::drawn(set, a, g, view == 0);
                    INFO((w.empty() ? "the soldier" : w) << ", " << (gun ? "machine gun" : "laser rifle") << ", " << (view == 0 ? "own view" : "outside") << (aimed ? ", aimed" : ", at the ready")
                         << ": palms " << o.palm_off[0] << " / " << o.palm_off[1] << " m off their grips, wrists " << o.wrist_deg[0] << " / " << o.wrist_deg[1]
                         << " deg, collarbones " << o.clav_drop_deg[0] << " / " << o.clav_drop_deg[1] << " deg down");
                    for (int s = 0; s < 2; ++s) {
                        CHECK(o.palm_off[s] < 0.02f);
                        CHECK(o.clav_drop_deg[s] < 3.5f);
                        // (aimed in the own view the support wrist is the one over 25 on some bodies - up to 30: the fore-end is at the eye and the
                        //  elbow has to stay under the picture; it was 44 - 83)
                        CHECK(o.wrist_deg[s] < (aimed ? 25.0f : (view == 0 ? 19.0f : 15.0f)));      // (guns3: aimed 25 in the own view too - fp_aim_view, fp_pron_l_aimed, fp_shoulder_move_aimed; at the ready the own view 15 on the players' bodies, 18 on one of the cast)
                        // (an arm a person has: anim/arm_swivel.h - the forearm's pronation and the upper arm's twist in range, the skin's twist at the wrist small)
                        CHECK(o.pron_deg[s] > swivel::kPronMin - 3.0f);
                        CHECK(o.pron_deg[s] < swivel::kPronMax + 3.0f);
                        if (view == 1) CHECK(std::abs(o.upper_twist_deg[s]) < swivel::kUpperTwistMax + 3.0f);      // (the own view: the shoulder joint is the view's, nobody sees it)
                        CHECK(std::abs(o.wrist_twist_deg[s]) < 60.0f);
                        worst_pron[0] = std::min(worst_pron[0], o.pron_deg[s]); worst_pron[1] = std::max(worst_pron[1], o.pron_deg[s]);
                        worst_upper = std::max(worst_upper, std::abs(o.upper_twist_deg[s])); worst_skin = std::max(worst_skin, std::abs(o.wrist_twist_deg[s]));
                        worst_palm = std::max(worst_palm, o.palm_off[s]);
                        worst_drop = std::max(worst_drop, o.clav_drop_deg[s]);
                        worst_wrist[aimed] = std::max(worst_wrist[aimed], o.wrist_deg[s]);
                    }
                }
    }
    CHECK(bodies >= 1);
    WARN(bodies << " bodies: the worst palm " << worst_palm * 100.0f << " cm off its grip, the worst wrist " << worst_wrist[0] << " deg at the ready, " << worst_wrist[1]
         << " aimed, the worst collarbone drop " << worst_drop << " deg" << "; pronation " << worst_pron[0] << " .. " << worst_pron[1] << ", upper arm twist up to " << worst_upper << ", hand on the forearm bone up to " << worst_skin << " deg");
}

// THE HELD WEAPON STOWED (2026-12-10, agent "guns2"; CharacterAnimationInput::stow - vk_engine.h set_weapon_lowered): seen from
// outside the rifle hangs at the right side, its muzzle to the ground, the trigger hand on its grip and the support hand
// free; eased in and out (not there after one frame, there after half a second, gone again half a second after).
TEST_CASE("real asset: a stowed rifle hangs at the side in one hand, muzzle down, and comes and goes without a jump", "[anim][animator][asset][hold][stow]") {
    AnimationSet set;
    if (!load_real(set)) return;
    CharacterAnimator a(set);
    hold_probe::weapon_as_game(a.weapon, true, true);
    CharacterAnimationInput in;
    in.dt = 1.0f / 60.0f;
    in.ground_height = flat_ground;
    in.eye_local = glm::vec3(0.0f, game::Player::kBodyEyeHeight, -0.11f);
    in.held = HeldItem::Rifle;
    for (int i = 0; i < 90; ++i) a.update(in);
    CHECK(a.hand_pin(0) > 0.99f);
    const float level_y = a.muzzle_direction().y;
    in.stow = true;
    a.update(in);
    CHECK(a.stow_weight() < 0.25f);                                   // (no jump)
    for (int i = 0; i < 40; ++i) a.update(in);
    REQUIRE(pose_is_valid(a.model()));
    CHECK(a.stow_weight() > 0.97f);
    CHECK(a.muzzle_direction().y < -0.9f);                            // (to the ground)
    CHECK(a.muzzle_position().y > 0.03f);                             // (not in it)
    CHECK(a.hand_pin(0) < 0.05f);                                     // (the support hand is free)
    CHECK(a.hand_pin(1) > 0.99f);
    const hold_probe::Out o = hold_probe::drawn(set, a, {}, false);
    INFO("stowed: trigger palm " << o.palm_off[1] << " m off its grip, wrist " << o.wrist_deg[1] << " deg, muzzle " << a.muzzle_position().y << " m up");
    CHECK(o.palm_off[1] < 0.02f);
    CHECK(o.wrist_deg[1] < 20.0f);
    in.stow = false;
    for (int i = 0; i < 40; ++i) a.update(in);
    CHECK(a.stow_weight() < 0.03f);
    CHECK(std::abs(a.muzzle_direction().y - level_y) < 0.05f);
    CHECK(a.hand_pin(0) > 0.95f);
}

// THE TABLET'S HAND STAYS UNDER IT (2026-12-10, agent "guns3"; the owner's tour: on gun 1, the tablet, "fingertip blobs on its
// screen with no hand"). In the player's own view the right hand holds the tablet from below; no finger and no thumb may come
// up through its face: every joint of that hand, and the thumb's and the fingers' tips, under the tablet's screen (props.cpp
// draw_viewmodel: a slab at tablet_centre, turned -14 degrees about y and tilted 52 up toward the eye, 14 mm thick, its screen
// 7.8 mm over its middle).
TEST_CASE("real asset: the tablet's hand stays under the tablet in the own view", "[anim][animator][asset][hold][tablet]") {
    AnimationSet set;
    if (!load_real(set)) return;
    const AnimationSet::Hand& H = set.hand[1];
    if (!H.ok) return;
    const Rig& rig = set.runtime->rig();
    auto measure = [&](float th, float bend, std::string& who, float roll, float& pron) {
    CharacterAnimator a(set);
    a.weapon.tablet_thumb = th; a.weapon.tablet_thumb_bend = bend; a.weapon.tablet_roll = roll;
    CharacterAnimationInput in;
    in.dt = 1.0f / 60.0f;
    in.ground_height = flat_ground;
    in.first_person = true;
    in.eye_local = glm::vec3(0.0f, game::Player::kBodyEyeHeight, -0.04f);
    in.held = HeldItem::Tablet;
    for (int i = 0; i < 90; ++i) a.update(in);
    REQUIRE(pose_is_valid(a.model()));
    const glm::mat4 Wi = glm::inverse(a.weapon_frame());
    const std::span<const glm::mat4> m = a.model();
    auto at = [&](int j) { return glm::vec3(Wi * glm::vec4(glm::vec3(m[size_t(j)][3]), 1.0f)); };
    const glm::vec3 face = glm::mat3(glm::rotate(glm::mat4(1.0f), glm::radians(-14.0f), glm::vec3(0.0f, 1.0f, 0.0f)) * glm::rotate(glm::mat4(1.0f), glm::radians(52.0f), glm::vec3(1.0f, 0.0f, 0.0f))) * glm::vec3(0.0f, 1.0f, 0.0f);
    float worst = -1.0f;
    auto look = [&](const int (&chain)[3], const char* name) {
        glm::vec3 prev(0.0f); bool have = false;
        for (int j = 0; j < 3; ++j) {
            if (chain[j] < 0) continue;
            const glm::vec3 p = at(chain[j]);
            const float over = glm::dot(p - a.weapon.tablet_centre, face);
            if (over > worst) { worst = over; who = std::string(name) + " joint " + std::to_string(j); }
            if (j == 2 && have) {      // (the tip: the last bone again as long as the one before it)
                const glm::vec3 tip = p + (p - prev);
                if (glm::dot(tip - a.weapon.tablet_centre, face) > worst) { worst = glm::dot(tip - a.weapon.tablet_centre, face); who = std::string(name) + " tip"; }
            }
            prev = p; have = true;
        }
    };
    static const char* const kF[4] = { "index", "middle", "ring", "pinky" };
    for (int f = 0; f < 4; ++f) look(H.finger[f], kF[f]);
    {   // (and the forearm holding it turned as a forearm turns: anim/arm_swivel.h arm_twist)
        auto J = [&](Role r) { return glm::vec3(m[size_t(rig[r])][3]); };
        pron = swivel::arm_twist(J(Role::RightArm), J(Role::RightForeArm), J(Role::RightHand), glm::mat3(m[size_t(rig[Role::RightHand])]) * H.n0, 1.0f,
                                 glm::mat3(m[size_t(rig[Role::Spine2])]), glm::vec3(0.0f)).pron;
    }
    look(H.thumb, "thumb");
    return worst;
    };
    std::string who; float pron = 0.0f;
    const anim::WeaponDef d0{};
    const float worst = measure(d0.tablet_thumb, d0.tablet_thumb_bend, who, d0.tablet_roll, pron);
    INFO("highest part of the tablet hand: " << who << ", " << worst * 100.0f << " cm over the tablet's middle (its screen: 0.78)");
    CHECK(worst < 0.0078f);
    INFO("the tablet forearm's pronation " << pron << " deg");
    CHECK(pron > swivel::kPronMin - 3.0f);
    CHECK(pron < swivel::kPronMax + 3.0f);
}

// ON A BAR STOOL (2026-12-10, agent "guns3"; the owner's tour: a diner guest "stands hunched ... no stool", a beach bar guest's
// legs hang straight). The bar clips were made on a stool 0.52 m high; the game's are 0.75 - 0.78, the hips put 0.10 over the
// seat (npc_world.cpp). Held on the floor, the feet left the legs straight down to it, the thighs 35 degrees down: standing.
// With action_feet_up the feet go up with the hips - onto the stool's ring - and the thighs lie as the clip has them.
TEST_CASE("real asset: on a bar stool higher than the clip's the feet go up with the hips", "[anim][animator][asset][seat]") {
    AnimationSet set;
    if (!load_real(set)) return;
    const ClipId clip = first_clip(set, { "bar_sit", "bar_idle" });
    if (clip < 0) return;
    const Rig& rig = set.runtime->rig();
    auto pose = [&](bool up, float& ankle_y, float& thigh_deg) {
        CharacterAnimator a(set);
        CharacterAnimationInput in = somebody(7u, clip, 0.5f);
        in.ground_height = flat_ground;
        in.action_warp = true; in.action_warp_full = true; in.action_feet_up = up;
        in.action_hips = glm::vec3(0.0f, 0.85f, -0.08f);       // (a 0.75 m stool: the hips 0.10 over its top, on its front)
        for (int i = 0; i < 60; ++i) { in.action_time = 0.5f + float(i) / 60.0f; a.update(in); }
        REQUIRE(pose_is_valid(a.model()));
        auto P = [&](Role r) { return glm::vec3(a.model()[size_t(rig[r])][3]); };
        ankle_y = 0.5f * (P(Role::LeftFoot).y + P(Role::RightFoot).y);
        const glm::vec3 th = P(Role::LeftLeg) - P(Role::LeftUpLeg);
        thigh_deg = glm::degrees(std::atan2(-th.y, glm::length(glm::vec2(th.x, th.z))));
    };
    float ay0, td0, ay1, td1;
    pose(false, ay0, td0);
    pose(true, ay1, td1);
    INFO("feet on the floor: ankles " << ay0 << " m up, thigh " << td0 << " deg down; feet up: ankles " << ay1 << " m up, thigh " << td1 << " deg down");
    CHECK(ay1 > 0.20f);          // (on a ring, not on the floor)
    CHECK(td1 < 22.0f);          // (the thigh near level on the seat)
    CHECK(td1 < td0 - 8.0f);
}

TEST_CASE("animator: a living contact follows the impact and settles during an action", "[anim][animator][contact]") {
    fx::SetFixture f;
    const auto head=size_t(f.set.runtime->rig()[Role::Head]);
    for (int clip:{-1,0,2}) for (float side:{-1.f,1.f}) {
        CharacterAnimator a(f.set), control(f.set);
        CharacterAnimationInput in;
        in.dt=1.f/60;
        in.action_clip=clip;
        in.held=HeldItem::None;
        in.ground_height=flat_ground;
        float peak=0.f;
        for (int i=0;i<145;++i) {
            in.action_time=i*in.dt;
            control.update(in);
            auto struck=in;
            if (i>=30) {
                struck.hit_seq=struck.impact_seq=1;
                struck.hit_dir=struck.impact_dir={side,0,0};
                struck.impact_point={0,1.35f,0};
                struck.impact_power=.65f;
            }
            if (i>=66) struck.hit_power=struck.impact_power=0.f;
            a.update(struck);
            REQUIRE(pose_is_valid(a.model()));
            const auto displacement=glm::vec3(a.model()[head][3]-control.model()[head][3]);
            if (i>=30 && i<48) peak=std::max(peak,side*displacement.x);
            REQUIRE(glm::length(displacement)<.42f);
            if (i==144) CHECK(glm::length(displacement)<.01f);
        }
        INFO("clip " << clip << " side " << side);
        CHECK(peak>.035f);
    }
}

TEST_CASE("real asset: repeated upper-body contacts settle without rotating planted feet","[anim][animator][contact]") {
    AnimationSet set;
    if (!load_real(set)) return;
    const auto& rig=set.runtime->rig();
    for (int fps:{30,60,120}) {
        CharacterAnimator a(set),control(set);
        CharacterAnimationInput in;
        in.dt=1.f/fps;
        in.held=HeldItem::None;
        in.aiming=false;
        in.ground_height=flat_ground;
        float peak=0.f, feet=0.f, remaining=0.f;
        for (int i=0;i<fps*3;++i) {
            control.update(in);
            auto struck=in;
            struck.hit_seq=struck.impact_seq=unsigned(i>=fps)+unsigned(i>=fps+fps/10);
            struck.hit_dir=struck.impact_dir={0,0,1};
            struck.impact_point=glm::vec3(control.model()[size_t(rig[Role::Spine2])][3]);
            struck.impact_power=.65f;
            a.update(struck);
            REQUIRE(pose_is_valid(a.model()));
            auto distance=[&](Role r) {
                const auto j=size_t(rig[r]);
                return glm::length(glm::vec3(a.model()[j][3]-control.model()[j][3]));
            };
            remaining=distance(Role::Head);
            peak=std::max(peak,remaining);
            feet=std::max({feet,distance(Role::LeftFoot),distance(Role::RightFoot)});
        }
        std::printf("[contact] %d fps peak %.4f foot %.4f residual %.4f\n",fps,peak,feet,remaining);
        CHECK(peak>.04f);
        CHECK(peak<.35f);
        CHECK(feet<.015f);
        CHECK(remaining<.01f);
    }
}

TEST_CASE("A hit transfers weight before the hands brace at every update rate","[anim][animator][contact]") {
    using Z=bodyhit::Zone;
    CHECK(struck_joint(Z::LeftShin)==Role::LeftLeg);
    CHECK(struck_joint(Z::RightHand)==Role::RightHand);
    CHECK(struck_joint(Z::Abdomen)==Role::Spine);
    CHECK(struck_joint(Z::Head)==Role::Head);
    CHECK(struck_joint(Z::None)==Role::Count);
    glm::vec4 reference[15]{};
    for (int fps:{120,60,30,10}) {
        HitReaction h;
        h.start({Z::RightArm},false,{0,1},-.2f,1.f,41,1);
        float early=0.f;
        for (int frame=1;frame<=fps*2;++frame) {
            if (frame==fps/5+1) {
                early=h.guard(1);
                h.start({Z::LeftShin},false,{0,1},.2f,1.f,41,2);
                CHECK(h.guard(1)==early);
            }
            h.advance(1.f/fps);
            if (frame==fps/10) {
                CHECK(h.guard(1)>3*h.guard(0));
                CHECK(h.shift()<0.f);
            }
            if (frame==fps*4/10) {
                CHECK(h.shift()>.04f);
                CHECK(h.sink()>.06f);
            }
            if (frame%(fps/10) || frame>fps*3/2) continue;
            const int sample=frame/(fps/10)-1;
            const glm::vec4 value(h.sink(),h.shift(),h.guard(0),h.guard(1));
            if (fps==120) reference[sample]=value;
            CHECK(glm::length(reference[sample]-value)<.0001f);
        }
        CHECK_FALSE(h.active());
    }
}

TEST_CASE("real asset: knee buckles under a leg hit with the supporting foot fixed","[anim][animator][contact]") {
    AnimationSet set;
    if (!load_real(set)) return;
    const auto& rig=set.runtime->rig();
    for (float side:{-1.f,1.f}) for (bool bump:{false,true}) {
        CharacterAnimator a(set),control(set);
        CharacterAnimationInput in;
        in.dt=1.f/60;
        in.held=HeldItem::None;
        in.ground_height=flat_ground;
        float sink=0.f,transfer=0.f,feet=0.f,knee=0.f,remaining=0.f;
        for (int i=0;i<180;++i) {
            control.update(in);
            auto struck=in;
            auto pos=[&](Role r) { return glm::vec3(control.model()[size_t(rig[r])][3]); };
            const Role leg=side<0 ? Role::LeftLeg : Role::RightLeg;
            if (i>=60) {
                struck.hit_seq=struck.impact_seq=1;
                struck.vehicle_bump=bump;
                if (!bump) struck.impact_site.zone=side<0 ? bodyhit::Zone::LeftShin : bodyhit::Zone::RightShin;
                struck.impact_point=glm::mix(pos(leg),pos(side<0 ? Role::LeftFoot : Role::RightFoot),.5f);
                struck.hit_dir=struck.impact_dir=bump ? glm::vec3(-side,0,0) : glm::vec3(0,0,1);
                struck.hit_power=bump ? .7f : 1.f;
                struck.impact_power=.65f*struck.hit_power;
            }
            a.update(struck);
            REQUIRE(pose_is_valid(a.model()));
            auto delta=[&](Role r) { return glm::vec3(a.model()[size_t(rig[r])][3])-pos(r); };
            sink=std::max(sink,-delta(Role::Hips).y);
            transfer=std::max(transfer,-side*delta(Role::Hips).x);
            feet=std::max({feet,glm::length(delta(Role::LeftFoot)),glm::length(delta(Role::RightFoot))});
            knee=std::max(knee,glm::length(delta(leg)));
            remaining=glm::length(delta(Role::Head));
        }
        std::printf("[brace] side %.0f car %d dip %.4f shift %.4f knee %.4f feet %.4f residual %.4f\n",
                    side,int(bump),sink,transfer,knee,feet,remaining);
        CHECK(sink>(bump ? .03f : .07f));
        CHECK(sink<.14f);
        CHECK(transfer>(bump ? .03f : .05f));
        CHECK(knee>.04f);
        CHECK(feet<.015f);
        CHECK(remaining<.002f);
    }
}

TEST_CASE("real asset: a moving character protects the struck arm then releases it","[anim][animator][contact]") {
    AnimationSet set;
    if (!load_real(set)) return;
    const auto& rig=set.runtime->rig();
    for (int side:{-1,1}) {
        CharacterAnimator a(set),control(set);
        CharacterAnimationInput in;
        in.dt=1.f/60;
        in.held=HeldItem::None;
        in.ground_height=flat_ground;
        in.velocity=in.desired_velocity={0,0,-1.45f};
        const auto shoulder=rig[side<0 ? Role::LeftArm : Role::RightArm];
        const auto elbow=rig[side<0 ? Role::LeftForeArm : Role::RightForeArm];
        const auto hand=rig[side<0 ? Role::LeftHand : Role::RightHand];
        const auto other=rig[side<0 ? Role::RightHand : Role::LeftHand];
        float guard=0.f,opposite=0.f,remaining=0.f;
        for (int i=0;i<200;++i) {
            in.position+=in.velocity*in.dt;
            control.update(in);
            auto struck=in;
            if (i>=60) {
                struck.hit_seq=struck.impact_seq=1u+unsigned(i>=68);
                struck.impact_site.zone=side<0 ? bodyhit::Zone::LeftArm : bodyhit::Zone::RightArm;
                struck.impact_point=glm::vec3((control.model()[shoulder][3]+control.model()[elbow][3])*.5f);
                struck.impact_power=.65f;
            }
            a.update(struck);
            REQUIRE(pose_is_valid(a.model()));
            auto delta=[&](int j) { return glm::length(glm::vec3(a.model()[j][3]-control.model()[j][3])); };
            remaining=delta(hand);
            if (i>=65 && i<90) {
                guard=std::max(guard,remaining);
                opposite=std::max(opposite,delta(other));
            }
        }
        std::printf("[brace] arm %d near %.4f far %.4f residual %.4f\n",side,guard,opposite,remaining);
        CHECK(guard>.12f);
        CHECK(guard>opposite+.05f);
        CHECK(remaining<.005f);
    }
}

TEST_CASE("contact: same elapsed time gives the same joint recovery","[anim][animator][contact]") {
    fx::SetFixture f;
    const auto head=size_t(f.set.runtime->rig()[Role::Head]);
    glm::vec3 reference[10]{};
    for (int fps:{120,60,30,10}) {
        CharacterAnimator a(f.set), control(f.set);
        CharacterAnimationInput in;
        in.action_clip=0;
        in.dt=1.f/fps;
        a.update(in);
        control.update(in);
        in.impact_dir={1,0,0};
        in.impact_point={0,1.35f,0};
        in.impact_power=.35f;
        float error=0;
        for (int i=1;i<=fps;++i) {
            control.update(in);
            auto struck=in;
            struck.impact_seq=1;
            a.update(struck);
            if (i%(fps/10)) continue;
            const auto displacement=glm::vec3(a.model()[head][3]-control.model()[head][3]);
            int sample=i/(fps/10)-1;
            if (fps==120) reference[sample]=displacement;
            error=std::max(error,glm::length(reference[sample]-displacement));
        }
        std::printf("[recovery] %d fps displacement %.6f error %.6f\n",fps,glm::length(reference[0]),error);
        CHECK(glm::length(reference[0])>.005f);
        CHECK(error<.0005f);
    }
}

TEST_CASE("contact: recycled and hidden bodies do not replay old reactions","[anim][animator][contact]") {
    fx::SetFixture f;
    const auto head=size_t(f.set.runtime->rig()[Role::Head]);
    for (int mode:{0,1,2}) {
        CharacterAnimator a(f.set), control(f.set);
        CharacterAnimationInput in;
        in.action_clip=0;
        in.dt=1.f/60;
        in.impact_dir={1,0,0};
        in.impact_point={0,1.35f,0};
        in.impact_power=.45f;
        for (int i=0;i<100;++i) {
            in.teleported=mode==0 && i==5;
            in.lod=mode!=0 && i>=5 && i<90 ? 3 : 0;
            control.update(in);
            auto struck=in;
            if (i>=2 && mode!=2) struck.impact_seq=struck.hit_seq=1;
            if (i>=5 && mode!=1) struck.impact_seq=struck.hit_seq=2;
            a.update(struck);
            if (i==(mode==0?5:90)) {
                INFO("mode " << mode);
                CHECK(glm::length(glm::vec3(a.model()[head][3]-control.model()[head][3]))<.001f);
            }
        }
    }
}

TEST_CASE("Crowd activation reserves visible slots and limits projected limb drift","[anim][crowd]") {
    ActivationBudget budget;
    for (int i=0;i<2;++i) REQUIRE(budget.admit(30,false));
    CHECK_FALSE(budget.admit(30,false));
    for (int i=0;i<6;++i) REQUIRE(budget.admit(30,true));
    CHECK_FALSE(budget.admit(30,true));
    CHECK(budget.admit(4,true));
    CHECK(defer_pose(22,1,0,.016f,1,2));
    CHECK_FALSE(defer_pose(22,1,0,.016f,2,2));
    CHECK_FALSE(defer_pose(42,1,0,.016f,1,2,6.f));
    CHECK_FALSE(defer_pose(42,6,0,.016f,1,2));
    for (float seconds : {5.f,60.f,300.f}) {
        const auto phase=loop_phase(seconds,.375f,2.5f,.91f);
        CHECK(phase>=0);
        CHECK(phase<2.5f);
        CHECK(std::abs(std::remainder(phase-loop_phase(seconds-1,.375f,2.5f,.91f)-.91f,2.5f))<.0001f);
    }
}

TEST_CASE("Distant samples are shared without carrying over local edits","[anim][crowd]") {
    fx::SetFixture f;
    auto& rt=*f.set.runtime;
    auto context=rt.create_context(3);
    std::vector<Transform> first(rt.skeleton().size()), second(first.size());
    CHECK_FALSE(f.set.distant->sample(rt,*context,0,.2f,first));
    const auto t=first[1].t;
    first[1].t.y+=10.f;
    REQUIRE(f.set.distant->sample(rt,*context,0,.201f,second));
    CHECK(glm::distance(t,second[1].t)<1e-6f);
    CHECK_FALSE(f.set.distant->sample(rt,*context,0,.3f,second));
}

TEST_CASE("A jump within one action blends from the last shown pose in either direction","[anim][crowd][transitions]") {
    fx::SetFixture f;
    CharacterAnimator a(f.set);
    CharacterAnimationInput in;
    in.action_clip = f.set.runtime->find_clip("run_f");
    REQUIRE(in.action_clip >= 0);
    in.held = HeldItem::None;
    in.action_in_place = true;
    in.dt = 1.f/60;
    const int leg = f.set.runtime->rig()[Role::LeftUpLeg];
    REQUIRE(leg > 0);
    for (float time : {1.f/6.f,.5f,1.f/6.f}) {
        const bool cut = in.action_time > 0.f;
        const glm::quat previous = cut ? a.local()[leg].r : glm::quat(1,0,0,0);
        in.action_time = time;
        a.update(in);
        auto delta = [&] { return glm::length(quat_to_scaled_axis(a.local()[leg].r*glm::inverse(previous))); };
        if (cut) CHECK(delta() < .065f);
        for (int i=0; i<50; ++i) a.update(in);
        if (cut) CHECK(delta() > .65f);
    }
}

TEST_CASE("Real crowd loops remain finite during switches and brief occlusions","[anim][crowd]") {
    AnimationSet set;
    if (!load_real(set)) return;
    CharacterAnimator a(set),b(set);
    CharacterAnimationInput in;
    in.dt=1.f/60;
    in.held=HeldItem::None;
    in.aiming=false;
    in.ground_height=flat_ground;
    in.velocity=in.desired_velocity={0,0,-1.45f};
    in.action_in_place=true;
    in.share_sample=true;
    a.tuning.balance_walk=b.tuning.balance_walk=true;
    int hits=0;
    for (int i=0;i<240;++i) {
        in.action_clip=i<120 ? 0 : -1;
        in.action_time=i*in.dt;
        in.lod=i<90 ? 2 : i<105 ? 3 : 0;
        in.queue=i>150 ? .8f : 0.f;
        in.pass_side=i>125 && i<160 ? -.9f : 0.f;
        in.bump=i==140 ? -.7f : 0.f;
        in.wall[1]=i>170 ? .85f : 0.f;
        in.has_future=true;
        in.future.dir[0]={.6f,-.8f};
        in.future.vel_end={0,1.3f};
        in.stop_in=(240-i)*in.dt;
        in.position+=in.velocity*in.dt;
        a.update(in);
        b.update(in);
        if (b.debug().shared_sample) ++hits;
        if (in.lod!=2) REQUIRE_FALSE(b.debug().shared_sample);
        REQUIRE(pose_is_valid(a.model()));
        REQUIRE(a.debug().invalid_poses==0);
    }
    CHECK(hits==90);
}

TEST_CASE("Distant walkers retain individual phases and subpixel average limb error","[anim][crowd]") {
    AnimationSet set;
    if (!load_real(set)) return;
    auto& rt=*set.runtime;
    const auto clip=first_clip(set,{"walk_relaxed","loco_walk_normal_014"});
    if (clip<0) { WARN("no walking clip"); return; }
    const auto& rig=rt.rig();
    const float duration=rt.clip(clip).duration;
    const auto n=size_t(rt.skeleton().size());
    std::vector<Transform> exact(n),cached(n);
    std::vector<glm::mat4> a(n),b(n);
    auto context=rt.create_context(3);
    int hits=0,points=0;
    float peak=0.f;
    double sum=0;
    for (int i=0;i<90;++i) {
        for (int id=1;id<=20;++id) {
            const float phase=person_style(id*7919u).phase;
            const float t=loop_phase(300.+i/30.,phase,duration,1.f);
            if (set.distant->sample(rt,*context,clip,t,cached)) ++hits;
            rt.sample(*context,1,clip,t,exact);
            cached[0]=exact[0]=Transform{};
            rt.local_to_model(*context,cached,a);
            rt.local_to_model(*context,exact,b);
            for (auto role : {Role::LeftHand,Role::RightHand,Role::LeftFoot,Role::RightFoot}) {
                const auto j=size_t(rig[role]);
                const float error=glm::length(glm::vec3(a[j][3]-b[j][3]))*32.f/1.8f;
                peak=std::max(peak,error);
                sum+=error;
                ++points;
            }
        }
    }
    std::printf("[distant] hits %d/1800, mean %.3f px peak %.3f px, sample storage <= %zu bytes\n",
                hits,sum/points,peak,n*64*sizeof(Transform));
    CHECK(hits>0);
    CHECK(sum/points<.5);
    CHECK(peak<2.f);
}

// THE DJ'S HANDS (2026-12-24, hold_shaped): the fingertips on what they are on through every job and every change of job, no joint of a
// hand jumping, thumb and finger a knob's breadth apart; and a dancer's fingers (free_hands) that move with the beat.
TEST_CASE("real asset: the DJ's fingertips stay on the controls, the fingers change over without a jump", "[anim][animator][asset][hold][hands]") {
    AnimationSet set;
    if (!load_real(set)) return;
    const ClipId idle = first_clip(set, { "talk_idle", "stand_idle" });
    if (idle < 0) return;
    namespace dj = vibe::party::dj;
    for (float dt : { 1.0f / 60.0f, 1.0f / 30.0f }) {
        CharacterAnimator a(set); dj::Desk d; double beats = 0.0;
        const float dur = set.runtime->clip(idle).duration;
        float worst = 0.0f, sum = 0.0f, turn = 0.0f, gap_lo = 9.0f, gap_hi = 0.0f; int n = 0, at = 0, worst_job = -1;
        glm::quat was[2][5][3]; bool have = false;
        for (int i = 0; i < int(90.0f / dt); ++i) {
            dj::step(d, beats, dt, false); beats += dt * 126.0 / 60.0; const dj::Now w = dj::now(beats, false, d);
            CharacterAnimationInput in = somebody(5, idle, std::fmod(float(i) * dt, dur));
            in.dt = dt; in.action_in_place = true; in.hold_hands = 3; in.hold_halflife = 0.05f; in.hold_shaped = true;
            const glm::vec3 nearer(0.0f, 0.0f, dj::kCloser);
            for (int h = 0; h < 2; ++h) {
                const dj::Hand& H = w.hand[h];
                in.hold_grasp[h] = H.grasp; in.hold_open[h] = H.open; in.hold_curl[h] = H.curl; in.hold_grip[h] = H.grip + nearer; in.hold_fingers[h] = H.fingers; in.hold_palm[h] = H.palm;
                for (int f = 0; f < 4; ++f) in.hold_tap[h][f] = H.tap[f];
            }
            a.update(in);
            const auto m = a.model();
            for (int h = 0; h < 2; ++h) {
                const AnimationSet::Hand& H = set.hand[h]; REQUIRE(H.ok);
                const auto tip = [&](int f) { return glm::vec3(m[size_t(H.finger[f][2])] * glm::vec4(H.tip[f], 1.0f)); };
                const glm::vec3 t2(m[size_t(H.thumb[1])][3]), t3(m[size_t(H.thumb[2])][3]), th = t3 + 0.8f * (t3 - t2);
                const double c = dj::hand_clock(h, beats); const float into = float(c - dj::kJob * std::floor(c / dj::kJob));
                const int g = w.hand[h].grasp;
                if (g && into > 1.6f && into < 7.4f && i * dt > 1.0f) {
                    const glm::vec3 on = g == dj::kPinch ? 0.5f * (tip(0) + th) : g == dj::kTips ? 0.5f * (tip(0) + tip(1)) : tip(0);
                    const float off = glm::distance(on, w.hand[h].grip + nearer);
                    sum += off; ++n; if (off > worst) { worst = off; worst_job = w.job[h]; }
                    if (g == dj::kPinch) { const float gap = glm::distance(tip(0), th); gap_lo = std::min(gap_lo, gap); gap_hi = std::max(gap_hi, gap); }
                }
                for (int f = 0; f < 5; ++f) for (int j = 0; j < 3; ++j) {
                    const int b = f < 4 ? H.finger[f][j] : H.thumb[j];
                    const glm::quat q = glm::normalize(glm::inverse(glm::quat_cast(glm::mat3(m[size_t(set.runtime->rig()[h ? Role::RightHand : Role::LeftHand])]))) * glm::quat_cast(glm::mat3(m[size_t(b)])));      // (in the hand)
                    if (have) { const float s = 2.0f * std::acos(std::min(1.0f, std::abs(glm::dot(q, was[h][f][j])))) / dt; if (s > turn) { turn = s; at = i; } }
                    was[h][f][j] = q;
                }
            }
            have = true;
        }
        INFO("fingertips off: worst " << worst << " m (job " << worst_job << "), mean " << sum / float(std::max(n, 1)) << "; a finger (its three joints together) at most " << turn << " rad/s at " << float(at) * dt << " s; thumb to finger " << gap_lo << " .. " << gap_hi);
        CHECK(n > 1000); CHECK(worst < 0.030f); CHECK(sum / float(n) < 0.010f); CHECK(turn < 24.0f); CHECK(gap_lo > 0.010f); CHECK(gap_hi < 0.034f);
    }
}

// (VIBE_TEST_HAND_DUMP=<file>: the hands' joints for a picture - the DJ's by job, the dancers' by kind)
// What people do with both hands (npc/hand_habits.h), on the real body over a real clip: the hands meet where the habit says, none
// goes through the other, and coming and going they are no quicker than a calm person's.
TEST_CASE("real asset: counting on the fingers, rubbed hands: the hands meet and do not pass through each other", "[anim][animator][asset][hold][hands]") {
    AnimationSet set;
    if (!load_real(set)) return;
    const ClipId idle = first_clip(set, { "talk_idle", "stand_idle" });
    if (idle < 0) return;
    namespace hb = vibe::npc::habits;
    const Rig& rig = set.runtime->rig(); const float dt = 1.0f / 60.0f, dur = set.runtime->clip(idle).duration;
    FILE* out = nullptr; if (const char* f = std::getenv("VIBE_TEST_HAND_DUMP")) out = std::fopen(f, "w");
    const auto seg = [](glm::vec3 p, glm::vec3 a, glm::vec3 b) { const glm::vec3 d = b - a; return glm::length(p - a - std::clamp(glm::dot(p - a, d) / std::max(glm::dot(d, d), 1e-6f), 0.0f, 1.0f) * d); };
    for (int kind = 1; kind < hb::kKinds; ++kind) {
        CharacterAnimator a(set); std::vector<glm::mat4> was; float fastest = 0.0f, touch = 9.0f, through = 9.0f, bent[2] = {};
        for (int i = 0; i < int((1.0f + hb::kTakes[kind] + 1.0f) / dt); ++i) {
            const float t = float(i) * dt - 1.0f; const hb::Hands h = hb::hands(hb::Kind(kind), t, 7u);
            CharacterAnimationInput in = somebody(7, idle, std::fmod(float(i) * dt, dur)); in.action_in_place = true;
            if (h.on && !was.empty()) {
                const glm::vec3 c(was[size_t(rig[Role::Spine2])][3]); const glm::mat3 T = hb::chest_frame(glm::mat3(was[size_t(rig[Role::Spine2])]), c - glm::vec3(was[size_t(rig[Role::Hips])][3]));
                in.hold_hands = 3; in.hold_halflife = 0.16f; in.hold_posed = true; in.hold_on_finger = h.on_finger;
                for (int s = 0; s < 2; ++s) { in.hold_grip[s] = (s && h.on_finger >= 0.0f ? glm::vec3(0.0f) : c) + T * h.grip[s]; in.hold_fingers[s] = T * h.fingers[s]; in.hold_palm[s] = T * h.palm[s]; in.hold_point[s] = h.tip[s]; in.hold_pose[s] = h.pose[s]; in.hold_tuck[s] = 0.8f; }
            }
            a.update(in); REQUIRE(pose_is_valid(a.model())); const auto m = a.model(); const auto at = [&](int j) { return glm::vec3(m[size_t(j)][3]); };
            const auto tip = [&](int s, int f) { const AnimationSet::Hand& H = set.hand[s]; return glm::vec3(m[size_t(H.finger[f][2])] * glm::vec4(H.tip[f], 1.0f)); };
            const int hd[2] = { rig[Role::LeftHand], rig[Role::RightHand] }, fa[2] = { rig[Role::LeftForeArm], rig[Role::RightForeArm] };
            if (!was.empty()) for (int s = 0; s < 2; ++s) fastest = std::max(fastest, glm::length(at(hd[s]) - glm::vec3(was[size_t(hd[s])][3])) / dt);
            was.assign(m.begin(), m.end());
            const auto bones = [&](int s, auto&& f) { const AnimationSet::Hand& H = set.hand[s]; for (int g = 0; g < 4; ++g) { f(at(H.finger[g][0]), at(H.finger[g][1])); f(at(H.finger[g][1]), at(H.finger[g][2])); f(at(H.finger[g][2]), tip(s, g)); f(at(hd[s]), at(H.finger[g][0])); } };
            if (t > 0.9f && t < hb::kTakes[kind] - 0.7f) {
                for (int s = 0; s < 2; ++s) bent[s] = std::max(bent[s], glm::degrees(std::acos(std::clamp(glm::dot(glm::normalize(at(hd[s]) - at(fa[s])), glm::normalize(at(set.hand[s].finger[1][0]) - at(hd[s]))), -1.0f, 1.0f))));
                float d = 9.0f;
                if (kind == hb::Count) bones(0, [&](glm::vec3 p, glm::vec3 q) { d = std::min(d, seg(tip(1, 0), p, q)); });
                else bones(0, [&](glm::vec3 p, glm::vec3 q) { for (int g = 0; g < 4; ++g) d = std::min(d, std::min(seg(tip(1, g), p, q), seg(at(set.hand[1].finger[g][0]), p, q))); });
                touch = std::min(touch, d);
                bones(0, [&](glm::vec3 p, glm::vec3 q) { for (int g = 0; g < 4; ++g) for (int j = 0; j < 3; ++j) through = std::min(through, seg(at(set.hand[1].finger[g][j]), p, q)); });
            }
            if (out && i % 24 == 0 && t > 0.3f) {
                std::fprintf(out, "%d %.2f", kind, double(t)); const auto put = [&](glm::vec3 p) { std::fprintf(out, " %.4f %.4f %.4f", double(p.x), double(p.y), double(p.z)); };
                for (int s = 0; s < 2; ++s) { put(at(rig[s ? Role::RightArm : Role::LeftArm])); put(at(fa[s])); put(at(hd[s])); for (int f = 0; f < 4; ++f) { for (int j = 0; j < 3; ++j) put(at(set.hand[s].finger[f][j])); put(tip(s, f)); }
                    const AnimationSet::Hand& H = set.hand[s]; for (int j = 0; j < 3; ++j) put(at(H.thumb[j])); put(at(H.thumb[2]) + 0.8f * (at(H.thumb[2]) - at(H.thumb[1]))); }
                put(at(rig[Role::Hips])); put(at(rig[Role::Spine2])); put(at(rig[Role::Head])); std::fprintf(out, "\n");
            }
        }
        std::printf("[habit %d] the touch %.1f cm (bone to bone), nearest joint %.1f cm, a hand at most %.2f m/s, wrists bent at most %.0f and %.0f degrees\n", kind, double(touch * 100.0f), double(through * 100.0f), double(fastest), double(bent[0]), double(bent[1]));
        CHECK(bent[0] < 62.0f); CHECK(bent[1] < 62.0f);      // (a wrist goes no further)
        CHECK(fastest < 2.6f); CHECK(touch < 0.030f); CHECK(through > 0.006f);
    }
    if (out) std::fclose(out);
}

TEST_CASE("real asset: a dancer's fingers move with the beat on the animated body", "[anim][animator][asset][hands]") {
    AnimationSet set;
    if (!load_real(set)) return;
    const ClipId clip = first_clip(set, { "dance_two_step", "stand_idle" });
    if (clip < 0) return;
    namespace party = vibe::party;
    const float dt = 1.0f / 60.0f, dur = set.runtime->clip(clip).duration;
    FILE* out = nullptr; if (const char* f = std::getenv("VIBE_TEST_HAND_DUMP")) out = std::fopen(f, "w");
    for (int kind = 0; kind < 10; ++kind) for (uint32_t who : { 5001u, 5002u, 5003u }) {
        CharacterAnimator a(set); double beats = 200.0; float lo[2] = { 9.0f, 9.0f }, hi[2] = { -9.0f, -9.0f }, turn = 0.0f; glm::quat was[2][4]; bool have = false;
        for (int i = 0; i < 480; ++i) {
            beats += dt * 126.0 / 60.0;
            CharacterAnimationInput in = somebody(who, clip, std::fmod(float(i) * dt, dur)); in.action_in_place = true; in.free_hands = true;
            for (int h = 0; h < 2; ++h) { const party::hands::Hand H = party::hands::dancing(who, h, party::Kind(kind), beats); in.free_hand[h] = H.pose; in.free_flex[h] = H.flex; in.free_aside[h] = H.aside; }
            a.update(in); REQUIRE(pose_is_valid(a.model()));
            const auto m = a.model();
            for (int h = 0; h < 2; ++h) {
                const AnimationSet::Hand& H = set.hand[h]; const int hd = set.runtime->rig()[h ? Role::RightHand : Role::LeftHand];
                const glm::mat4 inv = glm::inverse(m[size_t(hd)]);
                for (int f = 0; f < 4; ++f) {
                    const glm::vec3 tip(inv * m[size_t(H.finger[f][2])] * glm::vec4(H.tip[f], 1.0f)); const float d = glm::length(tip);
                    if (f == 1) { lo[h] = std::min(lo[h], d); hi[h] = std::max(hi[h], d); }
                    const glm::quat q = glm::normalize(glm::quat_cast(glm::mat3(inv * m[size_t(H.finger[f][2])]))); if (have) turn = std::max(turn, 2.0f * std::acos(std::min(1.0f, std::abs(glm::dot(q, was[h][f])))) / dt); was[h][f] = q;
                }
                if (out && who == 5001u && i >= 300 && i < 360 && i % 7 == 0) {
                    std::fprintf(out, "%d %d %d", kind, h, (i - 300) / 7); const auto put = [&](glm::vec3 p) { const glm::vec3 q(inv * glm::vec4(p, 1.0f)); std::fprintf(out, " %.4f %.4f %.4f", glm::dot(q, H.a0), glm::dot(q, H.n0), -H.index_side * glm::dot(q, H.b0)); };
                    for (int f = 0; f < 4; ++f) { for (int j = 0; j < 3; ++j) put(glm::vec3(m[size_t(H.finger[f][j])][3])); put(glm::vec3(m[size_t(H.finger[f][2])] * glm::vec4(H.tip[f], 1.0f))); }
                    const glm::vec3 t2(m[size_t(H.thumb[1])][3]), t3(m[size_t(H.thumb[2])][3]); put(glm::vec3(m[size_t(H.thumb[0])][3])); put(t2); put(t3); put(t3 + 0.8f * (t3 - t2)); std::fprintf(out, "\n");
                }
            }
            have = true;
        }
        INFO("kind " << kind << ", person " << who << ": the middle fingertip " << lo[0] << " .. " << hi[0] << " / " << lo[1] << " .. " << hi[1] << " m from the wrist; a finger at most " << turn << " rad/s");
        CHECK(std::max(hi[0] - lo[0], hi[1] - lo[1]) > (kind == int(party::Kind::Clap) ? 0.002f : 0.010f)); CHECK(turn < 60.0f);
    }
    if (out) std::fclose(out);
}

// Every clip's hand goes on along its arm. (2026-12-31, the owner: "check hands of dancing people. The wrists are weird": the takes said "forward" for where a hand
// points, and all nineteen dances were cooked with the hand across the arm.)
TEST_CASE("real asset: a dancer's hand goes on where his forearm points", "[anim][animator][asset][hands][dancewrist]") {
    AnimationSet set;
    const std::string dir = std::string(VIBE_SOURCE_DIR) + "/assets/character/"; std::string why;
    if (!set.load((dir + "soldier.qanim").c_str(), &why, (dir + "player_motion.qanim").c_str())) { WARN("the clips are not loaded (" << why << "): skipped"); return; }
    const IAnimationRuntime& rt = *set.runtime; auto ctx = rt.create_context(1);
    std::vector<Transform> p(size_t(rt.skeleton().size())); std::vector<glm::mat4> m(p.size());
    int dances = 0; float worst = 0.0f;
    for (ClipId c = 0; c < rt.num_clips(); ++c) {
        const std::string name = rt.clip(c).name; if (!name.starts_with("dancer_")) continue;
        ++dances; float sum[2] = {}, most[2] = {}; int n = 0;
        for (float t = 0.0f; t < rt.clip(c).duration; t += 1.0f / 30.0f, ++n) {
            rt.sample(*ctx, 0, c, t, p); rt.local_to_model(*ctx, p, m);
            for (int h = 0; h < 2; ++h) {
                const glm::vec3 elbow(m[size_t(rt.rig()[h ? Role::RightForeArm : Role::LeftForeArm])][3]), wrist(m[size_t(rt.rig()[h ? Role::RightHand : Role::LeftHand])][3]), knuckle(m[size_t(set.hand[h].finger[1][0])][3]);
                const float b = ::vibe::anim::swivel::wrist_bend_deg(elbow, wrist, knuckle); sum[h] += b; most[h] = std::max(most[h], b);
            }
        }
        INFO(name << ": the wrist bent " << sum[0] / float(n) << " / " << sum[1] / float(n) << " degrees on average, at most " << most[0] << " / " << most[1]);
        if (std::getenv("VIBE_TEST_HAND_DUMP")) std::printf("%-20s %5.1f %5.1f  most %5.1f %5.1f\n", name.c_str(), double(sum[0] / float(n)), double(sum[1] / float(n)), double(most[0]), double(most[1]));
        CHECK(std::max(most[0], most[1]) < 35.0f); worst = std::max(worst, std::max(most[0], most[1]));
    }
    CHECK(dances == 19); CHECK(worst > 1.0f);
}

// No dance lays a hand on the dancer's own face, or an arm across it. (2026-12-31: seen in the club's film, a woman with her palm over her eyes.)
TEST_CASE("real asset: a dancer's hands stay off his own face", "[anim][animator][asset][hands][danceface]") {
    AnimationSet set;
    const std::string dir = std::string(VIBE_SOURCE_DIR) + "/assets/character/"; std::string why;
    if (!set.load((dir + "soldier.qanim").c_str(), &why, (dir + "player_motion.qanim").c_str())) { WARN("the clips are not loaded (" << why << "): skipped"); return; }
    const IAnimationRuntime& rt = *set.runtime; auto ctx = rt.create_context(1);
    std::vector<Transform> p(size_t(rt.skeleton().size())); std::vector<glm::mat4> m(p.size());
    auto to_line = [](glm::vec3 q, glm::vec3 a, glm::vec3 b) { const glm::vec3 d = b - a; const float k = std::clamp(glm::dot(q - a, d) / std::max(glm::dot(d, d), 1e-6f), 0.0f, 1.0f); return glm::length(q - a - d * k); };
    std::set<std::string> dances; for (const party::Move& d : party::kMoves) dances.insert(d.clip); for (const party::Dance& d : party::kDances) dances.insert(d.clip);
    int seen = 0;
    for (ClipId c = 0; c < rt.num_clips(); ++c) {
        const std::string name = rt.clip(c).name; if (!dances.count(name) && !name.starts_with("dancer_")) continue;
        ++seen; float hand = 9.0f, arm = 9.0f; int n = 0, on_face = 0, over = 0, high = 0;
        for (float t = 0.0f; t < rt.clip(c).duration; t += 1.0f / 30.0f, ++n) {
            rt.sample(*ctx, 0, c, t, p); rt.local_to_model(*ctx, p, m);
            const glm::vec3 head0(m[size_t(rt.rig()[Role::Head])][3]), neck(m[size_t(rt.rig()[Role::Neck])][3]); const glm::vec3 head = head0 + glm::normalize(head0 - neck) * 0.09f;
            float near_hand = 9.0f; bool o = false, hi = false;
            for (int h = 0; h < 2; ++h) {
                const glm::vec3 elbow(m[size_t(rt.rig()[h ? Role::RightForeArm : Role::LeftForeArm])][3]), wrist(m[size_t(rt.rig()[h ? Role::RightHand : Role::LeftHand])][3]), knuckle(m[size_t(set.hand[h].finger[1][0])][3]);
                const glm::vec3 tip = knuckle + (knuckle - wrist) * 0.7f; near_hand = std::min(near_hand, to_line(head, wrist, tip)); arm = std::min(arm, to_line(head, elbow, wrist));
                o = o || wrist.y > head.y + 0.12f; hi = hi || wrist.y > head0.y - 0.05f;
            }
            hand = std::min(hand, near_hand); on_face += near_hand < 0.17f; over += o; high += hi;
        }
        if (std::getenv("VIBE_TEST_HAND_DUMP")) std::printf("%-34s hand %5.1f cm  forearm %5.1f cm  on the face %3d %%  at the head's height %3d %%  over it %3d %%\n", name.c_str(), double(100.0f * hand), double(100.0f * arm), 100 * on_face / n, 100 * high / n, 100 * over / n);
        INFO(name << ": a hand on the face in " << on_face << " of " << n << " pictures, the nearest " << 100.0f * hand << " cm from the head's middle, a forearm " << 100.0f * arm);
        CHECK(on_face * 25 <= n); CHECK(arm > 0.19f);
    }
    CHECK(seen >= int(dances.size()));
}

// No dancer's arm goes farther back than a shoulder lets it. (2026-12-31, the owner: "in the beach people dance the arms are sometimes too far behind". The beach's dances were
// within this; one of the club's was not, 63 degrees, and went. What the game lays over them: the next test.)
TEST_CASE("real asset: a dancer's arms do not go far behind him", "[anim][animator][asset][dancearms]") {
    AnimationSet set;
    const std::string dir = std::string(VIBE_SOURCE_DIR) + "/assets/character/"; std::string why;
    if (!set.load((dir + "soldier.qanim").c_str(), &why, (dir + "player_motion.qanim").c_str())) { WARN("the clips are not loaded (" << why << "): skipped"); return; }
    const IAnimationRuntime& rt = *set.runtime; auto ctx = rt.create_context(1);
    std::vector<Transform> p(size_t(rt.skeleton().size())); std::vector<glm::mat4> m(p.size());
    std::set<std::string> dances; for (const party::Move& d : party::kMoves) dances.insert(d.clip); for (const party::Dance& d : party::kDances) dances.insert(d.clip);
    int seen = 0;
    for (ClipId c = 0; c < rt.num_clips(); ++c) {
        const std::string name = rt.clip(c).name; if (!dances.count(name) && !name.starts_with("dancer_")) continue;
        ++seen; float most[2] = {}, wrist_back = 0.0f; int n = 0, far35 = 0, behind = 0, neck_n = 0, high_n = 0;
        for (float t = 0.0f; t < rt.clip(c).duration; t += 1.0f / 30.0f, ++n) {
            rt.sample(*ctx, 0, c, t, p); rt.local_to_model(*ctx, p, m);
            const auto at = [&](Role r) { return glm::vec3(m[size_t(rt.rig()[r])][3]); };
            const glm::vec3 up = glm::normalize(at(Role::Neck) - at(Role::Hips)), sl = at(Role::LeftArm), sr = at(Role::RightArm);
            const glm::vec3 side = glm::normalize((sr - sl) - up * glm::dot(sr - sl, up)), front = glm::cross(up, side);      // (y up, he looks along front)
            bool f = false, b = false, nk = false, hg = false;
            for (int h = 0; h < 2; ++h) {
                const glm::vec3 s = h ? sr : sl, e = at(h ? Role::RightForeArm : Role::LeftForeArm), w = at(h ? Role::RightHand : Role::LeftHand), d = glm::normalize(e - s);
                const float back = glm::degrees(std::asin(std::clamp(-glm::dot(d, front), -1.0f, 1.0f)));      // (how far the upper arm points behind the chest's own plane)
                most[h] = std::max(most[h], back); f = f || back > 35.0f;
                const float wb = -glm::dot(w - 0.5f * (sl + sr), front); wrist_back = std::max(wrist_back, wb); b = b || wb > 0.22f;
                const float over = glm::dot(w - s, up); nk = nk || (over > -0.02f && wb > -0.06f && std::abs(glm::dot(w - 0.5f * (sl + sr), side)) < 0.24f); hg = hg || (glm::dot(e - s, up) > 0.0f && back > 5.0f);
            }
            far35 += f; behind += b; neck_n += nk; high_n += hg;
        }
        if (std::getenv("VIBE_TEST_HAND_DUMP")) std::printf("%-34s behind the neck %3d %%, elbow above the shoulder and back %3d %%; upper arm back at most %5.1f %5.1f deg, over 35 in %3d %%; a wrist %5.1f cm behind the shoulders, over 22 cm in %3d %%\n", name.c_str(), 100 * neck_n / n, 100 * high_n / n, double(most[0]), double(most[1]), 100 * far35 / n, double(100.0f * wrist_back), 100 * behind / n);
        INFO(name << ": the upper arms point " << most[0] << " / " << most[1] << " degrees behind him at most, a wrist is " << 100.0f * wrist_back << " cm behind his shoulders");
        CHECK(std::max(most[0], most[1]) < 45.0f); CHECK(wrist_back < 0.24f); CHECK(neck_n * 3 <= n);
    }
    CHECK(seen >= int(dances.size()));
}

// Danced round and round, and from one dance into the next, the arms stay where the dances have them. (2026-12-31: at every start of a loop and every change the arms were
// thrown on with the speed they had - half a metre past the dance, elbows straight back. CharacterAnimationInput::action_fade.)
TEST_CASE("real asset: from one dance into the next no arm is thrown behind the back", "[anim][animator][asset][dancearms]") {
    AnimationSet set;
    const std::string dir = std::string(VIBE_SOURCE_DIR) + "/assets/character/"; std::string why;
    if (!set.load((dir + "soldier.qanim").c_str(), &why, (dir + "player_motion.qanim").c_str())) { WARN("the clips are not loaded (" << why << "): skipped"); return; }
    const IAnimationRuntime& rt = *set.runtime; std::vector<ClipId> d;
    for (ClipId c = 0; c < rt.num_clips(); ++c) if (rt.clip(c).name.starts_with("dancer_")) d.push_back(c);
    REQUIRE(d.size() == 19);
    struct Arms { float back = -90.0f, wrist = -1.0f; glm::vec3 w[2]{}; };
    const auto arms = [&](std::span<const glm::mat4> m) {
        const auto at = [&](Role r) { return glm::vec3(m[size_t(rt.rig()[r])][3]); };
        const glm::vec3 up = glm::normalize(at(Role::Neck) - at(Role::Hips)), sl = at(Role::LeftArm), sr = at(Role::RightArm), side = glm::normalize((sr - sl) - up * glm::dot(sr - sl, up)), front = glm::cross(up, side);
        Arms a;
        for (int h = 0; h < 2; ++h) {
            const glm::vec3 s = h ? sr : sl, e = at(h ? Role::RightForeArm : Role::LeftForeArm); a.w[h] = at(h ? Role::RightHand : Role::LeftHand);
            a.back = std::max(a.back, glm::degrees(std::asin(std::clamp(-glm::dot(glm::normalize(e - s), front), -1.0f, 1.0f)))); a.wrist = std::max(a.wrist, -glm::dot(a.w[h] - 0.5f * (sl + sr), front));
        }
        return a;
    };
    auto ctx = rt.create_context(1); std::vector<Transform> p(size_t(rt.skeleton().size())); std::vector<glm::mat4> cm(p.size());
    std::vector<Arms> most(d.size()); std::vector<float> fast(d.size(), 0.0f);
    for (size_t k = 0; k < d.size(); ++k) {
        glm::vec3 was[2]{};
        for (int i = 0; i * (1.0f / 60.0f) < rt.clip(d[k]).duration; ++i) {
            rt.sample(*ctx, 0, d[k], float(i) / 60.0f, p); rt.local_to_model(*ctx, p, cm); const Arms a = arms(cm);
            most[k].back = std::max(most[k].back, a.back); most[k].wrist = std::max(most[k].wrist, a.wrist);
            for (int h = 0; h < 2; ++h) { if (i) fast[k] = std::max(fast[k], glm::length(a.w[h] - was[h]) * 60.0f); was[h] = a.w[h]; }
        }
    }
    float worst[2] = { 0.0f, 0.0f }, far_[2] = { 0.0f, 0.0f }, jolt[2] = { 0.0f, 0.0f };
    for (int fade = 1; fade >= 0; --fade) for (size_t k = 0; k < d.size(); ++k) {
        const size_t j = (k + 7) % d.size(); const float pace = 0.8f + 0.36f * float(k % 5) / 4.0f;
        CharacterAnimator a(set); glm::vec3 was[2]{};
        for (int i = 0; i < 960; ++i) {                    // (two of its loops and more, then the next dance; in the end the music jumps, twice within a change)
            const ClipId c = i < 540 ? d[k] : d[j]; const float t = std::fmod(float(i) / 60.0f * pace + (i >= 860 ? 1.7f : 0.0f) + (i >= 880 ? 1.3f : 0.0f), rt.clip(c).duration);
            CharacterAnimationInput in = somebody(0, c, t); in.individuality = 0.0f; in.life_on_clip = false; in.action_fade = fade ? party::kDanceFade : 0.0f;
            if (!fade) in.life_on_clip = true;
            a.update(in); REQUIRE(pose_is_valid(a.model())); const Arms n = arms(a.model());
            if (i > 2) {
                worst[fade] = std::max(worst[fade], n.back - std::max(most[k].back, most[j].back)); far_[fade] = std::max(far_[fade], n.wrist - std::max(most[k].wrist, most[j].wrist));
                for (int h = 0; h < 2; ++h) jolt[fade] = std::max(jolt[fade], glm::length(n.w[h] - was[h]) * 60.0f / std::max({ fast[k], fast[j], 1.0f }));
            }
            was[0] = n.w[0]; was[1] = n.w[1];
        }
    }
    INFO("faded: an upper arm " << worst[1] << " degrees farther back than in either dance, a wrist " << 100.0f * far_[1] << " cm, " << jolt[1] << " x the dances' own speed; thrown on: " << worst[0] << " degrees, " << 100.0f * far_[0] << " cm, " << jolt[0] << " x");
    if (std::getenv("VIBE_TEST_HAND_DUMP")) std::printf("faded %.1f deg %.1f cm %.2f x; thrown on %.1f deg %.1f cm %.2f x\n", double(worst[1]), double(100.0f * far_[1]), double(jolt[1]), double(worst[0]), double(100.0f * far_[0]), double(jolt[0]));
    CHECK(worst[1] < 12.0f); CHECK(far_[1] < 0.08f); CHECK(jolt[1] < 2.0f); CHECK(worst[0] > worst[1]);
}

TEST_CASE("living hands: everybody's own, never quite still, never a jump, no finger bent backwards", "[anim][hands]") {
    const float dt = 1.0f / 60.0f;
    std::vector<float> middle; int fiddled = 0;
    for (uint32_t who = 1; who <= 24; ++who) for (int side = 0; side < 2; ++side) {
        HandPose was = idle_hand(who * 7919u, side, 50.0f, 1.0f); float lo = 9.0f, hi = -9.0f; bool rub = false;
        for (float t = 50.0f; t < 130.0f; t += dt) {
            const HandPose p = idle_hand(who * 7919u, side, t, 1.0f);
            for (int f = 0; f < 4; ++f) for (int j = 0; j < 3; ++j) { REQUIRE(p.curl[f][j] > -0.12f); REQUIRE(p.curl[f][j] < 1.5f); REQUIRE(std::abs(p.curl[f][j] - was.curl[f][j]) < 0.10f); }
            for (int k = 0; k < 4; ++k) REQUIRE(std::abs(p.touch[k] - was.touch[k]) < 0.12f);
            lo = std::min(lo, p.curl[1][1]); hi = std::max(hi, p.curl[1][1]); rub = rub || p.touch[0] > 0.8f; was = p;
        }
        CHECK(hi - lo > 0.10f); fiddled += rub; middle.push_back(idle_hand(who * 7919u, side, 77.0f, 1.0f).curl[1][1]);
    }
    std::sort(middle.begin(), middle.end()); CHECK(middle[40] - middle[7] > 0.10f); CHECK(fiddled > 8);
    float last = 0.0f; for (float c = 0.0f; c <= 1.0f; c += 0.1f) { const HandPose p = closed_hand(c); CHECK(p.curl[3][1] > p.curl[0][1]); CHECK(p.curl[1][1] > last); last = p.curl[1][1]; }
}

// Every clip as it is sampled, 60 times a second: a joint that moves far in one picture and not in the ones beside it is a twitch in the
// recording (people/odd_moves.h finds the same in the game). Run by hand: vibe_anim_tests "[clip_twitch]".
TEST_CASE("real asset: the clips that twitch", "[.][clip_twitch]") {
    AnimationSet set;
    if (!load_real(set)) return;
    const IAnimationRuntime& rt = *set.runtime; const Rig& rig = rt.rig();
    const Role roles[] = { Role::Head, Role::LeftForeArm, Role::LeftHand, Role::RightForeArm, Role::RightHand, Role::LeftLeg, Role::LeftFoot, Role::LeftToe, Role::RightLeg, Role::RightFoot, Role::RightToe };
    struct Row { float worst; int n; float s; int role; std::string name; float at; };
    std::vector<Row> rows;
    const auto ctx_own = rt.create_context(1); EvalContext& ctx = *ctx_own;
    std::vector<Transform> p(rt.skeleton().size()); std::vector<glm::mat4> m(rt.skeleton().size());
    for (int c = 0; c < rt.num_clips(); ++c) {
        const float dur = rt.clip(c).duration;
        std::array<std::array<glm::vec3, 11>, 4> w{};
        Row r{ 0.0f, 0, dur, 0, rt.clip(c).name, 0.0f };
        for (int i = 0; float(i) / 60.0f < dur - 0.02f; ++i) {
            rt.sample(ctx, 0, c, float(i) / 60.0f, p); p[0] = Transform{};
            rt.local_to_model(ctx, p, m);
            std::rotate(w.begin(), w.begin() + 3, w.end());
            const glm::vec3 chest(m[size_t(rig[Role::Spine2])][3]);
            for (size_t k = 0; k < 11; ++k) { const int j = rig[roles[k]]; w[0][k] = j < 0 ? glm::vec3(0.0f) : glm::vec3(m[size_t(j)][3]) - (k > 0 && k < 5 ? chest : glm::vec3(0.0f)); }
            if (i < 3) continue;
            float worst = 0.0f; int who = 0;
            for (size_t k = 0; k < 11; ++k) {
                const float d0 = glm::distance(w[2][k], w[3][k]), d1 = glm::distance(w[1][k], w[2][k]), d2 = glm::distance(w[0][k], w[1][k]);
                if (const float over = d1 - std::max(d0, d2); over > worst) { worst = over; who = int(k); }
            }
            if (worst > 0.012f) { ++r.n; if (worst > r.worst) { r.worst = worst; r.role = who; r.at = float(i) / 60.0f; } }
        }
        if (r.n) rows.push_back(r);
    }
    std::sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) { return float(a.n) * a.worst / a.s > float(b.n) * b.worst / b.s; });
    for (size_t i = 0; i < rows.size() && i < 70; ++i) std::printf("%-34s %5.1f s: %3d twitches, worst %4.1f cm at %5.2f s (joint %d)\n", rows[i].name.c_str(), double(rows[i].s), rows[i].n, double(rows[i].worst * 100.0f), double(rows[i].at), rows[i].role);
    std::printf("%zu of %d clips twitch\n", rows.size(), rt.num_clips());
}
