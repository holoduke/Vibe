// A PLAYER'S BODY IS DRIVEN THE SAME WAY ON HIS OWN MACHINE AND ON EVERY OTHER (2026-12-13, agent "lananim";
// engine/body_drive.h, engine/net/net_anim.h drive_to_state / drive_from_state / remote_body_input; protocol 56).
// The own third-person body is posed from a Drive; that Drive goes over the wire; another machine's copy of the body is
// posed from what arrives, through the same step / stand / fill. These tests hold the two against each other.
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "anim/player_tuning.h"
#include "engine/body_drive.h"
#include "engine/net/net_anim.h"
#include "fixtures.h"

#include <functional>

using namespace vibe;
using namespace vibe::anim;
using namespace vibe::net;
namespace bd = vibe::body_drive;
using Catch::Matchers::WithinAbs;

namespace {

constexpr float kPi_ = 3.14159265f;
float flat_ground_bd(void*, float, float) { return 0.0f; }
float ang(float a, float b) { return std::abs(bd::wrap_pi(a - b)); }

// A sender's controller, as VulkanEngine::body_drive_local fills a Drive from it (third person: the aim to a point).
struct Script {
    glm::vec3 pos{ 10.0f, 0.9f, -4.0f };       // the capsule's middle
    float view_yaw = 0.0f, view_pitch = 0.0f;
    float aim_dist = 40.0f;
    glm::vec2 stick{ 0.0f };                   // x right, y forward, along the view; length 1 = a key
    bool sprint = false, crawl = false, aiming = false, face_view = false;
    float crouch = 0.0f;
    uint32_t shots = 0;
    HeldItem held = HeldItem::Rifle;
    glm::vec3 vel{ 0.0f };
};
bd::Drive drive_of(const Script& s) {
    bd::Drive d;
    game::Player p;
    p.crouch_factor = s.crouch;
    d.eye_h = game::Player::kHalfExtents.y + p.eye_offset_y();
    d.eye = s.pos + glm::vec3(0.0f, p.eye_offset_y(), 0.0f);
    d.velocity = s.vel;
    d.view_yaw = s.view_yaw;
    bd::aim_at(d, d.eye, d.eye + bd::look_dir(s.view_yaw, s.view_pitch) * s.aim_dist, s.view_yaw, s.view_pitch);
    const glm::vec3 vf(std::sin(s.view_yaw), 0.0f, -std::cos(s.view_yaw)), vr(std::cos(s.view_yaw), 0.0f, std::sin(s.view_yaw));
    const glm::vec3 w = vf * s.stick.y + vr * s.stick.x;
    const float push = glm::length(w);
    if (push > 1e-3f) d.wish = glm::normalize(w) * wish_pace(s.sprint, s.crawl, s.aiming) * std::min(push, 1.0f);
    d.wish_on = push > 0.1f;
    d.sprint = s.sprint; d.crawl = s.crawl; d.aiming = s.aiming; d.face_view = s.face_view;
    d.crouch = s.crouch;
    d.held = s.held;
    d.shot_seq = s.shots;
    return d;
}
// The state as sent (multiplayer.cpp mp_update), through the wire's bytes.
PlayerState wire_of(const Script& s, const bd::Drive& d) {
    PlayerState st;
    st.px = s.pos.x; st.py = s.pos.y; st.pz = s.pos.z;
    st.vx = d.velocity.x; st.vy = d.velocity.y; st.vz = d.velocity.z;
    st.crouch = s.crouch;
    st.flags = kFlagGround;
    st.weapon = s.held == HeldItem::None ? 3 : s.held == HeldItem::Tablet ? 1 : 2;
    st.shot_seq = uint16_t(s.shots);
    drive_to_state(d, st);
    return unpack_state(pack_state(st));
}

// The own body (as update_player_body: step, the root under the eye, fill) and a copy from the wire, side by side.
struct Pair {
    bd::Facing own;
    bd::ViewRate own_view;
    RemoteBody copy;
    bool first = true;
    CharacterAnimationInput in_own, in_copy;
    RemoteFrame rf;
    bd::Stand st;
    void frame(const Script& s, float dt) {
        const bd::Drive d = drive_of(s);
        const bd::Aim a = bd::step(own, d, dt, s.view_yaw);
        st = bd::stand(d, a);
        in_own = CharacterAnimationInput{};
        bd::fill(in_own, d, a, st.feet, st.back, true, own.faces_view, own.aim_w, own_view.step(d.view_yaw, dt));
        in_copy = CharacterAnimationInput{};
        rf = remote_body_input(copy, wire_of(s, d), dt, first, in_copy);
        first = false;
    }
};

// How far apart two animator inputs are, in what decides the pose. Angles in radians, lengths in metres.
struct Gap { float facing = 0, twist = 0, pitch = 0, pos = 0, vel = 0, wish = 0, aim_dir = 0, aim_far = 0, eye = 0; bool flags = true; };
Gap gap(const CharacterAnimationInput& a, const CharacterAnimationInput& b) {
    Gap g;
    g.facing = ang(a.facing_yaw, b.facing_yaw);
    g.twist = ang(a.aim_yaw, b.aim_yaw);
    g.pitch = std::abs(a.aim_pitch - b.aim_pitch);
    g.pos = glm::length(a.position - b.position);
    g.vel = glm::length(a.velocity - b.velocity);
    g.wish = glm::length(a.desired_velocity - b.desired_velocity);
    g.eye = glm::length(a.eye_local - b.eye_local);
    g.flags = a.has_aim_point == b.has_aim_point && a.sight_aim == b.sight_aim && a.grounded == b.grounded && a.swimming == b.swimming &&
              a.first_person == b.first_person && a.face_travel == b.face_travel && a.held == b.held && a.aiming == b.aiming &&
              a.reloading == b.reloading && a.aim_point_always == b.aim_point_always && uint16_t(a.shot_seq) == uint16_t(b.shot_seq) &&
              a.carry == b.carry && a.wants_jump == b.wants_jump && a.player_motion && b.player_motion &&
              a.sprint_requested == b.sprint_requested;
    if (a.has_aim_point && b.has_aim_point) {
        const glm::vec3 da = a.aim_point - a.eye_local, db = b.aim_point - b.eye_local;
        g.aim_dir = std::acos(glm::clamp(glm::dot(glm::normalize(da), glm::normalize(db)), -1.0f, 1.0f));
        g.aim_far = std::abs(glm::length(db) / glm::length(da) - 1.0f);
    }
    return g;
}

}  // namespace

