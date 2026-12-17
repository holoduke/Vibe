#pragma once
// A CAR THAT TIPS (2026-12-14, crashes round 5; docs/ARCHITECTURE.md "Crashes round 5"). The pitch and roll of a car that is
// NOT the driven one (its cage tips by itself) when it is struck: a light rigid state - two angles, their rates, the car's
// mass, the height of its centre of mass, half its track and half its wheelbase. Pure numbers (tests/test_crash5.cpp).
//
// The model, per axis (roll about the car's length, pitch about its width):
//   - ON ITS WHEELS (under the lift angle): the suspension, a spring-damper - 1.4 Hz, damping 0.25 of critical - about the
//     centre of mass. A blow dips the nose, lifts the rear, rolls the body; it settles.
//   - ON TWO WHEELS (past the lift angle): the car pivots on the wheel line it leans to; gravity holds it back with
//     m g (w cos a - h sin a) (w half the track, h the centre's height, a the angle) - zero at the tip angle atan(w / h),
//     about 55 degrees for a saloon. Under it, it falls back; past it, it goes over.
//   - LYING: at 90 degrees of roll it comes down on its side; still turning fast (over kRoofRate) it goes on to its roof
//     (180). Lying is for good (`lying`): what stands it up again is the recovery truck, not this. Pitch is held to
//     kPitchMax - a car does not go end over end from a car-to-car blow here.
// Energy: the springs and gravity only take (the damping) - nothing is put in; a car that lands on its side keeps the
// side's angle with no rate.
#include <algorithm>
#include <cmath>

namespace vibe::car_tilt {

constexpr float kHz = 1.4f, kDamp = 0.25f;
constexpr float kLift = 0.10f;          // rad (about 6 degrees): beyond it the wheels on one side are off the ground
constexpr float kRoofRate = 3.0f;       // rad/s still turning when it lands on its side: it goes on to its roof
constexpr float kPitchMax = 0.45f;      // rad (26 degrees)
constexpr float kG = 14.2f;             // the game's gravity for cars

struct State {
    float pitch = 0.0f, roll = 0.0f;    // rad; pitch + : nose up; roll + : about +z (the car's back), its top toward its left (-x)
    float wp = 0.0f, wr = 0.0f;         // rad/s
    bool  lying = false;                // on its side (roll +-90 deg) or its roof (180): for good
};
struct Car { float mass = 1500.0f, com_h = 0.55f, half_track = 0.78f, half_wb = 1.35f; };

inline float inertia(const Car& c, bool roll) {     // about the wheel line (it pivots there once tipping)
    const float w = roll ? c.half_track : c.half_wb;
    return c.mass * (w * w + c.com_h * c.com_h) * 1.15f;      // (about the wheel line: the centre's distance squared, and a little for the body's own size)
}
// An angular impulse (N m s) about the car's width (pitch) and length (roll).
inline void impulse(State& s, const Car& c, float lp, float lr) {
    if (s.lying) return;
    s.wp += lp / inertia(c, false);
    s.wr += lr / inertia(c, true);
}
inline float tip_angle(const Car& c, bool roll) { return std::atan2(roll ? c.half_track : c.half_wb, c.com_h); }

// One step of one axis: the spring on its wheels, gravity on two wheels.
inline void axis(float& a, float& w, const Car& c, bool roll, float dt) {
    const float I = inertia(c, roll), om = 6.2831853f * kHz;
    const float m = std::abs(a);
    float acc;
    if (m < kLift) acc = -om * om * a - 2.0f * kDamp * om * w;
    else {
        // Beyond the balance point gravity tips the body further.
        // On reaching its side the pivot moves to the upper edge.
        constexpr float side=1.570796327f;
        const bool over=roll && m>=side;
        const float lever=over ? c.com_h : (roll ? c.half_track : c.half_wb);
        const float height=over ? c.half_track : c.com_h;
        const float phi=over ? m-side:m;
        const float back=c.mass*kG*(lever*std::cos(phi)-height*std::sin(phi));
        acc = -std::copysign(1.f,a)*(back/I) - 0.4f*w;
    }
    w += acc * dt;
    a += w * dt;
}

inline void step(State& s, const Car& c, float dt) {
    if (s.lying || dt <= 0.0f) return;
    axis(s.pitch, s.wp, c, false, dt);
    if (std::abs(s.pitch) > kPitchMax) { s.pitch = std::copysign(kPitchMax, s.pitch); if (s.wp * s.pitch > 0.0f) s.wp = 0.0f; }
    axis(s.roll, s.wr, c, true, dt);
    const float half_pi = 1.5707963f;
    if (std::abs(s.roll) >= half_pi) {
        if (std::abs(s.wr) > kRoofRate && std::abs(s.roll) < 2.0f * half_pi) { /* (still turning fast: on over the side to the roof) */ }
        else {
            s.roll = std::abs(s.roll) >= 2.0f * half_pi - 0.05f ? std::copysign(2.0f * half_pi, s.roll) : std::copysign(half_pi, s.roll);
            s.wr = 0.0f; s.wp = 0.0f; s.pitch *= 0.3f;
            s.lying = true;
        }
        if (std::abs(s.roll) >= 2.0f * half_pi) { s.roll = std::copysign(2.0f * half_pi, s.roll); s.wr = 0.0f; s.wp = 0.0f; s.pitch = 0.0f; s.lying = true; }
    }
}
// Settled: on its wheels with no motion left (then the owner's own lean and dip are all that is drawn).
inline bool settled(const State& s) { return !s.lying && std::abs(s.pitch) < 0.003f && std::abs(s.roll) < 0.003f && std::abs(s.wp) < 0.02f && std::abs(s.wr) < 0.02f; }

}  // namespace vibe::car_tilt

