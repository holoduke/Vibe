#pragma once
// How dry the country is at a place of the planet, and what a desert's ground is shaped like (2026-12-27). The rules are
// shaders/climate.glsl - one text for the shaders and for this; here is what the game asks them with.
#include <glm/glm.hpp>

namespace vibe::globe { struct Chart; }

namespace vibe::climate {

struct Here {
    float     dry = 0.0f;             // 0 rain forest .. 1 desert (0 as well within 150 km of home)
    float     sand = 0.0f;            // 0 rock and gravel .. 1 sand seas
    glm::vec3 kinds{0.0f};            // x a sea of sand, y rock country, z desert of any kind
};
// `G`: the place (unit vector, planet frame); `land`: the world map's value there (> 0 land).
Here at(const glm::dvec3& G, float land);

// The landscape formula's octaves there, and the ground's height made from the height `h` the formula gives.
float octaves(float oct, const Here& c);
float ground(float h, const Here& c, const glm::dvec3& G, float water_level);
float dunes(const Here& c, const glm::dvec3& G);      // (the sand over the ground it lies on, m)

// What grows (0..1): `grass` the share of the turf that is left at the chart place (x, z), `sand` loose sand (no stone lies on it).
// `wadi`: the floor of a dry river, where the last trees and bushes stand.
struct Cover { float grass = 1.0f, sand = 0.0f, wadi = 0.0f; };
Cover cover(const Here& c, const glm::dvec3& G, float x, float z);

// The dunes' map: metres along the dry belt and across it (keeps angles, repeats every 25.6 km).
glm::dvec2 dune_map(const glm::dvec3& G);
// ... from a chart, as the shaders work it out: q = q0 + J l + (l.x l.x h0 + l.x l.y h1 + l.y l.y h2), l = p - wp0.
struct DuneMap { glm::dvec2 wp0{0.0}, q0{0.0}, jx{1.0, 0.0}, jz{0.0, 1.0}, h0{0.0}, h1{0.0}, h2{0.0}; };
DuneMap dune_map_of(const globe::Chart& c);

// In the chart the engine is in (terrain.cpp; nothing in home's).
Here here(float x, float z);

}  // namespace vibe::climate