TEST_CASE("lananim: what drives a body survives the wire", "[lananim][net]") {
    Script s;
    s.view_yaw = 2.3f; s.view_pitch = -0.31f; s.aim_dist = 17.5f;
    s.stick = glm::vec2(0.42f, 0.31f);            // a stick part way, forward and to the right
    s.aiming = true; s.vel = glm::vec3(0.8f, 0.0f, 0.5f); s.shots = 77; s.crouch = 0.4f;
    const bd::Drive d = drive_of(s);
    const bd::Drive r = drive_from_state(wire_of(s, d));
    CHECK(ang(r.aim_yaw, d.aim_yaw) < 1e-4f);                       // 16 bits
    CHECK(std::abs(r.aim_pitch - d.aim_pitch) < 1e-4f);
    CHECK(std::abs(r.aim_dist / d.aim_dist - 1.0f) < 0.02f);        // 3.4 % steps
    CHECK(glm::length(r.wish - d.wish) < 0.03f * glm::length(d.wish) + 0.01f);      // the way in 1.4 degree steps, the push in 255ths
    CHECK(glm::length(d.wish) < wish_pace(false, false, true) * 0.6f);              // (it WAS part way: under the aimed walk's full pace)
    CHECK(r.wish_on);
    CHECK(r.aiming);
    CHECK_FALSE(r.face_view);
    CHECK(glm::length(r.eye - d.eye) < 5e-3f);                      // (the crouch in 255ths)
    CHECK(std::abs(r.eye_h - d.eye_h) < 5e-3f);
    CHECK(r.shot_seq == 77u);
    CHECK(r.held == HeldItem::Rifle);
    // nothing asked: no wish, whatever the way byte says; no aim point known: none made up
    Script still;
    still.aim_dist = 0.0f;
    const bd::Drive q = drive_from_state(wire_of(still, drive_of(still)));
    CHECK_FALSE(q.wish_on);
    CHECK(glm::length(q.wish) == 0.0f);
    CHECK(q.aim_dist == 0.0f);
    // the setting "hips always on the aim" and the paces travel
    Script run; run.stick = glm::vec2(0.0f, 1.0f); run.sprint = true; run.face_view = true;
    const bd::Drive rr = drive_from_state(wire_of(run, drive_of(run)));
    CHECK(rr.face_view);
    CHECK(rr.sprint);
    CHECK_THAT(glm::length(rr.wish), WithinAbs(game::kPlayerMove.max_walk_speed * game::kSprintMult, 1e-3));
    // the distance byte: 0 is "not known", the ends are kept, every step within 3.5 %
    CHECK(pack_aim_dist(0.0f) == 0);
    CHECK(pack_aim_dist(0.01f) == 1);
    CHECK(pack_aim_dist(1.0e6f) == 255);
    for (float m = 0.3f; m < 1500.0f; m *= 1.37f) CHECK(std::abs(unpack_aim_dist(pack_aim_dist(m)) / m - 1.0f) < 0.018f);
    CHECK(sizeof(PackedState) == 50);
    CHECK(kProtocolVersion >= 56);
}

