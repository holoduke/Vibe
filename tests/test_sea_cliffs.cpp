// The sea cliffs (engine/sea_cliffs.h, a ground feature; shaders/sea_cliffs.glsl its twin): the rule only fills,
// the clifftop joins the land behind it (no void behind the face), the face is a face, the ends and the box's edges
// meet the natural ground, the shader's numbers are the header's, and the game's ground has the cliffs in it.
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

#include "engine/sea_cliffs.h"
#include "engine/terrain.h"
#include "engine/highway.h"
#include "engine/highway_roadnet.h"
#include "engine/region_tile.h"
#include "engine/sector.h"
#include "engine/globe.h"
#include <filesystem>
#include <iterator>
#include <glm/glm.hpp>

namespace sc = sea_cliffs;
using namespace vibe;

namespace {
float natural(float x, float z) { return 18.0f + 0.03f * (x - 1600.0f) * -1.0f + 4.0f * std::sin(z * 0.01f); }      // (a stand-in slope)
}

TEST_CASE("sea cliffs: the rule only fills, and leaves everything outside its box alone", "[seacliff]") {
    for (float z = -2450.0f; z <= -1350.0f; z += 7.3f)
        for (float x = 1250.0f; x <= 1800.0f; x += 3.1f) {
            const float h = natural(x, z), g = sc::ground(h, x, z);
            REQUIRE(g >= h - 1e-4f);
            if (x < sc::kBox[0] || x > sc::kBox[2] || z < sc::kBox[1] || z > sc::kBox[3]) REQUIRE(g == h);
        }
    // (at the box's edges the rule has faded out: no step where it stops)
    for (float z = sc::kBox[1]; z <= sc::kBox[3]; z += 5.0f) {
        CHECK(std::abs(sc::ground(5.0f, sc::kBox[0] + 0.5f, z) - 5.0f) < 0.05f);      // (inland edge: far behind the plateau)
        CHECK(std::abs(sc::ground(-20.0f, sc::kBox[2] - 0.5f, z) + 20.0f) < 0.05f);   // (seaward edge: deep water)
    }
    for (float x = sc::kBox[0]; x <= sc::kBox[2]; x += 5.0f) {
        CHECK(std::abs(sc::ground(5.0f, x, sc::kBox[1] + 0.5f) - 5.0f) < 0.05f);
        CHECK(std::abs(sc::ground(5.0f, x, sc::kBox[3] - 0.5f) - 5.0f) < 0.05f);
    }
}

TEST_CASE("sea cliffs: high, varied, a real face, and solid land behind the top", "[seacliff]") {
    float hmin = 1e9f, hmax = 0.0f;
    for (float z = -2300.0f; z <= -1500.0f; z += 4.0f) {
        const float H = sc::height(z);
        if (sc::cove(z) < 0.1f) { hmin = std::min(hmin, H); hmax = std::max(hmax, H); }
        if (H < 15.0f) continue;
        const float F = sc::face_run(H);
        const float m = sc::line_m(z), k = std::sqrt(1.0f + m * m);
        const float x0 = sc::line_x(z) + sc::off(z);           // (the foot)
        const float sea = -25.0f;                               // (natural ground: deep sea in front, a low slope behind)
        auto g = [&](float u) { const float x = x0 - u * k; return sc::ground(u < 0.0f ? sea : sc::kWater - 1.0f + 0.05f * u, x, z); };
        // the foot is at the water, the top at H, within the face's run
        REQUIRE(std::abs(g(0.1f) - (sc::kWater + 0.5f)) < 1.0f);
        REQUIRE(g(F + 0.5f) > sc::kWater + H - 2.5f);
        // NO VOID BEHIND: from the top 90 m inland the land never sinks more than 2.5 m under the top
        for (float u = F; u <= F + 90.0f; u += 1.0f) REQUIRE(g(u) > sc::kWater + H - 2.5f);
        // and it then comes down to the natural ground gently (never steeper than 1 in 2.5)
        for (float u = F + 80.0f; u <= F + 260.0f; u += 2.0f) REQUIRE(g(u) - g(u + 2.0f) < 0.8f);
        // the platform in front is just under the water
        REQUIRE(g(-8.0f) < sc::kWater);
        REQUIRE(g(-8.0f) > sc::kWater - 1.5f);
    }
    CHECK(hmin < 30.0f);       // (variation along the coast)
    CHECK(hmax > 48.0f);
    CHECK(sc::height(-2400.0f) == 0.0f);
    CHECK(sc::height(-1400.0f) == 0.0f);
}

