// The sea cliffs (engine/sea_cliffs.h, a ground feature; shaders/sea_cliffs.glsl its twin): the rule only fills,
// the clifftop joins the land behind it (no void behind the face), the face is a face, the ends and the box's edges
// meet the natural ground, the shader's numbers are the header's, and the game's ground has the cliffs in it.
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

#include "engine/rock_pictures.h"
#include "engine/cliff_assets.h"
#include "engine/giant_boulders.h"
#include "engine/rock_folds.h"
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

namespace {
uint32_t word(std::istream& f) {
    uint32_t v = 0;
    f.read(reinterpret_cast<char*>(&v), sizeof(v));
    return v;
}
bool starts(std::istream& f, const char* what) {
    char m[4]{};
    f.read(m, 4);
    return f.good() && std::string(m, 4) == what;
}
}

// THE SCANNED WALLS (engine/cliff_assets.h): the three files fit each other, and every piece keeps to the plane of the slope it was
// made for at all its levels (one that stood far out of it would hang in the air).
TEST_CASE("the scanned cliff walls: meshes, bake and photographs ship together", "[seacliff][rock][rock_rule]") {
    const std::string root = VIBE_SOURCE_DIR "/";
    std::ifstream mesh(root + rockf::kScanKit, std::ios::binary), bake(root + rockf::kScanBake, std::ios::binary), photo(root + rockf::kScanPhoto, std::ios::binary);
    REQUIRE(starts(mesh, "RKF2"));
    const uint32_t count = word(mesh);
    std::string order;
    for (uint32_t i = 0; i < count; ++i) {
        char label[25]{};
        REQUIRE(mesh.read(label, 24).good());
        const std::string name(label);
        CAPTURE(name);
        REQUIRE(name.starts_with("scan_"));
        order += name[5];
        const bool free = name[5] == 'k' || name[5] == 'b';      // (it lies or stands by itself: no slope's plane)
        REQUIRE(word(mesh) == 3);
        float peak = 0.f;
        uint32_t prev = 1000000;
        for (int l = 0; l < 3; ++l) {
            const auto nv = word(mesh), ni = word(mesh);
            REQUIRE(nv > 0);
            REQUIRE(ni > 0);
            REQUIRE(ni < prev);
            REQUIRE(ni % 3 == 0);
            REQUIRE(nv <= ni);
            prev = ni;
            float bounds[6];
            REQUIRE(mesh.read(reinterpret_cast<char*>(bounds), sizeof(bounds)).good());
            std::vector<float> vertices(8 * nv);
            REQUIRE(mesh.read(reinterpret_cast<char*>(vertices.data()), 32LL * nv).good());
            float outward = 0.f;                       // (out of the reference slope's plane)
            for (size_t j = 0; j < vertices.size(); j += 8)
                outward = std::max(outward, .42261826f * vertices[j + 1] + .90630779f * vertices[j + 2]);
            CAPTURE(l, outward);
            CHECK(outward > .5f);
            if (!free) CHECK(outward < 1.1f + .22f * std::min(bounds[4], bounds[3] - bounds[0]));
            if (l == 0) peak = outward;
            else CHECK(std::abs(outward - peak) < .1f);
            mesh.seekg(4LL * ni, std::ios::cur);
        }
        mesh.seekg(16, std::ios::cur);
        const auto nx = word(mesh), ny = word(mesh), nz = word(mesh);
        REQUIRE(nx * ny * nz > 0);
        mesh.seekg(int64_t(nx) * ny * nz, std::ios::cur);
    }
    REQUIRE(mesh.tellg() == std::streampos(std::filesystem::file_size(root + rockf::kScanKit)));
    // large, medium, the stack, small: what the picture a piece takes is counted by
    CHECK(order == "llllmmmmmkkkssssbbbb");
    CHECK(std::count(order.begin(), order.end(), 'k') == rockf::kScanStacks);
    CHECK(std::count(order.begin(), order.end(), 's') == rockf::kScanSmall);
    CHECK(std::count(order.begin(), order.end(), 'b') == rockf::kScanBlocks);
    { std::ifstream in(root + "shaders/rock_breaker.glsl"); std::stringstream ss; ss << in.rdbuf(); CHECK(ss.str().find("kRkBlocks = " + std::to_string(rockf::kScanBlocks) + ".0, kRkStacks = " + std::to_string(rockf::kScanStacks) + ".0;") != std::string::npos); }
    constexpr uint32_t shared = uint32_t(rockf::kScanSmall + rockf::kScanBlocks);

    REQUIRE(starts(bake, "RKB1"));
    const auto dim = word(bake), layers = word(bake), mips = word(bake);
    REQUIRE(word(bake) == count);
    REQUIRE(dim == 512);
    REQUIRE(layers == count * 3 + 2);
    REQUIRE(mips <= 8);
    uint64_t bytes = 20 + 4 * count;
    for (uint32_t m = 0; m < mips; ++m) bytes += layers * (dim >> m) * (dim >> m);
    REQUIRE(std::filesystem::file_size(root + rockf::kScanBake) == bytes);

    REQUIRE(starts(photo, "RKP1"));
    const auto size = word(photo), pm = word(photo), pl = word(photo);
    REQUIRE(word(photo) == count);
    REQUIRE(word(photo) == count - shared);
    REQUIRE(pl == count - shared + (shared + 3) / 4);
    bytes = 24;
    for (uint32_t m = 0; m < pm; ++m) bytes += uint64_t(pl) * ((size >> m) / 4) * ((size >> m) / 4) * 24;      // (colour 8 bytes a block, normal 16)
    REQUIRE(std::filesystem::file_size(root + rockf::kScanPhoto) == bytes);
}