TEST_CASE("lananim: the own body and its copy on another machine get the same animator input", "[lananim][net]") {
    // Each phase holds one way of moving for 1.2 s at 120 frames a second; the two are compared over its last 0.6 s (the
    // copy's velocity is eased over 45 ms: just after a change the two differ by that much, and no more).
    struct Phase { const char* name; std::function<void(Script&)> set; };
    const Phase phases[] = {
        { "standing", [](Script& s) { s = Script{}; s.view_yaw = 0.4f; } },
        { "walking forward", [](Script& s) { s.stick = glm::vec2(0.0f, 1.0f); } },
        { "running back, not aiming: the hips turn to the travel", [](Script& s) { s.stick = glm::vec2(0.0f, -1.0f); } },
        { "sprinting to the left", [](Script& s) { s.stick = glm::vec2(-1.0f, 0.0f); s.sprint = true; } },
        { "a stick half pushed, forward and right", [](Script& s) { s.sprint = false; s.stick = glm::vec2(0.35f, 0.35f); } },
        { "aiming, walking to the right: the aimed strafe", [](Script& s) { s.stick = glm::vec2(1.0f, 0.0f); s.aiming = true; s.view_pitch = -0.2f; s.aim_dist = 9.0f; } },
        { "aiming, standing, the view turned a quarter", [](Script& s) { s.stick = glm::vec2(0.0f); s.view_yaw += 1.4f; s.view_pitch = 0.3f; } },
        { "a shot from the hip, walking forward: the hips on the aim while it holds", [](Script& s) { s.aiming = false; s.stick = glm::vec2(0.0f, 1.0f); ++s.shots; } },
        { "crouched, crawling forward", [](Script& s) { s.crouch = 1.0f; s.crawl = true; } },
        { "the setting hips-on-the-aim, running back", [](Script& s) { s.crouch = 0.0f; s.crawl = false; s.face_view = true; s.stick = glm::vec2(0.0f, -1.0f); } },
        { "empty hands, walking", [](Script& s) { s.face_view = false; s.held = HeldItem::None; s.stick = glm::vec2(0.0f, 1.0f); } },
    };
    Script s;
    Pair p;
    const float dt = 1.0f / 120.0f;
    for (const Phase& ph : phases) {
        ph.set(s);
        Gap worst;
        bool flags = true;
        for (int i = 0; i < 144; ++i) {
            // (the controller: at the wish's speed at once - a walker's capsule is there in a tenth of a second)
            const bd::Drive d0 = drive_of(s);
            s.vel = d0.wish;
            s.pos += s.vel * dt;
            p.frame(s, dt);
            if (i < 72) continue;
            const Gap g = gap(p.in_own, p.in_copy);
            worst.facing = std::max(worst.facing, g.facing); worst.twist = std::max(worst.twist, g.twist); worst.pitch = std::max(worst.pitch, g.pitch);
            worst.pos = std::max(worst.pos, g.pos); worst.vel = std::max(worst.vel, g.vel); worst.wish = std::max(worst.wish, g.wish);
            worst.aim_dir = std::max(worst.aim_dir, g.aim_dir); worst.aim_far = std::max(worst.aim_far, g.aim_far); worst.eye = std::max(worst.eye, g.eye);
            flags = flags && g.flags;
        }
        INFO(ph.name << ": facing " << worst.facing << " twist " << worst.twist << " pitch " << worst.pitch << " rad, root " << worst.pos
             << " m, velocity " << worst.vel << " wish " << worst.wish << " m/s, aim point " << worst.aim_dir << " rad / " << worst.aim_far
             << " of its distance, eye " << worst.eye << " m");
        CHECK(flags);                             // aiming, shouldered, faces travel, what is held, the shot counter: the same
        CHECK(worst.facing < 0.03f);              // the hips: within 2 degrees (the wish's way is sent in 1.4 degree steps)
        CHECK(worst.twist < 0.03f);
        CHECK(worst.pitch < 2e-3f);
        CHECK(worst.pos < 0.01f);                 // the root under the eye: a centimetre
        CHECK(worst.vel < 0.02f);
        CHECK(worst.wish < 0.03f * glm::length(p.in_own.desired_velocity) + 0.01f);
        CHECK(worst.aim_dir < 0.01f);             // the point the bore goes through: the same way from the eye ...
        CHECK(worst.aim_far < 0.03f);             // ... and as far, within the byte's step
        CHECK(worst.eye < 5e-3f);
        // the copy is drawn where the own body is: its model matrix and the frame its rifle is drawn in
        CHECK(glm::length(glm::vec3(p.rf.model[3]) - p.st.feet) < 0.01f);
        CHECK(glm::length(glm::vec3(p.rf.view_inv[2]) - glm::vec3(p.st.view_inv[2])) < 0.03f);
    }
}