TEST_CASE("sea cliffs: the shader's numbers are the header's", "[seacliff]") {
    std::ifstream in(VIBE_SOURCE_DIR "/shaders/sea_cliffs.glsl");
    std::stringstream ss; ss << in.rdbuf();
    const std::string s = ss.str();
    std::smatch mt;
    REQUIRE(s.find("return 1662.5879 + t * (1.8818 + t * (-123.2877 + t * (113.8191 + t * (62.5410 + t * -129.5553))));") != std::string::npos);
    CHECK(sc::kLineC[0] == 1662.5879f); CHECK(sc::kLineC[1] == 1.8818f); CHECK(sc::kLineC[2] == -123.2877f);
    CHECK(sc::kLineC[3] == 113.8191f); CHECK(sc::kLineC[4] == 62.5410f); CHECK(sc::kLineC[5] == -129.5553f);
    REQUIRE(std::regex_search(s, mt, std::regex(R"(kSclBox = vec4\(([^)]*)\))")));
    CHECK(mt[1].str() == "1200.0, -2420.0, 1760.0, -1380.0");
    REQUIRE(s.find("kSclWater = 20.9, kSclZ0 = -2400.0;") != std::string::npos);
    REQUIRE(s.find("vec3(-2140.0, -1905.0, -1715.0)") != std::string::npos);
    REQUIRE(s.find("clamp(37.0 + 15.0 * n, 20.0, 56.0)") != std::string::npos);
}

// THE SHIPPED TILES ARE THE RULE (levels/city/regions, written by `vibe_placeauthor sea_cliffs`): every inner sample of the
// level-14 tiles that lie on the cliffs holds the rule's delta over the land, to a few centimetres.
TEST_CASE("sea cliffs: deterministic, and the shipped height tiles hold the rule's delta", "[seacliff]") {
    REQUIRE(sc::ground(10.0f, 1640.0f, -1900.0f) == sc::ground(10.0f, 1640.0f, -1900.0f));
    // The tiles are added over everything else, so on the clifftop's road and on Raven Point's terraces they hold what is left
    // of the rule there (nothing): terrain.h world_sea_cliffs_delta, the function the tool writes them with.
    std::ifstream net(VIBE_SOURCE_DIR "/levels/city/world/home.roadnet", std::ios::binary);
    highway::roadnet::reset();
    struct Reset { ~Reset() { highway::roadnet::reset(); } } reset;
    REQUIRE(highway::roadnet::load(std::vector<uint8_t>((std::istreambuf_iterator<char>(net)), std::istreambuf_iterator<char>()), 20.9f));
    REQUIRE(highway::ready());
    namespace fs = std::filesystem;
    int tiles = 0; size_t raised = 0, off = 0;
    float top = 0.0f;
    for (const auto& e : fs::directory_iterator(VIBE_SOURCE_DIR "/levels/city/regions")) {
        const std::string name = e.path().filename().string();
        if (name.rfind("h_2-14-", 0) != 0) continue;
        std::ifstream f(e.path(), std::ios::binary);
        const std::string bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        region::Tile t;
        REQUIRE(region::decode(reinterpret_cast<const uint8_t*>(bytes.data()), bytes.size(), t));
        constexpr int S = region::kTileN - 1;
        const glm::dvec2 mid = sector::to_chart(globe::Chart{}, t.id, 0.5, 0.5);
        if (mid.x < sc::kBox[0] - 400.0 || mid.x > sc::kBox[2] + 400.0 || mid.y < sc::kBox[1] - 400.0 || mid.y > sc::kBox[3] + 400.0) continue;
        ++tiles;
        for (int ib = 4; ib < S - 4; ib += 3)
            for (int ia = 4; ia < S - 4; ia += 3) {
                const glm::dvec2 q = sector::to_chart(globe::Chart{}, t.id, double(ia) / S, double(ib) / S);
                const float x = float(q.x), z = float(q.y);
                float want = 0.0f;
                if (x >= sc::kBox[0] && x <= sc::kBox[2] && z >= sc::kBox[1] && z <= sc::kBox[3]) {
                    want = vibe::world_sea_cliffs_delta(x, z, 20.9f);
                    if (want < 0.01f) want = 0.0f;
                }
                const float got = float(t.at(ia, ib)) * t.unit_m;
                top = std::max(top, got);
                raised += got > 0.5f ? 1 : 0;
                if (std::abs(got - want) > 0.1f) ++off;
            }
    }
    CHECK(tiles >= 2);
    CHECK(raised > 10000);
    CHECK(top > 40.0f);
    CHECK(off == 0);
}
TEST_CASE("sea cliffs: the colour zone covers the face and the water before it", "[seacliff]") {
    for (float x : { 1600.0f, 1640.0f, 1660.0f, 1700.0f, 1900.0f }) CHECK(sc::zone(x, -1975.0f) > 0.99f);
    CHECK(sc::zone(1300.0f, -1975.0f) == 0.0f);
    CHECK(sc::zone(1650.0f, -2600.0f) == 0.0f);
}

