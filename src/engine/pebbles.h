#pragma once
// PEBBLES OFF THE WHEELS (2026-12-13; the owner: "when driving offroad make realistic pebbles that move around. Make them
// move in the wheel arch and get thrown away ... a lot of those smaller objects flying around").
//
// The maths, no Vulkan (tests/test_pebbles.cpp, [pebbles]); the engine's side is vk_engine/vehicles/pebbles.cpp, the stones'
// shapes are the stone carpet's (engine/stone_carpet.h make_stone), drawn by shaders/pebbles.vert / .frag.
//
//   * WHAT A WHEEL THROWS (emission): by how fast the tyre's surface slides over the ground at the patch (slip_velocity:
//     nothing for a wheel that rolls, the spin's speed backwards under a driven wheel that spins, the car's own speed under
//     a locked one, sideways in a slide), a little by rolling speed alone, times the ground's looseness and the wheel's load.
//   * HOW A STONE LEAVES (launch): one caught by the tread leaves it TANGENT to the tyre at the tread's speed, at an angle
//     past the patch - a few degrees under a rolling wheel (it barely moves over the ground: few and low), up to 40 degrees
//     under a spinning one (the rooster tail, backwards and up); what a locked or sideways-sliding tyre shoves along goes
//     the way the tyre slides. A share stays in the tread longer and is carried up INTO THE ARCH.
//   * IN THE ARCH (arch_step): the wheel's own frame, two circles - the tyre (its surface moves, so it drags and kicks a
//     stone on) and the liner over the upper half - and the body's side inboard; open below and outboard. A stone rattles
//     between them and drops out behind (or ahead of) the wheel.
//   * FREE (fly, bounce, roll_step): gravity, quadratic air drag by its size, a bounce with restitution and Coulomb
//     friction on the ground's plane, then rolling to a stop.
#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace vibe::pebbles {

constexpr float kG = 9.81f;
constexpr float kSizeMin = 0.006f, kSizeMax = 0.026f, kSizeAlpha = 2.0f;     // a stone's width (m): p(s) ~ s^-alpha, many small
constexpr float kClodMin = 0.03f, kClodMax = 0.05f;                         // a clod of earth: breaks where it lands
constexpr float kClodShare = 0.02f;
constexpr int   kShapes = 5;                                                // stone meshes (the carpet's 0, 2, 3, 5, 7)
constexpr float kRollRate = 80.0f;      // stones a second off a wheel rolling fast on the loosest ground
constexpr float kSlipRate = 240.0f;     // ... off one whose tread slides at 10 m/s there
constexpr float kThrowMax = 8.0f;        // the most of a tread's speed a stone leaves with (m/s): a fan 2 - 6 m back and up to 1.5 m high
// DRAWN no smaller than this share of its distance from the eye (about a pixel of the picture the game renders at half
// scale): a 1 cm stone 6 m off would otherwise be a third of a pixel - there some frames, gone the next. In the air it is
// what the eye follows: about two pixels of the finished picture.
constexpr float kDrawMin = 0.0028f, kDrawMinAir = 0.0038f;
constexpr float kDrawMinReach = 12.0f;   // ... growing with the distance no further than this (m)
constexpr float kStreak = 0.7f;          // a flying stone is drawn stretched back along its way by this many frames of travel, 10 cm at most, less for a big one (pebbles.vert)
constexpr float kPinchShare = 0.50f;     // the share of a rolling wheel's stones shot out sideways from under the tread's edge, going along with the car
constexpr float kNear = 40.0f, kFar = 90.0f;      // a car this far from the eye: all its stones .. none (its dust stays)

// How many stones live at once, by the setting `pebble_quality` (0 off).
inline int budget(int quality) { return quality <= 0 ? 0 : quality == 1 ? 768 : quality == 2 ? 1792 : 4096; }
// A car's share by its distance from the eye.
inline float distance_share(float d) { return 1.0f - glm::smoothstep(kNear, kFar, d); }

inline uint32_t pcg(uint32_t& s) { s = s * 747796405u + 2891336453u; const uint32_t w = ((s >> ((s >> 28u) + 4u)) ^ s) * 277803737u; return (w >> 22u) ^ w; }
inline float rnd(uint32_t& s) { return float(pcg(s) >> 8) * (1.0f / 16777216.0f); }

// A stone's width from a uniform number: the power law between kSizeMin and kSizeMax.
inline float size_of(float u) {
    const float a = 1.0f - kSizeAlpha, lo = std::pow(kSizeMin, a), hi = std::pow(kSizeMax, a);
    return std::pow(lo + (hi - lo) * glm::clamp(u, 0.0f, 1.0f), 1.0f / a);
}