// THE MOUNTAINS' WALLS (engine/cliff_assets.h kVary): in the order the shader reads their photographs by, whole at every level, their bake with them.
TEST_CASE("the mountains' walls: meshes, bake and the shader's list ship together", "[seacliff][rock][rock_rule][vary]") {
    const std::string root = VIBE_SOURCE_DIR "/";
    std::ifstream mesh(root + rockf::kVaryKit, std::ios::binary), bake(root + rockf::kVaryBake, std::ios::binary);
    REQUIRE(starts(mesh, "RKF2"));
    REQUIRE(word(mesh) == uint32_t(rockf::kVaryCount));
    for (const rockf::Vary& v : rockf::kVary) {
        char label[25]{};
        REQUIRE(mesh.read(label, 24).good());
        CAPTURE(v.name);
        REQUIRE(std::string(label) == v.name);
        REQUIRE(word(mesh) == 3);
        uint32_t prev = 1000000; float peak = 0.0f;
        for (int l = 0; l < 3; ++l) {
            const auto nv = word(mesh), ni = word(mesh);
            REQUIRE(nv > 0); REQUIRE(ni > 0); REQUIRE(ni < prev); REQUIRE(ni % 3 == 0); prev = ni;
            float bounds[6]; REQUIRE(mesh.read(reinterpret_cast<char*>(bounds), sizeof(bounds)).good());
            std::vector<float> vertices(8 * size_t(nv)); REQUIRE(mesh.read(reinterpret_cast<char*>(vertices.data()), 32LL * nv).good());
            std::vector<uint32_t> index(ni); REQUIRE(mesh.read(reinterpret_cast<char*>(index.data()), 4LL * ni).good());
            float outward = 0.0f; int bad = 0, out_of = 0;
            for (size_t j = 0; j < vertices.size(); j += 8) {
                outward = std::max(outward, .42261826f * vertices[j + 1] + .90630779f * vertices[j + 2]);
                for (int k = 0; k < 8; ++k) bad += !std::isfinite(vertices[j + size_t(k)]);
                bad += std::abs(std::sqrt(vertices[j + 3] * vertices[j + 3] + vertices[j + 4] * vertices[j + 4] + vertices[j + 5] * vertices[j + 5]) - 1.0f) > 0.05f;
            }
            for (const uint32_t i : index) out_of += i >= nv;
            CAPTURE(l, outward);
            CHECK(bad == 0); CHECK(out_of == 0); CHECK(outward > 0.5f);
            if (l == 0) peak = outward; else CHECK(std::abs(outward - peak) < 0.25f);
        }
        mesh.seekg(16, std::ios::cur);
        const auto nx = word(mesh), ny = word(mesh), nz = word(mesh);
        REQUIRE(nx * ny * nz > 0);
        mesh.seekg(int64_t(nx) * ny * nz, std::ios::cur);
    }
    REQUIRE(mesh.tellg() == std::streampos(std::filesystem::file_size(root + rockf::kVaryKit)));
    REQUIRE(starts(bake, "RKB1"));
    const auto dim = word(bake), layers = word(bake), mips = word(bake);
    REQUIRE(word(bake) == uint32_t(rockf::kVaryCount)); REQUIRE(dim == 512); REQUIRE(layers == uint32_t(rockf::kVaryCount) * 3 + 2);
    uint64_t bytes = 20 + 4 * uint64_t(rockf::kVaryCount);
    for (uint32_t m = 0; m < mips; ++m) bytes += uint64_t(layers) * (dim >> m) * (dim >> m);
    REQUIRE(std::filesystem::file_size(root + rockf::kVaryBake) == bytes);
    // (the mountains' ground: a picture of the walls' size and levels)
    std::ifstream face(root + rockf::kFacePhoto, std::ios::binary), photo(root + rockf::kScanPhoto, std::ios::binary);
    REQUIRE(starts(face, "RKP1")); REQUIRE(starts(photo, "RKP1"));
    const auto size = word(face), pm = word(face); CHECK(size == word(photo)); CHECK(pm == word(photo)); CHECK(word(face) == 1);
    bytes = 24; for (uint32_t m = 0; m < pm; ++m) bytes += uint64_t((size >> m) / 4) * ((size >> m) / 4) * 24;
    CHECK(std::filesystem::file_size(root + rockf::kFacePhoto) == bytes);
    // (the shader's list: the photograph's number from one on, minus = its mirror image)
    std::string list = "const int kRkVary[" + std::to_string(rockf::kVaryCount) + "] = int[" + std::to_string(rockf::kVaryCount) + "](";
    for (int i = 0; i < rockf::kVaryCount; ++i) list += (i ? ", " : "") + std::to_string(rockf::kVary[i].over ? -rockf::kVary[i].from - 1 : rockf::kVary[i].from);
    std::ifstream in(root + "shaders/rock_breaker.glsl"); std::stringstream ss; ss << in.rdbuf(); INFO(list); CHECK(ss.str().find(list + ");") != std::string::npos);
}

