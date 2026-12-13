#pragma once
// A STRUCK CAR THAT NOBODY STEERS, ON ITS FOUR TYRES (2026-12-09, the owner: "the player must be able to push other cars
// better; sometimes they can't be moved at all"). Plain numbers, no engine (tests/test_car_crash.cpp, tag [crash]).
//
// What was there: a struck car (jeep.cpp cars_collide's shove, npc's `knock`, the commuters' `knock`) lost 5 - 6 m/s
// every second whichever way it went - a car shunted from behind stopped as fast as one thrown sideways, as if its
// four wheels were locked, and a parked car leaned on gave way at a walk at most.
//
// The rule: along its own axis a car ROLLS - its brakes let go for a moment after a blow (`kLooseTime`, the driver
// stunned, a parked car's handbrake not holding against a shunt): rolling resistance and drag only (`kRollLoose`);
// after that the brakes are on again (`kRollBraked`). Across its axis the tyres SCRUB (`kScrub`, ~0.5 g). Its
// turning dies away by `kSpinDecay`.
//
// And LEANING ON A CAR under power (`push_accel`): the pusher's drive force moves both cars, so the pair speeds up
// by that force over the two masses together - a light car pushes a heavy one slowly, a heavy one a light one
// nearly as fast as it drives alone.
#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <functional>