// How many loose stones the ground has for a wheel (0..1), by the car's ground kind (jeep.cpp: 0 road / paving, 1 grass,
// 2 sand, 3 snow, 4 rock and scree) and `dirt_road` (a dirt road, the race track, the hill track, the haul road): gravel
// and dirt the most, a little on grass and sand, none on asphalt, paving or snow.
inline float loose_of(int surf, bool dirt_road) {
    if (dirt_road) return 1.0f;
    switch (surf) {
    case 1: return 0.22f;
    case 2: return 0.25f;
    case 4: return 0.90f;
    default: return 0.0f;
    }
}

// ---- THE WHEEL ---------------------------------------------------------------------------------------------------------
struct Wheel {
    bool      contact = false;
    glm::vec3 centre{0.0f};                     // the wheel's middle (world)
    glm::vec3 fw{0.0f, 0.0f, -1.0f};            // the wheel's forward along the ground
    glm::vec3 up{0.0f, 1.0f, 0.0f};
    glm::vec3 out{1.0f, 0.0f, 0.0f};            // the axle, away from the car
    glm::vec3 vel{0.0f};                        // the wheel's velocity over the ground
    float     tread = 0.0f;                     // spin x radius, signed: + turning forwards
    float     radius = 0.4f, width = 0.26f;
    float     load = 1.0f;                      // its share of its static load
    float     loose = 0.0f;                     // the ground's looseness 0..1 (car_smoke.h ground_dust)
    float     wet = 0.0f;
};

// The tyre's surface over the ground at the contact patch: nothing while it rolls; -fw x (spin - speed) under a wheel that
// spins; the car's own velocity under a locked one; the sideways part in a slide.
inline glm::vec3 slip_velocity(const Wheel& w) {
    const glm::vec3 s = w.vel - w.fw * w.tread;
    return s - w.up * glm::dot(s, w.up);
}
// How much faster the tread goes than the road in the wheel's own direction of turning (m/s, >= 0): the spin of a driven wheel
// that has lost its grip. A locked wheel has none - what slides there is the car.
inline float spin_slip(const Wheel& w) {
    const float dir = w.tread < 0.0f ? -1.0f : 1.0f;
    return std::max(std::abs(w.tread) - std::max(glm::dot(w.vel, w.fw) * dir, 0.0f), 0.0f);
}
// The point of the tyre's surface `theta` past the patch on the side where the tread LEAVES the ground (behind a wheel that
// turns forwards), relative to the wheel's middle, and that point's velocity relative to the car.
inline glm::vec3 tread_point(const Wheel& w, float theta, float r) {
    const float side = w.tread < 0.0f ? -1.0f : 1.0f;
    return -w.up * (std::cos(theta) * r) - w.fw * (side * std::sin(theta) * r);
}
inline glm::vec3 tread_velocity(const Wheel& w, float theta) {
    return -w.fw * (w.tread * std::cos(theta)) + w.up * (std::abs(w.tread) * std::sin(theta));
}

struct Emission {
    float rate = 0.0f;          // stones a second
    float carry = 0.0f;         // the share carried up into the arch
    float spin = 0.0f;          // 0 the stones come of rolling or of being shoved .. 1 of a spinning wheel (the rooster tail)
    float slip = 0.0f;          // the slide's speed past what a gripping tyre creeps (m/s)
};
inline Emission emission(const Wheel& w) {
    Emission e;
    if (!w.contact || w.loose <= 0.0f) return e;
    const glm::vec3 s = slip_velocity(w);
    const float s_long = glm::dot(s, w.fw);
    const float s_lat = glm::length(s - w.fw * s_long);
    const float a = std::max(std::abs(s_long) - 0.6f, 0.0f), b = std::max(s_lat - 0.9f, 0.0f);     // (a tyre that grips creeps this much)
    e.slip = std::sqrt(a * a + b * b);
    const float v_long = std::abs(glm::dot(w.vel, w.fw));
    const float roll = glm::smoothstep(2.0f, 22.0f, v_long);
    const float slide = std::min(e.slip / 10.0f, 1.6f);
    // (damp ground holds its stones: 40 % at soaked; a light wheel digs less)
    const float keep = glm::clamp(w.loose, 0.0f, 1.0f) * (1.0f - 0.6f * glm::clamp(w.wet, 0.0f, 1.0f)) * glm::clamp(w.load, 0.3f, 1.8f);
    const float r_roll = kRollRate * roll, r_slide = kSlipRate * slide;
    e.rate = (r_roll + r_slide) * keep;
    if (e.rate <= 0.0f) return e;
    // (the rooster tail's share: the slide that is the wheel turning faster than the road, s_long < 0 for a wheel going forwards)
    const float back = spin_slip(w);
    e.spin = r_slide > 0.0f ? glm::clamp(back / std::max(e.slip + 0.6f, 1e-3f), 0.0f, 1.0f) * (r_slide / (r_roll + r_slide)) : 0.0f;
    // (a rolling tread carries more of what it picks up; a locked wheel carries nothing round)
    const float turning = glm::smoothstep(0.5f, 3.0f, std::abs(w.tread));
    e.carry = turning * (0.42f * r_roll + 0.16f * r_slide) / (r_roll + r_slide);
    return e;
}