// ROCK THAT WAS CUT FOR A ROAD (engine/cliff_assets.h kCut): in the order the shader reads its photographs by, whole at every level, its bake and pictures with it.
TEST_CASE("the faces cut for a road: meshes, bake, pictures and the shader's number ship together", "[seacliff][rock][rock_rule][cut]") {
    const std::string root = VIBE_SOURCE_DIR "/";
    std::ifstream mesh(root + rockf::kCutKit, std::ios::binary), bake(root + rockf::kCutBake, std::ios::binary), photo(root + rockf::kCutPhoto, std::ios::binary), walls(root + rockf::kScanPhoto, std::ios::binary);
    REQUIRE(starts(mesh, "RKF2"));
    REQUIRE(word(mesh) == uint32_t(rockf::kCutCount));
    for (const char* name : rockf::kCut) {
        char label[25]{};
        REQUIRE(mesh.read(label, 24).good());
        CAPTURE(name);
        REQUIRE(std::string(label) == name);
        REQUIRE(word(mesh) == 3);
        uint32_t prev = 1000000;
        for (int l = 0; l < 3; ++l) {
            const auto nv = word(mesh), ni = word(mesh);
            REQUIRE(nv > 0); REQUIRE(ni > 0); REQUIRE(ni < prev); REQUIRE(ni % 3 == 0); prev = ni;
            float bounds[6]; REQUIRE(mesh.read(reinterpret_cast<char*>(bounds), sizeof(bounds)).good());
            std::vector<float> v(8 * size_t(nv)); REQUIRE(mesh.read(reinterpret_cast<char*>(v.data()), 32LL * nv).good());
            std::vector<uint32_t> index(ni); REQUIRE(mesh.read(reinterpret_cast<char*>(index.data()), 4LL * ni).good());
            int bad = 0, out_of = 0, front = 0, ledge = 0;
            for (size_t j = 0; j < v.size(); j += 8) {
                for (int k = 0; k < 8; ++k) bad += !std::isfinite(v[j + size_t(k)]);
                front += v[j + 7] < 0.74f; ledge += v[j + 7] > 0.985f;      // (rock_cliffs.cpp load_cliff_kit tells the face and the ledge's far edge by the picture's height)
            }
            for (const uint32_t i : index) out_of += i >= nv;
            CAPTURE(l);
            CHECK(bad == 0); CHECK(out_of == 0); CHECK(front > 100); CHECK(ledge >= 5);
            CHECK(bounds[3] - bounds[0] > 5.0f); CHECK(bounds[3] - bounds[0] < 9.5f); CHECK(bounds[4] > 4.5f);
        }
        mesh.seekg(16, std::ios::cur);
        const auto nx = word(mesh), ny = word(mesh), nz = word(mesh);
        REQUIRE(nx * ny * nz > 0);
        mesh.seekg(int64_t(nx) * ny * nz, std::ios::cur);
    }
    REQUIRE(mesh.tellg() == std::streampos(std::filesystem::file_size(root + rockf::kCutKit)));
    REQUIRE(starts(bake, "RKB1"));
    const auto dim = word(bake), layers = word(bake), mips = word(bake);
    REQUIRE(word(bake) == uint32_t(rockf::kCutCount)); REQUIRE(dim == 512); REQUIRE(layers == uint32_t(rockf::kCutCount) * 3 + 2);
    uint64_t bytes = 20 + 4 * uint64_t(rockf::kCutCount);
    for (uint32_t m = 0; m < mips; ++m) bytes += uint64_t(layers) * (dim >> m) * (dim >> m);
    REQUIRE(std::filesystem::file_size(root + rockf::kCutBake) == bytes);
    REQUIRE(starts(photo, "RKP1")); REQUIRE(starts(walls, "RKP1"));
    const auto size = word(photo), pm = word(photo); CHECK(size == word(walls)); CHECK(pm == word(walls)); CHECK(word(photo) == uint32_t(rockf::kCutPhotos));
    bytes = 24; for (uint32_t m = 0; m < pm; ++m) bytes += uint64_t(rockf::kCutPhotos) * ((size >> m) / 4) * ((size >> m) / 4) * 24;
    CHECK(std::filesystem::file_size(root + rockf::kCutPhoto) == bytes);
    std::ifstream in(root + "shaders/rock_breaker.glsl"); std::stringstream ss; ss << in.rdbuf();
    CHECK(ss.str().find("const float kRkCut = " + std::to_string(rockf::kCutCount) + ".0;") != std::string::npos);
}

