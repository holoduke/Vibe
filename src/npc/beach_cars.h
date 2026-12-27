#pragma once
// THE BEACH GUESTS' CARS (2026-12-06, second pass; npc_beach.cpp drives them, npc/beach_day.h says who comes when):
// some of the beach's guests come by car. A car comes down Shoreside's road from the south highway, along
// the quarter's north street into the car park's aisle, turns nose first into a bay and stands there for the
// day; its people get out and walk to the stairs. When their hours are over they walk back, get in, the car
// backs out of the bay and drives the same way out to the highway, where it leaves the world once no player
// is near enough to see it go. Nobody appears or vanishes at the car park.
//
// This file is the GEOMETRY (pure: tests/test_beach.cpp, tag [beach]): the car park is an aisle with a dead
// end - a line from its mouth, `into` it - and bays square to it on either side. A car turns in from the mouth and backs
// out the OTHER way round, its tail toward the dead end, so that it stands in the aisle with its nose to the mouth
// (the turns: npc/bay_turn.h, chosen clear of who is parked there - npc/site_drive.cpp).
#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <vector>

namespace vibe::npc::beachcars {

constexpr float kRunUp = 6.7f;           // m of the aisle a car needs before its bay to turn in
constexpr float kRunOut = 8.5f;          // ... and behind it, before the dead end, to back out: the turn and its tail
constexpr float kDoor = 1.3f;            // a door's place: so far beside the car's middle

struct Park {
    glm::vec3 mouth{0.0f};               // the middle of the aisle where it leaves the street
    glm::vec2 into{0.0f, -1.0f};         // the way in (x, z; unit)
    float     length = 20.0f;            // from the mouth to the dead end
};
struct Bay { glm::vec3 p{0.0f}; float yaw = 0.0f; };

inline glm::vec2 side_of(const Park& P) { return glm::vec2(-P.into.y, P.into.x); }       // (to the right of the way in)
// A bay's place along the aisle (u, from the mouth) and beside it (w, + = right of the way in).
inline glm::vec2 along(const Park& P, glm::vec3 p) {
    const glm::vec2 d(p.x - P.mouth.x, p.z - P.mouth.z);
    return glm::vec2(glm::dot(d, P.into), glm::dot(d, side_of(P)));
}
inline glm::vec3 at(const Park& P, float u, float w, float y) {
    const glm::vec2 q = glm::vec2(P.mouth.x, P.mouth.z) + P.into * u + side_of(P) * w;
    return glm::vec3(q.x, y, q.y);
}
// Can a car use this bay both ways?
inline bool usable(const Park& P, glm::vec3 bay) {
    const glm::vec2 b = along(P, bay);
    return b.x > kRunUp && b.x + kRunOut < P.length && std::abs(b.y) > 3.5f && std::abs(b.y) < 8.0f;
}
// Where somebody stands at a door of a car: seat 0 the driver's (left), 1 beside him, 2 behind on the right.
inline glm::vec3 door(glm::vec3 car, float yaw, int seat) {
    const glm::vec3 f(std::sin(yaw), 0.0f, -std::cos(yaw)), r(std::cos(yaw), 0.0f, std::sin(yaw));
    return car + r * (seat == 0 ? -kDoor : kDoor) + f * (seat == 2 ? -0.55f : 0.30f);
}
// A point of the aisle beside a place (a door): where somebody on foot leaves the aisle for it.
inline glm::vec3 aisle_beside(const Park& P, glm::vec3 p) { return at(P, std::clamp(along(P, p).x, 1.0f, P.length - 1.0f), 0.0f, P.mouth.y); }

}  // namespace vibe::npc::beachcars
