// THE POLICE STATION AND THE PRISON (engine/police_station.h; levels/city/places/police_station): the package is there, every
// anchor the behaviour's author is promised exists and stands on the paving, clear of every collider; the bays do not
// overlap; its road ends at the plot's edge and its junction on the south highway keeps the standard.
#include "engine/highway.h"
#include "engine/highway_roadnet.h"
#include "engine/junction_check.h"
#include "engine/place_package.h"
#include "engine/place_roads.h"
#include "engine/police_station.h"
#include "engine/resource.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using namespace vibe;
namespace ps = vibe::police_station;

namespace {
struct Box { glm::vec3 lo, hi; };
struct Bay { glm::vec3 p; float yaw; };
std::string slurp(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    std::stringstream ss; ss << f.rdbuf();
    return ss.str();
}
bool load_pkg(place_package::Package& p, std::string& err) {
    const char* roots[] = { "levels/city/places/police_station", "../levels/city/places/police_station", "../../levels/city/places/police_station" };
    for (const char* r : roots) if (place_package::load(r, p, &err)) return true;
    return false;
}
// the sidecar's solid boxes, carried to `base`
std::vector<Box> boxes(const std::string& text, glm::vec3 base) {
    std::vector<Box> out;
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        glm::vec3 a, b;
        if (std::sscanf(line.c_str(), "box %f %f %f %f %f %f", &a.x, &a.y, &a.z, &b.x, &b.y, &b.z) == 6) out.push_back({ base + glm::min(a, b), base + glm::max(a, b) });
    }
    return out;
}
std::vector<Bay> bays(const std::string& text, glm::vec3 base) {
    std::vector<Bay> out;
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        Bay b; float toward = 0.0f;
        if (std::sscanf(line.c_str(), "bay %f %f %f %f %f", &b.p.x, &b.p.y, &b.p.z, &b.yaw, &toward) == 5) { b.p += base; out.push_back(b); }
    }
    return out;
}
// Is the point inside a collider (a hand's width of slack)?
bool in_box(const std::vector<Box>& bx, glm::vec3 p) {
    for (const Box& b : bx)
        if (p.x > b.lo.x + 0.02f && p.x < b.hi.x - 0.02f && p.y > b.lo.y + 0.02f && p.y < b.hi.y - 0.02f && p.z > b.lo.z + 0.02f && p.z < b.hi.z - 0.02f) return true;
    return false;
}
// A parked car's outline (4.6 x 1.9 m) at a bay: its corners, edge middles and middle, knee-high.
std::vector<glm::vec3> car_points(glm::vec3 p, float yaw) {
    const glm::vec2 f(std::sin(yaw), -std::cos(yaw)), r(-f.y, f.x);
    std::vector<glm::vec3> out;
    for (float a : { -2.3f, 0.0f, 2.3f })
        for (float b : { -0.95f, 0.0f, 0.95f }) out.push_back(glm::vec3(p.x + f.x * a + r.x * b, p.y + 0.5f, p.z + f.y * a + r.y * b));
    return out;
}
// Do two cars' outlines at two bays overlap (separating axes of two rectangles)?
bool cars_overlap(glm::vec3 pa, float ya, glm::vec3 pb, float yb) {
    const glm::vec2 fa(std::sin(ya), -std::cos(ya)), fb(std::sin(yb), -std::cos(yb));
    const glm::vec2 ax[4] = { fa, glm::vec2(-fa.y, fa.x), fb, glm::vec2(-fb.y, fb.x) };
    const glm::vec2 d(pb.x - pa.x, pb.z - pa.z);
    for (const glm::vec2& n : ax) {
        const float ra = 2.3f * std::abs(glm::dot(fa, n)) + 0.95f * std::abs(glm::dot(glm::vec2(-fa.y, fa.x), n));
        const float rb = 2.3f * std::abs(glm::dot(fb, n)) + 0.95f * std::abs(glm::dot(glm::vec2(-fb.y, fb.x), n));
        if (std::abs(glm::dot(d, n)) > ra + rb) return false;
    }
    return true;
}
}  // namespace

