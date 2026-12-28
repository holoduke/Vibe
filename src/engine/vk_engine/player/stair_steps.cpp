// THE PLAYER'S FEET ON A STAIR (2026-12-28): anim/stair_walk.h finds it and puts the places down, anim/footholds_layer.cpp takes his feet there.
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/systems/body.h"
#include "engine/vk_engine/systems/stair_walk.h"
#include "anim/character_animator.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>

namespace vibe {

namespace {
bool off() {
    static const bool o = std::getenv("VIBE_NO_STAIR_FEET") != nullptr;      // VIBE_NO_STAIR_FEET=1: over a stair as over a slope, at full pace (to compare)
    return o;
}
}  // namespace

void StairStepsSys::feet(anim::CharacterAnimationInput& in, bool free) {
    if (off()) return;
    static const bool kLog = std::getenv("VIBE_LOG_STAIR_FEET") != nullptr;      // VIBE_LOG_STAIR_FEET=1: each step of the player's on a stair; every 5 s what looking for stairs costs
    const auto t0 = kLog ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{};
    static int asked = 0, frames = 0;
    anim::StairWalk::In w;
    w.dt = in.dt;
    w.pos = in.position;
    w.vel = { in.velocity.x, in.velocity.z };
    w.facing = { std::sin(in.facing_yaw), -std::cos(in.facing_yaw) };
    w.wish = glm::length(glm::vec2(in.desired_velocity.x, in.desired_velocity.z)) / std::max(eng.last_pin_.stair_pace, .1f);
    w.walking = free && in.grounded && !in.swimming && !in.seated && in.action_clip < 0 && in.crouch < .3f && !in.teleported;
    w.arms = in.held == anim::HeldItem::None && !in.hold_hands && in.gesture == anim::Gesture::None && !in.reloading;
    // (the lookup takes a box up to 0.6 m over the height it is given: 0.45, the controller's own step)
    const auto& f = walk_.update(w, [&](float x, float z, float y) { ++asked; return eng.sys<BodySys>().anim_ground_height(x, z, y - .15f); });
    if (f.n && !in.first_person) in.footholds = f;
    if (static double us = 0.0, most = 0.0; kLog) {
        const double t = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count();
        us += t; most = std::max(most, t);
        if (++frames == 300) { log::infof("[stair] looking: %.1f us a frame, at most %.1f, %.1f heights a frame", us / 300.0, most, double(asked) / 300.0); us = most = 0.0; frames = asked = 0; }
    }
    static int last = -99, first_n = 0;
    if (kLog && f.n) {
        const int k = int(std::floor(f.u));
        if (k != last || f.n != first_n)
            log::infof("[stair] u %.2f of %d places, %d treads a step, %.2f m/s of %.2f asked, at (%.2f, %.2f, %.2f); the next at %.2f %.2f %.2f", double(f.u), f.n, walk_.treads_a_step(), double(glm::length(w.vel)), double(w.wish),
                       double(w.pos.x), double(w.pos.y), double(w.pos.z), double(f.place(k + 1).x), double(f.place(k + 1).y), double(f.place(k + 1).z));
        last = k; first_n = f.n;
    }
}

float StairStepsSys::pace(float wish) const { return off() ? 1.f : walk_.pace(wish); }

} // namespace vibe
