#include "game/player.h"
#include "game/peek.h"
#include "game/step_ease.h"
#include <cstdio>
#include <cstdlib>

#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

namespace vibe::game {

namespace {
constexpr float kHalfPi   = 1.57079632679f;
constexpr float kPitchCap = kHalfPi - 0.01f;
}

glm::vec3 Player::forward() const {
    float cp = std::cos(pitch);
    return { std::sin(yaw) * cp, std::sin(pitch), -std::cos(yaw) * cp };
}

glm::vec3 Player::right() const {
    return { std::cos(yaw), 0.0f, std::sin(yaw) };
}

glm::vec3 Player::peek_offset() const { return right() * peek_side - glm::vec3(0.0f, peek::drop_of(peek_side), 0.0f); }

glm::mat4 Player::view_matrix() const {
    // In double precision: "eye + forward" in floats rounds the look direction once the eye is far
    // from the origin (at 400 km up a float is 3 cm coarse - the view turned in steps of almost
    // two degrees, and looking around in space was jerky).
    const glm::dvec3 eye = glm::dvec3(eye_position());
    return glm::mat4(glm::lookAt(eye, eye + glm::dvec3(forward()), glm::dvec3(0.0, 1.0, 0.0)));
}

void update_player(Player& p, const PlayerInput& in, const Level& world, float dt) {
    update_player(p, in, std::span<const collision::AABB>(world.aabbs), dt);
}

void update_player(Player& p, const PlayerInput& in,
                   std::span<const collision::AABB> world_aabbs, float dt,
                   size_t static_count) {
    // Mouse-look has been moved to the render loop (so it runs at frame rate
    // for low latency, decoupled from fixed-timestep physics). Calls passing
    // mouse_dx/dy here would still apply, but the engine now passes 0.
    if (in.mouse_dx != 0.0f || in.mouse_dy != 0.0f) {
        p.yaw   += in.mouse_dx * Player::kMouseSensitivity;
        p.pitch -= in.mouse_dy * Player::kMouseSensitivity;
        p.pitch = std::clamp(p.pitch, -kPitchCap, kPitchCap);
    }

    auto& travel = p.traversal;
    if (in.swim || p.swim_out.active || p.vault.active) travel = {};
    else travel.begin(in.crawl, p.on_ground,
                      p.velocity.x * std::sin(p.yaw) - p.velocity.z * std::cos(p.yaw),
                      in.jump && !p.jump_edge, dt);
    const bool sliding = travel.slide > 0;
    const bool recovering = travel.bracing();
    // Smooth crouch lerp at ~8/sec (≈125 ms full transition). Decoupled from
    // hitbox to avoid the "uncrouch into a low ceiling" trap.
    {
        static const bool test_crawl = std::getenv("VIBE_TEST_CRAWL") != nullptr;   // capture hook
        float target = ((in.crawl && !in.swim) || sliding || travel.recovery > .65f || test_crawl) ? 1.0f : 0.0f;
        // (2026-12-25: a critically damped spring - a first-order ease set off at 5 m/s the moment the key went down, or he landed)
        constexpr float w = 15.f;
        const float x = p.crouch_factor - target, c = p.crouch_vel + w * x, e = std::exp(-w * dt);
        p.crouch_factor = target + (x + c * dt) * e;
        p.crouch_vel = (p.crouch_vel - w * c * dt) * e;
        if (p.crouch_factor <= 0.f || p.crouch_factor >= 1.f) { p.crouch_factor = std::clamp(p.crouch_factor, 0.f, 1.f); p.crouch_vel = 0.f; }
    }

    if (in.swim || p.swim_out.active) {
        // ---- Swimming (game/swim.h) ----
        p.vault.active = false;
        p.on_ground = false;
        p.air_jumps_left = Player::kAirJumps;
        const bool jp = in.jump && !p.jump_edge;
        p.jump_edge = in.jump;
        step_ease::State se{ p.step_smooth_offset, p.step_smooth_vel };
        step_ease::tick(se, dt);
        p.step_smooth_offset = se.off; p.step_smooth_vel = se.vel;

        swim::Out& o = p.swim_out;
        if (o.active) {
            const glm::vec3 a = o.centre(o.t), c = o.centre(o.t + dt);
            o.t += dt;
            p.position += c - a;      // (added on: whatever carries him - a boat - keeps doing so)
            p.velocity = (c - a) / std::max(dt, 1e-4f);
            if (o.t >= o.secs) { o.active = false; o.rest = 0.4f; p.velocity = glm::vec3(o.dir.x, 0.0f, o.dir.y) * 0.4f; p.on_ground = true; }
            return;
        }
        const glm::vec2 axis = in.move_axis();
        const float amount = std::min(glm::length(axis), 1.0f);
        const glm::vec3 r3(std::cos(p.yaw), 0.0f, std::sin(p.yaw)), level(std::sin(p.yaw), 0.0f, -std::cos(p.yaw));
        const float head_out = p.position.y + Player::kEyeOffsetStand - in.water_y;            // > 0: the eye over the water
        // Under water the way ahead is the view's; at the surface it is level.
        const float under = glm::smoothstep(0.10f, 0.45f, -head_out);
        const glm::vec3 fwd = glm::normalize(glm::mix(level, p.forward(), under) + level * 1e-4f);
        glm::vec3 wish = fwd * axis.y + r3 * axis.x;
        if (const float l = glm::length(wish); l > 1e-4f) wish *= amount / l;

        // An edge to get out on: swum against for a moment, or Space.
        o.rest = std::max(0.0f, o.rest - dt);
        glm::vec2 way(wish.x, wish.z);
        const bool meant = glm::length(way) > 0.5f;
        way = meant ? glm::normalize(way) : glm::vec2(level.x, level.z);
        const float going = glm::dot(glm::vec2(p.velocity.x, p.velocity.z), way);
        o.push = meant && head_out > -0.3f && going < 0.45f ? o.push + dt : 0.0f;
        if (o.rest <= 0.0f && head_out > -0.3f && (jp || (o.push > 0.25f && std::fmod(o.push, 0.1f) < dt)) &&
            swim::find_edge(p.position, Player::kHalfExtents, in.water_y, way, world_aabbs, in.around, o, jp ? swim::kHighJump : swim::kHigh)) {
            p.velocity = glm::vec3(0.0f);
            return;
        }

        // Along the water: he gets going in half a second and glides out slowly; a dive or a run into it is braked hard at first.
        const float top = glm::mix(in.sprint ? swim::kFast : swim::kCalm, in.sprint ? 1.25f * swim::kDive : swim::kDive, under);
        glm::vec3 want = wish * top;
        if (in.jump) want.y += swim::kDive * under;
        if (in.crawl) want.y -= swim::kDive;
        glm::vec2 h(p.velocity.x, p.velocity.z);
        const float rate = (amount > 0.05f ? 2.6f : 1.1f) + 0.9f * std::max(glm::length(h) - swim::kFast, 0.0f);
        h += (glm::vec2(want.x, want.z) - h) * (1.0f - std::exp(-rate * dt));
        p.velocity.x = h.x; p.velocity.z = h.y;

        // Up and down: at the surface he rides the water with the eye just over it; thrown out of it he falls back; under it the wish, and a slow rise.
        const float rise = p.swim_wet ? std::clamp((in.water_y - p.swim_water_y) / std::max(dt, 1e-4f), -2.0f, 2.0f) : 0.0f;
        p.swim_water_y = in.water_y; p.swim_wet = true;
        const float off = swim::kFloatEye - head_out;            // > 0: too deep
        float& vy = p.velocity.y;
        if (off < -0.30f) vy -= in.gravity * std::min(1.0f, (-0.30f - off) / 0.25f + 0.35f) * dt;
        else if (in.crawl || off > 0.45f) {
            // (he comes up by himself unless he means to go down: a view some 20 degrees down, or the key)
            const float to = want.y + (in.crawl ? 0.0f : 0.45f * (1.0f - glm::smoothstep(0.25f, 0.70f, -want.y)));
            vy += (to - vy) * (1.0f - std::exp(-3.2f * dt));
        } else {
            constexpr float w = 7.5f;                            // (critically damped, on the moving surface; the sea's short waves are a second long: softer lags a hand behind them)
            vy += (w * w * off - 2.0f * w * (vy - rise)) * dt;
        }
        auto mv = collision::slide_move(p.shape(), p.position, p.velocity, world_aabbs, dt, 4, static_count);
        p.position = mv.position;
        p.velocity = mv.velocity;
        return;
    }
    p.swim_wet = false;

    // Build wish direction from input + horizontal axes (no pitch).
    glm::vec3 fwd_h(std::sin(p.yaw), 0.0f, -std::cos(p.yaw));
    glm::vec3 right_h(std::cos(p.yaw), 0.0f, std::sin(p.yaw));

    // (keys: -1 / 0 / 1 each way; a stick: any amount - pushed half way is walking slowly)
    const glm::vec2 axis = in.move_axis();
    glm::vec3 wish = fwd_h * axis.y + right_h * axis.x;

    // OVER A LOW OBSTACLE (game/vault.h: the rule, the plan and its reasons). VIBE_NO_VAULT=1: never (a box is jumped as before).
    VaultPlan& v = p.vault;
    if (v.active) {
        // Called off while his feet are still on the ground: the stick let go or turned away.
        // (climbing over, only going back calls it off: he may have begun it from a stand)
        const float push = glm::dot(glm::vec2(wish.x, wish.z), v.dir);
        if (!v.in_air() && push < (v.climbs() ? -0.3f : 0.6f)) { v.active = false; v.rest = VaultPlan::kRest; }
    } else {
        v.rest = std::max(0.0f, v.rest - dt);
        static const bool kNoVault = std::getenv("VIBE_NO_VAULT") != nullptr;      // VIBE_NO_VAULT=1: the player never vaults over a low box (game/vault.h; jumping it as before)
        static std::FILE* const kLogVault = [] { const char* e = std::getenv("VIBE_LOG_VAULT"); return e ? std::fopen(e, "w") : nullptr; }();      // VIBE_LOG_VAULT=<file>: while sprinting or jumping, why the player's vault did or did not begin (game/vault.h over_choice's reason)
        const bool jp = in.jump && !p.jump_edge;
        if (!kNoVault && !sliding && !recovering && p.on_ground && !in.crawl && !in.aiming && v.rest <= 0.0f && (in.sprint || jp)) {
            VaultPlan plan;
            const char* why = "";
            const bool go = find_vault(p.position, Player::kHalfExtents.y, p.velocity, glm::vec2(wish.x, wish.z), in.sprint, jp,
                                       world_aabbs, std::min(static_count, world_aabbs.size()), in.around, plan, &why);
            if (go) { plan.seq = v.seq + 1; v = plan; }
            static int vlog = 0;
            if (kLogVault && (go || jp || ++vlog % 10 == 0)) {
                std::fprintf(kLogVault, "[vault] at %.2f %.2f %.2f v %.2f: %s%s\n", double(p.position.x), double(p.position.y), double(p.position.z),
                             double(glm::length(glm::vec2(p.velocity.x, p.velocity.z))), why, go ? " - VAULT BEGINS" : "");
                std::fflush(kLogVault);
            }
        }
        // ... and without a run-up: both hands on top of it and over in one hop.
        const glm::vec2 w2(wish.x, wish.z);
        const float wl = glm::length(w2), along = wl > 0.1f ? (p.velocity.x * w2.x + p.velocity.z * w2.y) / wl : 0.0f;
        p.bar_push = in.around && !in.around->bars.empty() && wl > 0.8f && along < 0.9f && p.on_ground ? p.bar_push + dt : std::min(p.bar_push, 0.0f);
        const bool push = p.bar_push >= kPush;
        if (!kNoVault && !v.active && !sliding && !recovering && p.on_ground && !in.crawl && !in.aiming && v.rest <= 0.0f && (jp || push)) {
            VaultPlan plan;
            const char* why = "";
            const bool go = find_climb(p.position, Player::kHalfExtents.y, wl > 0.1f ? w2 / wl : glm::vec2(fwd_h.x, fwd_h.z), along, wl > 0.4f, in.sprint, jp, push,
                                       world_aabbs, std::min(static_count, world_aabbs.size()), in.around, plan, &why);
            if (go) { plan.seq = v.seq + 1; v = plan; }
            if (kLogVault) {
                std::fprintf(kLogVault, "[climb] at %.2f %.2f %.2f v %.2f: %s%s\n", double(p.position.x), double(p.position.y), double(p.position.z), double(along), why, go ? " - CLIMB BEGINS" : "");
                std::fflush(kLogVault);
            }
            p.bar_push = go ? 0.0f : push ? -0.6f : p.bar_push;      // (no way over here: asked again in a second)
        }
    }
    if (v.active) {
        const float was = v.t;
        const glm::vec3 a = vault_center(v, was);
        v.t += dt;
        const glm::vec3 c = vault_center(v, v.t);
        // Something in the way that was not there: he does not go through it. (Not the thing itself: its top is under his feet
        // over it, and beside the leap's foot his box is smaller by the corner he cuts.)
        const collision::AABB me{ c - Player::kHalfExtents + glm::vec3(0.04f, 0.46f, 0.04f), c + Player::kHalfExtents - glm::vec3(0.04f, 0.0f, 0.04f) };
        const float over = v.from.y - Player::kHalfExtents.y + v.top + 0.01f;
        bool hit = false;
        for (const collision::AABB& b : world_aabbs) hit = hit || (b.max.y > over && collision::aabb_overlap(me, b));
        if (in.around) for (const collision::AABB& b : in.around->people) hit = hit || collision::aabb_overlap(me, b);
        if (hit) {
            v.active = false; v.rest = VaultPlan::kRest;
            p.velocity = glm::vec3(0.0f);
        } else {
            p.position = c;
            p.velocity = (c - a) / std::max(dt, 1e-4f);
            p.on_ground = v.climbs() || !v.in_air();
            // (the eye goes up half as far as the body: a wave of the picture, not a hop)
            p.step_smooth_offset = v.climbs() ? 0.26f * v.share(v.t) : 0.55f * (v.lift(v.t) - v.floor(v.t)); p.step_smooth_vel = 0.0f;
            // (down on both feet and he wants to go on: he does, he need not stand up first)
            const bool go_on = v.climbs() && v.t > v.down() + 0.12f && glm::dot(wish, wish) > 0.16f;
            if (v.t >= v.duration() || go_on) {
                v.active = false; v.rest = VaultPlan::kRest;
                p.velocity = glm::vec3(v.dir.x, 0.0f, v.dir.y) * (v.climbs() ? std::max(climb_take(v.climb).out, go_on ? 1.2f : 0.0f) : v.speed);
                p.on_ground = true;
            }
            p.jump_edge = in.jump;
            p.air_jumps_left = Player::kAirJumps;
            return;
        }
    }

    float wish_len_sq = glm::dot(wish, wish);
    glm::vec3 wishdir(0.0f);
    float wishspeed = 0.0f;
    if (wish_len_sq > 1e-6f) {
        float len = std::sqrt(wish_len_sq);
        wishdir = wish / len;
        const float amount = std::min(len, 1.0f);
        // Holding crouch after sliding keeps the slower pace. Air movement keeps
        // the base air_wish_cap regardless — sprint/crawl are ground-only.
        float speed_mult = pace_mult(in.sprint && !in.crawl, in.crawl, in.aiming);
        speed_mult *= travel.uphill_speed();
        // Wading: water around the legs / waist slows the walk.
        speed_mult *= in.wade_pace * in.stair_pace;
        wishspeed = kPlayerMove.max_walk_speed * speed_mult * amount;
    }

    // Apply ground friction or air drag style behavior, then accelerate.
    if (recovering || sliding) {
        // Carry the existing momentum through the normal collision sweep.
        // No acceleration from the stick until the slide or brace ends.
        const float drag = recovering ? 15.f : 1.65f;
        const float keep = std::exp(-drag * dt);
        p.velocity.x *= keep;
        p.velocity.z *= keep;
    } else if (p.on_ground) {
        // 0.05 m/s snap threshold (matches Quake's "1 unit/s" for our meters world).
        p.velocity = physics::apply_friction(p.velocity,
            kPlayerMove.ground_friction, kPlayerMove.stop_speed, dt, 0.05f);
        // (2026-12-02) A slow pace accelerates as hard as stop_speed would: the push is accel x wishspeed and
        // friction below stop_speed takes stop_speed x friction, so any wish under 1.5 m/s (aiming at 1.28, a
        // stick pushed a little) never got going - the body stood at 0.1 m/s. Paces of 2.5 m/s and up are as before.
        const float push = wishspeed > 1e-4f ? std::max(wishspeed, kPlayerMove.stop_speed) / wishspeed : 1.0f;
        p.velocity = physics::accelerate(p.velocity, wishdir, wishspeed,
            kPlayerMove.ground_accel * push, dt);
    } else {
        p.velocity = physics::air_accelerate(p.velocity, wishdir, wishspeed,
            kPlayerMove.air_accel, kPlayerMove.air_wish_cap, dt);
    }

    // A steep terrain snap can momentarily clear on_ground. Limit the
    // retained sprint momentum to what the climbing stride can cover.
    if (travel.climb > 0 && travel.steep_time > .075f && p.velocity.y <= .5f) {
        const float limit = 1.65f + (1.f-travel.climb)*6.f;
        const float speed = std::sqrt(p.velocity.x*p.velocity.x + p.velocity.z*p.velocity.z);
        if (speed > limit) {
            p.velocity.x *= limit/speed;
            p.velocity.z *= limit/speed;
        }
    }

    // Gravity (per-tick override from PlayerInput so the menu can drive it).
    p.velocity = physics::apply_gravity(p.velocity, in.gravity, dt);

    // Jump: leading-edge-only so we don't burn the air jump on a single
    // long press. Ground jump uses the regular speed. Air (double) jump
    // gets +10% boost AND a horizontal-speed-scaled extra kick — when
    // strafe-jumping (high horizontal speed), the second jump goes a
    // bit higher than a standing double-jump, rewarding the trick.
    bool jump_pressed = !recovering && in.jump && !p.jump_edge;
    if (jump_pressed) {
        if (p.on_ground) {
            p.velocity.y = kPlayerMove.jump_speed;
            p.on_ground  = false;
            travel.launch();
            p.air_jumps_left = game::Player::kAirJumps;
        } else if (p.air_jumps_left > 0) {
            // Base double-jump 10% higher than ground jump.
            float base = kPlayerMove.jump_speed * 1.10f;
            // Strafe bonus: scale with horizontal speed beyond walk
            // speed. At kMaxStrafe (12 m/s — well-tuned strafe-jump
            // chain), add up to +20% on top of the base.
            float hsp = std::sqrt(p.velocity.x * p.velocity.x +
                                   p.velocity.z * p.velocity.z);
            constexpr float kStrafeFloor = kPlayerMove.max_walk_speed;  // 8
            constexpr float kMaxStrafe   = kPlayerMove.max_walk_speed * kSprintMult;   // (12 when the run was 8)
            float strafe = glm::clamp((hsp - kStrafeFloor) /
                                       (kMaxStrafe - kStrafeFloor),
                                       0.0f, 1.0f);
            float jump_y = base * (1.0f + 0.20f * strafe);
            // Take the MAX of (current upward velocity, jump impulse) —
            // a double-jump while already rising shouldn't slow you
            // down, but a double-jump while falling should reset to a
            // full impulse.
            p.velocity.y = std::max(p.velocity.y, jump_y);
            p.air_jumps_left -= 1;
            travel.launch();
        }
    }
    p.jump_edge = in.jump;

    auto move = collision::slide_move(p.shape(), p.position, p.velocity,
                                       world_aabbs, dt, 4, static_count, in.furniture_step);
    const glm::vec3 was_at = p.position;
    p.position = move.position;
    p.velocity = move.velocity;
    if (in.around) bars_push(p.position, p.velocity, was_at, Player::kHalfExtents.y, in.around->bars, dt);
    if (sliding && p.velocity.x*p.velocity.x + p.velocity.z*p.velocity.z < .25f)
        travel.slide = 0.f;
    bool was_grounded = p.on_ground;
    p.on_ground = move.grounded;
    // Refill air jumps the moment we touch ground (rising edge of
    // on_ground). Reset on the immediate jump above doesn't catch
    // landings between jumps.
    // was_grounded also covers terrain: the engine's heightfield snap sets
    // on_ground AFTER this function, so move.grounded alone never saw a
    // terrain landing (air jumps stayed spent after walking off a slope).
    if (p.on_ground || was_grounded) p.air_jumps_left = game::Player::kAirJumps;

    // STEP DOWN (2026-12-08): walking off a tread (on the ground the tick before, not jumping, nothing under
    // the box now) he is put on the floor within a step below instead of falling to it - going down a flight
    // of box stairs was a hop and a landing at every tread (half the frames in the air). The terrain has the
    // same "sticky" rule of its own (game_loop.cpp); this is the boxes'.
    float step = move.step_amount;
    if (was_grounded && !p.on_ground && !jump_pressed && p.velocity.y <= 0.5f) {
        constexpr float kStepDown = 0.45f;          // (collision.cpp kStepHeight: as far down as up)
        const float drop = collision::step_down(p.shape(), p.position, world_aabbs, kStepDown);
        if (drop >= 0.0f) {
            p.position.y -= drop;
            if (p.velocity.y < 0.0f) p.velocity.y = 0.0f;
            p.on_ground = true;
            if (drop > 0.02f) step -= drop;       // (a step's height: eased on the screen; less is a seam)
        }
    }

    // Step smoothing - the renderer subtracts step_smooth_offset from the eye y, so a step up or down a
    // stair reads as an even slope: this tick's step goes in, a critically damped spring takes it out
    // (game/step_ease.h; before 2026-12-08 steps up only, and an exponential decay at 10/s).
    step_ease::State se{ p.step_smooth_offset, p.step_smooth_vel };
    step_ease::add(se, step);
    step_ease::tick(se, dt);
    p.step_smooth_offset = se.off; p.step_smooth_vel = se.vel;
}

} // namespace vibe::game