TEST_CASE("lananim: another player's body faces its travel, and the aim when aiming or just fired", "[lananim][net]") {
    RemoteBody rb;
    PlayerState st;
    st.py = 0.9f;
    st.flags = kFlagGround;
    st.weapon = 2;
    st.yaw = 0.0f;                                // the view: north (-z)
    st.shot_seq = 4000;                           // (shots of before he came into the picture)
    st.aim_dist = 30.0f;
    const float dt = 1.0f / 100.0f;
    CharacterAnimationInput in;
    auto run = [&](float secs) { for (float t = 0.0f; t < secs; t += dt) { in = CharacterAnimationInput{}; remote_body_input(rb, st, dt, false, in); st.px += st.vx * dt; st.pz += st.vz * dt; } };
    remote_body_input(rb, st, dt, true, in);
    CHECK(rb.facing.shot_age > 100.0f);           // the counter he came with is no fresh shot
    run(0.5f);
    CHECK(in.face_travel);
    CHECK_THAT(in.facing_yaw, WithinAbs(0.0, 1e-3));
    CHECK_FALSE(in.has_aim_point);                // (not on the aim: the rifle at the low ready, no point for its bore)
    // running east with the view north, not aiming: the hips go east, the legs run forward - no strafe
    st.vx = 4.0f; st.wish_yaw = kPi_ * 0.5f; st.wish_push = 1.0f;
    run(1.0f);
    CHECK(in.face_travel);
    CHECK_THAT(in.facing_yaw, WithinAbs(double(kPi_) * 0.5, 0.02));
    CHECK_THAT(in.aim_yaw, WithinAbs(0.0, 0.02)); // no twist to the view
    CHECK_THAT(double(in.desired_velocity.x), WithinAbs(4.0, 0.01));
    CHECK(in.sight_aim);
    CHECK_FALSE(in.first_person);
    CHECK(in.carry == 0.0f);
    // the sights up, still going east: the hips come to the aim, the body strafes
    st.flags |= kFlagAim;
    st.vx = 1.8f;
    run(1.0f);
    CHECK_FALSE(in.face_travel);
    CHECK(in.aiming);
    CHECK_THAT(in.facing_yaw, WithinAbs(0.0, 0.02));
    CHECK(in.has_aim_point);
    CHECK_THAT(double(glm::length(in.desired_velocity)), WithinAbs(double(wish_pace(false, false, true)), 0.01));
    // sights down: to the travel again
    st.flags = uint8_t(st.flags & ~kFlagAim);
    st.vx = 4.0f;
    run(1.0f);
    CHECK(in.face_travel);
    CHECK_THAT(in.facing_yaw, WithinAbs(double(kPi_) * 0.5, 0.02));
    // a shot from the hip: on the aim for kShotHold, then to the travel
    ++st.shot_seq;
    run(0.6f);
    CHECK_FALSE(in.face_travel);
    CHECK_THAT(in.facing_yaw, WithinAbs(0.0, 0.03));
    CHECK(in.has_aim_point);
    run(bd::kShotHold);
    CHECK(in.face_travel);
    CHECK_THAT(in.facing_yaw, WithinAbs(double(kPi_) * 0.5, 0.03));
    // a respawn: nothing eased across it
    st.yaw = 2.0f; st.vx = 0.0f; st.wish_push = 0.0f;
    in = CharacterAnimationInput{};
    remote_body_input(rb, st, dt, true, in);
    CHECK_THAT(in.facing_yaw, WithinAbs(2.0, 1e-3));
    CHECK(glm::length(in.velocity) == 0.0f);
}

