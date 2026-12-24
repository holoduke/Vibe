#pragma once

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>

namespace vibe::game::parachute {

// Only with height to use it (2026-12-24, the owner: "we see deploy when we jump a bit high"): a double jump rises 2.9 m
// and comes down at 12 m/s, a jump down a hillside has 4 - 8 m under it. A cliff's edge permits an early pull.
inline bool falling(float vertical_speed, float clearance, bool grounded, bool swimming, bool vaulting) {
    return !grounded && !swimming && !vaulting && vertical_speed < -2.f &&
           clearance > (vertical_speed < -9.f ? 8.f : 12.f);
}

// Shared by the character, risers and pack. The hands pull the two
// toggles relative to the shoulders as the harness swings.
struct Harness {
    glm::vec3 origin, right, up, forward;
    glm::vec3 grip(int side, float brake, float front) const {
        return origin + right * (side ? .34f : -.34f)
             + up * (.54f - .51f*brake) + forward * (.24f + .08f*front);
    }
};

struct Suspension {
    glm::vec3 origin, span, lift, nose;
    glm::vec3 world(glm::vec3 p) const {
        return origin + span*p.x + lift*p.y + nose*p.z;
    }
    glm::vec3 local(glm::vec3 p) const {
        const auto d = p-origin;
        return {glm::dot(d,span),glm::dot(d,lift),glm::dot(d,nose)};
    }
};

struct Flight {
    bool active = false;
    bool released = false;
    void release() {
        active = false;
        released = true;
    }
    bool may_open(float vy,float height,bool ground,bool swimming,bool vault) const {
        return !active && (falling(vy,height,ground,swimming,vault) ||
               (released && !ground && !swimming && !vault && height>.3f));
    }
    float age = 0, heading = 0, bank = 0, bank_rate = 0, pitch = 0, pitch_rate = 0;
    float left = 0, right = 0, front = 0, flare = 0;
    float lines = 0, fill = 0, airspeed = 0;
    float swing = 0, swing_rate = 0, lean = 0, lean_rate = 0;

    void deploy(float yaw) {
        *this = Flight{};
        active = true;
        heading = yaw;
    }

    glm::vec3 forward() const { return {std::sin(heading), 0, -std::cos(heading)}; }
    glm::vec3 lateral() const { return {std::cos(heading), 0, std::sin(heading)}; }
    Harness harness(glm::vec3 eye) const {
        const auto f = forward(), r = lateral();
        const glm::vec3 up(0,1,0);
        const auto axis = up*std::cos(swing) + r*std::sin(swing);
        return {eye - up*.29f - f*.11f, r*std::cos(swing) - up*std::sin(swing),
                axis*std::cos(lean) - f*std::sin(lean), f*std::cos(lean) + axis*std::sin(lean)};
    }

    Suspension suspension(glm::vec3 eye) const {
        const glm::vec3 up(0,1,0), f = forward(), r = lateral();
        const float sn = std::sin(bank), cs = std::cos(bank);
        const auto normal = r*sn + up*cs;
        const float tilt = .4f * pitch;
        return {harness(eye).origin, r*cs - up*sn, normal*std::cos(tilt) + f*std::sin(tilt),
                f*std::cos(tilt) - normal*std::sin(tilt)};
    }

