// The open ground's outcrops on the CPU (engine/ground_cells.h, the twin of shaders/ground_relief_cells.glsl).
#include "engine/ground_cells.h"
#include "engine/terrain.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include <glm/common.hpp>
#include <glm/vec3.hpp>

using namespace vibe::gcell;

namespace stone_contact {
using glm::max;
using glm::mix;
using glm::smoothstep;
using glm::vec3;
#include "../shaders/ground_cover.glsl"

TEST_CASE("outcrop collars leave the dry part of a mixed footprint exposed", "[ground_cells]") {
    REQUIRE(stone_turf(0.f, 0.f) == 1.f);
    REQUIRE(stone_turf(1.f, 0.f) == 0.f);
    REQUIRE(stone_turf(0.f, 1.f) == 0.f);
    REQUIRE(stone_turf(0.5f, 0.25f) == Catch::Approx(0.25f));
    REQUIRE(stone_turf(0.95f, 0.1f) == 0.f);
}

TEST_CASE("stone stains take the sampled clay and keep moss on green turf", "[ground_cells]") {
    const vec3 turf(0.060f, 0.100f, 0.036f);
    const vec3 moss(0.070f, 0.105f, 0.038f);
    const vec3 clay(0.242f, 0.201f, 0.152f);
    const vec3 loam(0.128f, 0.090f, 0.058f);
    REQUIRE(grass_ground_dead(turf) == 0.f);
    REQUIRE(stone_stain(moss, turf, grass_ground_dead(turf)) == mix(moss, turf, 0.6f));
    for (vec3 soil : {clay, loam, clay * 0.25f}) {
        REQUIRE(grass_ground_dead(soil) == 1.f);
        REQUIRE(stone_stain(moss, soil, grass_ground_dead(soil)) == soil);
    }
    float last = 0.f;
    for (int i = 0; i <= 32; ++i) {
        const vec3 sample = mix(turf, clay, float(i) / 32.f);
        float bare = grass_ground_dead(sample);
        REQUIRE(bare >= last);
        REQUIRE(bare <= 1.f);
        last = bare;
    }
}
} // namespace stone_contact

TEST_CASE("ground cells: an outcrop lies inside its own 5 m cell, at its sizes", "[ground_cells]") {
    const float kR = cell_size(5.0f);
    REQUIRE(kR == Catch::Approx(5.0f));
    int n = 0;
    for (int iz = -60; iz < 60; ++iz)
        for (int ix = -60; ix < 60; ++ix) {
            const Outcrop O = outcrop_of_cell(float(ix), float(iz), 1.0f);
            if (O.r <= 0.0f) continue;
            ++n;
            REQUIRE(O.r >= 0.45f - 1e-4f);
            REQUIRE(O.r <= 1.35f + 1e-4f);
            // the whole footprint inside the cell: the terrain, the grass and the debris read one cell
            REQUIRE(O.cx - O.r >= float(ix) * kR - 1e-3f);
            REQUIRE(O.cx + O.r <= float(ix + 1) * kR + 1e-3f);
            REQUIRE(O.cz - O.r >= float(iz) * kR - 1e-3f);
            REQUIRE(O.cz + O.r <= float(iz + 1) * kR + 1e-3f);
            REQUIRE(O.h > 0.0f);
        }
    // flat ground: between 6 % and 41 % of the cells by the slow stony patches (14 400 cells here)
    const float share = float(n) / (120.0f * 120.0f);
    REQUIRE(share > 0.05f);
    REQUIRE(share < 0.42f);
}

TEST_CASE("ground cells: more outcrops on sloping ground", "[ground_cells]") {
    int flat = 0, steep = 0;
    for (int iz = 0; iz < 80; ++iz)
        for (int ix = 0; ix < 80; ++ix) {
            flat  += outcrop_of_cell(float(ix), float(iz), 1.0f).r > 0.0f;
            steep += outcrop_of_cell(float(ix), float(iz), 0.7f).r > 0.0f;
        }
    REQUIRE(steep > flat);
}

TEST_CASE("ground cells: the same outcrops in every tile (a chart's shift changes nothing)", "[ground_cells]") {
    const float shift = kTile / cell_size(5.0f);           // whole cells in a tile
    REQUIRE(shift == Catch::Approx(1280.0f));
    for (int iz = -20; iz < 20; ++iz)
        for (int ix = -20; ix < 20; ++ix) {
            // (cells near the origin against the same cells one tile east and one tile north - the noise's own wrap)
            const Outcrop a = outcrop_of_cell(float(ix), float(iz), 1.0f);
            const Outcrop b = outcrop_of_cell(float(ix) + shift, float(iz) - shift, 1.0f);
            REQUIRE((a.r > 0.0f) == (b.r > 0.0f));
            if (a.r <= 0.0f) continue;
            REQUIRE(a.r == Catch::Approx(b.r).margin(1e-3));
            REQUIRE(a.yaw == Catch::Approx(b.yaw).margin(1e-3));
            REQUIRE(a.cx + kTile == Catch::Approx(b.cx).margin(0.02));
            REQUIRE(a.cz - kTile == Catch::Approx(b.cz).margin(0.02));
        }
}

TEST_CASE("ground cells: a point finds its cell's outcrop", "[ground_cells]") {
    for (int iz = 0; iz < 30; ++iz)
        for (int ix = 0; ix < 30; ++ix) {
            const Outcrop O = outcrop_of_cell(float(ix), float(iz), 1.0f);
            if (O.r <= 0.0f) continue;
            const Outcrop P = outcrop_at(O.cx, O.cz, 1.0f);
            REQUIRE(P.r == Catch::Approx(O.r));
            REQUIRE(P.cx == Catch::Approx(O.cx));
        }
}

TEST_CASE("near soil lift stays within the scatter placement budget", "[ground_cells][terrain]") {
    float peak = 0.0f;
    for (int i = 0; i < 2048; ++i) {
        const float x = 172.0f + i * 0.117f;
        const float z = 673.0f + i * 0.231f;
        const float dry = vibe::raymarch_ground_relief(x, z, 42.f, 20.f);
        const float sand = vibe::raymarch_ground_relief(x, z, 20.2f, 20.f);
        REQUIRE(dry >= 0.f);
        REQUIRE(dry <= 0.06001f);
        REQUIRE(sand >= dry);
        REQUIRE(sand <= dry + 0.03001f);
        peak = std::max(peak, dry);
    }
    REQUIRE(peak > 0.05f);
}
