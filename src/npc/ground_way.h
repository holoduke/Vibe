#pragma once
// AN AIRCRAFT'S WAY OVER THE GROUND (2026-12-30; no engine types; tests/test_charter.cpp)
//
// From a runway to a stand and back. Going forward the nose wheel keeps to a painted line and the main wheels follow it, cutting the
// corners, as three wheels do; pushed back, the main wheels are led along the line and the nose follows. The whole way is worked out
// once, a point every quarter of a metre, with the speed that is comfortable there; npc/charter.cpp drives it, npc/jet_body.h sits on
// its springs meanwhile.
#include "npc/jet_body.h"
#include <vector>

namespace vibe::npc {

struct GroundWay {
    static constexpr float kStep = .25f;
    struct At { glm::dvec2 mains; float yaw, bend, share, v; bool back; };      // bend: rad to the right a metre of the way; share: how far the main wheels go in a metre of it
    struct Corner { double x, z; float r = 0; float v = 13; };                  // r: the bend's radius there; v: at most, on the leg to it
    std::vector<At> at;
    float hold = 1e9f;                       // m: the line it stops before while the way on is not free

    float length() const { return at.empty() ? 0 : kStep * float(at.size() - 1); }
    At point(float s) const;
    glm::dvec2 nose(float s) const { const At a = point(s); return a.mains + glm::dvec2(std::sin(double(a.yaw)), -std::cos(double(a.yaw))) * double(JetBody::kBase); }

    // Where it begins: the main wheels' middle, and which way it looks.
    explicit GroundWay(glm::dvec2 mains, float yaw) { at.push_back({mains, yaw, 0, 1, 13, false}); }
    GroundWay() = default;
    GroundWay& forward(const std::vector<Corner>& nose);
    GroundWay& back(const std::vector<Corner>& mains);
    GroundWay& settle(glm::dvec2 mains, float yaw, float over);      // its end is exactly there: what is missing is spread over the last metres
    GroundWay& done();                                               // the speeds: bends, stops, no sudden braking
    float find_z(double z, float from = 0) const;                    // the first place past `from` whose nose passes that line
};

}  // namespace vibe::npc
