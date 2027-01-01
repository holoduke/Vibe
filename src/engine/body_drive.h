#pragma once
// WHAT A PLAYER'S BODY IS DRIVEN BY - ONE PATH FOR THE OWN BODY AND FOR EVERY OTHER PLAYER'S (2026-12-13, agent "lananim";
// the owner: "Work on LAN. Animations should also be using the newest."; docs/animation/architecture.md "One drive").
//
// The own body seen from outside (vk_engine/player_body.cpp, player/tps.cpp) had grown, in two days, a way of standing
// and moving that another player's copy (vk_engine/net/multiplayer.cpp) never got: the hips to the travel unless aiming,
// the wish from the stick's real push, the player's own tuning, the aim point for the bore. The copy was told a state's
// yaw as "hips = view" and a wish from four key bits. So the rules are here now, once, with no engine in them:
//
//   Drive        what is known of a player this frame, the same fields whoever fills them: the own controller
//                (VulkanEngine::body_drive_local) or a replicated state (net_anim.h drive_from_state).
//   Facing/step  which way the hips face, how far the body is on the aim, the chest's twist (was tps.cpp tps_body_frame).
//   stand        where the body's root is under that eye, its model matrix and the frame its gun is drawn in.
//   fill         the animator's input from those.
//   tune         the player's tuning on an animator (anim/player_tuning.h), every frame's walk band with it.
//
// A change to how a player moves is made here and both get it; tests/anim/test_body_drive.cpp ([lananim]) holds the two
// against each other through the wire form.
#include "anim/character_animator.h"
#include "anim/player_tuning.h"
#include "game/peek.h"
#include "game/player.h"

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>