TEST_CASE("lananim: states that come in steps do not jitter the animation's input", "[lananim][net]") {
    // 30 states a second, 120 frames: between two states the same one is seen four times. He starts to run and turns his
    // view at 1.5 rad/s, aiming (so the hips follow the view).
    RemoteBody rb;
    const float dt = 1.0f / 120.0f;
    PlayerState st;
    st.py = 0.9f; st.flags = uint8_t(kFlagGround | kFlagAim); st.weapon = 2; st.aim_dist = 20.0f;
    float worst_dv = 0.0f, worst_dfacing = 0.0f, rate_lo = 1e9f, rate_hi = -1e9f, worst_raw_dv = 0.0f;
    glm::vec3 last_v(0.0f), last_raw(0.0f);
    float last_facing = 0.0f;
    for (int i = 0; i < 360; ++i) {
        const float t = float(i) * dt;
        if (i % 4 == 0) {                         // a new state
            const float sp = std::min(1.8f, 6.0f * t);            // 0 to 1.8 m/s in 0.3 s
            st.yaw = 1.5f * t;
            st.vx = std::sin(st.yaw) * sp; st.vz = -std::cos(st.yaw) * sp;
            st.wish_yaw = st.yaw; st.wish_push = 1.0f;
        }
        CharacterAnimationInput in;
        remote_body_input(rb, st, dt, i == 0, in);
        const glm::vec3 raw(st.vx, 0.0f, st.vz);
        if (i > 0) {
            worst_dv = std::max(worst_dv, glm::length(in.velocity - last_v));
            worst_raw_dv = std::max(worst_raw_dv, glm::length(raw - last_raw));
            worst_dfacing = std::max(worst_dfacing, ang(in.facing_yaw, last_facing));
        }
        if (t > 1.0f) { rate_lo = std::min(rate_lo, in.view_yaw_rate); rate_hi = std::max(rate_hi, in.view_yaw_rate); }
        last_v = in.velocity; last_raw = raw; last_facing = in.facing_yaw;
    }
    INFO("velocity steps " << worst_dv << " m/s a frame (as sent: " << worst_raw_dv << "), facing " << worst_dfacing << " rad a frame, view rate " << rate_lo << " .. " << rate_hi);
    CHECK(worst_raw_dv > 0.19f);                  // (what came in: 0.2 m/s at once, every fourth frame)
    CHECK(worst_dv < 0.08f);                      // what the animator's prediction reads: a third of that a frame
    CHECK(worst_dfacing < 1.5f * dt * 1.6f);      // the hips turn evenly (1.5 rad/s is 0.0125 a frame; the steps were 0.05)
    CHECK(rate_lo > 1.5f * 0.8f);                 // the view's turn rate: steady near the real one, not 0 / 6 / 0 / 6
    CHECK(rate_hi < 1.5f * 1.2f);
}