    // Fixed step (120 Hz). The caller owns position, collision and touchdown.
    // Forward stick pulls both front risers. A turn shortens one brake line
    // and lets the opposite one out, even while holding both brakes.
    void step(glm::vec3& velocity, glm::vec3 wind, float turn, float drive, float gravity, float dt) {
        if (!active) return;
        age += dt;
        turn = std::clamp(turn, -1.f, 1.f);
        drive = std::clamp(drive, -1.f, 1.f);
        const float brake = std::max(-drive, 0.f);
        const float old = std::min(left, right);
        const float response = 1.f - std::exp(-dt * 9.f);
        left += (std::clamp(brake - turn, 0.f, 1.f) - left) * response;
        right += (std::clamp(brake + turn, 0.f, 1.f) - right) * response;
        front += (std::max(drive, 0.f) - front) * response;
        const float both = std::min(left, right), diff = right - left;
        const glm::vec3 air = velocity - wind;
        airspeed = glm::length(air);

        // A deployment bag extends first. The cell mouths then pressurise
        // faster in a fast fall. Keep real momentum through line stretch.
        lines = glm::smoothstep(0.f, .37f, age);
        const float intake = std::clamp(.82f + airspeed * .025f, .9f, 1.8f);
        fill = std::min(1.f, fill + dt * lines * intake);
        const float load = glm::smoothstep(.02f, .94f, fill);
        const float flying = glm::smoothstep(.38f, 1.f, fill) * (1.f - glm::smoothstep(16.f, 26.f, airspeed));
        const float target_roll = diff * (.68f + .11f * front) * flying;
        bank_rate += ((target_roll - bank) * 14.f - bank_rate * 5.3f) * dt;
        bank += bank_rate * dt;
        heading += dt * (9.81f * std::tan(bank) / std::clamp(airspeed, 8.f, 19.f) + .16f * diff * flying);
        const auto f = forward(), r = lateral();
        const float u = glm::dot(air, f), slip = glm::dot(air, r), v = air.y;
        const float speed = std::sqrt(u*u + v*v);

        // The extra lift of a flare consumes forward speed. A held brake
        // settles into slow flight. Pulling again without airspeed gives
        // no fresh lift. Pitch lags the change in suspension load.
        flare = std::clamp(flare * std::exp(-dt * 2.4f) + (both - old) * glm::smoothstep(6.f, 12.f, u), 0.f, 1.f);
        const float target_pitch = flying * (.11f * front - .12f * both - .24f * flare)
                                 + .31f * (load - flying);
        pitch_rate += ((target_pitch - pitch) * 20.f - pitch_rate * 5.f) * dt;
        pitch += pitch_rate * dt;

        // Reduced lift and drag coefficients include area, density and
        // suspended mass. Lift is perpendicular to relative airflow, so
        // it cannot supply energy. Banking trades support for lateral force.
        const float drag = (.022f + .052f * both + .012f * std::abs(diff) - .004f * front) * speed;
        const float lift = (.067f + .042f * both + .085f * flare - .027f * front)
                         * speed * glm::smoothstep(-2.f, 5.f, u + 2.6f);
        const glm::vec3 up(0, 1, 0);
        const glm::vec3 chord = f * u + up * v;
        glm::vec3 force = (-f * v + up * u) * (lift * std::cos(bank)) - chord * drag;
        // In a steep descent the underside catches the flow directly.
        const float sink = std::max(-v - 4.f - 3.f * front, 0.f);
        force += up * (.19f * sink * sink);
        force += r * (lift * u * std::sin(bank) - slip * (2.1f + .1f * std::abs(slip)));
        // A reefed canopy catches the fall before it starts gliding.
        const glm::vec3 opening = -air * (.12f * airspeed);
        force = glm::mix(opening, force, flying);
        force *= load * std::min(1.f, 49.f / std::max(.01f, glm::length(force)));
        // Pendulum below the riser attachments. The opening impulse and
        // a flare carry the pilot's legs forward relative to the canopy.
        const float lean_goal = load*.105f + std::clamp(-glm::dot(force,f)*.021f,-.15f,.38f)
                              + .17f * (load - flying) + .18f * flare;
        lean_rate += ((lean_goal - lean)*22.f - 4.1f*lean_rate) * dt;
        lean += lean_rate * dt;
        swing_rate += ((bank*.66f - swing)*21.f - 4.4f*swing_rate) * dt;
        swing += swing_rate * dt;
        velocity += dt * (force - up * glm::mix(gravity, 9.81f, load));
    }
};

} // namespace vibe::game::parachute