// EVERY KIT HAS ITS BAKE, piece for piece: the pieces' numbers run through all kits, and one kit whose bake is left out (rock_bake.cpp asked for the
// mountains' walls before they were loaded, 2026-12-31) gives every kit after it the relief of another rock.
TEST_CASE("the rock kits and their bakes have the same pieces", "[seacliff][rock][rock_rule][cut]") {
    const std::string root = VIBE_SOURCE_DIR "/";
    const char* kits[][2] = { { rockf::kBoulderKit, rockf::kBoulderBake }, { "assets/shore/shore.rockf", "assets/shore/shore_bake.bin" }, { rockf::kScanKit, rockf::kScanBake },
        { rockf::kVaryKit, rockf::kVaryBake }, { rockf::kCutKit, rockf::kCutBake }, { "assets/rocks/river.rockf", "assets/rocks/river_bake.bin" }, { "assets/rocks/worn.rockf", "assets/rocks/worn_bake.bin" },
        { "assets/rocks/sand.rockf", "assets/rocks/sand_bake.bin" }, { "assets/river/banks.rockf", "assets/river/banks_bake.bin" } };
    std::ifstream in(root + "src/engine/vk_engine/nature/rock_bake.cpp"); std::stringstream ss; ss << in.rdbuf(); const std::string reader = ss.str();
    CHECK(reader.find("_loaded()") == std::string::npos);      // (whether meshes are loaded says nothing yet when the bakes are read)
    for (const auto& k : kits) {
        CAPTURE(k[0]);
        std::ifstream mesh(root + k[0], std::ios::binary), bake(root + k[1], std::ios::binary);
        REQUIRE(starts(mesh, "RKF2")); REQUIRE(starts(bake, "RKB1"));
        const auto pieces = word(mesh); word(bake); word(bake); word(bake);
        CHECK(pieces == word(bake));
    }
}

