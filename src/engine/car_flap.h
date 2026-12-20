#pragma once
// A LOOSE PIECE SWINGS (2026-12-12, round 2; the owner: "panels: hanging pieces should bend/flap with some give rather than
// swing stiff; tearing at the seam in hard hits"). Plain numbers, no engine (tests/test_car_crash.cpp, tag [crash]).
//
// What was there (vk_engine/car_damage.cpp car_piece_m): a piece under half its hit points was drawn turned about its
// hinge by a fixed angle - by how few hit points it had left - and stayed there, as if welded at that angle, whatever the
// car did. Now:
//   the swing   a loose piece is a pendulum on its hinge: a spring (what is left of the hinge and latch) and a damper,
//               driven by the car's own acceleration (its inertia: braking throws a door's back edge forward and a bonnet's
//               front edge up, a bump makes a bumper bounce). The looser it is, the softer and slower it swings.
//   the tear    under kTearShare of its hit points a piece hangs by ONE of its mounts - a bumper by one end (the other end
//               on the road), a bonnet or boot lid by one hinge (twisted), a door by its lower hinge (sagging), a wing by
//               its top front corner. Which end holds: the side the car was crushed less (car_damage.cpp car_piece_m reads
//               it from the cage, the same on every machine). At none it comes off, as before.
// The swing is only drawn (each machine works it out from the car's motion it sees); hit points, the tear and the piece
// coming off are the damage's, sent as before.
#include <algorithm>
#include <cmath>

namespace vibe::car_flap {

constexpr float kMaxSwing = 0.45f;     // rad either way, on top of the piece's hanging angle
constexpr float kTearShare = 0.20f;    // under this share of its hit points a piece hangs by one mount

struct Swing { float a = 0.0f, w = 0.0f; };       // the angle (rad, + opens it further) and its rate

// How stiff a piece's hinge still is: 2.4 Hz just loose, 1.0 Hz about to come off; damping 0.25 .. 0.12 of critical.
inline float hz_of(float loose) { return 2.4f - 1.4f * std::clamp(loose, 0.0f, 1.0f); }
inline float zeta_of(float loose) { return 0.25f - 0.13f * std::clamp(loose, 0.0f, 1.0f); }

// One step: `push` the car's inertia along the way that opens the piece (m/s2: minus the car's acceleration, taken along
// it), `loose` 0 (just loose) .. 1 (about to come off). The steady angle is 0.015 rad per m/s2 of push (a hard stop,
// 9 m/s2: 0.14 rad), the swing never past kMaxSwing. Substepped: stable at any frame time.
inline void step(Swing& s, float push, float loose, float dt) {
    if (!(dt > 0.0f) || !std::isfinite(dt) || !std::isfinite(push)) return;
    dt=std::min(dt,.25f);
    const float w0 = 6.2831853f * hz_of(loose), z = zeta_of(loose);
    const float gain = 0.015f * w0 * w0;
    const int n = std::clamp(int(std::ceil(dt * w0 / 0.25f)), 1, 16);
    const float h = std::min(dt, 0.25f) / float(n);
    for (int i = 0; i < n; ++i) {
        const float acc = gain * std::clamp(push, -40.0f, 40.0f) - w0 * w0 * s.a - 2.0f * z * w0 * s.w;
        s.w += acc * h;
        s.a += s.w * h;
        if (std::abs(s.a) > kMaxSwing) { s.a = std::copysign(kMaxSwing, s.a); s.w *= -0.3f; }      // (it knocks against its stop)
    }
}

// The spring displacement is signed. Closing motion stops at the frame,
// even on a right-hand door whose opening axis is reversed.
inline float angle(const Swing& s,float base,float loose) {
    const float k=std::clamp(loose,0.f,1.f);
    const float opening=std::abs(base)*k+s.a*std::min(1.f,.4f+k);
    return std::copysign(std::max(0.f,opening),base);
}

// The bonnet catches air under its leading edge. A slide sideways
// or a fast reverse should not strip it from the car.
inline float bonnet_lift(float forward,float opening) {
    const float v=std::clamp(forward,0.f,65.f);
    return .025f*v*v*std::clamp(std::sin(opening),0.f,1.f);
}

// Airflow across a front-hinged door or a fascia hanging below its
// mounts. Resolve the velocity along the opening arc, including yaw.
inline float air_push(float normal_speed,float opening) {
    const float v=std::clamp(normal_speed,-55.f,55.f);
    return -.018f*v*std::abs(v)*std::min(1.f,4.f*std::abs(opening));
}

// Work on the surviving hinge. A panel must already be hanging by
// one bracket and moving under load. A parked, open door costs nothing.
inline float hinge_wear(float share,float angular_speed,float push,float dt) {
    const float loose=std::clamp((kTearShare-share)/.12f,0.f,1.f);
    const float speed=std::clamp(std::abs(angular_speed)-.65f,0.f,7.f);
    const float load=std::clamp((std::abs(push)-3.f)/25.f,0.f,1.f);
    return .031f*loose*speed*load*std::clamp(dt,0.f,.06f);
}

inline float bonnet_wear(float forward,float opening) {
    return std::clamp((forward-24.f)/6.f,0.f,1.f)*std::min(.75f,.020f*bonnet_lift(forward,opening));
}

// How far a piece is torn (0: hangs by all its mounts .. 1: by one), from its hit points left as a share of its own.
inline float tear_of(float hp_share) {
    const float t = std::clamp((kTearShare - hp_share) / (0.5f * kTearShare), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

}  // namespace vibe::car_flap