namespace vibe::body_drive {

inline constexpr float kShotHold = 1.5f;          // seconds the body keeps facing the aim after a shot
inline constexpr float kTurnAt = 1.13f;           // radians (65 degrees) the chest may twist from the hips before they turn in place
inline constexpr float kTurnDone = 0.07f;         // ... and the turn ends within this of the aim
inline constexpr float kMovingSpeed2 = 0.36f;     // (m/s)^2 over the ground from which a wish counts as moving
inline constexpr float kAimPointW = 0.02f;        // the aim's weight from which the bore is put through the aim point
// The eye in front of the neck, seen from outside: further when looking down (the bottom of the view looks back past straight down).
inline constexpr float kBack0 = 0.11f, kBackDown = 0.30f, kBackCrouch = 0.25f;

inline float wrap_pi(float a) { while (a > 3.14159265f) a -= 6.2831853f; while (a < -3.14159265f) a += 6.2831853f; return a; }
// A critically damped spring (no overshoot, no jitter): x and its velocity v toward `target`, half of the way in `halflife` seconds.
inline void spring(float& x, float& v, float target, float halflife, float dt) {
    const float y = 2.0f * 0.69314718f / std::max(halflife, 1e-4f);
    const float j0 = x - target, j1 = v + j0 * y;
    const float e = std::exp(-y * dt);
    x = e * (j0 + j1 * dt) + target;
    v = e * (v - j1 * y * dt);
}
// The same for an angle: the shorter way round.
inline void spring_angle(float& x, float& v, float target, float halflife, float dt) {
    spring(x, v, x + wrap_pi(target - x), halflife, dt);
    x = wrap_pi(x);
}
inline glm::vec3 look_dir(float yaw, float pitch) {
    const float cp = std::cos(pitch);
    return glm::vec3(std::sin(yaw) * cp, std::sin(pitch), -std::cos(yaw) * cp);
}

// One player, one frame. World space, metres, radians (yaw: forward = (sin, ., -cos)).
struct Drive {
    glm::vec3 eye{0.0f};                  // the player's eye
    float     eye_h = 1.6f;               // ... over the feet
    glm::vec3 velocity{0.0f};
    float     view_yaw = 0.0f;            // the view's own turn (its rate turns the wish in the prediction)
    float     aim_yaw = 0.0f, aim_pitch = 0.0f;   // from the eye to what the crosshair is on (first person: the view)
    float     aim_dist = 0.0f;            // metres to it; 0 = not known (no aim point: the bore along the aim)
    glm::vec3 wish{0.0f};                 // the velocity asked for: keys or stick, as far as it is pushed
    bool      wish_on = false;            // a key held or the stick pushed
    bool      sprint = false, crawl = false;
    bool      aiming = false;             // the sights up
    bool      climbing = false;           // over a barrier, his hands on it: he faces his way, whatever he shot at a moment ago
    bool      face_view = false;          // the hips always on the aim (setting third_person_strafe; a test)
    bool      grounded = true, swimming = false, jump = false, reloading = false;
    float     crouch = 0.0f;              // 0 standing .. 1 crawling
    glm::vec3 peek{0.0f};                 // where the eye is from over his place: leaning out past a corner (game/peek.h; world, m)
    anim::HeldItem held = anim::HeldItem::Rifle;
    uint32_t  shot_seq = 0;               // shots fired so far
};

// The aim from the eye to a point (the own third person: the eased crosshair point). Nearer than 0.3 m: `yaw`, `pitch`.
inline void aim_at(Drive& d, glm::vec3 from, glm::vec3 point, float yaw, float pitch) {
    const glm::vec3 v = point - from;
    const float l = glm::length(v);
    d.aim_yaw = l > 0.3f ? std::atan2(v.x, -v.z) : yaw;
    d.aim_pitch = l > 0.3f ? std::asin(glm::clamp(v.y / l, -1.0f, 1.0f)) : pitch;
    d.aim_dist = l;
}
inline glm::vec3 aim_point(const Drive& d) { return d.eye + look_dir(d.aim_yaw, d.aim_pitch) * d.aim_dist; }

// THE AIM OFFSET (was tps.cpp tps_body_frame). The aim goes through critically damped springs; the chest twists to its
// yaw from the hips (the animator spreads it over the spine, CharacterAnimationInput::aim_yaw) and the body bends to its
// pitch. The hips stay where they are until the twist passes kTurnAt, then turn in place to the aim (the motion matcher
// steps the feet round: it is told the facing turns); moving while aiming, they follow the aim at once (a strafe). Not
// aiming, the twist and the pitch ease out and the hips go the way the body goes.
struct Facing {
    float aim_yaw = 0.0f, aim_yaw_v = 0.0f, aim_pitch = 0.0f, aim_pitch_v = 0.0f;   // the aim's angles (world), springs
    bool  aim_set = false;
    float body_yaw = 0.0f, body_yaw_v = 0.0f;       // which way the hips face
    bool  body_yaw_set = false;
    bool  turning = false;                          // a turn in place is under way
    bool  faces_view = true;                        // this frame the body faces the aim (face_view, aiming, a fresh shot) - else its travel
    float aim_w = 0.0f, aim_w_v = 0.0f;             // 0..1: how far the body is on the aim (a spring)
    uint32_t shot_seq = 0;                          // Drive::shot_seq last seen
    bool  shot_set = false;
    float shot_age = 1e9f;                          // seconds since the last shot seen
    float look_side = 1.0f;                         // the side the head is turned to while the aim is behind the back
    bool  knee = false; float knee_w = 0.0f;        // on one knee
    float crouch_was = 0.0f, sneak = 0.0f;          // the crouch a frame ago; how far he is up out of it to walk (m)
    void reset() { *this = Facing{}; }              // (a respawn, a join: nothing eased across it)
};
struct Aim {
    float yaw = 0.0f, pitch = 0.0f, twist = 0.0f;       // the hips' yaw, the body's pitch, the chest's yaw from the hips
    float look_yaw = 0.0f, look_pitch = 0.0f, look_w = 0.0f;      // THE HEAD ON THE CROSSHAIR (below): its way from the hips' forward, how much
    bool  knee = false; float knee_w = 0.0f;                       // ON ONE KNEE (below), and how far he is off his crouch for it (eased)
    float sneak = 0.0f;                                            // CROUCHED AND WALKING (below): his eye this much higher (m)
};
inline constexpr float kSneakUp = 0.28f;          // m: how much higher than crouched still he walks crouched
inline constexpr float kLookBehind = 2.6f;        // radians: past this the aim is behind the back, and the head keeps the side it is turned to

// The view's turn rate (rad/s), eased: the prediction turns the wish with it.
struct ViewRate {
    float rate = 0.0f, last = 0.0f;
    bool  set = false;
    float step(float view_yaw, float dt) {
        if (!set) { last = view_yaw; rate = 0.0f; set = true; }
        rate += (glm::clamp(float(std::remainder(view_yaw - last, 6.2831853f)) / std::max(dt, 1e-4f), -12.0f, 12.0f) - rate) * (1.0f - std::exp(-dt * 10.0f));
        last = view_yaw;
        return rate;
    }
};

// `start_yaw`: where the hips begin when nothing is known yet. `known_shots`: the first shot counter seen is taken as
// the past (another player's: he did not fire the moment he came into the picture).
inline Aim step(Facing& S, const Drive& d, float dt, float start_yaw, bool known_shots = false) {
    dt = glm::clamp(dt, 0.0f, 0.1f);
    if (!S.shot_set) { S.shot_set = true; if (known_shots) S.shot_seq = d.shot_seq; }
    S.shot_age += dt;
    if (d.shot_seq != S.shot_seq) { S.shot_seq = d.shot_seq; S.shot_age = 0.0f; }
    const bool aim = !d.climbing && (d.face_view || d.aiming || S.shot_age < kShotHold);
    S.faces_view = aim;
    if (!S.aim_set) { S.aim_yaw = d.aim_yaw; S.aim_pitch = d.aim_pitch; S.aim_yaw_v = S.aim_pitch_v = 0.0f; S.aim_set = true; }
    spring_angle(S.aim_yaw, S.aim_yaw_v, d.aim_yaw, 0.035f, dt);
    spring(S.aim_pitch, S.aim_pitch_v, d.aim_pitch, 0.035f, dt);
    if (!S.body_yaw_set) { S.body_yaw = start_yaw; S.body_yaw_v = 0.0f; S.body_yaw_set = true; S.turning = false; }
    const glm::vec2 v(d.velocity.x, d.velocity.z);
    // (the keys OR the stick - 2026-12-12, "gait3": with only the keys counted, a controller's stick never moved the body, so
    //  it never turned to its travel - running back or down a ramp it back-pedalled at 4 m/s)
    const bool moving = d.wish_on && glm::dot(v, v) > kMovingSpeed2;
    const float twist = wrap_pi(S.aim_yaw - S.body_yaw);
    float target = S.body_yaw, half = 0.12f;
    if (aim) {
        if (moving) { target = S.aim_yaw; half = 0.08f; S.turning = false; }
        else {
            if (std::abs(twist) > kTurnAt) S.turning = true;
            if (S.turning) { target = S.aim_yaw; half = 0.10f; if (std::abs(twist) < kTurnDone) S.turning = false; }
        }
    } else {
        S.turning = false;
        if (moving) target = std::atan2(v.x, -v.y);
        if (d.swimming) half = 0.26f;      // (in the water a turn takes a stroke)
    }
    spring_angle(S.body_yaw, S.body_yaw_v, target, half, dt);
    spring(S.aim_w, S.aim_w_v, aim ? 1.0f : 0.0f, aim ? 0.05f : 0.12f, dt);
    S.aim_w = glm::clamp(S.aim_w, 0.0f, 1.0f);
    Aim a;
    a.yaw = S.body_yaw;
    a.twist = glm::clamp(wrap_pi(S.aim_yaw - S.body_yaw), -1.55f, 1.55f) * S.aim_w;
    a.pitch = S.aim_pitch * S.aim_w;
    // THE HEAD ON THE CROSSHAIR (2026-12-24, the owner: in third person the character "should always try to look at where we
    // point the mouse", within a head's limits). Not aiming, the hips go their own way and the head turns to the aim, as far
    // as a neck, the shoulders and the eyes reach (the animator's held look: anim/look_split.h). Aiming, the whole body is on
    // the aim and the eye belongs behind the sight: the look gives way as the aim comes up. With the aim behind the back
    // the head stays at its limit on the side it had: a crosshair moving over the spine does not whip it across.
    const float to_aim = wrap_pi(S.aim_yaw - S.body_yaw);
    if (std::abs(to_aim) < kLookBehind) S.look_side = to_aim < 0.0f ? -1.0f : 1.0f;
    a.look_yaw = S.look_side * (std::abs(to_aim) < kLookBehind ? std::abs(to_aim) : kLookBehind);
    a.look_pitch = S.aim_pitch;
    a.look_w = 1.0f - S.aim_w;
    // ON ONE KNEE (2027-01-01; anim/kneel.h, the officers' since the same day): crouched and standing still he goes down on the knee of the
    // gun's side - until then he squatted on his toes, his knees together. Up again as soon as he wants to go anywhere, or rises past it.
    const bool still = !d.wish_on && glm::dot(v, v) < 0.20f && d.grounded && !d.swimming && !d.jump;
    // (straight down onto it as soon as the key goes down: he sat on a chair that was not there first, and then got onto the knee)
    const bool sinks = d.crouch > S.crouch_was + 1e-4f;
    S.knee = still && (S.knee ? d.crouch > 0.62f || sinks : d.crouch > 0.72f || (sinks && d.crouch > 0.12f));
    S.crouch_was = d.crouch;
    S.knee_w += ((S.knee ? 1.0f : 0.0f) - S.knee_w) * (1.0f - std::exp(-dt * (S.knee ? 9.0f : 12.0f)));
    if (S.knee_w < 1e-3f) S.knee_w = 0.0f;
    a.knee = S.knee; a.knee_w = S.knee_w;
    // CROUCHED AND WALKING (2027-01-01, the owner: "crouching should be much better"). Recorded people who sneak have their hips 6 - 10 cm lower
    // than upright and bend their trunk 27 degrees; as low as a crouched eye (1.03 m) nobody walks - he went along like a duck, a knee by the
    // ground at every step. So seen from outside he comes up kSneakUp to go anywhere and is down on the knee again when he stands still.
    const float go = d.grounded && !d.swimming ? d.crouch * glm::smoothstep(0.3f, 1.1f, std::sqrt(glm::dot(v, v))) : 0.0f;
    S.sneak += (kSneakUp * go - S.sneak) * (1.0f - std::exp(-dt * 7.0f));
    if (S.sneak < 1e-3f) S.sneak = 0.0f;
    a.sneak = S.sneak;
    return a;
}

// How far the eye sits in front of the neck, seen from outside (the body is stood back by this much).
inline float back_offset(float pitch, float crouch, float back0 = kBack0, float back_down = kBackDown) {
    return back0 + back_down * glm::smoothstep(0.15f, 1.25f, -pitch) + kBackCrouch * glm::clamp(crouch, 0.0f, 1.0f);
}

// A body drawn at `scale` of the model's size (a player's soldier: game::Player::kBodyScale), its root at `feet`, facing `yaw`.
inline glm::mat4 body_frame(glm::vec3 feet, float yaw, float scale) {
    const glm::vec3 fwd(std::sin(yaw), 0.0f, -std::cos(yaw)), right(std::cos(yaw), 0.0f, std::sin(yaw));
    return glm::mat4(glm::vec4(right * scale, 0.0f), glm::vec4(0.0f, scale, 0.0f, 0.0f), glm::vec4(-fwd * scale, 0.0f), glm::vec4(feet, 1.0f));
}
// The frame what is carried is drawn in: at the eye, along the body's aim (the hips' yaw + the twist, the pitch).
inline glm::mat4 held_view(glm::vec3 eye, float yaw, float pitch) {
    const glm::vec3 f(std::sin(yaw), 0.0f, -std::cos(yaw)), r(std::cos(yaw), 0.0f, std::sin(yaw));
    const float cp = std::cos(pitch), sp = std::sin(pitch);
    const glm::vec3 look(f.x * cp, sp, f.z * cp), u = glm::cross(r, look);
    return glm::mat4(glm::vec4(r, 0.0f), glm::vec4(u, 0.0f), glm::vec4(-look, 0.0f), glm::vec4(eye, 1.0f));
}

struct Stand {
    float     back = 0.0f;
    glm::vec3 feet{0.0f};
    glm::mat4 model{1.0f};                // (with the scale)
    glm::mat4 view_inv{1.0f};             // held_view
};
// Seen from outside: the root under the eye, stood back along the hips.
inline Stand stand(const Drive& d, const Aim& a, float scale = game::Player::kBodyScale) {
    Stand s;
    s.back = back_offset(a.pitch, d.crouch);
    s.feet = d.eye - d.peek - glm::vec3(0.0f, d.eye_h, 0.0f) - glm::vec3(std::sin(a.yaw), 0.0f, -std::cos(a.yaw)) * s.back;
    s.model = body_frame(s.feet, a.yaw, scale);
    s.view_inv = held_view(d.eye + glm::vec3(0.0f, a.sneak, 0.0f), a.yaw + a.twist, a.pitch);
    return s;
}

// The animator's input. `feet`, `back`: where the body's root is and how far the eye is in front of it (stand(), or the
// own body's - first person, the human pace); `third_person`: seen from outside; `faces_view`, `aim_w`: the
// Facing's (first person: true, 1); `view_rate`: a ViewRate's. The caller adds dt, level of detail, reload sequence, hits, seats.
inline void fill(anim::CharacterAnimationInput& in, const Drive& d, const Aim& a, glm::vec3 feet, float back, bool third_person,
                 bool faces_view, float aim_w, float view_rate, float scale = game::Player::kBodyScale) {
    const glm::vec3 fwd(std::sin(a.yaw), 0.0f, -std::cos(a.yaw)), right(std::cos(a.yaw), 0.0f, std::sin(a.yaw));
    in.position = feet;
    in.velocity = d.velocity;
    in.facing_yaw = a.yaw;
    in.aim_pitch = a.pitch;
    in.aim_yaw = a.twist;
    in.head_look_aim = third_person;        // (step(): the head on the crosshair)
    in.head_look_w = third_person ? a.look_w : 0.0f;
    in.head_look_yaw = a.look_yaw; in.head_look_pitch = a.look_pitch;
    in.has_aim_point = false;
    if (d.aim_dist > 0.0f && (!third_person || aim_w >= kAimPointW)) {      // (the rifle's line through what the crosshair is on)
        const glm::vec3 w = aim_point(d) - feet;
        in.has_aim_point = true;
        in.aim_point = glm::vec3(glm::dot(w, right), w.y, -glm::dot(w, fwd)) / scale;
    }
    in.aim_point_always = false;            // (at the low ready the rifle points at the crosshair only when fired from the hip - the animator's `level`)
    in.sight_aim = third_person;            // (aiming: the shouldered pose - butt in the shoulder, the eye behind the sight)
    in.one_hand = third_person;             // (a handgun not in use: in one hand - CharacterAnimator::one_hand)
    in.grounded = d.grounded && !d.swimming;
    in.swimming = d.swimming;
    in.wants_jump = d.jump;
    in.crouch = glm::clamp(d.crouch, 0.0f, 1.0f);
    in.eye_local = glm::vec3(0.0f, d.eye_h + (third_person ? a.sneak : 0.0f), -back) / scale;      // (model space: the model's units)
    if (d.peek != glm::vec3(0.0f)) {        // (out past a corner: the trunk goes over from the hips, the eye with it)
        in.eye_local += glm::vec3(glm::dot(d.peek, right), d.peek.y, -glm::dot(d.peek, fwd)) / scale;
        in.lean = game::peek::lean_of(glm::dot(d.peek, glm::vec3(std::cos(d.view_yaw), 0.0f, std::sin(d.view_yaw))));
    }
    if (third_person && a.knee_w > 0.0f) {      // (crouched as far as his eye says: sat back on the heel with his head low, upright on the knee to fire)
        const float low = glm::clamp((d.crouch - 0.80f) / 0.20f, 0.0f, 1.0f);
        in.kneel = a.knee; in.kneel_low = 0.80f * low; in.stoop = a.knee_w * glm::mix(0.14f, 0.50f, low);
        in.crouch *= 1.0f - a.knee_w;
    }
    in.stand_eye_height = game::Player::kBodyEyeHeight;
    in.first_person = !third_person;
    in.player_motion = true;
    in.sprint_requested = d.sprint && !d.crawl;
    in.desired_velocity = glm::dot(d.wish, d.wish) > 1e-6f ? d.wish : glm::vec3(0.0f);
    // (seen from outside, not aiming: the body turns to its travel; the prediction turns it so, and the wish with the view)
    in.face_travel = third_person && !faces_view;
    in.view_yaw_rate = view_rate;
    in.held = d.held;
    in.shot_seq = d.shot_seq;
    in.reloading = d.reloading;
    in.aiming = d.aiming;
}

// Where the water is for a swimmer (anim/swim_pose.h): `surface` its height in the world about his head, as drawn, `slope` its rise from his feet to there.
inline void water(anim::CharacterAnimationInput& in, float surface, float slope, glm::vec3 eye, glm::vec3 feet, float scale = game::Player::kBodyScale) {
    in.swim.surface = (surface - feet.y) / scale;
    in.swim.slope = slope;
    in.swim.under = glm::smoothstep(0.10f, 0.50f, surface - eye.y);
}

// A STORY SCENE'S BODY (2026-12-13, agent "scenewalk"; story.cpp story_player_seat / story_player_stands): the scene puts the
// body - where its feet are, which way it faces, how fast it walks that way (0: it stands) - and nothing of the player's own
// state reaches it: not his weapon (a scene draws him unarmed: story_body_after_pose), not his aim or his camera's turn (the
// camera is the film's), not his crouch or a jump. One path with fill(): call it after fill() and after the caller's own
// weapon and aim, so it has the last word. (A seat is the caller's: seat_body.)
inline void scene(anim::CharacterAnimationInput& in, glm::vec3 feet, float yaw, glm::vec3 velocity) {      // ("sceneturn": the velocity as he really moves, not along his facing)
    in.position = feet;
    in.facing_yaw = yaw;
    in.velocity = glm::vec3(velocity.x, 0.0f, velocity.z);
    in.desired_velocity = in.velocity;
    in.grounded = true; in.swimming = false; in.wants_jump = false; in.crouch = 0.0f;
    in.held = anim::HeldItem::None;
    in.aiming = false; in.aim_yaw = 0.0f; in.aim_pitch = 0.0f; in.has_aim_point = false; in.aim_point_always = false;
    in.sight_aim = false; in.first_person = false;
    in.player_motion = in.sprint_requested = false;
    in.lean = in.stoop = 0.0f; in.kneel = false;
    in.face_travel = false;            // (the scene turns him: `stand ... yaw`)
    in.view_yaw_rate = 0.0f;           // (the film's camera is not his view)
    in.reloading = false;
}

// The player's own tuning (anim/player_tuning.h): once on a new animator, then every frame the walk band with the aim.
inline void tune_new(anim::CharacterAnimator& a, const anim::MotionDatabase& db) { anim::apply_player_tuning(a.tuning, db); }
inline void tune_frame(anim::CharacterAnimator& a, bool aiming) { anim::player_walk_band(a.tuning, aiming); }

// ANOTHER PLAYER'S STATE COMES IN STEPS (30 a second, carried on between them): its velocity and its view's turn are
// eased over a few frames before the animator's prediction reads them (a velocity that jumps 30 times a second is 30
// new futures a second for the motion search; a view that turns in steps is a turn rate of zero, then four times the
// real one). Positions are eased by the network's own buffer (net_state.h SmoothCorrection).
struct Eased {
    glm::vec3 vel{0.0f};
    float view_yaw = 0.0f;
    bool  set = false;
    static constexpr float kVelTau = 0.045f, kViewTau = 0.03f;
    void reset() { set = false; }
    void apply(Drive& d, float dt) {
        if (!set || dt <= 0.0f) { vel = d.velocity; view_yaw = d.view_yaw; set = true; }
        else {
            const float kv = 1.0f - std::exp(-dt / kVelTau), ky = 1.0f - std::exp(-dt / kViewTau);
            vel.x += (d.velocity.x - vel.x) * kv; vel.z += (d.velocity.z - vel.z) * kv;
            vel.y = d.velocity.y;                                     // (a jump's rise and fall as told)
            view_yaw = wrap_pi(view_yaw + wrap_pi(d.view_yaw - view_yaw) * ky);
        }
        d.velocity = vel;
        d.view_yaw = view_yaw;
    }
};

}  // namespace vibe::body_drive