// THE BOULDERS, STACKS AND OUTCROPS (engine/cliff_assets.h kBoulderKit): the pieces the world asks for by name, on a root, the giants no wider than they
// are given room for; their bake and pictures, and the shader's two numbers, with them.
TEST_CASE("the scanned boulders: meshes, bake, pictures and the shader's numbers ship together", "[seacliff][rock][rock_rule][boulders]") {
    const std::string root = VIBE_SOURCE_DIR "/";
    std::ifstream mesh(root + rockf::kBoulderKit, std::ios::binary), bake(root + rockf::kBoulderBake, std::ios::binary), photo(root + rockf::kBoulderPhoto, std::ios::binary),
        breaker(root + rockf::kBreakerBake, std::ios::binary), walls(root + rockf::kScanPhoto, std::ios::binary);
    REQUIRE(starts(mesh, "RKF2"));
    REQUIRE(word(mesh) == uint32_t(rockf::kBoulders));
    std::vector<std::string> names;
    for (int i = 0; i < rockf::kBoulders; ++i) {
        char label[25]{};
        REQUIRE(mesh.read(label, 24).good());
        names.push_back(label);
        CAPTURE(names.back());
        REQUIRE(word(mesh) == 3);
        uint32_t prev = 1000000; float top = 0.0f;
        for (int l = 0; l < 3; ++l) {
            const auto nv = word(mesh), ni = word(mesh);
            REQUIRE(nv > 0); REQUIRE(ni > 0); REQUIRE(ni < prev); REQUIRE(ni % 3 == 0); prev = ni;
            float b[6]; REQUIRE(mesh.read(reinterpret_cast<char*>(b), sizeof(b)).good());
            mesh.seekg(32LL * nv + 4LL * ni, std::ios::cur);
            CAPTURE(l, b[1], b[4]);
            CHECK(b[1] < -0.10f * b[4]);                                      // (it stands in the ground, not on it)
            if (l == 0) top = b[4]; else CHECK(std::abs(b[4] - top) < 0.04f * top + 0.03f);      // (no level lower or higher than the nearest: it would pop)
            for (int k = 0; k < giants::KindCount; ++k)
                if (names.back() == giants::name(k)) CHECK(0.5f * std::max(b[3] - b[0], b[5] - b[2]) < 1.08f * giants::reach(k));
        }
        mesh.seekg(16, std::ios::cur);
        const auto nx = word(mesh), ny = word(mesh), nz = word(mesh);
        REQUIRE(nx * ny * nz > 0);
        mesh.seekg(int64_t(nx) * ny * nz, std::ios::cur);
    }
    REQUIRE(mesh.tellg() == std::streampos(std::filesystem::file_size(root + rockf::kBoulderKit)));
    for (const char* n : { "giant_whole", "giant_tall", "giant_slab", "giant_split", "giant_fallen", "giant_burst", "buttress", "pillars", "stack", "cleft", "overhang", "arch", "pile", "outcrop",
                           "boulder_l1", "boulder_l2", "boulder_l3", "boulder_l4", "boulder_m1", "boulder_m2", "boulder_m3", "boulder_m4", "boulder_s1", "boulder_s2", "boulder_s3", "boulder_s4",
                           "sea_boulder1", "sea_boulder2", "sea_boulder3", "sea_skerry", "sea_crag", "sea_group" }) { CAPTURE(n); CHECK(std::count(names.begin(), names.end(), n) == 1); }
    REQUIRE(starts(bake, "RKB1"));
    const auto dim = word(bake), layers = word(bake), mips = word(bake);
    REQUIRE(word(bake) == uint32_t(rockf::kBoulders)); REQUIRE(dim == 512); REQUIRE(layers == uint32_t(rockf::kBoulders) * 3 + 2);
    uint64_t bytes = 20 + 4 * uint64_t(rockf::kBoulders);
    for (uint32_t m = 0; m < mips; ++m) bytes += uint64_t(layers) * (dim >> m) * (dim >> m);
    CHECK(std::filesystem::file_size(root + rockf::kBoulderBake) == bytes);
    // (the breaker pattern alone: twice the size of the kits' bakes, two layers, no piece)
    REQUIRE(starts(breaker, "RKB1")); CHECK(word(breaker) == 2 * dim); CHECK(word(breaker) == 2); CHECK(word(breaker) == mips); CHECK(word(breaker) == 0);
    // (the pictures: of the walls' size and levels, as they lie in one array)
    REQUIRE(starts(photo, "RKP1")); REQUIRE(starts(walls, "RKP1"));
    const auto size = word(photo), pm = word(photo), pl = word(photo); CHECK(size == word(walls)); CHECK(pm == word(walls));
    CHECK(pl == uint32_t(rockf::kBoulderOwn + (rockf::kBoulders - rockf::kBoulderOwn + 3) / 4)); CHECK(word(photo) == uint32_t(rockf::kBoulders)); CHECK(word(photo) == uint32_t(rockf::kBoulderOwn));
    bytes = 24; for (uint32_t m = 0; m < pm; ++m) bytes += uint64_t(pl) * ((size >> m) / 4) * ((size >> m) / 4) * 24;
    CHECK(std::filesystem::file_size(root + rockf::kBoulderPhoto) == bytes);
    std::ifstream in(root + "shaders/rock_breaker.glsl"); std::stringstream ss; ss << in.rdbuf();
    // (those scattered over the home land: the shader's list the header's; the random sequence that lays them counts on every third being a flat one)
    std::string list = "const int kRkScattered[" + std::to_string(rockf::kScatteredCount) + "] = int[" + std::to_string(rockf::kScatteredCount) + "](";
    for (int i = 0; i < rockf::kScatteredCount; ++i) { list += (i ? ", " : "") + std::to_string(rockf::kScattered[i].piece); CHECK(rockf::kScattered[i].flat == (i % 3 == 1)); CHECK(rockf::kScattered[i].piece < rockf::kBoulders); }
    CHECK(ss.str().find(list + ");") != std::string::npos);
    CHECK(ss.str().find("kRkBoulders = " + std::to_string(rockf::kBoulders) + ".0, kRkBoulderOwn = " + std::to_string(rockf::kBoulderOwn) + ".0,") != std::string::npos);
}