static void check_cliff_assets(const std::string& kit, const std::string& prefix, std::array<unsigned,3> expected) {
    const bool cutting = kit == "cutting";
    const std::string path = VIBE_SOURCE_DIR "/assets/cliffs/" + kit;
    std::ifstream mesh(path + ".rockf", std::ios::binary);
    std::ifstream bake(path + "_bake.bin", std::ios::binary);
    auto word = [](std::istream& f) {
        uint32_t v = 0;
        f.read(reinterpret_cast<char*>(&v), sizeof(v));
        return v;
    };
    char magic[4];
    REQUIRE(mesh.read(magic, 4).good());
    REQUIRE(std::string(magic, 4) == "RKF2");
    const auto count = word(mesh);
    REQUIRE(count == expected[0]+expected[1]+expected[2]);
    std::array<unsigned,3> tiers{};
    for (unsigned i = 0; i < count; ++i) {
        char label[25]{};
        REQUIRE(mesh.read(label, 24).good());
        const std::string name(label);
        CAPTURE(name);
        REQUIRE(name.starts_with(prefix));
        const size_t suffix = name.rfind('_');
        REQUIRE(suffix != std::string::npos);
        REQUIRE(suffix + 1 < name.size());
        const size_t tier = std::string("lms").find(name[suffix+1]);
        REQUIRE(tier < 3);
        ++tiers[tier];
        REQUIRE(word(mesh) == 3);
        float peak = 0.f;
        uint32_t prev = 1000000;
        for (int l = 0; l < 3; ++l) {
            const auto nv = word(mesh), ni = word(mesh);
            REQUIRE(nv > 0);
            REQUIRE(ni > 0);
            REQUIRE(ni < prev);
            REQUIRE(ni % 3 == 0);
            prev = ni;
            // Project the vertices onto the reference slope normal. This
            // catches individual spurs even on a wall with a rounded centre.
            float bounds[6];
            REQUIRE(mesh.read(reinterpret_cast<char*>(bounds), sizeof(bounds)).good());
            REQUIRE(nv <= ni);
            std::vector<float> vertices(8 * nv);
            REQUIRE(mesh.read(reinterpret_cast<char*>(vertices.data()), 32LL*nv).good());
            float outward = 0.f;
            for (size_t j = 0; j < vertices.size(); j += 8)
                outward = std::max(outward, .42261826f*vertices[j+1] + .90630779f*vertices[j+2]);
            CAPTURE(l, outward);
            CHECK(outward > .5f);
            CHECK(outward < (cutting ? .9f + .13f*bounds[4] : 1.1f + .22f*bounds[4]));
            if (l == 0) peak = outward;
            else CHECK(std::abs(outward - peak) < (cutting ? .10f : .25f));
            mesh.seekg(4LL*ni, std::ios::cur);
        }
        mesh.seekg(16, std::ios::cur);
        const auto nx = word(mesh), ny = word(mesh), nz = word(mesh);
        REQUIRE(nx * ny * nz > 0);
        mesh.seekg(int64_t(nx)*ny*nz, std::ios::cur);
    }
    REQUIRE(mesh.tellg() == std::streampos(std::filesystem::file_size(path + ".rockf")));
    REQUIRE(tiers == expected);
    REQUIRE(bake.read(magic, 4).good());
    REQUIRE(std::string(magic, 4) == "RKB1");
    const auto dim = word(bake), layers = word(bake), mips = word(bake);
    REQUIRE(word(bake) == count);
    REQUIRE(dim == 512);
    REQUIRE(layers == count * 3 + 2);
    REQUIRE(mips <= 8);
    uint64_t bytes = 20 + 4*count;
    for (uint32_t m = 0; m < mips; ++m) bytes += layers*(dim >> m)*(dim >> m);
    REQUIRE(std::filesystem::file_size(path + "_bake.bin") == bytes);
}

TEST_CASE("coastal rock meshes, collision grids and displacement layers ship together", "[seacliff][rock]") {
    check_cliff_assets("headlands", "cliff_coast_", {2,2,2});
}

TEST_CASE("inland cliff faces keep their rounded profile through all detail levels", "[rock][rock_rule]") {
    check_cliff_assets("cliffs", "cliff_", {7,6,6});
}

TEST_CASE("Northbank road cut stays shallow across its three mesh levels", "[rock][rock_rule]") {
    check_cliff_assets("cutting", "cliff_cut_", {1,2,1});
}