TEST_CASE("police station: the package is there, on the plot the header names", "[police_station][package]") {
    place_package::Package p;
    std::string err;
    const bool ok = load_pkg(p, err);
    INFO(err);
    REQUIRE(ok);
    REQUIRE(p.id == ps::kId);
    CHECK(p.slab);                                                                 // (no ground paste on its walls' feet: place_package.h)
    const std::string lv = place_package::level_text(p);
    REQUIRE(lv.find("place police_station") != std::string::npos);
    REQUIRE(lv.find("at 1857 55 2355") != std::string::npos);
    REQUIRE(lv.find("shape rect 1802 2275 1912 2435") != std::string::npos);      // (kAt -+ kHalfX / kHalfZ)
    REQUIRE(lv.find("clear rocks") != std::string::npos);
    REQUIRE(lv.find("ground sink") != std::string::npos);                          // (the paving's: nothing grows through the slab)
    const std::string col = slurp(p.root + "/police.col");
    // the paving: one pad over the whole plot at the header's height, and no grass on it
    float x0, z0, x1, z1, h0, h1;
    const size_t pad = col.find("\npad ");
    REQUIRE(pad != std::string::npos);
    REQUIRE(std::sscanf(col.c_str() + pad + 1, "pad %f %f %f %f %f %f", &x0, &z0, &x1, &z1, &h0, &h1) == 6);
    CHECK(x0 == -ps::kHalfX); CHECK(x1 == ps::kHalfX); CHECK(z0 == -ps::kHalfZ); CHECK(z1 == ps::kHalfZ);
    CHECK(std::abs(h0 - ps::kPad) < 1e-4f); CHECK(std::abs(h1 - ps::kPad) < 1e-4f);
    const size_t ng = col.find("\nnograss ");
    REQUIRE(ng != std::string::npos);
    REQUIRE(std::sscanf(col.c_str() + ng + 1, "nograss %f %f %f %f", &x0, &z0, &x1, &z1) == 4);
    CHECK(x0 <= -ps::kHalfX); CHECK(x1 >= ps::kHalfX); CHECK(z0 <= -ps::kHalfZ); CHECK(z1 >= ps::kHalfZ);
    // the two insides are sets of their own with a distance
    CHECK(col.find("\nzone st_in ") != std::string::npos);
    CHECK(col.find("\nzone pr_in ") != std::string::npos);
}

TEST_CASE("police station: the gun stands fit the cabinets and can only be reached from behind the desk", "[police_station][weapon]") {
    place_package::Package pkg;
    std::string err;
    REQUIRE(load_pkg(pkg,err));
    const auto solids = boxes(slurp(pkg.root + "/police.col"), glm::vec3(0));
    float last = -100.f;
    for (const auto& stand : ps::stands) {
        CAPTURE(stand.slot);
        const auto c = stand.centre();
        CHECK(c.z - stand.width*.5f > last);
        last = c.z + stand.width*.5f;
        bool supported = false;
        for (const auto& b : solids) {
            if (std::abs(b.hi.y-ps::kCabinetTop)<.001f && b.lo.x < c.x-.15f && b.hi.x > c.x+.2f &&
                b.lo.z < c.z - stand.width*.5f && b.hi.z > last) supported = true;
        }
        REQUIRE(supported);
        const glm::vec3 eye(-5.65f,1.71f,c.z);
        CHECK(ps::aimed_weapon(eye,glm::normalize(c-eye)) == stand.slot);
        CHECK(ps::aimed_weapon(eye,glm::normalize(eye-c)) == 0);
        for (float x : {-7.8f,-3.9f}) {
            const glm::vec3 outside(x,1.71f,c.z);
            CHECK(ps::aimed_weapon(outside,glm::normalize(c-outside)) == 0);
        }
    }
}