// WHICH ROCK WEARS WHICH PICTURE (engine/rock_pictures.h): texture streaming keeps a picture sharp for the rocks this table says wear it, the shader
// reads it by its own sums (rock_breaker.glsl rk_scan_place, below the same in C++): one wrong number, and a rock at arm's length stays a blur.
TEST_CASE("a rock's picture is the one that is kept sharp for it", "[seacliff][rock][rockpictures]") {
    const rockf::PhotoOrder o{ 53, 20, 12 };      // (boulders 32, shore 21; twenty walls, twelve with a picture of their own)
    std::ifstream in(VIBE_SOURCE_DIR "/shaders/rock_pictures.glsl"); std::stringstream ss; ss << in.rdbuf();
    CHECK(ss.str().find("u_rock_bake[" + std::to_string(rockf::kPieceSlots) + "]") != std::string::npos);
    CHECK(ss.str().find("u_scan_col[" + std::to_string(rockf::kPhotoSlots) + "]") != std::string::npos);
    CHECK(ss.str().find("u_scan_nrm[" + std::to_string(rockf::kPhotoSlots) + "]") != std::string::npos);
    CHECK(o.count() <= rockf::kPhotoSlots);
    const float x = float(o.first), y = float(o.n), z = float(o.own), B = float(rockf::kBoulders), own_b = float(rockf::kBoulderOwn);
    const float after = z + std::ceil((y - z) * 0.25f - 0.01f);
    CHECK(o.stones() == int(after + 0.5f));      // (rp_stones)
    std::vector<int> worn(size_t(o.count()), 0);
    for (int piece = 0; piece < o.first + o.n + rockf::kVaryCount + rockf::kCutCount + 9; ++piece) {
        CAPTURE(piece);
        const rockf::PhotoOf got = rockf::photo_of(o, piece);
        const bool loose = float(piece) < B - 0.5f;
        float k = float(piece) - (loose ? 0.0f : x);
        const bool is_scan = (k > -0.5f && k < y + 11.5f + float(rockf::kCutCount)) || loose;
        if (!is_scan) { CHECK(got.slot == -1); continue; }
        const float own = loose ? own_b : z;
        float layer = k, part = 1.0f;
        if (!loose && k > y + 11.5f) {
            layer = after + 2.0f + own_b + std::ceil((B - own_b) * 0.25f) + std::floor((k - y - 12.0f) * 0.5f + 0.01f);
            k = 0.0f;
        } else if (!loose && k > y - 0.5f) layer = k = float(rockf::kVary[int(k - y + 0.5f)].from);
        if (k > own - 0.5f) { layer = own + std::floor((k - own) * 0.25f + 0.01f); part = 0.5f; }
        if (loose) layer += after + 2.0f;
        CHECK(got.slot == int(layer + 0.5f));
        CHECK(got.part == part);
        REQUIRE(got.slot >= 0); REQUIRE(got.slot < o.count());
        ++worn[size_t(got.slot)];
    }
    for (int i = 0; i < o.count(); ++i) { CAPTURE(i); CHECK((worn[size_t(i)] > 0) == (i != o.stones() && i != o.face())); }
    rockf::PictureNeed need;
    need.touch(o, 53, 4.0f); need.touch(o, 53, 9.0f); need.touch(o, o.first + o.n, 2.0f);      // (the first wall, and a mountain's wall made from it)
    CHECK(need.photo[0] == 2.0f); CHECK(need.bake[53] == 4.0f); CHECK(need.bake[size_t(o.first + o.n)] == 2.0f); CHECK(need.photo[1] == rockf::PictureNeed::unused);
    need.touch(o, 1000, 1.0f); need.touch(o, -1, 1.0f);
}