namespace vibe::npc::car_slide {

// (2026-12-12, the owner: "hitting other car results in other car bouncing away too much"; the numbers before: loose
//  1.5 s, braked 6, scrub 5, spin 3. A standing car shunted at 70 km/h went off at 15 m/s and rolled 1.5 s on almost
//  free wheels: 40 m. A car that stands has its brake or handbrake on and is in gear; the foot comes off the pedal
//  only for the moment of the blow - then the wheels drag again. Across its axis a tyre slides at about its grip -
//  the game's cars hold 0.8 of a gravity of 14.2 m/s2, a sliding tyre some 0.6 of it. Now 19 m for that shunt; a car
//  pushed sideways at 7 m/s stops in 3 m.)
constexpr float kRollLoose  = 0.6f;    // m/s2 along the car, brakes off (rolling resistance, a little drag)
constexpr float kRollBraked = 7.5f;    // m/s2 along the car, brakes (or the handbrake and the gear) on again
constexpr float kScrub      = 8.0f;    // m/s2 across it: the tyres slide sideways
constexpr float kSpinDecay  = 5.0f;    // rad/s2: the four sliding tyres' moment over the car's yaw inertia
constexpr float kLooseTime  = 0.3f;    // s after a blow (or while it is pushed) the brakes are off

// VIBE_CRASH_OLD=1: the numbers before 2026-12-12 (loose 1.5 s, braked 6, scrub 5, spin 3) - with car_crash's restitution 0.08,
// no buckle (car_deform.cpp) and the parts behind the pieces and the glass not bent (jeep_load): the crash as it was, to compare.
inline bool crash_old() { static const bool b = [] { const char* e = std::getenv("VIBE_CRASH_OLD"); return e && e[0] == '1'; }(); return b; }      // VIBE_CRASH_OLD=1: car crashes as before 2026-12-12 (restitution 0.08, the old slide, no buckle, inner parts and glass not bent)
struct Rule { float roll_loose = kRollLoose, roll_braked = kRollBraked, scrub = kScrub, spin = kSpinDecay, loose_time = kLooseTime; };
inline const Rule& rule() { static const Rule r = [] { Rule x; if (crash_old()) { x.roll_loose = 0.6f; x.roll_braked = 6.0f; x.scrub = 5.0f; x.spin = 3.0f; x.loose_time = 1.5f; } return x; }(); return r; }

// THE WORLD STOPS A SLIDE (2026-12-12, round 3, the owner: "fix the still weak points": a struck traffic car slid on
// through rails, posts and walls - only other vehicles stopped it). `solid(p, r)`: the static world near p within r (the
// engine's offroad_solid: boxes, packages, the highway's rails and lamp posts, rock outcrops, the sea). The car is two
// circles of its half width along its axis; a step that brings either into something it was not in is refused - the car
// stops there (its slide and spin end), as the players' struck cars do at a wall (jeep.cpp cars_collide).
inline bool slide_blocked(const std::function<bool(glm::vec3, float)>& solid, glm::vec3 p0, glm::vec2 f0, glm::vec3 p1, glm::vec2 f1, float half_l = 2.2f, float half_w = 0.85f) {
    if (!solid) return false;
    const float o = std::max(half_l - half_w, 0.0f);
    auto in = [&](glm::vec3 p, glm::vec2 f, float k) { return solid(p + glm::vec3(f.x, 0.0f, f.y) * (o * k), half_w); };
    for (float k : { 1.0f, -1.0f }) if (in(p1, f1, k) && !in(p0, f0, k)) return true;
    return false;
}
// A KERB STOPS A SLIDE (2026-12-13): kerbs, a footway's edge and banks are GROUND, not boxes - `solid` does not know them,
// and a struck car slid up over the kerb and across the footway. `ground(x, z)`: the ground as drawn (the engine's
// people_ground: the road's shelf, the kerb and the footway, the paved pads with their edges). The slide moves in pieces
// of at most 0.3 m: where the ground under one of the car's four corners (its half width out, at the two circles'
// middles) rises by kKerbStep or more in one piece - a third and more of a slope: a kerb stone, a bank's foot, never a
// road - the step is refused and the car stops there. Down a kerb it goes. Four heights a piece, sliding cars only.
constexpr float kKerbStep = 0.09f;
inline bool kerb_blocked(const std::function<float(float, float)>& ground, glm::vec3 p0, glm::vec2 f0, glm::vec3 p1, glm::vec2 f1, float half_l = 2.2f, float half_w = 0.85f) {
    if (!ground) return false;
    const float o = std::max(half_l - half_w, 0.0f);
    for (float k : { 1.0f, -1.0f }) for (float s : { 1.0f, -1.0f }) {
        const glm::vec2 a = glm::vec2(p0.x, p0.z) + f0 * (o * k) + glm::vec2(-f0.y, f0.x) * (half_w * s);
        const glm::vec2 b = glm::vec2(p1.x, p1.z) + f1 * (o * k) + glm::vec2(-f1.y, f1.x) * (half_w * s);
        if (ground(b.x, b.y) - ground(a.x, a.y) >= kKerbStep) return true;
    }
    return false;
}
// THE DRIVER STEERS ALONG HIS LANE while he brakes (round 3: on a bend a struck car slid straight on, out of its lane, as on
// locked wheels; a braked car with working brakes is steered): once the blow's moment is over and the car is not spinning,
// its heading turns toward the lane's at kSteerBack - its slide along its axis follows (step() keeps the speed along the
// nose, the tyres scrub the rest), so it brakes round the bend. A car turned more than kSteerGiveUp off its lane is not
// steered (it has spun: the driver only brakes).
constexpr float kSteerBack = 0.5f, kSteerGiveUp = 0.8f;      // rad/s, rad
inline float steer_back(float yaw, float lane_yaw, float spin, float loose, float dt) {
    if (loose > 0.0f || std::abs(spin) > 0.6f) return yaw;
    const float d = std::remainder(lane_yaw - yaw, 6.2831853f);
    if (std::abs(d) > kSteerGiveUp) return yaw;
    return yaw + std::clamp(d, -kSteerBack * dt, kSteerBack * dt);
}

// A blow that is a crash, not a nudge (2026-12-12, round 2): a change of speed of more than kCrashDv. A car that DRIVES and is
// struck that hard slides on with its own motion and the blow together, braked (npc.cpp World::push_car, commute.cpp
// Commute::push); a lighter one goes into its driver's speed as before (a touch in a queue).
constexpr float kCrashDv = 3.0f;      // m/s (about 11 km/h)
inline bool crash_of(float dv) { return dv > kCrashDv; }

// One step of the slide. `v` world speed on the ground plan, `w` turning (rad/s), `fwd` the car's nose (unit),
// `loose` the seconds of loose brakes left (counted down here).
inline void step(glm::vec2& v, float& w, glm::vec2 fwd, float& loose, float dt) {
    if (dt <= 0.0f) return;
    const float fl = glm::length(fwd);
    if (fl > 1e-4f) fwd /= fl; else fwd = glm::vec2(0.0f, -1.0f);
    float along = glm::dot(v, fwd);
    glm::vec2 side = v - fwd * along;
    const Rule& R = rule();
    const float da = (loose > 0.0f ? R.roll_loose : R.roll_braked) * dt;
    along = std::abs(along) > da ? along - std::copysign(da, along) : 0.0f;
    const float sl = glm::length(side);
    side = sl > R.scrub * dt ? side * ((sl - R.scrub * dt) / sl) : glm::vec2(0.0f);
    v = fwd * along + side;
    w = std::abs(w) > R.spin * dt ? w - std::copysign(R.spin * dt, w) : 0.0f;
    loose = std::max(0.0f, loose - dt);
}

// How fast a car pushing another speeds the pair up (m/s2): `throttle` 0..1, `a_drive` what the pusher's drive gives
// it alone (traction-limited in a low gear), the two masses.
constexpr float kDriveAccel = 4.5f;    // m/s2: a car's own pull at full throttle in first gear on tarmac
inline float push_accel(float throttle, float m_pusher, float m_pushed, float a_drive = kDriveAccel) {
    if (m_pusher <= 0.0f || m_pushed <= 0.0f) return 0.0f;
    return std::clamp(throttle, 0.0f, 1.0f) * a_drive * m_pusher / (m_pusher + m_pushed);
}

// AFTER THE SLIDE (2026-12-11, the owner: "when i am hitting other cars the cars are ghosting or suddenly somewhere else").
// Two things put a struck car back where the blow had found it:
//  * how far along its way it is (`s`) stayed what it was at the blow - the commuters' cars only ever look AHEAD for the
//    nearest point - so one thrown back along its way was measured against the old point, found "lost", and put there;
//    `nearest_s`: the nearest point of the way within `reach` either side of `s`, every `step` metres;
//  * the model of a car that STANDS (parked, a wreck) is laid on its wheels once and then left alone (jeep.cpp
//    npc_cars_place) - struck, the car slid on but its model and body stayed, until the model was lent again and it
//    jumped. `still_moved`: the car's place or heading is no longer where its model was laid - lay it again.
template <class At>
inline float nearest_s(float s, float reach, float step, float len, At at, glm::vec3 p) {
    float best = 1e30f, bs = s;
    const float lo = std::max(0.0f, s - reach), hi = std::min(len, s + reach);
    for (float q = lo; q <= hi + 1e-4f; q += step) {
        const glm::vec3 a = at(std::min(q, hi));
        const float d2 = (a.x - p.x) * (a.x - p.x) + (a.z - p.z) * (a.z - p.z);
        if (d2 < best) { best = d2; bs = std::min(q, hi); }
    }
    return bs;
}
constexpr float kStillMove = 0.02f, kStillTurn = 0.002f;      // m, rad: less is the same place
inline bool still_moved(glm::vec3 laid, float laid_yaw, glm::vec3 now, float now_yaw) {
    const float dx = now.x - laid.x, dz = now.z - laid.z;
    return dx * dx + dz * dz > kStillMove * kStillMove || std::abs(std::remainder(now_yaw - laid_yaw, 6.2831853f)) > kStillTurn;
}

}  // namespace vibe::npc::car_slide
