// Raven Point, the viewpoint on the sea cliffs (levels/city/places/russet_point, tools/clifftop/make_viewpoint.py).
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

#include "engine/highway.h"
#include "engine/highway_roadnet.h"
#include "engine/russet_point.h"
#include "engine/sea_cliffs.h"
#include "engine/terrain.h"
#include "engine/world_places.h"

using namespace vibe;

namespace {
constexpr float kWl = 20.9f;
struct Box { glm::vec3 lo, hi; };
struct Bay { glm::vec3 at; float yaw; };
struct Side { std::vector<Box> boxes; std::vector<Bay> bays; std::vector<glm::vec3> lights; };
std::string text(const std::string& path) {
    std::ifstream f(std::string(VIBE_SOURCE_DIR) + path, std::ios::binary);
    REQUIRE(f);
    return { std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>() };
}
Side side() {
    Side s;
    std::istringstream lines(text("/levels/city/places/russet_point/viewpoint.col"));
    for (std::string row; std::getline(lines, row);) {
        std::istringstream in(row);
        std::string kind;
        in >> kind;
        if (kind == "box") { Box b; REQUIRE(bool(in >> b.lo.x >> b.lo.y >> b.lo.z >> b.hi.x >> b.hi.y >> b.hi.z)); s.boxes.push_back(b); }
        if (kind == "bay") { Bay b; REQUIRE(bool(in >> b.at.x >> b.at.y >> b.at.z >> b.yaw)); s.bays.push_back(b); }
        if (kind == "lightin") { glm::vec3 p; REQUIRE(bool(in >> p.x >> p.y >> p.z)); s.lights.push_back(p); }
    }
    return s;
}
struct Net {
    Net() { highway::roadnet::reset(); const auto t = text("/levels/city/world/home.roadnet"); REQUIRE(highway::roadnet::load(std::vector<uint8_t>(t.begin(), t.end()), kWl)); }
    ~Net() { highway::roadnet::reset(); }
};
}  // namespace

TEST_CASE("Raven Point: a rail stands all round the terrace and the skywalk", "[places][russet]") {
    const Side s = side();
    // every 10 cm of the edge to the drop (x east, z south): solid from the knee to the hip, 1.1 m or higher
    const std::vector<glm::vec2> edge{{8,-9},{14,-13},{24,-13},{31,-6.5f},{31,-1.85f},{39.2f,-1.85f},{40.94f,-.85f},{40.94f,.85f},{39.2f,1.85f},{31,1.85f},{31,6.5f},{24,13},{14,13},{8,9}};
    for (size_t i = 0; i + 1 < edge.size(); ++i) {
        const int n = int(glm::length(edge[i + 1] - edge[i]) / .1f);
        for (int k = 0; k <= n; ++k) {
            const auto p = glm::mix(edge[i], edge[i + 1], float(k) / float(n));
            CAPTURE(p.x, p.y);
            for (float y : {.35f, .7f, 1.08f})
                REQUIRE(std::any_of(s.boxes.begin(), s.boxes.end(), [&](const Box& b) {
                    return p.x > b.lo.x - .03f && p.x < b.hi.x + .03f && p.y > b.lo.z - .03f && p.y < b.hi.z + .03f && y > b.lo.y && y < b.hi.y; }));
        }
    }
    CHECK(s.lights.size() <= 10);
}

TEST_CASE("Raven Point: thirteen bays", "[places][russet]") {
    const Side s = side();
    REQUIRE(s.bays.size() == 13);
    for (const auto& b : s.bays) {
        CHECK(b.at.z * std::cos(b.yaw) < 0.f);          // nose to the kerb, away from the aisle
        for (const auto& c : s.bays) if (&c != &b) CHECK(glm::distance(b.at, c.at) > 2.65f);
    }
}

