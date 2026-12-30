// Garden and house plants (engine/garden.h): the planting rule of the buildings' planters and pots,
// and the foliage generator's garden shapes (eztree.h: topiary, leaf blades, clumps).
#include "engine/garden.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

using namespace vibe;

namespace {
bool inside(const garden::Spot& s, float x0, float z0, float x1, float z1) {
    return s.pos.x >= x0 && s.pos.x <= x1 && s.pos.z >= z0 && s.pos.z <= z1;
}
}  // namespace

TEST_CASE("garden: every plant of a planter stands in its soil", "[garden]") {
    const float boxes[][4] = { { 0.0f, 0.0f, 0.65f, 3.6f }, { 0.0f, 0.0f, 0.9f, 1.2f }, { 0.0f, 0.0f, 7.0f, 3.0f },
                               { 0.0f, 0.0f, 18.5f, 0.7f }, { 0.0f, 0.0f, 24.0f, 20.0f }, { 0.0f, 0.0f, 1.8f, 0.6f } };
    for (const auto& b : boxes)
        for (int indoor = 0; indoor < 2; ++indoor)
            for (int style = 0; style < 3; ++style) {
                std::vector<garden::Spot> out;
                garden::fill_planter(b[0], b[1], b[2], b[3], 2.5f, indoor != 0, style, out);
                REQUIRE(!out.empty());
                for (const auto& s : out) {
                    CHECK(inside(s, b[0], b[1], b[2], b[3]));
                    CHECK(s.pos.y == 2.5f);
                    CHECK(s.height > 0.2f);
                    CHECK(s.height < 5.0f);
                    CHECK(s.kind >= 0); CHECK(s.kind < garden::kKinds);
                    CHECK(s.indoor == (indoor != 0));
                    if (indoor) CHECK((s.kind == garden::Snake || s.kind == garden::Monstera));
                    // a clipped shrub is no wider than its bed
                    if (s.width > 0.0f) CHECK(s.width <= std::max(b[2] - b[0], b[3] - b[1]) + 1e-3f);
                }
            }
}

TEST_CASE("garden: trees only in large planters, never in narrow ones", "[garden]") {
    std::vector<garden::Spot> wide, narrow;
    garden::fill_planter(0.0f, 0.0f, 6.6f, 2.6f, 0.0f, false, 0, wide);      // (the tower's plaza planters)
    garden::fill_planter(0.0f, 0.0f, 18.5f, 0.7f, 0.0f, false, 0, narrow);
    int t_wide = 0, t_narrow = 0;
    for (const auto& s : wide) t_wide += s.kind == garden::Tree;
    for (const auto& s : narrow) t_narrow += s.kind == garden::Tree;
    CHECK(t_wide == 1);
    CHECK(t_narrow == 0);
}

TEST_CASE("garden: the same planter is planted the same way every time", "[garden]") {
    std::vector<garden::Spot> a, b;
    garden::fill_planter(10.0f, 4.0f, 13.6f, 4.65f, 1.0f, false, 0, a);
    garden::fill_planter(10.0f, 4.0f, 13.6f, 4.65f, 1.0f, false, 0, b);
    REQUIRE(a.size() == b.size());
    for (size_t i = 0; i < a.size(); ++i) {
        CHECK(a[i].kind == b[i].kind);
        CHECK(a[i].pos == b[i].pos);
        CHECK(a[i].yaw == b[i].yaw);
    }
}

TEST_CASE("garden: terrace plants stand in the raised soil in every bed", "[garden][places]") {
    for (bool quay : {false, true}) {
        const char* path = quay ? VIBE_SOURCE_DIR "/levels/city/places/quayside/quayside.col"
                                : VIBE_SOURCE_DIR "/levels/city/places/gallery/gallery.col";
        INFO(path);
        std::ifstream file(path);
        REQUIRE(file.good());
        std::vector<garden::Spot> spots;
        std::string line;
        while (std::getline(file, line)) garden::parse_line(line.c_str(), glm::vec3(0.0f), spots);
        size_t planted = 0;
        auto check_bed = [&](float x, float z, float w, float d, float soil) {
            bool shrub = false, grass = false;
            for (const auto& s : spots) {
                if (!inside(s, x - w, z - d, x + w, z + d)) continue;
                CHECK(s.pos.y == soil);
                CHECK_FALSE(s.indoor);
                shrub |= s.kind == garden::BoxBall;
                grass |= s.kind == garden::Grass;
                ++planted;
            }
            CHECK(shrub);
            CHECK(grass);
        };
        if (quay) {
            for (float x : {-37.f, -18.f, 0.f, 18.f, 37.f}) check_bed(x, 8.5f, .54f, 3.38f, .59f);
        } else {
            // The clubhouse and parking islands keep all planting behind the firing line.
            for (float x : {5.f,9.94f,20.06f,25.f}) check_bed(x,-6.39f,.66f,.42f,.51f);
            for (float x : {5.24f,10.06f,20.06f,24.76f}) check_bed(x,-9.23f,1.36f,.8f,.51f);
            for (int j=0; j<4; ++j) check_bed(-5.2f-j*5.73f,-9.23f,1.76f,.8f,.51f);
            for (float x : {-26.59f,26.59f}) check_bed(x,-14.1f,.78f,3.53f,.51f);
        }
        CHECK(planted == spots.size());
    }
}

