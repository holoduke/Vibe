// [hitgeo] engine/hit_geometry.h: the table a mirror's rays read (the layout shaders/hit_surface.glsl reads by hand).
#include <catch2/catch_test_macros.hpp>

#include "engine/hit_geometry.h"

using namespace vibe;

TEST_CASE("a mirror's table has every instance's entry where the shader looks for it", "[hitgeo]") {
    hitgeo::Table t;
    t.at(1) = { 0x1122334455667788ull, 0x99AABBCCDDEEFF00ull, hitgeo::kByUv, 0.5f };
    glm::vec4 look[hitgeo::kLookRows];
    for (uint32_t k = 0; k < hitgeo::kLookRows; ++k) look[k] = glm::vec4(float(k));
    t.person(3, 7, 9, look);
    std::vector<glm::uvec4> rows;
    t.pack(100, 1000, rows);
    REQUIRE(rows.size() == 2 + 2 * 4 + hitgeo::kLookRows);
    CHECK(rows[0].x == 100); CHECK(rows[0].y == 4);
    CHECK(rows[2 + 0 + 1].x == hitgeo::kNone);                 // (never written: nothing known)
    CHECK(rows[2 + 2].x == 0x55667788u); CHECK(rows[2 + 2].y == 0x11223344u);
    CHECK(rows[2 + 2].z == 0xDDEEFF00u); CHECK(rows[2 + 2].w == 0x99AABBCCu);
    CHECK(rows[3 + 2].x == hitgeo::kByUv); CHECK(glm::uintBitsToFloat(rows[3 + 2].y) == 0.5f);
    const uint32_t at = rows[3 + 6].z;
    CHECK(rows[3 + 6].x == hitgeo::kPerson);
    REQUIRE(at + hitgeo::kLookRows == rows.size());
    for (uint32_t k = 0; k < hitgeo::kLookRows; ++k) CHECK(glm::uintBitsToFloat(rows[at + k].x) == float(k));
}

TEST_CASE("a mirror's table that does not fit says nothing rather than something wrong", "[hitgeo]") {
    hitgeo::Table t;
    t.at(50).kind = hitgeo::kByUv;
    std::vector<glm::uvec4> rows;
    t.pack(0, 60, rows);
    REQUIRE(rows.size() == 2); CHECK(rows[0].y == 0);
    t.clear(); t.pack(0, 60, rows);
    CHECK(rows[0].y == 0);
}
