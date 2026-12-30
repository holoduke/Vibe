#pragma once
// WHO FLIES IT (2026-12-30; no engine types; tests/test_charter.cpp)
//
// The charter's pilot: a pair of hands on npc/jet_body.h. Nothing is put anywhere: it pushes the levers and the stick, looks where
// the aircraft has got to, and corrects. From lined up on one runway to rolling slowly on the other:
//   Run-up     brakes on, the fans come up; then off the brakes, straight ahead with the pedals
//   Rotate     at the speed the wing carries, the nose up by 3 degrees a second; the wheels leave when they leave
//   Way        along a line through the air (AirWay: corners rounded to a bank of 22 degrees), its height and speed
//   Final      the glide path, 3 degrees, on the centre line, nose into the wind
//   Flare      the sinking taken off over the last metres, the nose turned from the wind to the runway, the main wheels first
//   Rollout    spoilers, the nose let down slowly, reversers, brakes
// A landing that is not to be (the runway not free, too far off the line) is broken off: `go_around`, and the circuit's way again.
#include "npc/jet_body.h"
#include <vector>

namespace vibe::npc {

struct Runway {                      // used one way only, for landing and for taking off
    glm::dvec3 start{0};             // the middle of its near end, on the paving
    float yaw = 0, length = 1000;    // 0 runs to the north (-z), growing to the east
    float aim = 250;                 // m from there: where the main wheels should touch
    glm::dvec2 ahead() const { return {std::sin(double(yaw)), -std::cos(double(yaw))}; }
    glm::dvec2 at(double along, double right = 0) const { const auto a = ahead(); return {start.x + a.x * along - a.y * right, start.z + a.y * along + a.x * right}; }
    // How far along it, and how far to the right of its middle, a place is.
    glm::dvec2 of(glm::dvec3 p) const { const auto a = ahead(); const double x = p.x - start.x, z = p.z - start.z; return {x * a.x + z * a.y, x * -a.y + z * a.x}; }
};

// A line through the air.
struct AirWay {
    struct Corner { double x, z; float v; double y = -1e9; };      // y: how high there (left out: between its neighbours)
    struct Point { glm::dvec3 p; float yaw, bend, grade, v; };     // bend: 1/m, to the right; grade: m up a metre
    static constexpr double kStep = 20;
    std::vector<Point> at;
    double length() const { return at.empty() ? 0 : kStep * double(at.size() - 1); }
    Point point(double s) const;
    // Through the corners, each rounded as an aircraft flies it; the last leg is the glide path to `land`, if there is one.
    static AirWay through(const std::vector<Corner>& corners, const Runway* land);
};

class JetPilot {
public:
    enum Doing : uint8_t { Standing, RunUp, TakeOff, OnWay, Final, Flare, Rollout, GoAround };
    static constexpr float kGlide = .0524f;                 // 3 degrees
    static constexpr float kRotate = 52.f, kRef = 57.f;     // m/s: where the nose comes up; over the threshold
    static constexpr float kTaxi = 11.f;                    // slower than this it is on the ground's own way again (npc/charter.h)

    Doing doing = Standing;
    float t = 0;                       // s in it
    double along = 0;                  // m on the way
    float touched = -1;                // s since the main wheels touched for good; below 0: not yet
    float touch_sink = 0;              // m/s it went down then
    float exit_at = 1e9f;              // m along the runway: slow there
    bool  ready = true;                // may start its run
    bool  clear = true;                // may land
    bool  lands = true;                // the way ends on a runway (a ring does not)

    void take_off(JetBody& b);
    void go_around(JetBody& b);
    // One step of JetBody::kStep. `from`, `to`: the runways; `way`: the line between them (or the circuit's).
    void step(JetBody& b, const Runway& from, const Runway& to, const AirWay& way, const JetBody::Ground& ground, glm::vec3 wind);
    double left(const AirWay& w) const { return w.length() - along; }

private:
    void  begin(Doing d) { doing = d; t = 0; }
    void  hold_bank(JetBody& b, float bank, float h);
    void  hold_pitch(JetBody& b, float pitch, float rate, float h);
    void  hold_speed(JetBody& b, float v, float climb, float h);
    void  steer_runway(JetBody& b, const Runway& r);
    float head_ = 0, add_ = 0;         // the wind on the nose; what is flown faster for it
    float bank_ = 0, pitch_ = 0, trim_ = 0, thr_ = 0, sink_ = 0, last_v_ = 0;
};

}  // namespace vibe::npc