// ---- THE LAUNCH ---------------------------------------------------------------------------------------------------------
struct Launch {
    glm::vec3 pos{0.0f};        // thrown: world; carried: in the wheel's frame (x forward, y up, z out) from its middle
    glm::vec3 vel{0.0f};        // thrown: over the ground; carried: relative to the car, same frame
    bool      carried = false;
    float     theta = 0.0f;     // where it left the tread, past the patch (rad)
};
// u[0..5]: uniform numbers (the angle, the grip, across the tread, the side scatter, the kick, the speed scatter).
inline Launch launch(const Wheel& w, const Emission& e, bool carried, float size, const float u[6]) {
    Launch L;
    L.carried = carried;
    const float r = w.radius + 0.5f * size;
    const float across = (u[2] - 0.5f) * w.width * 0.9f;
    if (carried) {
        // (stuck in the tread to between 55 and 150 degrees past the patch - up the back of the wheel and over; it leaves at
        //  most of the tread's speed)
        L.theta = glm::radians(55.0f + 95.0f * u[0]);
        const float k = 0.55f + 0.40f * u[1];
        const glm::vec3 p = tread_point(w, L.theta, r + 0.004f), v = tread_velocity(w, L.theta) * k;
        L.pos = glm::vec3(glm::dot(p, w.fw), glm::dot(p, w.up), across);
        L.vel = glm::vec3(glm::dot(v, w.fw), glm::dot(v, w.up), (u[3] - 0.5f) * 0.25f * std::abs(w.tread));
        return L;
    }
    // (thrown clear: it leaves the tread 4 - 20 degrees past the patch under a rolling wheel, 10 - 44 under a spinning one)
    const float lo = glm::mix(4.0f, 10.0f, e.spin), hi = glm::mix(20.0f, 44.0f, e.spin);
    L.theta = glm::radians(lo + (hi - lo) * u[0]);
    const float k = 0.50f + 0.45f * u[1];           // (how well the tread held it)
    // (what the tyre shoves along - a locked wheel, a slide: the slip that is not the wheel's own spin - goes with the tyre,
    //  at most of its speed: a sheet of stones that travels beside the sliding car and is kicked up a little)
    const glm::vec3 s = slip_velocity(w);
    const glm::vec3 shove = s + w.fw * ((w.tread < 0.0f ? -1.0f : 1.0f) * spin_slip(w));
    const float shove_len = glm::length(shove);
    // (the rest is the tread's: a stone is not glued on - the faster the tread, the less of its speed it gets, never much
    //  over kThrowMax)
    const glm::vec3 v_tread = w.vel + tread_velocity(w, L.theta) - shove;
    const float vt = glm::length(v_tread);
    L.vel = (shove * 0.9f + v_tread * (vt > 1e-3f ? kThrowMax * std::tanh(vt / kThrowMax) / vt : 1.0f)) * k;
    L.vel += w.up * ((0.15f + 0.30f * u[4]) * std::min(shove_len, kThrowMax));
    // (scatter: a fan to the sides by the speed - wide behind a spinning wheel -, a little more outward: the tread squeezes
    //  stones out from under the car)
    const float sp = glm::length(L.vel);
    L.vel += w.out * ((u[3] - 0.5f) * glm::mix(0.34f, 0.90f, e.spin) * sp + glm::mix(0.05f, 0.22f, e.spin) * sp);
    L.vel *= 0.9f + 0.2f * u[5];
    // PINCHED OUT (a rolling wheel only): a stone caught under the tread's edge is shot out to the side, and it has the
    // car's own speed along the road - it skips along beside the car instead of being left where it lay. A third of
    // a rolling wheel's stones: what is seen of a steady drive on gravel, from behind the car.
    if (u[4] < kPinchShare * (1.0f - e.spin) && shove_len < 1.5f) {
        const float v = glm::length(w.vel);
        L.vel += w.vel * (0.55f + 0.35f * u[1]) + w.out * std::min((0.12f + 0.25f * u[3]) * v, 5.0f) + w.up * std::min(0.05f * v, 1.2f);
    }
    L.pos = w.centre + tread_point(w, L.theta, r) + w.out * across;
    if (shove_len > 0.5f) L.pos += shove * (0.5f * w.radius * (1.0f - e.spin) / shove_len) * u[4];     // (at the tyre's leading edge)
    return L;
}