TEST_CASE("Raven Point: the way there is gentle and meets the car park level", "[places][roadbake][russet]") {
    const Net net;
    const auto* line = highway::road_points("russet_point/access");
    REQUIRE(line);
    const auto at = places::home().origin("russet_point");
    REQUIRE(at.y > 0.f);
    const auto& pts = *line;
    REQUIRE(pts.size() > 10);
    float length = 0.f, steepest = 0.f;
    for (size_t i = 1; i < pts.size(); ++i) {
        const float d = glm::length(glm::vec2(pts[i].x - pts[i - 1].x, pts[i].z - pts[i - 1].z));
        if (d < .01f) continue;
        length += d;
        steepest = std::max(steepest, std::abs(pts[i].y - pts[i - 1].y) / d);
    }
    CAPTURE(length, steepest);
    CHECK(length > 300.f);
    CHECK(length < 600.f);
    CHECK(steepest < .06f);
    // its last point: under the paving's lip, which falls 12 cm to it, half a metre out from the car park's open side
    const auto& a = pts.front(); const auto& b = pts.back();
    const auto& end = std::abs(a.x - at.x) < std::abs(b.x - at.x) ? a : b;
    CHECK(std::abs(end.x - (at.x - 62.5f)) < .1f);
    CHECK(std::abs(end.z - at.z) < .3f);
    CHECK(std::abs(end.y - (at.y + 1.46f)) < .03f);
}

TEST_CASE("Raven Point: no turf comes up through the paving", "[places][roadbake][seacliff][russet]") {
    const Net net;
    const auto at = places::home().origin("russet_point");
    struct Slab { float x0, z0, x1, z1, y; };
    for (const Slab& s : {Slab{-59.4f,-8.4f,-34.4f,8.4f,1.6f}, Slab{-20.6f,-9.f,-8.4f,6.8f,1.f}, Slab{9.f,-8.f,27.5f,8.f,0.f}, Slab{28.5f,-5.5f,30.f,5.5f,0.f}, Slab{31.f,-1.f,38.f,1.f,0.f}, Slab{15.f,-12.f,23.5f,12.f,0.f}})
        for (float x = s.x0; x <= s.x1; x += 1.f)
            for (float z = s.z0; z <= s.z1; z += 1.f) {
                CAPTURE(x, z);
                const float raised = world_sea_cliffs_delta(at.x + x, at.z + z, kWl);
                            REQUIRE(world_ground_height(at.x + x, at.z + z, kWl, 9) + raised < at.y + s.y - .06f);
            }
    // where the road's shelf stops inside the car park the tiles hold nothing: a step there is smeared over their samples and came up
    // through the asphalt
    for (float x = -61.f; x < -36.f; x += .5f) { CAPTURE(x); REQUIRE(std::abs(world_sea_cliffs_delta(at.x + x, at.z, kWl)) < .05f); }
    // the view is open: from the terrace to the cliff's lip nothing stands higher than the paving, and the land UNDER the cliff's
    // tiles has no step there (a tile's coarser copies cannot follow one: it stood 3 m high along the rail)
    REQUIRE(at.x == russet_point::kX); REQUIRE(at.y == russet_point::kY); REQUIRE(at.z == russet_point::kZ);
    for (float x = 24.f; x <= 46.f; x += 1.f)
        for (float z = -20.f; z <= 20.f; z += 1.f) {
            CAPTURE(x, z);
            const float land = world_ground_height(at.x + x, at.z + z, kWl, 9);
            REQUIRE(land + world_sea_cliffs_delta(at.x + x, at.z + z, kWl) < at.y + .02f);
            REQUIRE(std::abs(world_ground_height(at.x + x + 1.f, at.z + z, kWl, 9) - land) < 1.6f);
        }
    // the skywalk's end hangs over the face, more than 20 m of air under it
    const float under = world_ground_height(at.x + 41.f, at.z, kWl, 9) + world_sea_cliffs_delta(at.x + 41.f, at.z, kWl);
    CHECK(at.y - under > 20.f);
}
