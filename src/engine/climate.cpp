#include "engine/climate.h"

#include "engine/globe.h"

#include <glm/gtc/constants.hpp>

#include <cmath>
#include <cstdint>

namespace vibe::climate {

namespace {
using namespace glm;
using uint = std::uint32_t;
#include "../../shaders/climate.glsl"

vec2 tile(const dvec2& q) { return vec2(q - double(kDuneTile) * glm::floor(q / double(kDuneTile) + 0.5)); }
}  // namespace

Here at(const glm::dvec3& G, float land) {
    Here c;
    const double home_km = glm::length(globe::home_az(G)) * 0.001;
    const glm::vec2 d = cl_here(glm::vec3(G * (globe::kR * 0.001)), float(std::abs(G.z)), float(home_km), land);
    c.dry = d.x; c.sand = d.y;
    c.kinds = cl_kinds(d.x, d.y, land);
    return c;
}

float octaves(float oct, const Here& c) { return cl_octaves(oct, c.kinds.x); }

float ground(float h, const Here& c, const glm::dvec3& G, float water_level) {
    return c.kinds.z <= 0.0f ? h : cl_ground(h, c.kinds, tile(dune_map(G)), water_level);
}
float dunes(const Here& c, const glm::dvec3& G) { return c.kinds.x <= 0.0f ? 0.0f : cl_dunes(tile(dune_map(G)), c.kinds.x); }

Cover cover(const Here& c, const glm::dvec3& G, float x, float z) {
    Cover r;
    if (c.dry < 0.24f) return r;
    const glm::vec2 p(x, z);
    // (clumps: a tuft survives where the others round it do)
    auto n2 = [](glm::vec2 q, int seed) {
        const glm::vec2 fl = glm::floor(q), f = q - fl, u = f * f * (3.0f - 2.0f * f);
        const glm::ivec2 i(fl);
        return glm::mix(glm::mix(cl_hash({ i.x, i.y, seed }), cl_hash({ i.x + 1, i.y, seed }), u.x), glm::mix(cl_hash({ i.x, i.y + 1, seed }), cl_hash({ i.x + 1, i.y + 1, seed }), u.x), u.y);
    };
    const float n = 0.45f * n2(p / 61.0f, 51) + 0.30f * n2(p / 13.0f, 52) + 0.25f * n2(p / 2.7f, 53) - 0.5f;
    // (and tufts a step across at a patch's edge: it ended like a cut hedge)
    r.grass = 1.0f - glm::smoothstep(0.36f, 0.76f, c.dry + 0.50f * n + 0.30f * (n2(p / 1.4f, 54) - 0.5f));
    if (c.kinds.z > 0.0f) {
        const glm::vec2 q = tile(dune_map(G));
        const float dune = c.kinds.x > 0.0f ? cl_dunes(q, c.kinds.x) : 0.0f;
        r.sand = cl_cover(dune, c.kinds.x) * glm::step(0.001f, c.kinds.x);
        const float wadi = r.wadi = cl_wadi(q) * (1.0f - c.kinds.x);
        r.grass = glm::max(r.grass * (1.0f - c.kinds.z), 0.55f * wadi * glm::smoothstep(-0.05f, 0.12f, n)) * (1.0f - r.sand);
    }
    return r;
}

glm::dvec2 dune_map(const glm::dvec3& G) {
    const double s = glm::clamp(G.z, -0.99, 0.99);
    return globe::kR * glm::dvec2(std::atan2(G.x, G.y), std::atanh(s));
}

DuneMap dune_map_of(const globe::Chart& c) {
    DuneMap m;
    m.wp0 = c.high || c.home ? c.org : glm::dvec2(0.0, globe::kNearOffZ);      // (where the player is: globe.h, "Small coordinates")
    const double e = 3000.0, around = glm::two_pi<double>() * globe::kR;
    const glm::dvec2 mid = dune_map(globe::to_planet(c, m.wp0.x, m.wp0.y));
    auto q = [&](double x, double z) {
        glm::dvec2 d = dune_map(globe::to_planet(c, m.wp0.x + x * e, m.wp0.y + z * e)) - mid;
        d.x -= around * std::floor(d.x / around + 0.5);
        return d;
    };
    const glm::dvec2 e1 = q(1, 0), w1 = q(-1, 0), s1 = q(0, 1), n1 = q(0, -1);
    m.jx = (e1 - w1) / (2.0 * e); m.jz = (s1 - n1) / (2.0 * e);
    m.h0 = (e1 + w1) / (2.0 * e * e); m.h2 = (s1 + n1) / (2.0 * e * e);
    m.h1 = (q(1, 1) - q(1, -1) - q(-1, 1) + q(-1, -1)) / (4.0 * e * e);
    m.q0 = mid - double(kDuneTile) * glm::floor(mid / double(kDuneTile) + 0.5);
    return m;
}

}  // namespace vibe::climate