// THE ROCK'S BEDS (engine/rock_folds.h): the shaders draw the folds the walls are turned to; gentle everywhere, one way over a hundred metres.
TEST_CASE("the rock's beds: one field of gentle folds, the shader's numbers the header's", "[seacliff][rock][rock_rule]") {
    std::ifstream in(VIBE_SOURCE_DIR "/shaders/rock_structure.glsl");
    std::stringstream ss; ss << in.rdbuf();
    const std::string s = ss.str();
    for (int k = 0; k < 3; ++k) {
        std::smatch m;
        REQUIRE(std::regex_search(s, m, std::regex("kRsFold" + std::to_string(k) + R"( = vec4\(([^,]*), ([^,]*), ([^,]*), ([^)]*)\))")));
        for (int i = 0; i < 4; ++i) CHECK(std::stof(m[size_t(i) + 1].str()) == rock_folds::kFold[k][i]);
    }
    float steep = 0.0f, bend = 0.0f;
    for (float z = -3000.0f; z < 3000.0f; z += 37.0f)
        for (float x = -3000.0f; x < 3000.0f; x += 41.0f) {
            const glm::vec2 g = rock_folds::slope(x, z), h = rock_folds::slope(x + 10.0f, z);
            steep = std::max(steep, glm::length(g));
            bend = std::max(bend, glm::length(h - g));
            const float d = (rock_folds::bed(x + 0.5f, z) - rock_folds::bed(x - 0.5f, z));
            REQUIRE(std::abs(d - g.x) < 0.01f);                    // (the slope is the height's)
        }
    CHECK(std::atan(steep) < glm::radians(28.0f));
    CHECK(bend < 0.12f);                                            // (no more than 7 degrees in ten metres)
    // on a face that falls to +z its right side is +x: beds that rise to +x climb to the right on it
    CHECK(rock_folds::climb(30.0f, 40.0f, { 0.0f, 1.0f }, glm::radians(90.0f)) == Catch::Approx(std::atan(rock_folds::slope(30.0f, 40.0f).x)));
}