// ---- IN THE ARCH --------------------------------------------------------------------------------------------------------
// The wheel's frame: x forward, y up, z out along the axle, the origin the wheel's middle.
struct Arch {
    float r_tyre = 0.40f;       // the tyre
    float r_liner = 0.50f;      // the liner: a half cylinder over the wheel
    float half_w = 0.13f;       // half the tyre's width
    float inner = 0.22f;        // the body's side, inboard of the wheel's middle
    float y_open = -0.10f;      // the liner ends this far (m) below the wheel's middle; under it the arch is open
};
inline Arch arch_of(float radius, float width) {
    Arch A;
    A.r_tyre = radius; A.r_liner = radius + std::max(0.22f * radius, 0.07f);
    A.half_w = 0.5f * width; A.inner = 0.5f * width + 0.07f; A.y_open = -0.25f * radius;
    return A;
}
struct ArchHit {
    bool  liner = false, tyre = false, side = false;
    bool  out = false;          // it has left the arch (below, ahead, behind or outboard)
    float speed = 0.0f;         // the hardest blow's speed along the normal (m/s)
};
// One step of a stone in the arch. `tread`: the tyre's surface speed (+ forwards), `acc`: gravity less the car's own
// acceleration, in the wheel's frame; `jit` (-1..1, a random number): no blow is square - each sends the stone a little
// along the axle too, so it works its way out to the side; `e`: the liner's restitution.
inline ArchHit arch_step(const Arch& A, glm::vec3& p, glm::vec3& v, float size, float tread, glm::vec3 acc, float dt, float jit = 0.0f, float e = 0.35f) {
    ArchHit h;
    v += acc * dt;
    p += v * dt;
    const float hs = 0.5f * size;
    float r = std::sqrt(p.x * p.x + p.y * p.y);
    if (r > 1e-4f) {
        const glm::vec2 o(p.x / r, p.y / r);
        // THE TYRE: its surface moves - the top forwards, the bottom backwards - and it is rubber: a blow drags the
        // stone along with it
        if (r < A.r_tyre + hs && std::abs(p.z) < A.half_w + hs) {
            const glm::vec2 surf = glm::vec2(o.y, -o.x) * tread;
            glm::vec2 u = glm::vec2(v.x, v.y) - surf;
            const float un = glm::dot(u, o);
            if (un < 0.0f) {
                u -= o * ((1.0f + 0.30f) * un);
                // (rubber grips: friction by the blow, mu 0.9 - a stone that only lies on it is carried off gently)
                const glm::vec2 ut = u - o * glm::dot(u, o);
                const float tl = glm::length(ut);
                if (tl > 1e-5f) u -= ut * (std::min(0.9f * 1.3f * -un, tl) / tl);
                h.tyre = true; h.speed = std::max(h.speed, -un);
            }
            v.x = u.x + surf.x; v.y = u.y + surf.y;
            p.x = o.x * (A.r_tyre + hs); p.y = o.y * (A.r_tyre + hs);
            r = A.r_tyre + hs;
        }
        // THE LINER: over the wheel, down to y_open on both sides
        if (r > A.r_liner - hs && p.y > A.y_open) {
            const float vo = v.x * o.x + v.y * o.y;
            if (vo > 0.0f) {
                v.x -= o.x * ((1.0f + e) * vo); v.y -= o.y * ((1.0f + e) * vo);
                const glm::vec2 vt = glm::vec2(v.x, v.y) - o * (v.x * o.x + v.y * o.y);
                const float tl = glm::length(vt);
                const float take = tl > 1e-5f ? std::min(0.4f * (1.0f + e) * vo, tl) / tl : 0.0f;
                v.x -= vt.x * take; v.y -= vt.y * take;
                h.liner = true; h.speed = std::max(h.speed, vo);
            }
            p.x = o.x * (A.r_liner - hs); p.y = o.y * (A.r_liner - hs);
        }
    }
    if (h.tyre || h.liner) v.z += jit * 0.3f * h.speed;
    // THE BODY'S SIDE, inboard
    if (p.z < -A.inner + hs) {
        if (v.z < 0.0f) { h.side = true; h.speed = std::max(h.speed, -v.z); v.z = -0.3f * v.z; }
        p.z = -A.inner + hs;
    }
    // OUT: under the liner's rim and clear of the tyre, or past the tyre's outer face
    if (p.z > A.half_w + 0.05f) h.out = true;
    if (p.y <= A.y_open && (std::sqrt(p.x * p.x + p.y * p.y) >= A.r_tyre + hs - 1e-4f || std::abs(p.z) >= A.half_w + hs)) h.out = true;
    return h;
}