TEST_CASE("police station: every promised anchor exists, on the paving, inside the plot, clear of every collider", "[police_station][package]") {
    place_package::Package p;
    std::string err;
    REQUIRE(load_pkg(p, err));
    const std::string col = slurp(p.root + "/police.col");
    const std::vector<ps::Anchor> A = ps::parse_anchors(col, ps::kAt);
    const std::vector<Box> bx = boxes(col, ps::kAt);
    REQUIRE(bx.size() > 100);
    std::vector<std::string> want = { "entry_in", "entry_out", "spine_station", "spine_prison", "spine_yard", "visitor_strip", "yard_gate_in", "yard_gate_out",
                                      "yard_lane_in", "yard_lane_out", "station_door", "station_lobby", "booking_desk", "booking_officer", "station_cells_door",
                                      "station_release", "prison_gate", "prison_gate_out", "prison_sally", "prison_gate_inner", "prison_block_door",
                                      "prison_block_lobby", "prison_yard", "prison_yard_gate", "prison_visitors_door", "release" };
    for (int i = 0; i < ps::kBays; ++i) want.push_back(ps::numbered("police_bay", i));
    for (int i = 0; i < ps::kGarageBays; ++i) want.push_back(ps::numbered("garage_bay", i));
    for (int i = 0; i < ps::kStationCells; ++i) want.push_back(ps::numbered("station_cell", i));
    for (int i = 0; i < ps::kPrisonCells; ++i) want.push_back(ps::numbered("prison_cell", i));
    for (const std::string& n : want) { INFO(n); CHECK(ps::find(A, n) != nullptr); }
    CHECK(A.size() == want.size());                    // (a new anchor of the script's is named in the header and here)
    std::set<std::string> names;
    for (const ps::Anchor& a : A) {
        INFO(a.name << " at " << a.p.x << ", " << a.p.y << ", " << a.p.z);
        CHECK(names.insert(a.name).second);
        // on the ground: the paving's top, the asphalt's or a floor's (at most 4 cm over the pad)
        CHECK(a.p.y >= ps::kAt.y + ps::kPad - 1e-3f);
        CHECK(a.p.y <= ps::kAt.y + ps::kPad + 0.04f);
        CHECK(std::abs(a.p.x - ps::kAt.x) < ps::kHalfX - 1.0f);
        CHECK(std::abs(a.p.z - ps::kAt.z) < ps::kHalfZ - 1.0f);
        // a man standing there (a column 30 cm round, knee to head) is in no collider
        for (float h : { 0.5f, 1.0f, 1.7f })
            for (glm::vec2 o : { glm::vec2(0.0f), glm::vec2(0.3f, 0.0f), glm::vec2(-0.3f, 0.0f), glm::vec2(0.0f, 0.3f), glm::vec2(0.0f, -0.3f) })
                CHECK_FALSE(in_box(bx, a.p + glm::vec3(o.x, h, o.y)));
        CHECK(std::abs(glm::length(a.fwd()) - 1.0f) < 1e-4f);
    }
    // the public road's end is where the lanes begin: entry_in drives into the plot (east), entry_out out of it, right-hand traffic
    const ps::Anchor* in = ps::find(A, "entry_in"); const ps::Anchor* outp = ps::find(A, "entry_out");
    REQUIRE(in); REQUIRE(outp);
    CHECK(in->fwd().x > 0.99f); CHECK(outp->fwd().x < -0.99f);
    CHECK(in->p.z > ps::kAt.z); CHECK(outp->p.z < ps::kAt.z);
    // the cells are different places, each closed in by colliders on its sides (bars or walls within 3 m either way across its facing)
    for (const char* stem : { "station_cell", "prison_cell" }) {
        const int n = std::string(stem) == "station_cell" ? ps::kStationCells : ps::kPrisonCells;
        for (int i = 0; i < n; ++i) {
            const ps::Anchor* c = ps::find(A, ps::numbered(stem, i));
            REQUIRE(c);
            for (int j = i + 1; j < n; ++j) CHECK(glm::distance(c->p, ps::find(A, ps::numbered(stem, j))->p) > 3.0f);
            const glm::vec2 f = c->fwd(), r(-f.y, f.x);
            for (float sd : { -1.0f, 1.0f }) {
                bool hit = false;
                for (float d = 0.3f; d < 3.2f && !hit; d += 0.05f) hit = in_box(bx, c->p + glm::vec3(r.x * sd * d, 1.0f, r.y * sd * d));
                INFO(stem << " " << i << " side " << sd);
                CHECK(hit);
            }
            bool back = false;
            for (float d = 0.3f; d < 3.5f && !back; d += 0.05f) back = in_box(bx, c->p + glm::vec3(-f.x * d, 1.0f, -f.y * d));
            CHECK(back);
        }
    }
}

TEST_CASE("police station: the police cars' bays, the garage's and the visitors' do not overlap and are clear of colliders", "[police_station][package]") {
    place_package::Package p;
    std::string err;
    REQUIRE(load_pkg(p, err));
    const std::string col = slurp(p.root + "/police.col");
    const std::vector<ps::Anchor> A = ps::parse_anchors(col, ps::kAt);
    const std::vector<Box> bx = boxes(col, ps::kAt);
    std::vector<Bay> all;
    for (int i = 0; i < ps::kBays; ++i) { const ps::Anchor* a = ps::find(A, ps::numbered("police_bay", i)); REQUIRE(a); all.push_back({ a->p, a->yaw }); }
    for (int i = 0; i < ps::kGarageBays; ++i) { const ps::Anchor* a = ps::find(A, ps::numbered("garage_bay", i)); REQUIRE(a); all.push_back({ a->p, a->yaw }); }
    const std::vector<Bay> visitors = bays(slurp(p.root + "/parking.col"), ps::kAt);
    CHECK(visitors.size() >= 8);
    all.insert(all.end(), visitors.begin(), visitors.end());
    for (size_t i = 0; i < all.size(); ++i) {
        INFO("bay " << i << " at " << all[i].p.x << ", " << all[i].p.z);
        for (const glm::vec3& q : car_points(all[i].p, all[i].yaw)) {
            CHECK_FALSE(in_box(bx, q));
            CHECK(std::abs(q.x - ps::kAt.x) < ps::kHalfX);
            CHECK(std::abs(q.z - ps::kAt.z) < ps::kHalfZ);
        }
        for (size_t j = i + 1; j < all.size(); ++j) { INFO("and bay " << j); CHECK_FALSE(cars_overlap(all[i].p, all[i].yaw, all[j].p, all[j].yaw)); }
    }
    // the police bays are a row: 2.8 m apart, all facing one way
    for (int i = 1; i < ps::kBays; ++i) {
        CHECK(std::abs(glm::distance(all[size_t(i)].p, all[size_t(i - 1)].p) - 2.8f) < 0.01f);
        CHECK(all[size_t(i)].yaw == all[0].yaw);
    }
}

