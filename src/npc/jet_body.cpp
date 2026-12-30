#include "npc/jet_body.h"
#include <algorithm>
#include <cmath>

namespace vibe::npc {
namespace {
constexpr float kG = 9.81f, kAir = 1.20f;
// Inertia about its own axes (pitch, yaw, roll).
constexpr glm::vec3 kInertia{39000.f, 56000.f, 21000.f};
float toward(float x, float to, float by) { return x < to ? std::min(to, x + by) : std::max(to, x - by); }
float soft(float x, float a, float b) { const float t = std::clamp((x - a) / (b - a), 0.f, 1.f); return t * t * (3.f - 2.f * t); }
}

float JetBody::yaw() const { const glm::vec3 f = turn * glm::vec3(0, 0, -1); return std::atan2(f.x, -f.z); }
float JetBody::pitch() const { return std::asin(std::clamp((turn * glm::vec3(0, 0, -1)).y, -1.f, 1.f)); }
float JetBody::roll() const {
    const glm::vec3 f = turn * glm::vec3(0, 0, -1), r = turn * glm::vec3(1, 0, 0);
    const glm::vec3 level = glm::normalize(glm::cross(f, glm::vec3(0, 1, 0)));
    return std::atan2(-r.y, glm::dot(r, level));
}

void JetBody::place(glm::dvec3 origin, float y, const JetGround& g) {
    turn = glm::angleAxis(-y, glm::vec3(0, 1, 0));
    vel = spin = last_vel_ = push = glm::vec3(0);
    cg = origin + glm::dvec3(turn * kCg);
    cg.y = double(g.y) + kCg.y;
    elevator = aileron = rudder = steer = spoiler = reverse = 0; gear = 1; brake = 1;
    for (int i = 0; i < 3; ++i) { leg[i] = {}; leg[i].squat = kHang[i]; leg[i].down = true; }
    // (its own weight on its springs: a second of standing)
    for (int i = 0; i < 480; ++i) guide([&](float, float) { return g; }, glm::dvec2(world({0, 0, kMainZ}).x, world({0, 0, kMainZ}).z), y, 0, 0, 0);
}

// Straight up to where the flow lets go, then a soft stall.
float JetBody::lift_of(float a) const {
    const float cl = .22f + 5.1f * a + .50f * flap - .48f * spoiler * (.4f + .6f * flap);
    const float top = 1.42f + .42f * flap;
    return cl < top - .2f ? std::max(cl, -1.f) : top - .2f + .2f * std::tanh((cl - top + .2f) / .2f) * (cl > top + .8f ? .8f : 1.f);
}
float JetBody::drag_of(float cl, float h) const {
    const float hb = std::max(.02f, h / kSpan), near_ground = 256.f * hb * hb / (1.f + 256.f * hb * hb);      // (the cushion between wing and runway)
    return .023f + .019f * gear + .052f * flap * flap + .012f * flap + .075f * spoiler + .049f * cl * cl * near_ground;
}
float JetBody::thrust() const {
    float t = 0;
    for (float n : n1) { const float u = std::clamp((n - .20f) / .80f, 0.f, 1.f); t += .5f * kThrust * u * (.35f + .65f * u); }
    return t * (1.f - std::min(airspeed, 200.f) / 460.f) * (1.f - 1.42f * reverse);
}

void JetBody::hands(float h) {
    elevator = toward(elevator, std::clamp(want.elevator, -1.f, 1.f), 3.2f * h);
    aileron = toward(aileron, std::clamp(want.aileron, -1.f, 1.f), 3.6f * h);
    rudder = toward(rudder, std::clamp(want.rudder, -1.f, 1.f), 2.8f * h);
    steer = toward(steer, std::clamp(want.steer, -1.1f, 1.1f), .8f * h);
    flap = toward(flap, want.flap, h / 9.f);
    spoiler = toward(spoiler, want.spoiler, h / (want.spoiler > spoiler ? .8f : 1.6f));
    gear = toward(gear, want.gear, h / 6.5f);
    reverse = toward(reverse, want.reverse, h / 1.3f);
    brake = toward(brake, want.brake, 1.4f * h);
    for (int i = 0; i < 2; ++i) {
        const float to = want.engine[i] ? fan(want.throttle) * (i ? 1.002f : .998f) : 0.f;
        const float tau = to <= 0.f ? 2.6f : n1[i] < .9f * kIdle ? 2.4f : to > n1[i] ? 1.15f + 1.2f * (1.f - soft(n1[i], .24f, .6f)) : 1.5f;      // (slow out of idle, quicker once it turns)
        n1[i] += (to - n1[i]) * (1.f - std::exp(-h / tau));
    }
}

// Gas over oil: soft at first, stiff at the end; the oil brakes the way out harder than the way in.
float JetBody::leg_force(int i, float s, float r) const {
    if (s <= 0.f) return 0.f;
    constexpr float nose = (kMainZ - kCg.z) / kBase;
    const float stand = kMass * kG * (i ? .5f * (1.f - nose) : nose);          // what it carries at rest, at kHang: it stands level then
    const float u = s / kHang[i];
    const float spring = stand * (u < 1.f ? .55f * u + .45f * u * u : 1.f + 1.45f * (u - 1.f) + 1.6f * (u - 1.f) * (u - 1.f));
    const float oil = stand / kHang[i] * (r > 0.f ? .085f : .15f) * r;
    return std::max(0.f, spring + oil);
}

void JetBody::step(const Ground& ground, glm::vec3 wind) {
    const float h = kStep;
    hands(h);
    const glm::quat inv = glm::conjugate(turn);
    const glm::vec3 air = inv * (vel - wind);
    airspeed = glm::length(air);
    glm::vec3 force(0), torque(0);       // in the model's axes, about the centre of gravity
    const auto add = [&](glm::vec3 f, glm::vec3 at) { force += f; torque += glm::cross(at - kCg, f); };

    const JetGround under = ground(float(cg.x), float(cg.z));
    const float wing_h = float(cg.y) - under.y - .3f;
    if (airspeed > 1.f) {
        alpha = std::atan2(-air.y, -air.z); beta = std::asin(std::clamp(air.x / airspeed, -1.f, 1.f));
        const float q = .5f * kAir * airspeed * airspeed, qs = q * kArea;
        const float cl = lift_of(alpha), cd = drag_of(cl, wing_h);
        const glm::vec3 along = air / airspeed;
        const glm::vec3 up = glm::normalize(glm::cross(glm::vec3(1, 0, 0), along));
        lift = qs * cl;
        force += up * lift - along * (qs * cd) + glm::vec3(-.62f * beta * qs, 0, 0);
        const float c = .5f * kChord / airspeed, b = .5f * kSpan / airspeed;
        const float p = -spin.z, r = -spin.y;        // roll to the right, nose to the right
        // The pitching moment about the centre of gravity: it wants the nose into the wind; the flaps push it down a little.
        const float cm = .055f - .95f * alpha - .035f * flap + .03f * spoiler - 21.f * c * spin.x + .52f * elevator;
        const float cr = -.075f * beta - .47f * b * p + .07f * b * r + .062f * aileron;
        const float cn = .088f * beta - .19f * b * r - .02f * b * p + .052f * rudder;
        torque += glm::vec3(qs * kChord * cm, -qs * kSpan * cn, -qs * kSpan * cr);
    } else { alpha = beta = lift = 0; }
    add({0, 0, -thrust()}, {0, 2.30f, 4.7f});        // (the fans sit a little over the middle; canted up so they hardly pitch it)

    // The legs. A wheel's place fully out, how far the ground pushes it in, what that gives; and the tyre's grip along and across.
    const glm::vec3 g_model = inv * glm::vec3(0, -1, 0);
    for (int i = 0; i < 3; ++i) {
        Leg& L = leg[i];
        const float x = i == 0 ? 0.f : i == 1 ? -kMainX : kMainX;
        const glm::vec3 out{x, -kHang[i], i ? kMainZ : kNoseZ};
        const glm::vec3 w = world(out);
        const JetGround g = ground(w.x, w.z);
        const float deep = gear > .98f ? (g.y - w.y) * g.up.y : -1.f;
        const float was = L.squat;
        L.down = deep > 0.f;
        L.squat = std::clamp(deep, 0.f, 2.4f * kHang[i]);
        L.rate = (L.squat - was) / h;
        L.slip = 0; L.load = 0;
        if (!L.down) { L.squat = 0; L.spin *= std::exp(-h / 9.f); L.turned += L.spin * h; continue; }
        const glm::vec3 at = out + glm::vec3(0, L.squat, 0);
        L.at = world(at);
        const glm::vec3 v = speed_at(at);
        const float sink = -glm::dot(v, g.up);
        L.load = leg_force(i, deep, sink);
        const glm::vec3 up = inv * g.up;
        const float turn_by = i ? 0.f : steer;
        glm::vec3 ahead(std::sin(turn_by), 0, -std::cos(turn_by));
        ahead = glm::normalize(ahead - up * glm::dot(ahead, up));
        const glm::vec3 side = glm::cross(ahead, up);
        const glm::vec3 vm = inv * v;
        const float vf = glm::dot(vm, ahead), vs = glm::dot(vm, side);
        const float grip = .78f - .32f * g.wet;
        // The wheel is spun up by the runway: for a tenth of a second it rubs.
        const float rim = L.spin * kWheelR[i], slide = vf - rim;
        const float inertia = i ? 2.6f : .7f;
        float drive = std::clamp(slide * inertia / (kWheelR[i] * kWheelR[i] * h) * .5f, -grip * L.load, grip * L.load);
        L.slip = std::abs(slide);
        L.spin += drive * kWheelR[i] / inertia * h;
        L.turned += L.spin * h;
        float along = drive + (.013f + .02f * g.wet) * L.load * std::tanh(vf / .3f);
        if (i) along += brake * .42f * grip / .78f * L.load * std::tanh(vf / .05f);
        const float across = grip * L.load * std::tanh(9.f * vs / (std::abs(vf) + 1.6f));
        add(up * L.load - ahead * along - side * across, at);
    }

    const glm::vec3 acc = force / kMass;         // (without the weight: what a passenger feels)
    push += (acc - g_model * -kG - push) * (1.f - std::exp(-h / .06f));
    vel += (turn * acc + glm::vec3(0, -kG, 0)) * h;
    cg += glm::dvec3(vel) * double(h);
    const glm::vec3 gyro = glm::cross(spin, kInertia * spin);
    spin += (torque - gyro) / kInertia * h;
    const float rate = glm::length(spin);
    if (rate > 1e-7f) turn = glm::normalize(turn * glm::angleAxis(rate * h, spin / rate));
    last_vel_ = vel;
}

void JetBody::guide(const Ground& ground, glm::dvec2 mains, float to_yaw, float v, float accel, float rate) {
    const float h = kStep;
    hands(h);
    airspeed = std::abs(v); alpha = beta = lift = 0;
    // The way it goes over the ground is given; how it sits on its legs is not: height, pitch and lean are worked out.
    float p = pitch(), r = roll();
    float rise = vel.y, dp = spin.x, dr = -spin.z;
    const auto pose = [&] {
        turn = glm::angleAxis(-to_yaw, glm::vec3(0, 1, 0)) * glm::angleAxis(p, glm::vec3(1, 0, 0)) * glm::angleAxis(-r, glm::vec3(0, 0, 1));
        const glm::vec3 off = turn * (glm::vec3(0, kCg.y, kMainZ) - kCg);
        cg.x = mains.x - off.x; cg.z = mains.y - off.z;
    };
    pose();
    float up = 0, mp = 0, mr = 0;
    for (int i = 0; i < 3; ++i) {
        Leg& L = leg[i];
        const float x = i == 0 ? 0.f : i == 1 ? -kMainX : kMainX, z = i ? kMainZ : kNoseZ;
        const glm::vec3 w = world({x, -kHang[i], z});
        const JetGround g = ground(w.x, w.z);
        const float s = std::max(0.f, g.y - w.y);
        const float slope = (ground(w.x + .3f * std::sin(to_yaw), w.z - .3f * std::cos(to_yaw)).y - g.y) / .3f;
        const float sink = -(rise + dp * (kCg.z - z) - dr * x) + slope * v;
        L.down = s > 0.f; L.rate = sink; L.squat = std::min(s, 2.4f * kHang[i]);
        L.load = leg_force(i, s, sink); L.at = w + glm::vec3(0, s, 0); L.slip = 0;
        const float side = std::cos(i ? 0.f : steer);
        L.spin = (v + (i ? 0.f : 0.f) - rate * (i == 0 ? 0.f : x) * -1.f) / kWheelR[i] * side; L.turned += L.spin * h;
        up += L.load; mp += L.load * (kCg.z - z); mr += -L.load * x;
    }
    // Brakes and thrust work at the wheels and the fans, the weight sits over them: it dips and squats; a bend leans it out.
    const float arm = kCg.y;
    mp += kMass * accel * (accel > 0.f ? .45f : 1.f) * arm;
    const float outward = v * rate;                       // m/s2 to the right of a right-hand bend
    mr += -kMass * outward * arm;
    rise += (up / kMass - kG) * h;
    dp += (mp / kInertia.x - .5f * dp) * h;
    dr += (mr / kInertia.z - .5f * dr) * h;
    cg.y += double(rise * h); p += dp * h; r += dr * h;
    pose();
    vel = glm::vec3(std::sin(to_yaw) * v, rise, -std::cos(to_yaw) * v) + glm::cross(glm::vec3(0, -rate, 0), turn * (kCg - glm::vec3(0, kCg.y, kMainZ)));
    vel.y = rise;
    spin = {dp, -rate, -dr};
    push += (glm::vec3(outward, 0, -accel) - push) * (1.f - std::exp(-h / .06f));
    last_vel_ = vel;
}

}  // namespace vibe::npc