TEST_CASE("garden: .col lines", "[garden]") {
    std::vector<garden::Spot> out;
    const glm::vec3 base(100.0f, 20.0f, -50.0f);
    CHECK(garden::parse_line("pot ficus 1.0 0.4 2.0 0.3 in\n", base, out));
    REQUIRE(out.size() == 1);
    CHECK(out[0].kind == garden::Ficus);
    CHECK(out[0].indoor);
    CHECK(out[0].pos == glm::vec3(101.0f, 20.4f, -48.0f));
    CHECK(garden::parse_line("pot boxball 1.0 0.4 2.0 0.45 out\n", base, out));
    REQUIRE(out.back().kind == garden::BoxBall);
    CHECK(out.back().width > 0.9f);
    CHECK(out.back().width < 1.0f);
    CHECK(garden::parse_line("pot any 1.0 0.4 2.0 0.3 out\n", base, out));
    CHECK(!garden::indoor_kind(out.back().kind));
    CHECK(garden::parse_line("plant tree 3 0 4 4.5 out\n", base, out));
    CHECK(out.back().kind == garden::Tree);
    CHECK(out.back().height == 4.5f);
    const size_t n = out.size();
    CHECK(garden::parse_line("planter 0 0 4 1 0.55 out hedge\n", base, out));
    CHECK(out.size() > n);
    for (size_t i = n; i < out.size(); ++i) CHECK(out[i].kind == garden::BoxBlock);
    CHECK(!garden::parse_line("pad 0 0 1 1 0 0\n", base, out));
    CHECK(!garden::parse_line("box 0 0 0 1 1 1\n", base, out));
}

TEST_CASE("garden: the generator grows every kind, with fewer triangles at lower detail", "[garden]") {
    for (int k = 0; k < garden::kKinds; ++k)
        for (int v = 0; v < garden::kVariants; ++v) {
            float H = 0.0f;
            const EzTreeOptions o = garden::options(k, v, H);
            REQUIRE(H > 0.2f);
            if (k == garden::BoxBall) CHECK(o.clip == 0); // Free shoots, no spherical topiary shell.
            if (k == garden::BoxBlock) CHECK(o.clip == 1);
            size_t prev = 0;
            for (int l = 0; l < 4; ++l) {
                game::LevelMesh m;
                build_ez_tree(m, o, kVegDetail[l], H);
                INFO("kind " << garden::kind_name(k) << " variant " << v << " level " << l);
                REQUIRE(!m.idx.empty());
                CHECK(m.idx.size() % 3 == 0);
                for (uint32_t i : m.idx) REQUIRE(i < m.verts.size());
                float top = 0.0f, wide = 0.0f;
                for (const auto& p : m.verts) {
                    REQUIRE(std::isfinite(p.p.x)); REQUIRE(std::isfinite(p.p.y)); REQUIRE(std::isfinite(p.p.z));
                    top = std::max(top, p.p.y);
                    wide = std::max(wide, std::max(std::abs(p.p.x), std::abs(p.p.z)));
                }
                // it stands about as tall as it was grown (leaves reach a little past the outline)
                if (o.habit.kind == 5) CHECK(top > 0.3f);      // (a rosette keeps its own size in metres)
                else { CHECK(top > 0.6f * H); CHECK(top < 1.6f * H); }
                CHECK(wide < 1.5f * H + 0.3f);
                if (l == 0) prev = m.idx.size();
                else { CHECK(m.idx.size() <= prev); prev = m.idx.size(); }
                if (l == 0) CHECK(m.idx.size() / 3 < 40000);
            }
        }
}

TEST_CASE("garden: a plant's own colour goes into its phase and comes out again, clear of the woods' and the house plants'", "[garden]") {
    std::vector<garden::Spot> out;
    const glm::vec3 base(10.0f, 20.0f, -5.0f);
    REQUIRE(garden::parse_line("plant rowan 3 0 4 7.5 out violet\n", base, out)); CHECK(out.back().tone == garden::Violet); CHECK(!out.back().land);
    REQUIRE(garden::parse_line("plant beech 3 -0.1 4 7.5 land plum\n", base, out)); CHECK(out.back().tone == garden::Plum); CHECK(out.back().land); CHECK(out.back().pos.y == -0.1f);      // (over the ground there: the game finds it)
    REQUIRE(garden::parse_line("plant rowan 3 0 4 7.5 out\n", base, out)); CHECK(out.back().tone == garden::Green);
    REQUIRE(garden::parse_line("plant lavender 3 0.5 4 0.7 out\n", base, out)); CHECK(out.back().kind == garden::Lavender); CHECK(out.back().tone == garden::Violet);
    CHECK(!garden::indoor_kind(garden::Lavender));
    for (int t = 0; t < garden::kTones; ++t) for (int i = 0; i < 100; ++i) {
        const float h = float(i) / 99.0f;
        const float tree = garden::phase_of(true, false, t, h), bed = garden::phase_of(false, false, t, h), room = garden::phase_of(false, true, t, h);
        REQUIRE(garden::tone_of(tree) == t); REQUIRE(garden::tone_of(bed) == t); REQUIRE(garden::tone_of(room) == 0);
        REQUIRE(tree >= 0.0f); REQUIRE(bed < -0.5f); REQUIRE(bed > -2.5f); REQUIRE(room < -2.5f);                    // (what veg.vert and the culling tell them by)
        if (t == 0) continue;
        const float code = garden::tone_code(t, h), carried = 0.05f + 0.40f * code;
        REQUIRE(code > 1.041f); REQUIRE(carried < 0.499f);                                                          // (vEmissive.a: over the seasons' numbers, under a lamp's)
        REQUIRE(int((code - 1.045f) / 0.025f) == t - 1);
        const glm::vec3 c = garden::tone_colour(t, h, 0.1f); REQUIRE(c.g < c.r); REQUIRE(c.g < c.b);                  // (never green)
    }
    for (float woods = 0.0f; woods < 6.3f; woods += 0.1f) REQUIRE(garden::tone_of(woods) == 0);
}