namespace vibe::car_tilt {
// THE TRIP (round 5): a car sliding sideways on its tyres is held by them at the ground - under its centre of mass - so the
// scrub that slows its slide rolls it toward the way it slides (the classic tripped roll-over; a kerb that stops the slide at
// once does the same in one blow). `v_lat` its sliding speed across itself (m/s, + toward its right, +x), `mu` the tyres'
// grip; returns the speed across it after `dt`, and gives the roll.
constexpr float kScrubMu = 0.8f;
inline float trip(State& s, const Car& c, float v_lat, float dt, float mu = kScrubMu) {
    if (s.lying || dt <= 0.0f || std::abs(v_lat) < 1e-3f) return v_lat;
    const float dv = std::min(std::abs(v_lat), mu * kG * dt);
    // (the force on the tyres is against the slide; about the centre, which is com_h above them, it turns the top TOWARD the slide:
    //  sliding toward +x the top goes to +x - roll about +z negative)
    // (round 7: only what its weight cannot hold. Its tyres' scrub at the ground tips it only if mu h > w - the static stability
    //  factor: a saloon needs 1.4 g across, a tyre gives at most ~0.9 -; below that the weight shifts to the outer wheels and holds it.
    //  Round 5 put the whole scrub into the roll: a 90 km/h side hit on flat ground rolled a car over by its tyres alone, 11 rad/s.)
    const float over = std::max(0.0f, 1.0f - c.half_track / std::max(mu * c.com_h, 1e-3f));
    impulse(s, c, 0.0f, -std::copysign(c.mass * dv * c.com_h * over, v_lat));
    return v_lat - std::copysign(dv, v_lat);
}
// ROUND 6: the scrub of a struck car's tyres sliding sideways (the plate in the cage's solve).
constexpr float kSlideMu = 8.0f / kG;      // (0.85 was tried: a 60 km/h side hit then rolled a car over on flat asphalt - its tyres alone cannot: a saloon needs 1.4 g across, so the round-5 scrub stays; the roll-over comes from a kerb)
// A KERB TRIP (round 6): the wheels on the side the car slides to strike a step (over kKerbStep m) at over kKerbSpeed m/s across
// itself: they stop, the body goes on over them - its angular momentum about the wheel line, m v h, is kept (a blow at that
// line), so it turns at m v h / I about it and its centre goes on at that turn's speed. A saloon goes over from ~9 m/s across
// (33 km/h; its suspension takes some first) - a tripped roll-over. Returns the speed across it after; gives the roll.
constexpr float kKerbStep = 0.07f, kKerbSpeed = 3.0f;
inline float kerb_trip(State& s, const Car& c, float v_lat, float min_v = kKerbSpeed) {      // (round 7: min_v - a car already held at the kerb by its wheels: every push across after it goes into the roll too)
    if (s.lying || std::abs(v_lat) < min_v) return v_lat;
    const float I = inertia(c, true);
    const float w = c.mass * std::abs(v_lat) * c.com_h / I;
    s.wr += -std::copysign(w, v_lat);
    return std::copysign(w * c.com_h, v_lat);
}
}  // namespace vibe::car_tilt