TEST_CASE("police station: its road ends square at the plot's edge; its junction on the south highway keeps the standard", "[police_station][roads]") {
    place_package::Package p;
    std::string err;
    REQUIRE(load_pkg(p, err));
    std::vector<place_roads::AccessRoad> roads;
    REQUIRE(place_roads::parse(slurp(p.root + "/police.roads"), roads, &err));
    REQUIRE(roads.size() == 1);
    const place_roads::AccessRoad& R = roads[0];
    CHECK(R.name == "access");
    CHECK(R.from == "south");
    CHECK(R.end_width > 0.0f);                                      // (an end record: the plot's paving takes over)
    // it arrives at the middle of the plot's west edge, at the asphalt's height, along its last via (heading east)
    CHECK(R.arrive.x == ps::kAt.x - ps::kHalfX);
    CHECK(R.arrive.z == ps::kAt.z);
    CHECK(std::abs(R.arrive.y - (ps::kAt.y + ps::kPad + 0.03f)) < 1e-3f);
    REQUIRE(!R.via.empty());
    CHECK(R.via.back().y == R.arrive.z);
    CHECK(R.arrive.x - R.via.back().x >= 16.0f);

    // THE JUNCTION (engine/junction_check.h; `vibe_roadbake --junctions --strict`): from the shipped bake when it is today's
    const float wl = highway::roadnet::kWaterLevel;
    std::ifstream f(res::where(highway::roadnet::kFile), std::ios::binary);
    const std::vector<uint8_t> file((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    highway::roadnet::reset();
    highway::roadnet::inputs(wl);
    std::string why;
    if (!highway::roadnet::load(file, wl, &why)) {
        WARN("levels/city/world/home.roadnet is not today's (" << why << "): the junction is checked by the [roadbake] test's search instead");
        highway::roadnet::reset();
        return;
    }
    REQUIRE(highway::road_line(ps::kRoad) >= 0);
    int side = 0, end = 0;
    for (const highway::junction_check::Arm& a : highway::junction_check::measure(wl)) {
        if (a.road != ps::kRoad) continue;
        INFO(highway::junction_check::describe(a));
        CHECK(a.breaches.empty());
        CHECK(a.known.empty());
        if (a.at_start) { ++side; CHECK(a.parent == "south"); CHECK(a.signed_for == 1); CHECK_FALSE(a.solid_across); CHECK(a.angle > 85.0f); }
        else ++end;
    }
    CHECK(side == 1);
    CHECK(end == 1);
    // the road's two ends: on the highway's edge, and at the plot
    const std::vector<glm::vec3>& P = highway::line_points(highway::road_line(ps::kRoad));
    REQUIRE(P.size() > 4);
    CHECK(glm::distance(glm::vec2(P.back().x, P.back().z), glm::vec2(R.arrive.x, R.arrive.z)) < 0.5f);
    CHECK(std::abs(P.back().y - R.arrive.y) < 0.05f);
    float steep = 0.0f;
    for (size_t i = 1; i < P.size(); ++i) steep = std::max(steep, std::abs(P[i].y - P[i - 1].y) / std::max(glm::distance(glm::vec2(P[i].x, P[i].z), glm::vec2(P[i - 1].x, P[i - 1].z)), 0.5f));
    CHECK(steep < 0.10f);
    highway::roadnet::reset();
}

TEST_CASE("police station: the perimeter fence closes the plot but for its two gateways, and the gateways are open", "[police_station][package]") {
    place_package::Package p;
    std::string err;
    REQUIRE(load_pkg(p, err));
    const std::string col = slurp(p.root + "/police.col");
    const std::vector<Box> bx = boxes(col, ps::kAt);
    struct Run { float x0, z0, x1, z1, h; };
    struct Gate { std::string kind; glm::vec3 p; float yaw, width; };
    std::vector<Run> runs; std::vector<Gate> gates;
    {
        std::istringstream in(col);
        std::string line;
        while (std::getline(in, line)) {
            Run r; Gate g; char kind[24] = {};
            if (std::sscanf(line.c_str(), "pfence %f %f %f %f %f", &r.x0, &r.z0, &r.x1, &r.z1, &r.h) == 5) runs.push_back(r);
            else if (std::sscanf(line.c_str(), "pgate %23s %f %f %f %f %f", kind, &g.p.x, &g.p.y, &g.p.z, &g.yaw, &g.width) == 6) { g.kind = kind; gates.push_back(g); }
        }
    }
    REQUIRE(runs.size() >= 8);
    REQUIRE(gates.size() == 2);
    // every run lies on the rectangle a metre inside the plot's edge, is 2.2 - 2.4 m high, and is SOLID along its length
    // (a walker's middle, knee to shoulder, every half metre)
    const float X = ps::kHalfX - 1.0f, Z = ps::kHalfZ - 1.0f;
    float length = 0.0f;
    for (const Run& r : runs) {
        INFO("run " << r.x0 << ", " << r.z0 << " .. " << r.x1 << ", " << r.z1);
        CHECK(r.h >= 2.2f); CHECK(r.h <= 2.4f);
        const bool along_z = r.x0 == r.x1;
        REQUIRE((along_z || r.z0 == r.z1));
        if (along_z) CHECK(std::abs(std::abs(r.x0) - X) < 1e-3f); else CHECK(std::abs(std::abs(r.z0) - Z) < 1e-3f);
        const float L = along_z ? r.z1 - r.z0 : r.x1 - r.x0;
        REQUIRE(L > 0.0f);
        length += L;
        for (float s = 0.05f; s < L; s += 0.5f)
            for (float h : { 0.5f, 1.4f }) {
                const glm::vec3 q = ps::kAt + glm::vec3(along_z ? r.x0 : r.x0 + s, h, along_z ? r.z0 + s : r.z0);
                CHECK(in_box(bx, q));
            }
    }
    // the runs and the gateways together are the whole rectangle
    float open = 0.0f;
    for (const Gate& g : gates) open += g.width;
    CHECK(std::abs(length + open - 2.0f * (2.0f * X + 2.0f * Z)) < 0.05f);
    // the gateways: on the fence's line where the road comes in (the west side), open across their whole width; the
    // vehicle gate is as wide as the road and more, and the lanes' anchors drive through it
    const std::vector<ps::Anchor> A = ps::parse_anchors(col, ps::kAt);
    for (const Gate& g : gates) {
        INFO("gate " << g.kind);
        CHECK(std::abs(g.p.x + X) < 1e-3f);
        const glm::vec2 f(std::sin(g.yaw), -std::cos(g.yaw)), r(-f.y, f.x);
        CHECK(f.x > 0.99f);                                                    // (the way in: east)
        for (float a = -0.5f * g.width + 0.35f; a <= 0.5f * g.width - 0.35f + 1e-3f; a += 0.25f)
            for (float d : { -1.0f, 0.0f, 1.0f, 3.0f })
                for (float h : { 0.4f, 1.0f, 1.8f })
                    CHECK_FALSE(in_box(bx, ps::kAt + g.p + glm::vec3(f.x * d + r.x * a, h, f.y * d + r.y * a)));
        if (g.kind == "vehicle") {
            CHECK(g.width >= 7.0f);
            CHECK(g.p.z == 0.0f);                                              // (the road arrives at the plot's middle)
            for (const char* n : { "entry_in", "entry_out" }) {
                const ps::Anchor* a = ps::find(A, n);
                REQUIRE(a);
                CHECK(std::abs(a->p.z - ps::kAt.z - g.p.z) < 0.5f * g.width - 1.2f);      // (a car's half width clear of the posts)
                CHECK(a->p.x > ps::kAt.x + g.p.x);                              // (inside the gate)
            }
        } else {
            CHECK(g.kind == "walk");
            CHECK(g.width >= 1.2f);
        }
    }
    // nothing the behaviour's author was promised stands outside the fence
    for (const ps::Anchor& a : A) { INFO(a.name); CHECK(std::abs(a.p.x - ps::kAt.x) < X - 0.5f); CHECK(std::abs(a.p.z - ps::kAt.z) < Z - 0.5f); }
}