TEST_CASE("lananim: another player's animator has the player's tuning and holds the rifle on the aim point", "[lananim][net][animator]") {
    fx::SetFixture f;
    CharacterAnimator own(f.set), copy(f.set);
    bd::tune_new(own, f.set.db);
    bd::tune_new(copy, f.set.db);
    CHECK(copy.tuning.lock_max_warp_rate == kPlayerLockMaxWarpRate);
    CHECK(copy.tuning.lock_max_warp_rate == own.tuning.lock_max_warp_rate);
    CHECK(copy.tuning.turn_pivot_time == own.tuning.turn_pivot_time);
    CHECK(copy.tuning.step_half_min == own.tuning.step_half_min);
    bd::tune_frame(copy, false);
    CHECK(copy.tuning.matcher.walk_hold_lo == kPlayerWalkBandLo);
    CHECK(copy.tuning.matcher.walk_hold_hi == kPlayerWalkBandHi);
    bd::tune_frame(copy, true);                   // (aiming: the aimed walk's own captures, no band)
    CHECK(copy.tuning.matcher.walk_hold_lo == 0.0f);

    // Aiming at a point 12 m out, a little down and turned from where he came in: the copy's rifle, as drawn from the
    // replicated state, lies along the way to that point - and so does the own body's, posed from the Drive itself.
    Script s;
    s.view_yaw = 0.7f; s.view_pitch = -0.15f; s.aim_dist = 12.0f; s.aiming = true;
    Pair p;
    const float dt = 1.0f / 60.0f;
    for (int i = 0; i < 150; ++i) {
        p.frame(s, dt);
        for (auto* pr : { &p.in_own, &p.in_copy }) {
            pr->dt = dt; pr->ground_height = flat_ground_bd; pr->teleported = i == 0;
            pr->position /= game::Player::kBodyScale; pr->velocity /= game::Player::kBodyScale; pr->desired_velocity /= game::Player::kBodyScale;      // (the model's units: pose_update_all)
        }
        bd::tune_frame(own, p.in_own.aiming); bd::tune_frame(copy, p.in_copy.aiming);
        own.update(p.in_own);
        copy.update(p.in_copy);
    }
    REQUIRE(p.in_copy.has_aim_point);
    const bd::Drive d = drive_of(s);
    const glm::vec3 target = bd::aim_point(d);
    auto bore_error = [&](const CharacterAnimator& a, const glm::mat4& model) {
        const glm::vec3 muzzle(model * glm::vec4(a.muzzle_position(), 1.0f));
        const glm::vec3 dir = glm::normalize(glm::mat3(model) * a.muzzle_direction());
        return std::acos(glm::clamp(glm::dot(dir, glm::normalize(target - muzzle)), -1.0f, 1.0f));
    };
    const float e_own = bore_error(own, p.st.model), e_copy = bore_error(copy, p.rf.model);
    INFO("the bore off the aim point: own " << e_own << " rad, the copy " << e_copy << " rad");
    CHECK(e_copy < 0.05f);                        // under 3 degrees on the test skeleton
    CHECK(std::abs(e_copy - e_own) < 0.01f);      // ... and as the own body holds it
    // the two poses are the same pose
    float worst = 0.0f;
    for (size_t j = 0; j < own.model().size(); ++j) worst = std::max(worst, glm::length(glm::vec3(own.model()[j][3]) - glm::vec3(copy.model()[j][3])));
    INFO("joints apart by up to " << worst << " m");
    CHECK(worst < 0.02f);
}

TEST_CASE("In third person the head goes to the crosshair, and gives way to the sights", "[anim][look][tps]") {
    const float dt = 1.0f / 60.0f;
    bd::Facing f;
    Script s;                                         // standing, not aiming: the hips stay
    bd::Aim a;
    auto run = [&](float yaw, int n) { s.view_yaw = yaw; for (int i = 0; i < n; ++i) a = bd::step(f, drive_of(s), dt, 0.0f); };
    s.view_pitch = 0.3f;
    run(0.9f, 60);
    CHECK_THAT(a.look_yaw, WithinAbs(0.9f, 0.02f));
    CHECK_THAT(a.look_pitch, WithinAbs(0.3f, 0.02f));
    CHECK(a.look_w > 0.99f);
    CHECK(std::abs(a.yaw) < 0.01f);
    // behind the back: it keeps its side while the crosshair crosses the spine, and changes it once the aim is well round
    run(3.0f, 60);
    CHECK(a.look_yaw > 2.0f);
    run(-3.0f, 60);
    CHECK(a.look_yaw > 2.0f);
    run(-2.0f, 60);
    CHECK_THAT(a.look_yaw, WithinAbs(-2.0f, 0.02f));
    // both machines turn the head alike
    Pair p;
    s.view_yaw = -0.8f;
    for (int i = 0; i < 90; ++i) p.frame(s, dt);
    CHECK(p.in_own.head_look_aim);
    CHECK(p.in_copy.head_look_aim);
    CHECK_THAT(p.in_copy.head_look_w, WithinAbs(p.in_own.head_look_w, 0.02f));
    CHECK_THAT(p.in_copy.head_look_pitch, WithinAbs(p.in_own.head_look_pitch, 0.02f));
    // the sights up: the eye belongs behind them
    s.aiming = true;
    run(0.4f, 90);
    CHECK(a.look_w < 0.02f);
}