// ---- FREE FLIGHT, THE GROUND ---------------------------------------------------------------------------------------------
// Air drag of a stone `size` across: a = -k |v| v (k per metre). A sphere of rock: 3/4 x (air / rock density) x Cd / d.
inline float drag_k(float size) { return 0.75f * (1.2f / 2600.0f) * 0.5f / std::max(size, 0.003f); }
inline void fly(glm::vec3& p, glm::vec3& v, float size, glm::vec3 wind, float dt) {
    const glm::vec3 rel = v - wind;
    // (the drag taken implicitly: stable at any step)
    const float k = drag_k(size) * glm::length(rel) * dt;
    v = wind + rel / (1.0f + k);
    v.y -= kG * dt;
    p += v * dt;
}

struct Ground { float e = 0.4f, mu = 0.55f, roll = 0.5f; };       // restitution, friction in a bounce, rolling resistance (x g)
// By the car's ground kind (jeep.cpp: 0 road / paving, 1 grass, 2 sand, 3 snow, 4 rock and scree) and `dirt_road`.
inline Ground ground_of(int surf, bool dirt_road) {
    if (dirt_road) return { 0.45f, 0.50f, 0.45f };
    switch (surf) {
    case 1: return { 0.15f, 0.80f, 1.20f };      // (grass: it swallows a stone)
    case 2: return { 0.08f, 0.90f, 1.50f };      // (sand)
    case 3: return { 0.05f, 0.90f, 1.80f };      // (snow)
    case 4: return { 0.52f, 0.45f, 0.40f };      // (rock, scree: it skips on)
    default: return { 0.50f, 0.40f, 0.30f };     // (a road, paving)
    }
}
struct Bounce { float speed = 0.0f; bool rest = false; };     // the speed it struck at (along the normal); it stays down
// A stone going into the ground's plane (unit normal n): the normal part comes back times e, Coulomb friction takes
// mu x the normal impulse from the part along the ground (at most 70 % of it: it rolls on). Returns rest when the
// rebound is too small to see.
inline Bounce bounce(glm::vec3& v, glm::vec3 n, const Ground& g) {
    Bounce b;
    const float vn = glm::dot(v, n);
    if (vn >= 0.0f) return b;
    b.speed = -vn;
    glm::vec3 vt = v - n * vn;
    const float tl = glm::length(vt);
    const float take = std::min(g.mu * (1.0f + g.e) * b.speed, 0.7f * tl);
    if (tl > 1e-5f) vt *= (tl - take) / tl;
    const float up = g.e * b.speed;
    b.rest = up < 0.35f;
    v = vt + n * (b.rest ? 0.0f : up);
    return b;
}
// Rolling along the ground's plane: the slope pulls, the rolling resistance brakes. True when it has stopped.
inline bool roll_step(glm::vec3& p, glm::vec3& v, glm::vec3 n, const Ground& g, float dt) {
    const glm::vec3 grav(0.0f, -kG, 0.0f);
    v -= n * glm::dot(v, n);
    v += (grav - n * glm::dot(grav, n)) * dt;
    const float sp = glm::length(v), brake = g.roll * kG * std::max(n.y, 0.0f) * dt;
    if (sp <= brake) { v = glm::vec3(0.0f); return true; }
    v *= (sp - brake) / sp;
    p += v * dt;
    return false;
}

// A box turned about any axes (a car's body): `p`, `v` in the box's own frame, its middle the origin. Inside: pushed out
// through the nearest face and thrown back off it. True on a hit.
inline bool box_bounce(glm::vec3& p, glm::vec3& v, glm::vec3 half, float e = 0.3f) {
    const glm::vec3 d = half - glm::abs(p);
    if (d.x <= 0.0f || d.y <= 0.0f || d.z <= 0.0f) return false;
    const int a = d.x < d.y ? (d.x < d.z ? 0 : 2) : (d.y < d.z ? 1 : 2);
    const float sgn = p[a] < 0.0f ? -1.0f : 1.0f;
    p[a] = sgn * half[a];
    if (v[a] * sgn < 0.0f) v[a] = -e * v[a];
    v *= 0.8f;
    return true;
}

}  // namespace vibe::pebbles
