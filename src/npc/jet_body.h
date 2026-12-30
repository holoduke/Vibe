#pragma once
// A SMALL JET AS A BODY WITH WEIGHT (2026-12-30; no engine types; tests/test_charter.cpp)
//
// The charter's aircraft (npc/charter.h; the GH-08 of tools/airfield/make_regional.py) take off and land by their forces: the wing's
// lift grows with the square of the speed and takes the weight off the wheels bit by bit; the legs are springs with oil in them that
// give at the touch and stretch as it leaves; the wheels are spun up by the runway, the brakes push the nose down, the flaps and the
// spoilers do what they are for, the fans need seconds to come up. Nothing here says "now it is in the air".
//
// Six degrees of freedom, a step of 1/240 s. The model's frame: x to its right, y up, -z ahead; its origin lies on the ground under it,
// as the model file has it. `Want` is what a hand (npc/charter.cpp's pilot) asks for; the surfaces, the legs and the fans get there at
// a pace of their own. On the taxiways (`guide`) the way over the ground is given and only the body on its springs is worked out.
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <functional>

namespace vibe::npc {

struct JetGround { float y = 0; glm::vec3 up{0, 1, 0}; float wet = 0; };       // the paving under a wheel

class JetBody {
public:
    // The GH-08: measures from make_regional.py, weights and wing as a jet of that size has them.
    static constexpr float kMass = 7600.f, kArea = 35.f, kChord = 2.45f, kSpan = 17.f;
    static constexpr float kThrust = 36000.f;                          // N, both fans, standing
    static constexpr glm::vec3 kCg{0.f, 1.92f, 1.10f};                 // in the model
    static constexpr float kNoseZ = -5.39f, kMainZ = 1.72f, kMainX = 1.87f;
    static constexpr float kBase = kMainZ - kNoseZ;                    // from axle to axle
    static constexpr float kWheelR[3] = {.225f, .34f, .34f};
    static constexpr float kHang[3] = {.10f, .19f, .19f};              // m a leg hangs lower in the air than it stands
    static constexpr float kStep = 1.f / 240.f;

    struct Leg {
        float squat = 0, rate = 0;       // m from fully out; m/s
        float load = 0;                  // N
        float spin = 0, turned = 0;      // the wheel: rad/s, and how far round it is
        float slip = 0;                  // m/s the tyre rubs over the runway (what smokes)
        bool  down = false;
        glm::vec3 at{0};                 // where it touches
    };
    struct Want {                        // -1 .. 1 or 0 .. 1
        float elevator = 0, aileron = 0, rudder = 0, steer = 0;      // steer: rad, the nose wheel, to the right
        float throttle = 0, reverse = 0, brake = 0, flap = 0, spoiler = 0, gear = 1;
        bool  engine[2] = {true, true};      // left, right: running
    };

    // --- the state ---
    glm::dvec3 cg{0};
    glm::vec3  vel{0};
    glm::quat  turn{1, 0, 0, 0};         // the model's axes in the world
    glm::vec3  spin{0};                  // rad/s about the model's axes
    Leg   leg[3];                        // nose, left, right
    Want  want;
    float elevator = 0, aileron = 0, rudder = 0, steer = 0, flap = 0, spoiler = 0, gear = 1, reverse = 0, brake = 0;
    float n1[2] = {0, 0};                // the fans, of full speed: left, right
    float alpha = 0, beta = 0, airspeed = 0, lift = 0;      // rad, rad, m/s, N: of the last step
    glm::vec3 push{0};                   // m/s2 as somebody in it feels them, in the model's axes, without his weight (smoothed)

    // --- how it stands ---
    void  place(glm::dvec3 origin, float yaw, const JetGround& g);      // at rest on its wheels there
    glm::vec3 axis(glm::vec3 v) const { return turn * v; }
    glm::vec3 world(glm::vec3 model) const { return glm::vec3(cg) + turn * (model - kCg); }
    glm::vec3 origin() const { return world(glm::vec3(0)); }
    glm::vec3 speed_at(glm::vec3 model) const { return vel + turn * glm::cross(spin, model - kCg); }
    float yaw() const;                   // 0 looks north (-z), growing to the right (east)
    float pitch() const;                 // nose up
    float roll() const;                  // right wing down
    float ground_speed() const { return glm::length(glm::vec2(vel.x, vel.z)); }
    int   wheels_down() const { return leg[0].down + leg[1].down + leg[2].down; }
    bool  flying() const { return !leg[0].down && !leg[1].down && !leg[2].down; }
    float height(const JetGround& g) const { return float(cg.y) - kCg.y - g.y; }      // of the origin over the ground, level

    using Ground = std::function<JetGround(float x, float z)>;
    // One step of kStep: free, by its forces.
    void step(const Ground& ground, glm::vec3 wind);
    // One step on the ground along a given way: the main wheels' middle at `mains`, looking to `yaw`, going `v` (m/s, backwards below 0),
    // changing speed by `accel` and turning by `rate` rad/s. The body heaves, dips and leans on its legs by itself.
    void guide(const Ground& ground, glm::dvec2 mains, float yaw, float v, float accel, float rate);

    // The wing: lift and drag coefficients at an angle, near the ground (`h`: the wing's height over it), as the flaps stand.
    float lift_of(float a) const;
    float drag_of(float cl, float h) const;
    float thrust() const;                // N, ahead (below 0: reversed)
    static constexpr float kIdle = .235f;
    static float fan(float throttle) { return kIdle + (1.f - kIdle) * throttle; }

private:
    void  hands(float h);                // surfaces, legs, fans on their way to `want`
    float leg_force(int i, float squat, float rate) const;
    glm::vec3 last_vel_{0};
};

}  // namespace vibe::npc
