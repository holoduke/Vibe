#pragma once
// THE MILITARY CARGO SHIP of Port Shoreside (2026-12-25), "Stannard" L 417: where she is, how she moves, what one walks on.
// Pure rules, no engine types beyond glm and the walker's box (tests/test_cargo_ship.cpp); the engine's side is
// vk_engine/vehicles/cargo_ship.cpp, the model tools/harbor/make_cargo_ship.py. She keeps the harbour's clock
// (harbor_crane.h shuttle, Part::Feeder): five minutes there and back, seventy seconds at the jetty.
//   Her own frame: x to the bow, y up from the waterline, z to starboard. She lies and sails with the bow to the west, and
//   goes out astern - so her frame is the world's turned half round, and her boxes stay straight with the world's axes.
#include "engine/harbor_crane.h"
#include "game/collision.h"
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace vibe::cargo_ship {
using glm::vec3;
using glm::mat4;

constexpr float kHalfLength = 48.0f, kHalfBeam = 8.2f, kDraught = 4.6f;
constexpr vec3  kBerth{ 112.0f, -4.18f, -10.0f };       // amidships at the waterline, in the harbour's frame (quay top y 0): the bow's tip is at x 64, as the old feeder's was
constexpr float kPeriod = 300.0f;
// The jetty beside her (tools/harbor/harbor_kit.py ship_jetty): its top, and the edge the ramp comes down on.
constexpr float kJettyTop = -1.30f, kJettyEdge = 1.2f;
// The vehicle door in her port side with its ramp.
constexpr vec3  kHinge{ 10.0f, 2.6f, -7.92f };
constexpr float kRampLength = 3.74f, kRampHalf = 2.96f;

// How far the ramp is down at `s` seconds of the clock: 0 shut .. 1 lying on the jetty. She is at rest from 115 to 185.
inline float ramp_down(float s) {
    s = std::fmod(s, kPeriod);
    const auto e = [](float a, float b, float x) { const float u = std::clamp((x - a) / (b - a), 0.0f, 1.0f); return u * u * (3.0f - 2.0f * u); };
    return e(117.0f, 126.0f, s) * (1.0f - e(170.0f, 179.0f, s));
}
// The ramp's angle over the level (rad; 90 degrees shut), `sill` the hinge's height over the jetty's top.
inline float ramp_angle(float down, float sill) {
    const float rest = -std::asin(std::clamp((sill - 0.05f) / (kRampLength - 0.15f), -0.45f, 0.45f));
    return rest + (1.5707963f - rest) * (1.0f - down);
}
// Her place: `sea` the water's level in the harbour's frame at the berth. A long, slow heave and roll, more of it outside.
struct Pose { vec3 at; float roll, pitch; };
inline Pose pose(float s, float sea) {
    const float east = harbor_crane::shuttle(harbor_crane::Part::Feeder, s).east;
    const float out = std::clamp(east / 160.0f, 0.0f, 1.0f), k = 0.18f + 0.82f * out * out * (3.0f - 2.0f * out), w = 6.2831853f / kPeriod;      // (whole numbers of swings in a cycle: no jump when the clock wraps)
    return { { kBerth.x + east, sea + k * (0.10f * std::sin(w * 31.0f * s) + 0.05f * std::sin(w * 43.0f * s + 1.0f)), kBerth.z },
             k * 0.0145f * std::sin(w * 27.0f * s + 0.6f), k * 0.0045f * std::sin(w * 37.0f * s) };
}
inline mat4 matrix(const Pose& p, vec3 place) {
    mat4 m = glm::translate(mat4(1.0f), place + p.at);
    m = glm::rotate(m, 3.14159265f, vec3(0, 1, 0));
    m = glm::rotate(m, p.roll, vec3(1, 0, 0));
    return glm::rotate(m, p.pitch, vec3(0, 0, 1));
}

// HER MODEL COMES AND GOES IN TWO BANKS (the streamed places' way): the ship herself, seen from far, and the fine things and
// fittings that are drawn close by only (a group "d<metres>_..." of at most kFineShow). `away`: metres from the eye to amidships.
constexpr float kFineShow = 200.0f;
struct Reach { float in, out; };
constexpr Reach kBank[2] = { { 2600.0f, 3100.0f }, { 420.0f, 620.0f } };
inline int  bank_of(float show_m) { return show_m > 0.0f && show_m <= kFineShow ? 1 : 0; }
inline bool bank_wanted(int bank, bool have, float away) { return away < (have ? kBank[bank].out : kBank[bank].in); }
// A group's draw distance by its name: "d<metres>_<name>.<material>"; 0 = always.
inline float show_of(const std::string& name) {
    return name.size() > 2 && name[0] == 'd' && name[1] >= '0' && name[1] <= '9' ? float(std::atoi(name.c_str() + 1)) : 0.0f;
}

struct Box { vec3 lo, hi; };
struct Lamp { bool room = true; vec3 at{ 0 }; float reach = 6, power = 1; vec3 col{ 1 }, dir{ 0, -1, 0 }; float cone = 0; };      // (room: burns by day too; cone: the spot's half angle in degrees, 0 all round)
struct Body {
    std::vector<Box> boxes;
    std::vector<Lamp> lamps;
    vec3 scan[2]{};             // the two radar scanners' pivots
};
inline bool read(std::istream& in, Body& b) {
    b = Body{};
    std::string line;
    while (std::getline(in, line)) {
        std::istringstream s(line); std::string w; s >> w;
        if (w == "box") { Box q; if (s >> q.lo.x >> q.lo.y >> q.lo.z >> q.hi.x >> q.hi.y >> q.hi.z) b.boxes.push_back(q); }
        else if (w == "lamp") {
            Lamp l; std::string kind, col;
            if (!(s >> kind >> l.at.x >> l.at.y >> l.at.z >> l.reach >> col >> l.power >> l.dir.x >> l.dir.y >> l.dir.z >> l.cone)) continue;
            l.room = kind == "room";
            l.col = col == "cool" ? vec3(0.86f, 0.95f, 1.0f) : col == "screen" ? vec3(0.35f, 0.80f, 0.85f) : vec3(1.0f, 0.86f, 0.66f);
            b.lamps.push_back(l);
        } else if (w == "pivot") { std::string n; vec3 p; if (s >> n >> p.x >> p.y >> p.z) b.scan[n == "scan2"] = p; }
    }
    return !b.boxes.empty();
}
inline bool read(const char* path, Body& b) { std::ifstream f(path); return f && read(f, b); }

// A box of hers in the world, lifted as the ship's tilt lifts the deck under `feet` (world): the walker meets boxes that are
// straight with the axes, and at a degree of roll the deck's height is what he would notice.
inline float tilt_lift(const mat4& m, vec3 feet) {
    const vec3 l(glm::inverse(m) * glm::vec4(feet, 1.0f));
    return (m * glm::vec4(std::clamp(l.x, -kHalfLength, kHalfLength), 0.0f, std::clamp(l.z, -kHalfBeam - 5.0f, kHalfBeam), 1.0f)).y - m[3].y;
}
// How far the deck under `feet` went from `prev` to `now`. Measured from the ship, not from the world's origin: two kilometres
// out, a matrix times an inverse is a quarter of a millimetre off a step - a walker standing still crept three centimetres a second.
inline vec3 deck_move(const mat4& prev, const mat4& now, vec3 feet) {
    const vec3 l = glm::transpose(glm::mat3(prev)) * (feet - vec3(prev[3]));
    return (vec3(now[3]) - vec3(prev[3])) + (glm::mat3(now) - glm::mat3(prev)) * l;
}
inline collision::AABB world_box(const mat4& m, const Box& b, float lift) {
    const vec3 c(m[3]);
    return { { c.x - b.hi.x, c.y + b.lo.y + lift, c.z - b.hi.z }, { c.x - b.lo.x, c.y + b.hi.y + lift, c.z - b.lo.z } };
}
// The ramp as boxes of her frame: strips along its slope while it lies out, a wall in the door while it is up.
inline void ramp_boxes(float angle, std::vector<Box>& out) {
    if (angle > 1.0f) { out.push_back({ { kHinge.x - 3.0f, 2.6f, kHinge.z - 0.27f }, { kHinge.x + 3.0f, 6.4f, kHinge.z } }); return; }
    const int n = 12; const float c = std::cos(angle), s = std::sin(angle), d = kRampLength / float(n);
    for (int i = 0; i < n; ++i) {
        const float y = kHinge.y + s * d * (float(i) + 0.5f), z = kHinge.z - c * d * float(i);
        out.push_back({ { kHinge.x - kRampHalf, y - 0.22f, z - c * d }, { kHinge.x + kRampHalf, y, z } });
    }
}

} // namespace vibe::cargo_ship
