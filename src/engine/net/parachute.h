#pragma once

#include "engine/net/net_state.h"
#include "game/parachute_cloth.h"
#include <memory>

namespace vibe::net {

inline void send_wing(PlayerState& s, const game::parachute::Flight& f) {
    if (!f.active || !can_show_wing(s)) return;
    s.wing = {true, f.lines, f.fill, f.left, f.right, f.front, f.bank, f.pitch, f.lean, f.swing};
    s.flags &= ~(kFlagTorch | kFlagReload | kFlagAim);
    s.weapon = 3;
    s.move = 0;
    s.crouch = s.aim_dist = s.wish_push = 0;
    s.yaw = f.heading;
    s.pitch = -.15f;
}

// Network interpolation already gives the pilot's position and attitude.
// Simulate only fabric motion, never integrate a second flight path.
struct RemoteWing {
    unsigned id = 0;
    glm::vec3 eye{};
    game::parachute::Flight flight;
    std::unique_ptr<game::parachute::Canopy> cloth;
    float remainder = 0;

    void update(unsigned peer, const PlayerState& s, glm::vec3 anchor, float dt, bool detail) {
        const auto& w = s.wing;
        if (!peer || !w.active || !can_show_wing(s)) {
            if (id) *this = {};
            return;
        }
        auto& f = flight;
        if (peer != id || glm::distance(eye,anchor) > kTeleportDistance || w.lines < f.lines - .2f) {
            f.deploy(s.yaw);
            cloth.reset();
            remainder = 0;
        }
        id = peer;
        eye = anchor;
        f.age += dt;
        f.heading = s.yaw;
        f.bank_rate = std::clamp((w.bank-f.bank)/std::max(.01f,dt),-3.f,3.f);
        f.pitch_rate = std::clamp((w.pitch-f.pitch)/std::max(.01f,dt),-3.f,3.f);
        f.bank = w.bank; f.pitch = w.pitch; f.lean = w.lean; f.swing = w.swing;
        f.lines = w.lines; f.fill = w.fill;
        f.left = w.left; f.right = w.right; f.front = w.front;
        f.airspeed = glm::length(glm::vec3(s.vx,s.vy,s.vz));
        if (!detail) { cloth.reset(); remainder = 0; return; }
        constexpr float step = 1.f/120.f;
        if (!cloth) {
            cloth = std::make_unique<game::parachute::Canopy>();
            remainder = step;
        }
        remainder = std::min(remainder + dt, 6.f*step);
        while (remainder >= step) {
            cloth->step(f,step);
            remainder -= step;
        }
    }
};

} // namespace vibe::net
