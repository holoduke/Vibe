#include "engine/world_places.h"
#include "engine/car_garage.h"
#include "engine/salvage_yard.h"
#include "game/world_map.h"
#include "npc/gallery.h"
#include "engine/gallery_targets.h"
#include "engine/gallery_damage_mesh.h"
#include "engine/gallery_drop.h"
#include "engine/bullet_mark.h"
#include "engine/gallery_weapons.h"
#include "game/resume.h"
#include "engine/vk_engine/people/cat_mesh.h"
#include "engine/airfield.h"
#include "engine/quarry.h"
#include "engine/terrain.h"

#include "home_level.h"
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <sstream>

using namespace vibe;
using namespace vibe::places;

// The launch site's outline is two discs since 2026-12-02: the pad's, 100 m inland, and the one where the pad stood
// (kLaunchRoadX: the coast road was planned on that ground). How far a point is from the nearer one's middle.
static float pad_dist(glm::vec2 p) {
    return std::min(glm::distance(p, glm::vec2(kLaunchSiteX, kLaunchSiteZ)), glm::distance(p, glm::vec2(kLaunchRoadX, kLaunchSiteZ)));
}

TEST_CASE("places: a level file is read, its mistakes named with their line", "[places]") {
    Registry R;
    std::string err;
    REQUIRE(R.parse("# a level\nplace a\n  shape disc 10 20 5   # round\n  clear rocks 3\nplace b\n  shape rect 0 0 10 10\n  clear rocks 1\n  clear props 2\n", &err));
    REQUIRE(R.all().size() == 2);
    REQUIRE(R.find("a") != nullptr);
    REQUIRE(R.find("a")->shape == Shape::Disc);
    REQUIRE(R.find("b")->claims.size() == 2);
    REQUIRE(R.layer("rocks") >= 0);
    REQUIRE(R.layer("props") >= 0);
    REQUIRE(R.layer("trees") == -1);
    REQUIRE(!R.blocked(R.layer("trees"), 5.0f, 5.0f));            // a layer nobody claims blocks nothing

    Registry B;
    REQUIRE(!B.parse("place a\n  shape disc 1 2\n", &err));
    REQUIRE(err.find("line 2") != std::string::npos);
    REQUIRE(!B.parse("shape disc 1 2 3\n", &err));                // before any place
    REQUIRE(!B.parse("place a\n  shape disc 1 2 3\nplace a\n  shape disc 1 2 3\n", &err));     // the name twice
    REQUIRE(!B.parse("place a\n  clear rocks 3\n", &err));        // no shape
    REQUIRE(!B.parse("place a\n  shape disc 1 2 3\n  clear rocks 3 4\n", &err));               // something left over
    REQUIRE(!B.parse("place a\n  shape disc 1 2 3\n  paint red\n", &err));
    REQUIRE(!B.loaded());                                         // nothing of a broken file is taken
    REQUIRE(B.all().empty());
}

TEST_CASE("places: disc, rect and code outlines with a margin and a reach", "[places]") {
    Registry R;
    R.code_shape("strip", [](float x, float, float reach) { return std::abs(x - 500.0f) < 10.0f + reach; });
    REQUIRE(R.parse("place d\n shape disc 100 100 20\n clear rocks 5\nplace r\n shape rect 200 0 220 40\n clear rocks 2\nplace s\n shape code strip\n clear rocks 1\nplace u\n shape code unknown\n clear rocks 1\n"));
    const int L = R.layer("rocks");
    REQUIRE(R.blocked(L, 100.0f, 124.0f));                        // 24 m from the centre: within 20 + 5
    REQUIRE(!R.blocked(L, 100.0f, 126.0f));
    REQUIRE(R.blocked(L, 100.0f, 126.0f, 2.0f));                  // ... a thing 2 m wide reaches it
    REQUIRE(R.blocked(L, 221.0f, 20.0f));
    REQUIRE(!R.blocked(L, 223.0f, 20.0f));
    REQUIRE(R.blocking(L, 221.0f, 20.0f)->id == "r");
    const std::vector<std::string> but{ "r" }, other{ "somebody else" };
    REQUIRE(R.blocking(L, 221.0f, 20.0f, 0.0f, &but) == nullptr);      // (leaving that one out)
    REQUIRE(R.blocking(L, 221.0f, 20.0f, 0.0f, &other)->id == "r");
    REQUIRE(R.blocked(L, 510.5f, 9999.0f));                       // the code outline: anywhere along it
    REQUIRE(!R.blocked(L, 512.0f, 9999.0f));
    REQUIRE(!R.blocked(L, -3000.0f, -3000.0f));                   // (an outline named and not given blocks nothing)
    REQUIRE(R.blocked(L, 100.0f, 400.0f, 280.0f));                // a reach larger than a grid cell (300 m from the disc: 20 + 5 + 280)
    REQUIRE(!R.blocked(L, 100.0f, 400.0f, 270.0f));
}

TEST_CASE("places: the grid answers as going through every place does", "[places]") {
    std::ostringstream f;
    uint32_t s = 7u;
    auto rnd = [&]() { s = s * 1664525u + 1013904223u; return float((s >> 8) & 0xFFFFu) / 65535.0f; };
    struct P { bool disc; float a, b, c, d, m; };
    std::vector<P> ps;
    for (int i = 0; i < 400; ++i) {
        P p{ rnd() < 0.5f, rnd() * 8000.0f - 4000.0f, rnd() * 8000.0f - 4000.0f, 0.0f, 0.0f, rnd() * 30.0f };
        if (p.disc) { p.c = rnd() * 60.0f; f << "place p" << i << "\n shape disc " << p.a << " " << p.b << " " << p.c << "\n clear rocks " << p.m << "\n"; }
        else { p.c = p.a + rnd() * 120.0f; p.d = p.b + rnd() * 120.0f; f << "place p" << i << "\n shape rect " << p.a << " " << p.b << " " << p.c << " " << p.d << "\n clear rocks " << p.m << "\n"; }
        ps.push_back(p);
    }
    // (one as large as a country: kept out of the grid, still found)
    f << "place huge\n shape rect -90000 9000 90000 9500\n clear rocks 0\n";
    Registry R;
    std::string err;
    REQUIRE(R.parse(f.str(), &err));
    // (the file's numbers are the text's: read them back as the registry has them)
    const int L = R.layer("rocks");
    int hits = 0;
    for (int i = 0; i < 20000; ++i) {
        const float x = rnd() * 9000.0f - 4500.0f, z = rnd() * 9000.0f - 4500.0f, r = rnd() < 0.2f ? rnd() * 200.0f : rnd() * 10.0f;
        bool slow = false;
        for (const Place& p : R.all()) {
            const float m = p.claims[0].margin;
            if (p.shape == Shape::Disc) slow = slow || glm::distance(glm::vec2(x, z), glm::vec2(p.a.x, p.a.y)) < p.a.z + m + r;
            else slow = slow || (x > p.a.x - m - r && x < p.a.z + m + r && z > p.a.y - m - r && z < p.a.w + m + r);
        }
        REQUIRE(R.blocked(L, x, z, r) == slow);
        hits += slow ? 1 : 0;
    }
    REQUIRE(hits > 500);
    REQUIRE(hits < 19500);
    REQUIRE(R.blocked(L, 50000.0f, 9200.0f));
}

// Shoreside (2026-12-03) is a place the file got AFTER the code's lists were retired: the old rules know nothing
// of it, so the comparisons below leave out its box and the reach of its rules (rocks 10 + 12, ground blend 28,
// woods 30).
static bool in_shoreside(float x, float z) {
    if (x > 395 && x < 622 && z > 1555 && z < 1778) return true;      // (Afterglow, the party centre: its terrace and the reach of the queries)
    if (x > 57 && x < 115 && z > 310 && z < 348) return true;             // (the castle's stone staircase, and the same reach)
    // Billboard footprints plus tree clearance and the legacy query radius.
    constexpr glm::vec2 boards[] = {{-1829,265},{1194,-2130},{2023,4890}};
    for (auto p : boards) if (std::abs(p.x-x)<=15 && std::abs(p.y-z)<=11) return true;
    // The six picnic decks, with their steps and the reach of rock queries.
    if (z>4600 && z<5120 && x>-2830 && x<-2250) {
        constexpr glm::vec2 decks[] = {{-2416,5042},{-2770,5092},{-2799,4821},{-2675,4661},{-2472,4628},{-2276,4776}};
        for (auto p : decks) if (std::abs(p.x-x)<=20 && std::abs(p.y-z)<=20) return true;
    }
    // Bruna Fishing Club, including its shore steps, pier and query margins.
    if (x>=-2529 && x<=-2485 && z>=5012 && z<=5071) return true;
    // Raven Point on the sea cliffs: car park, path and terrace with their blends and the reach of the queries.
    if (x>=1520 && x<=1672 && z>=-2020 && z<=-1934) return true;
    // Mount Bruna's parking terrace, including the rock and query margins.
    if (x>=-2557 && x<=-2488 && z>=3155 && z<=3235) return true;
    // West Court and the 34 m transition from the hotel terrace to the west slope.
    if (x >= 1492 && x <= 1720 && z >= 3990 && z <= 4202) return true;
    // Gannet Rock and the surrounding 166 m vegetation clearance, added after the legacy rules.
    if (glm::distance(glm::vec2(x,z), glm::vec2(3500.f,830.f)) < 192.f) return true;
    // Auto salvage terrace, driveway and woods margin.
    if (x >= -939 && x <= -810 && z >= 1430 && z <= 1530) return true;
    // Westvale yard, including its 38 m terrace blend.
    if (x >= -1066 && x <= -794 && z >= 1242 && z <= 1478) return true;
    if (x>1502 && x<1601 && z>1778 && z<1877) return true; // fire station terrace, planting and apron
    if (x>1505 && x<1607 && z>1876 && z<1974) return true; // Southside garage and planting margins
    // Northbank's terrace and the two hills projecting beyond its northern edge.
    if (x>-90 && x<1360 && z>-4640 && z<-3360) return true;
    if (x>440 && x<1355 && z>-4825 && z<-4640) return true;
    if (x>8 && x<678 && z>-4790 && z<-4640) return true;
    if (x > 1768 && x < 1876 && z > 4150 && z < 4209) return true; // hotel restaurants and rock clearance
    // Reclaimed port and its clearance margins, added after the legacy terrain rules.
    if (x > 480 && x < 584 && z > 1868 && z < 2048) return true; // gallery terrace and blend
    if (x > 2136 && x < 2264 && z > 4346 && z < 4574) return true;
    if (x > 1545.0f - 45.0f && x < 1617.0f + 45.0f && z > 1999.0f - 45.0f && z < 2051.0f + 45.0f) return true;      // (and the road works depot, 2026-12-04: made after the code's lists too)
    if (x > 1356.0f - 45.0f && x < 1440.0f + 45.0f && z > 2215.0f - 45.0f && z < 2300.0f + 45.0f) return true;
    if (x > 1272.0f - 45.0f && x < 1428.0f + 45.0f && z > 1604.0f - 45.0f && z < 1766.0f + 45.0f) return true;      // (and the shopping centre by the interchange, place mall 2026-12-09: ground blend 30, woods 30, rocks 10 + 12)
    if (x > 1565.0f - 75.0f && x < 1845.0f + 75.0f && z > -4060.0f - 75.0f && z < -3460.0f + 75.0f) return true;
    if (x > 1565.0f - 20.0f && x < 1605.0f + 20.0f && z > -523.0f - 20.0f && z < -487.0f + 20.0f) return true;          // (and the airfield's power yard: blend 14, rocks 4 + 12)
    if (x > 1785.0f - 20.0f && x < 1825.0f + 20.0f && z > 2487.0f - 20.0f && z < 2523.0f + 20.0f) return true;          // (and Shoreside's)      // (and the power station, 2026-12-06: ground blend 70, woods 60, rocks 14 + 12)      // (and the race track's paddock, 2026-12-04)
    // (and Shoreside's beach, 2026-12-06: its rectangle and the discs that round it out under the water)
    if (x > 2080.0f - 12.0f && x < 2220.0f + 12.0f && z > 2600.0f - 12.0f && z < 2820.0f + 12.0f) return true;      // (and its shoreface, place beach_shore 2026-12-07: clear rocks 12)
    if (x > 1932.0f - 24.0f && x < 1954.0f + 24.0f && z > 2628.0f - 24.0f && z < 2656.0f + 24.0f) return true;      // (and Shoreside's car park's north end, place shoreside_park 2026-12-07: woods 24, blend 20)
    if (x > 2018.0f - 45.0f && x < 2165.0f + 45.0f && z > 2617.0f - 45.0f && z < 2803.0f + 45.0f) return true;
    if (x > 1951.2f - 2.0f && x < 1990.0f + 2.0f && z > 2664.45f - 2.0f && z < 2669.55f + 2.0f) return true;      // (and the ground under the beach's way down, place beach_stairway 2026-12-08: a sink, no claims)
    if (x > 1802.0f - 45.0f && x < 1912.0f + 45.0f && z > 2275.0f - 45.0f && z < 2435.0f + 45.0f) return true;      // (and the police station and the prison, place police_station 2026-12-13: ground blend 30, woods 30, rocks 12 + 12)
    return x > 1862.0f - 45.0f && x < 1970.0f + 45.0f && z > 2536.0f - 45.0f && z < 2775.0f + 45.0f;
}

// Home's own file against the rules as they were typed into the code before it (rock_formations_gpu.cpp
// keep_out, world_props.cpp excluded): the same answer everywhere, so no rock and no tuft has moved.
TEST_CASE("places: home's file keeps the rocks and props where the code's lists kept them", "[places]") {
    std::stringstream ss(test::home_level_text(false, "mall spotting bruna_fuel poppy_cafe pine_ember tide_club river_jetty tower_gate airfield_gate"));      // (home.places and the place packages' own blocks: tests/home_level.h)
    Registry R;
    R.code_shape("airfield", [](float x, float z, float reach) { return airfield::clear_of(x, z, reach); });
    R.code_shape("quarry", [](float x, float z, float reach) { return quarry::clear_of(x, z, reach); });
    std::string err;
    REQUIRE(R.parse(ss.str(), &err));
    const int rocks = R.layer("rocks"), props = R.layer("props");
    REQUIRE(rocks >= 0);
    REQUIRE(props >= 0);
    auto old_rocks = [](float x, float z, float r) {
        if (x > kCastlePark[0] - 8.0f - r && x < kCastlePark[2] + 8.0f + r && z > kCastlePark[1] - 8.0f - r && z < kCastlePark[3] + 8.0f + r) return true;
        if (x > kStationRect[0] - 12.0f - r && x < kStationRect[2] + 12.0f + r && z > kStationRect[1] - 12.0f - r && z < kStationRect[3] + 12.0f + r) return true;
        if (airfield::clear_of(x, z, 20.0f + r)) return true;
        if (quarry::clear_of(x, z, r)) return true;
        if (glm::length(glm::vec2(x, z)) < 95.0f + r) return true;
        if (pad_dist(glm::vec2(x, z)) < 230.0f + r) return true;
        return false;
    };
    auto old_props = [](float x, float z) { return airfield::clear_of(x, z, 25.0f) || quarry::clear_of(x, z, 6.0f); };
    uint32_t s = 99u;
    auto rnd = [&]() { s = s * 1664525u + 1013904223u; return float((s >> 8) & 0xFFFFu) / 65535.0f; };
    int in_rocks = 0, in_props = 0;
    // everywhere, and close round each place (where the edges are)
    const glm::vec2 near_[5] = { { 0.0f, 0.0f }, { 113.0f, 335.0f }, { kStationX, kStationZ }, { kLaunchSiteX, kLaunchSiteZ }, { airfield::kOriginX, airfield::kOriginZ } };
    for (int i = 0; i < 200000; ++i) {
        float x, z;
        if (i % 2) { x = rnd() * 12000.0f - 6000.0f; z = rnd() * 12000.0f - 6000.0f; }
        else { const glm::vec2 c = near_[size_t(i / 2) % 5]; x = c.x + rnd() * 700.0f - 350.0f; z = c.y + rnd() * 700.0f - 350.0f; }
        const float r = rnd() < 0.5f ? 0.0f : rnd() * 12.0f;
        if (in_shoreside(x, z)) continue;          // (a place made after the code's lists: not in them)
        const bool a = old_rocks(x, z, r), b = R.blocked(rocks, x, z, r);
        REQUIRE(a == b);
        REQUIRE(old_props(x, z) == R.blocked(props, x, z, 0.0f));
        in_rocks += a ? 1 : 0; in_props += old_props(x, z) ? 1 : 0;
    }
    REQUIRE(in_rocks > 1000);
    REQUIRE(in_props > 100);

    // the streamed woods (veg_stream.cpp in_home, as it was typed)
    const int trees = R.layer("trees");
    REQUIRE(trees >= 0);
    int in_trees = 0, differ = 0;
    for (int i = 0; i < 200000; ++i) {
        const float x = rnd() * 6000.0f - 2000.0f, z = rnd() * 6000.0f - 3000.0f;
        if (in_shoreside(x, z)) continue;
        const bool a = (std::abs(x) < 1000.0f && std::abs(z) < 1000.0f) || pad_dist(glm::vec2(x, z)) < 150.0f || airfield::clear_of(x, z, 12.0f);
        differ += a != R.blocked(trees, x, z, 0.0f) ? 1 : 0;
        in_trees += a ? 1 : 0;
    }
    REQUIRE(differ == 0);
    REQUIRE(in_trees > 10000);

    // where the models stand: the file says what the code's constants said
    auto same = [&](const char* id, glm::vec3 was) {
        const Place* p = R.find(id);
        return p && p->has_at && p->at == was && R.origin(id, glm::vec3(-1.0f)) == was;
    };
    REQUIRE(same("office", glm::vec3(kLaunchSiteX, kLaunchSiteH, kLaunchSiteZ - 86.0f)));
    REQUIRE(same("houses", glm::vec3(kLaunchSiteX, kLaunchSiteH, kLaunchSiteZ - 132.0f)));
    REQUIRE(same("service_station", glm::vec3(kStationX, kStationH, kStationZ)));
    REQUIRE(same("tower", glm::vec3(kTowerX, kTowerH, kTowerZ)));
    REQUIRE(same("hospital", glm::vec3(kHospitalX, kTowerH, kHospitalZ)));
    REQUIRE(same("airfield", glm::vec3(airfield::kOriginX, airfield::kLevel, airfield::kOriginZ)));
    REQUIRE(same("quarry", glm::vec3(quarry::kOriginX, quarry::kF, quarry::kOriginZ)));
    REQUIRE(R.origin("nowhere", glm::vec3(1.0f, 2.0f, 3.0f)) == glm::vec3(1.0f, 2.0f, 3.0f));      // (not in the file: the caller's own)
    REQUIRE(R.origin("castle", glm::vec3(7.0f)) == glm::vec3(7.0f));                                // (a place without an `at`)
}

TEST_CASE("places: a ground shape levels its outline and gives the ground back over its blend", "[places]") {
    Registry R;
    std::string err;
    REQUIRE(R.parse("place a\n shape rect 0 0 100 50\n ground flat 10 blend 20 with b\nplace b\n shape rect 100 0 150 50\nplace c\n shape disc 1000 1000 30\n ground flat 5 blend 10\n", &err));
    REQUIRE(R.stamps().size() == 2);
    REQUIRE(R.stamps()[0].shapes.size() == 2);
    REQUIRE(R.ground(77.0f, 50.0f, 25.0f) == 10.0f);              // on the outline: level
    REQUIRE(R.ground(77.0f, 125.0f, 25.0f) == 10.0f);             // ... and on the one named after `with`
    REQUIRE(R.ground(77.0f, 50.0f, 71.0f) == 77.0f);              // past the blend: the ground as it was
    const float mid = R.ground(77.0f, 50.0f, 60.0f);              // half way out: half way between
    REQUIRE(mid > 43.0f);
    REQUIRE(mid < 44.0f);
    REQUIRE(R.ground(77.0f, 1000.0f, 1029.0f) == 5.0f);           // the disc
    REQUIRE(R.ground(77.0f, 1000.0f, 1041.0f) == 77.0f);
    REQUIRE(R.ground(77.0f, -5000.0f, 9000.0f) == 77.0f);         // nowhere near anything
    // no step anywhere along a line out of the terrace
    float prev = R.ground(77.0f, 50.0f, 40.0f);
    for (float z = 40.0f; z < 80.0f; z += 0.05f) {
        const float g = R.ground(77.0f, 50.0f, z);
        REQUIRE(std::abs(g - prev) < 0.5f);
        REQUIRE(g >= prev - 1e-4f);
        prev = g;
    }
    // what the file may not say
    Registry B;
    REQUIRE(!B.parse("place a\n shape code x\n ground flat 1 blend 2\n", &err));              // an outline in code has no numbers to level
    REQUIRE(!B.parse("place a\n shape disc 0 0 1\n ground flat 1 blend 0\n", &err));          // no blend: a cliff
    REQUIRE(!B.parse("place a\n shape disc 0 0 1\n ground flat 1 blend 2 with nobody\n", &err));
    REQUIRE(!B.parse("place a\n shape disc 0 0 1\n ground flat 1 blend 2\n ground flat 3 blend 2\n", &err));
    REQUIRE(!B.parse("place a\n shape disc 0 0 1\n ground bumpy 1\n", &err));
}

TEST_CASE("places: the shader's copy holds each shape's numbers, by cell", "[places][cells]") {
    Registry S;
    REQUIRE(S.parse("place a\n shape rect 0 0 10 10\n ground flat 1 blend 2\n"));
    GpuGround g;
    S.fill_gpu_grid(g, glm::vec2(0.0f));
    REQUIRE(g.shapes == 1); REQUIRE(g.left_out == 0); REQUIRE(g.dropped == 0);
    REQUIRE(g.cell.size() == size_t(kGgLevels) * kGgWin * kGgWin);
    // its box (-2 .. 12) touches the cells -1 and 0 of both windows: four cells each, one entry a cell
    size_t with = 0;
    for (const uint32_t c : g.cell) with += (c & 255u);
    REQUIRE(with == 8);
    // the cell under (5, 5): one entry -> the record: box, hb, p0, p1, then the outline
    const uint32_t cw = g.cell[size_t(0 - g.org[0].y) * kGgWin + size_t(0 - g.org[0].x)];
    REQUIRE((cw & 255u) == 1u);
    const size_t e = cw >> 8, b = size_t(g.v[e >> 2][int(e & 3)]);
    REQUIRE(g.v[b] == glm::vec4(-2.0f, -2.0f, 12.0f, 12.0f));
    REQUIRE(g.v[b + 1] == glm::vec4(1.0f, 2.0f, float(b + 4), 1.0f));
    REQUIRE(g.v[b + 3] == glm::vec4(0.0f));                         // (a blend all round: nothing by side)
    REQUIRE(g.v[b + 4] == glm::vec4(5.0f, 5.0f, 5.0f, 5.0f));
    REQUIRE(S.ground_gpu(g, 50.0f, 5.0f, 5.0f) == 1.0f);
    // the block's bytes: the head, the cells, the lists and records
    std::vector<unsigned char> raw(g.bytes());
    g.pack(raw.data());
    REQUIRE(raw.size() == 64 + size_t(kGgLevels) * kGgWin * kGgWin * 4 + g.v.size() * 16);
    REQUIRE(std::memcmp(raw.data() + 64 + 4 * (size_t(0 - g.org[0].y) * kGgWin + size_t(0 - g.org[0].x)), &cw, 4) == 0);
    // the windows stay while the camera is near their middle, and are made again when it has left it or the level is another
    REQUIRE(!S.gpu_grid_stale(g, glm::vec2(0.0f)));
    REQUIRE(!S.gpu_grid_stale(g, glm::vec2(64.0f * float(kGgSnap / 2 + kGgHold - kGgSnap / 2), 0.0f)));
    REQUIRE(S.gpu_grid_stale(g, glm::vec2(64.0f * float(kGgSnap / 2 + kGgHold + 1), 0.0f)));
    Registry S2;
    REQUIRE(S2.parse("place a\n shape rect 0 0 10 10\n ground flat 1 blend 2\n"));
    REQUIRE(S2.gpu_grid_stale(g, glm::vec2(0.0f)));
    // (2026-12-08) a side's own blend reaches the shader too - it drew `blend` all round before
    Registry T;
    REQUIRE(T.parse("place a\n shape rect 0 0 10 10\n ground flat 1 blend 20 north 5\n"));
    T.fill_gpu_grid(g, glm::vec2(0.0f));
    REQUIRE(T.ground(50.0f, 5.0f, -6.0f) == 50.0f);              // 6 m north: past its 5 m
    REQUIRE(T.ground(50.0f, 5.0f, 16.0f) < 50.0f);               // 6 m south: still in its 20 m
    REQUIRE(T.ground_gpu(g, 50.0f, 5.0f, -6.0f) == 50.0f);
    REQUIRE(std::abs(T.ground_gpu(g, 50.0f, 5.0f, 16.0f) - T.ground(50.0f, 5.0f, 16.0f)) < 1e-4f);
    // ... and the broken edge's number
    Registry U;
    REQUIRE(U.parse("place a\n shape rect 0 0 10 10\n ground slope 1 at 0 0 to 2 at 10 0 blend 20 rough 7\n"));
    U.fill_gpu_grid(g, glm::vec2(0.0f));
    for (float x = -40.0f; x < 50.0f; x += 1.7f) REQUIRE(std::abs(U.ground_gpu(g, 50.0f, x, 3.0f) - U.ground(50.0f, x, 3.0f)) < 1e-4f);
    // a buffer too small for the lists and records: nothing is drawn rather than half a list (and it says so)
    S.fill_gpu_grid(g, glm::vec2(0.0f), 2);
    REQUIRE(g.left_out == 2); REQUIRE(g.v.empty());
    REQUIRE(S.ground_gpu(g, 50.0f, 5.0f, 5.0f) == 50.0f);
    // a level without shapes
    Registry E;
    REQUIRE(E.parse("place a\n shape rect 0 0 10 10\n"));
    E.fill_gpu_grid(g, glm::vec2(0.0f));
    REQUIRE(g.shapes == 0);
    REQUIRE(E.ground_gpu(g, 50.0f, 5.0f, 5.0f) == 50.0f);
}

// THE CELLS GIVE WHAT THE WALK OVER ALL SHAPES GIVES (2026-12-09: the shader walked a list of the nearest 40 at every
// height; now it asks one cell of a window round the camera - world_places.h GpuGround). A made-up level of every kind
// of shape, small and kilometres wide, overlapping, with order keys; the walk over all of them is done here by
// registries of ONE place each, laid in the level's order.
TEST_CASE("places: the shader's cells give the ground of the walk over every shape", "[places][cells]") {
    uint32_t seed = 4242u;
    auto rnd = [&]() { seed = seed * 1664525u + 1013904223u; return float((seed >> 8) & 0xFFFFFFu) / 16777216.0f; };
    const int n = 400;
    std::vector<std::string> block;
    std::string all;
    char line[400];
    for (int i = 0; i < n; ++i) {
        // (most are plots of tens of metres; every tenth is hundreds of metres to kilometres wide: many cells)
        const float x = std::round((rnd() - 0.5f) * 12000.0f), z = std::round((rnd() - 0.5f) * 12000.0f);
        const float big = (i % 10 == 0) ? 200.0f + rnd() * 1500.0f : 10.0f + rnd() * 90.0f;
        const float hx = std::round(big), hz = std::round(big * (0.5f + rnd()));
        std::string t = "place p" + std::to_string(i) + "\n";
        if (i % 3 == 0) std::snprintf(line, sizeof(line), " shape disc %.0f %.0f %.0f\n", double(x), double(z), double(hx));
        else if (i % 7 == 0) std::snprintf(line, sizeof(line), " shape rect %.0f %.0f %.0f %.0f\n shape disc %.0f %.0f %.0f\n", double(x - hx), double(z - hz), double(x + hx), double(z + hz), double(x + hx), double(z), double(0.5f * hz));
        else std::snprintf(line, sizeof(line), " shape rect %.0f %.0f %.0f %.0f\n", double(x - hx), double(z - hz), double(x + hx), double(z + hz));
        t += line;
        const float lvl = std::round(20.0f + rnd() * 40.0f), bl = std::round(4.0f + rnd() * 60.0f);
        switch (i % 5) {
        case 0: std::snprintf(line, sizeof(line), " ground flat %.0f blend %.0f\n", double(lvl), double(bl)); break;
        case 1: std::snprintf(line, sizeof(line), " ground slope %.0f at %.0f %.0f to %.0f at %.0f %.0f blend %.0f rough %.0f\n", double(lvl), double(x - hx), double(z), double(lvl + 9.0f), double(x + hx), double(z + 5.0f), double(bl), double(std::round(rnd() * 20.0f))); break;
        case 2: std::snprintf(line, sizeof(line), " ground sink %.1f feather -3 -0.5\n", double(0.5f + rnd())); break;
        case 3: std::snprintf(line, sizeof(line), " ground flat %.0f blend %.0f%s\n", double(lvl), double(bl), (i % 3 != 0 && i % 7 != 0) ? " north 5 east 30" : " rough 12"); break;
        default: std::snprintf(line, sizeof(line), " ground flat %.0f blend %.0f\n woods %.0f %.0f\n", double(lvl), double(bl), double(std::round(rnd() * 10.0f)), double(std::round(20.0f + rnd() * 40.0f))); break;
        }
        t += line;
        if (i % 4 == 0) t += " order " + std::to_string(int(rnd() * 7.0f) - 3) + "\n";
        block.push_back(t);
        all += t;
    }
    Registry R;
    std::string err;
    { const bool ok = R.parse(all, &err); INFO(err); REQUIRE(ok); }
    std::vector<Registry> one(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i) REQUIRE(one[size_t(i)].parse(block[size_t(i)], &err));
    // (the laying order: the level's - each place's ground once)
    std::vector<int> lay;
    for (const Stamp& s : R.stamps()) if (s.kind != Stamp::Woods) lay.push_back(std::atoi(R.all()[s.place].id.c_str() + 1));
    REQUIRE(lay.size() == size_t(n));
    auto walk = [&](float h, float x, float z) { for (const int i : lay) h = one[size_t(i)].ground(h, x, z); return h; };
    auto land = [](float x, float z) { return 40.0f + 6.0f * std::sin(0.011f * x) + 5.0f * std::cos(0.013f * z); };

    const glm::vec2 cams[] = { glm::vec2(0.0f), glm::vec2(1023.9f, -2048.0f), glm::vec2(-5000.0f, 4100.0f), glm::vec2(5990.0f, 5990.0f), glm::vec2(40000.0f, 0.0f), glm::vec2(-300000.0f, 20000.0f) };
    size_t points = 0, changed = 0, far_flat = 0;
    for (const glm::vec2 cam : cams) {
        GpuGround g;
        R.fill_gpu_grid(g, cam);
        REQUIRE(g.left_out == 0); REQUIRE(g.dropped == 0);
        // (what the coarse window covers: inside it the ground must be the walk's, outside it the land's)
        const glm::vec2 lo = glm::vec2(g.org[1]) * kGgCell[1], hi = glm::vec2(g.org[1] + kGgWin) * kGgCell[1];
        REQUIRE(cam.x - lo.x >= 26000.0f); REQUIRE(hi.x - cam.x >= 26000.0f);       // (a place 5 km off keeps its terrace: 26 km at least on every side)
        REQUIRE(cam.y - lo.y >= 26000.0f); REQUIRE(hi.y - cam.y >= 26000.0f);
        auto check = [&](float x, float z) {
            const float h = land(x, z), w = walk(h, x, z);
            const bool in = x >= lo.x && x < hi.x && z >= lo.y && z < hi.y;
            const float gp = R.ground_gpu(g, h, x, z);
            INFO("camera " << cam.x << " " << cam.y << " point " << x << " " << z);
            if (in) { REQUIRE(std::abs(gp - w) < 1e-3f); REQUIRE(std::abs(R.woods_gpu(g, x, z) - R.woods(x, z)) < 1e-5f); }
            else { REQUIRE(gp == h); far_flat += w != h; }
            REQUIRE(std::abs(R.ground(h, x, z) - w) < 1e-3f);          // (and the CPU's own grid)
            ++points; changed += w != h;
        };
        // anywhere
        for (int k = 0; k < 2500; ++k) check((rnd() - 0.5f) * 14000.0f, (rnd() - 0.5f) * 14000.0f);
        // ON the cells' borders of both windows, and a float's step either side
        for (int k = 0; k < 600; ++k) {
            const float cell = kGgCell[k & 1];
            const float bx = std::round((rnd() - 0.5f) * 13000.0f / cell) * cell, oz = (rnd() - 0.5f) * 13000.0f;
            for (const float x : { std::nextafter(bx, -1e9f), bx, std::nextafter(bx, 1e9f) }) { check(x, oz); check(oz, x); }
            check(bx, std::round(oz / cell) * cell);          // (a corner of four cells)
        }
        // on every tenth shape's box edges and corners (where a list must still hold it)
        for (size_t i = 0; i < R.stamps().size(); i += 10) {
            const glm::vec4 b = R.stamps()[i].box;
            for (int k = 0; k <= 8; ++k) {
                const float t = float(k) / 8.0f, x = b.x + (b.z - b.x) * t, z = b.y + (b.w - b.y) * t;
                check(x, b.y); check(x, b.w); check(b.x, z); check(b.z, z); check(x, z);
            }
        }
        // the fine window's edge: the coarse cells carry on with the same ground
        const float ex = float(g.org[0].x) * kGgCell[0], ez = float(g.org[0].y + kGgWin) * kGgCell[0];
        for (int k = 0; k < 400; ++k) { const float o = (rnd() - 0.5f) * 8000.0f; check(ex - 0.01f, cam.y + o); check(ex + 0.01f, cam.y + o); check(cam.x + o, ez - 0.01f); check(cam.x + o, ez + 0.01f); }
    }
    INFO(points << " points, " << changed << " on a shape");
    REQUIRE(points > 40000);
    REQUIRE(changed > 10000);
    REQUIRE(far_flat > 100);         // (the camera 300 km off: the level is beyond both windows - the land's ground there)
}

// THE BROKEN EDGE (`rough`, 2026-12-08: "the corner of mountains near the hangar and landing strip is very straight"):
// the outline and all inside it stay level; out from it the level reaches 0 .. rough m further, unevenly, and the land
// comes back over 0.6 - 1.4 blends, without a step; the foot of the cut is no longer a line parallel to the outline.
TEST_CASE("places: a rough edge keeps the outline level and breaks the line of the cut", "[places]") {
    Registry R;
    std::string err;
    REQUIRE(R.parse("place a\n shape rect 0 0 1000 400\n ground flat 50 blend 60 rough 22\n", &err));
    uint32_t s = 99u;
    auto rnd = [&]() { s = s * 1664525u + 1013904223u; return float((s >> 8) & 0xFFFFu) / 65535.0f; };
    for (int i = 0; i < 20000; ++i) REQUIRE(R.ground(120.0f, rnd() * 1000.0f, rnd() * 400.0f) == 50.0f);      // on and inside: level
    for (int i = 0; i < 2000; ++i) REQUIRE(R.ground(120.0f, rnd() * 1000.0f, -107.0f - rnd() * 50.0f) == 120.0f);   // past 22 + 1.4 x 60: as it was
    // along the north side: where the level ends (the cut's foot) and where the land is back (its crest) wander
    float foot_lo = 1e9f, foot_hi = -1e9f, crest_lo = 1e9f, crest_hi = -1e9f;
    for (float x = 0.0f; x <= 1000.0f; x += 5.0f) {
        float foot = 0.0f, crest = 0.0f, prev = 50.0f;
        for (float d = 0.0f; d < 110.0f; d += 0.25f) {
            const float g = R.ground(120.0f, x, -d);
            REQUIRE(g >= prev - 0.1f);                // the cut rises outward (a hollow of a few cm where the edge wanders: allowed)
            REQUIRE(g - prev < 1.0f);                 // no step (0.25 m apart)
            if (g <= 50.0f + 1e-4f) foot = d;
            if (g < 120.0f - 1e-3f) crest = d;
            prev = g;
        }
        foot_lo = std::min(foot_lo, foot); foot_hi = std::max(foot_hi, foot);
        crest_lo = std::min(crest_lo, crest); crest_hi = std::max(crest_hi, crest);
    }
    REQUIRE(foot_hi - foot_lo > 12.0f);
    REQUIRE(crest_hi - crest_lo > 30.0f);
    // what the file may not say
    Registry B;
    REQUIRE(!B.parse("place a\n shape rect 0 0 1 1\n ground flat 1 blend 2 north 1 rough 3\n", &err));     // sides or rough
    REQUIRE(!B.parse("place a\n shape rect 0 0 1 1\n ground sink 1 feather -1 0 rough 3\n", &err));
    REQUIRE(!B.parse("place a\n shape rect 0 0 1 1\n woods 1 2 rough 3\n", &err));
}

TEST_CASE("street cats walk independently and stop at a step", "[cats][places]") {
    using namespace vibe;
    street_cats::Colony colony;
    auto& cat=colony.cats[0];
    cat.active=true;
    cat.at=cat.home=glm::vec3(5000,3,5100);
    cat.goal=cat.at-glm::vec3(0,0,3);
    const auto floor=[](float,float z){return z<5099.f ? 2.f : 3.f;};
    const auto clear=[](glm::vec3,glm::vec3){return true;};
    const std::vector<npc::View> walkers;
    for (int i=0;i<100;++i) {
        colony.tick(.02f,cat.home,walkers,0.f,floor,clear);
        CHECK(cat.at.y==3.f);
        CHECK(cat.at.z>=5099.f);
    }
    CHECK(cat.at.z<5099.25f);
    CHECK(cat.speed==0.f);
    int parts=0;
    for (const auto& m : street_cats::pose(cat)) {
        ++parts;
        CHECK(std::isfinite(glm::determinant(m)));
    }
    CHECK(parts==31);
    colony.tick(.02f,glm::vec3(0),walkers,0.f,floor,clear);
    CHECK_FALSE(cat.active);
}

TEST_CASE("a resting cat rises before walking away", "[cats][places]") {
    using namespace vibe;
    street_cats::Colony colony;
    auto& cat=colony.cats[0];
    cat.active=true;
    cat.at=cat.home=glm::vec3(5000,3,5100);
    cat.goal=cat.at-glm::vec3(0,0,3);
    cat.rest=3.f;
    float peak=0.f;
    for (int i=0;i<200;++i) {
        colony.tick(.02f,cat.home,std::vector<npc::View>{},0.f,
                    [](float,float){return 3.f;},[](glm::vec3,glm::vec3){return true;});
        peak=std::max(peak,cat.sit);
        if (cat.sit>0.f) REQUIRE(cat.speed==0.f);
    }
    CHECK(peak==1.f);
    CHECK(cat.sit==0.f);
    CHECK(cat.at.z<5099.6f);
}

TEST_CASE("cat contact, stride and tail continuity", "[cats][places]") {
    using namespace vibe::street_cats;
    Cat c{};
    c.speed=.71f;
    c.step=.21f;
    const Vec foot(-.046f,.04f,-.162f);
    const auto a=pose(c);
    c.step+=.1f;
    c.at.z-=.0432f;
    const auto b=pose(c);
    CHECK(glm::distance(point(a[9],foot),point(root_of(c)*b[9],foot))<.0001f);
    c.step=.78f;
    CHECK(point(pose(c)[9],foot).y>foot.y+.035f);
    c.slope=glm::vec2(.24f,-.07f);
    const Vec normal(-c.slope.x,1,-c.slope.y);
    CHECK(std::abs(glm::dot(normal,point(root_of(c),Vec(.04f,0,-.17f))-c.at))<.0001f);
    for (int j=0;j<=32;++j) {
        c.sit=j/32.f;
        c.clock=j*.12f;
        c.speed=0;
        const auto bones=pose(c);
        for (int k=1;k<10;++k) {
            Vec joint(0,.259f,.18f+.034f*k);
            CHECK(glm::distance(point(bones[18+k],joint),point(bones[19+k],joint))<.0001f);
        }
    }
}

TEST_CASE("street cat skin is valid at each detail level", "[cats][places]") {
    using namespace vibe::street_cats;
    Model model;
    REQUIRE(model.load());
    REQUIRE(model.levels[0].indices.size() > model.levels[1].indices.size());
    REQUIRE(model.levels[1].indices.size() > model.levels[2].indices.size());
    CHECK(model.levels[2].indices.size() < 12000);
    Cat c{};
    for (auto& level:model.levels) {
        REQUIRE(level.samples.size()>1000);
        for (int i=0;i<10;++i) {
            c.speed=i<8?.81f:0.f;
            c.step=i/8.f;
            c.sit=i==9?1.f:0.f;
            c.clock=i*.57f;
            const auto bones=pose(c);
            float low=1.f,high=-1.f;
            for (const Sample& v:level.samples) {
                const auto p=deform(v,bones);
                if (!std::isfinite(glm::length(p))) FAIL("nonfinite cat vertex");
                low=std::min(low,p.y);
                high=std::max(high,p.y);
            }
            CAPTURE(i,low,high);
            CHECK(low>-.008f);
            CHECK(low<.005f);
            CHECK(high>.30f);
            CHECK(high<.68f);
        }
    }
}

TEST_CASE("Gulls Eye issues two independent guns from the arrivals side", "[places][gallery]") {
    using namespace vibe::gallery_weapons;
    vibe::game::Resume player;
    player.inventory.starter = false;
    REQUIRE(player.inventory.empty());
    CHECK_FALSE(player.inventory.take(4, true));
    for (const int slot : {2,3}) {
        const auto target = pad(slot);
        const auto eye = centre + glm::vec3(0,.42f,-1.23f);
        CHECK(aimed_weapon(eye,glm::normalize(target-eye)) == slot);
        for (const float z : {-3.f, 1.f}) {
            const auto outside = centre + glm::vec3(0,.42f,z);
            CHECK(aimed_weapon(outside,glm::normalize(target-outside)) == 0);
        }
        REQUIRE(player.inventory.take(slot,true));
        CHECK_FALSE(player.inventory.take(slot,true));
        CHECK(player.inventory.has(slot));
        CHECK(player.inventory.available(slot));
    }
    std::stringstream save;
    player.write(save);
    auto inventory = vibe::game::Resume::read(save).inventory;
    CHECK(inventory.slots() == ((1u<<2) | (1u<<3)));
    CHECK_FALSE(inventory.available(2,true));
    CHECK_FALSE(inventory.available(3,true));
    CHECK(inventory.take(3));
    inventory = {false};
    CHECK(inventory.empty());
    CHECK(inventory.available(2,true));
    CHECK(inventory.available(3,true));
}

TEST_CASE("Gulls Eye keeps Use on the gun under the crosshair across the display", "[places][gallery]") {
    using namespace vibe::gallery_weapons;
    constexpr glm::vec3 forward{0,0,1};
    for (const int slot : {2,3}) {
        for (const float distance : {.66f, 1.32f, 2.5f}) {
            const auto eye = pad(slot) + glm::vec3(0,.45f,-distance);
            CHECK(aimed_weapon(eye,forward) == slot);
            CHECK(aimed_weapon(eye - glm::vec3(0,.7f,0),forward) == slot);
            CHECK(aimed_weapon(eye,glm::normalize(pad(slot)-eye)) == slot);
            CHECK(aimed_weapon(eye,-forward) == 0);
            CHECK(aimed_weapon(eye,glm::normalize(forward + glm::vec3(0,1,0))) == 0);
            CHECK(aimed_weapon(eye,glm::normalize(forward - glm::vec3(0,2,0))) == 0);
        }
    }

    const auto eye = centre + glm::vec3(0,.55f,-1.32f);
    // Same view direction and body, different shoulders. The right shoulder
    // looks directly at the pistol label, even with the rifle nearer the body.
    const auto look = glm::normalize(glm::vec3(0,-.18f,1));
    const auto right = glm::vec3(-.65f,.3f,0) - 3.3f*look;
    CHECK(aimed_weapon(eye,look,{},right) == 3);
    CHECK(aimed_weapon(eye,look,{},right + glm::vec3(1.3f,0,0)) == 2);
    CHECK(aimed_weapon(eye + glm::vec3(0,0,-1.5f),look,{},right) == 0);

    const auto gap = centre + glm::vec3(-.18f,.45f,-1.25f);
    vibe::game::Inventory rack{false};
    CHECK(aimed_weapon(gap,forward,rack) == 2);
    REQUIRE(rack.take(2,true));
    CHECK(aimed_weapon(gap,forward,rack) == 3);
    CHECK(aimed_weapon(eye,forward,rack) == 3);
    CHECK(aimed_weapon(eye,glm::normalize(pad(2)-eye),rack) == 0);
    REQUIRE(rack.take(3,true));
    CHECK(aimed_weapon(gap,forward,rack) == 0);
}

TEST_CASE("Gulls Eye target faces stop shots at the numbers on the lane signs", "[places][gallery]") {
    using M = impact_sparks::Mat;
    std::ifstream file(VIBE_SOURCE_DIR "/levels/city/places/gallery/gallery.col");
    REQUIRE(file.good());
    struct Box { glm::vec3 lo, hi; };
    std::vector<Box> boxes;
    int bays=0;
    for (std::string line; std::getline(file,line); ) {
        std::istringstream input(line);
        std::string kind;
        input >> kind;
        if (kind=="box") {
            Box b;
            REQUIRE(input >> b.lo.x >> b.lo.y >> b.lo.z >> b.hi.x >> b.hi.y >> b.hi.z);
            boxes.push_back(b);
        } else if (kind=="bay") {
            float x,y,z;
            REQUIRE(input >> x >> y >> z);
            CHECK(z < -18.f);
            CHECK(std::abs(x) > 4.f);
            ++bays;
        }
    }
    CHECK(bays==14);
    for (const auto& lane : gallery_targets::lanes) {
        for (bool steel : {false,true}) {
            const float dx=steel ? 1.18f : 0.f;
            const float distance=float(steel ? lane.steel : lane.card);
            const float y=steel ? 1.33f : 1.45f;
            CAPTURE(lane.x,steel,distance);
            float first=200.f;
            for (const auto& b : boxes) {
                if (b.hi.y<y || b.lo.y>y || b.lo.z<1.f) continue;
                const float x=lane.x+dx*(b.lo.z-1.f)/distance;
                if (x>=b.lo.x && x<=b.hi.x) first=std::min(first,b.lo.z-1.f);
            }
            REQUIRE(first==distance);
            const glm::vec3 face(lane.x+dx,y,1.f+first);
            const auto post=face+glm::vec3(steel ? .58f : .35f,0,.09f);
            CHECK(gallery_targets::material(post,M::Stone)==(steel ? M::Metal : M::Wood));
            CHECK(gallery_targets::material(face,M::Stone)==M::Stone);  // no static target left behind
            CHECK(gallery_targets::material(face+glm::vec3(.5f,0,0),M::Stone)==M::Stone);
            CHECK(gallery_targets::material(face+glm::vec3(0,0,.2f),M::Stone)==M::Stone);
        }
    }
}

TEST_CASE("Gulls Eye shots cut the card and dent the plate in the exported model", "[places][gallery]") {
    using namespace vibe::gallery_targets;
    const auto groups = game::load_mesh_groups(VIBE_SOURCE_DIR "/levels/city/places/gallery/gallery.mesh");
    Range range;
    for (int id=0; id<count; ++id) {
        const auto c=centre(id);
        const auto start=c+glm::vec3(.027f,-.008f,-2.f);
        const glm::vec3 step(0,0,4.f);
        CHECK(range.trace(start,step,.2f).id==-1);
        const Hit contact=range.trace(start,step,1.f);
        REQUIRE(contact.id==id);
        auto& panel=range.panels[id];
        panel.strike(contact,1.f);
        CHECK(range.trace(start,step,1.f).id==(steel(id) ? id : -1));
        CHECK(range.trace(start+glm::vec3(.06f,0,0),step,1.f).id==id);

        // Independent triangle tests against every original layer and the
        // rebuilt model. No opaque disk can substitute for the through hole.
        auto trace=[&](const game::LevelMesh& m,float& t) {
            glm::vec3 n;
            for (size_t j=0;j<m.idx.size();j+=3)
                bullet_mark::triangle(start,step,m.verts.at(m.idx[j]).p,m.verts.at(m.idx[j+1]).p,
                                      m.verts.at(m.idx[j+2]).p,t,n);
        };
        float before=2.f, after=2.f;
        const auto prefix="face_"+std::to_string(id)+".";
        for (const auto& g:groups) if (g.name.starts_with(prefix)) {
            trace(g.mesh,before);
            auto mesh=damaged(g.mesh,g.name.substr(prefix.size()),id,panel);
            trace(mesh,after);
        }
        CAPTURE(id,before,after);
        REQUIRE(before<.5f);
        if (steel(id)) {
            CHECK(after>before+.001f);
            CHECK(after<.5f);
        } else CHECK(after==2.f);
    }
}

TEST_CASE("Gulls Eye moving targets retain hits and leave the shot path when released", "[places][gallery]") {
    using namespace vibe::gallery_targets;
    for (int id : {0,1}) {
        Range range;
        auto& p=range.panels[id];
        const auto c=centre(id);
        auto aim=[&](glm::vec3 local) {
            const auto v=glm::vec3(p.pose[2]);
            return range.trace(glm::vec3(p.pose*glm::vec4(local,1))-v,2.f*v,1.f);
        };
        auto h=aim(c);
        REQUIRE(h.id==id);
        p.strike(h,1.f);
        for (int j=0;j<20;++j) p.swing_step(id,1.f/60.f);
        CHECK(p.swing<0.f);
        CHECK(aim(c).id==(steel(id) ? id : -1));
        for (int side : {0,1}) {
            h=aim(fastener(id,side));
            REQUIRE(h.id==id);
            p.strike(h,1.f);
            for (int j=0;j<15;++j) p.swing_step(id,1.f/60.f);
            if (!side) {
                CHECK(p.broken==1);
                CHECK(p.lean>0.f);
            }
        }
        REQUIRE(p.broken==3);
        PhysicsWorld world;
        const auto initial=world.body_count();
        Drop falling;
        bool bounced=false;
        const glm::vec3 origin(532,61,1918);
        for (int j=0;j<480 && p.moving;++j) {
            bounced |= falling.step(world,p,id,origin,1.f/60.f,[](float,float){return 60.5f;});
            world.step(1.f/60.f);
        }
        CHECK(bounced);
        CHECK_FALSE(p.moving);
        CHECK(world.body_count()==initial);
        CHECK(range.trace(c-glm::vec3(0,0,1),glm::vec3(0,0,2),1.f).id==-1);
        const auto rest=glm::vec3(p.pose*glm::vec4(c,1));
        CHECK(std::abs(rest.y-half(id).z+.5f)<.025f);
        CHECK(range.trace(rest+glm::vec3(.1f,1,0),glm::vec3(0,-2,0),1.f).id==id);
    }
}

TEST_CASE("Gulls Eye hit history stays bounded through sustained fire", "[places][gallery]") {
    using namespace vibe::gallery_targets;
    for (int id : {0,1}) {
        auto c=centre(id);
        c.z-=half(id).z;
        const auto h=half(id);
        game::LevelMesh clean;
        for (auto v: {glm::vec2(-1,-1),glm::vec2(-1,1),glm::vec2(1,1),glm::vec2(1,-1)})
            clean.verts.push_back({c+glm::vec3(v*glm::vec2(h),0),{0,0,-1},0,0});
        clean.idx={0,1,2,0,2,3};
        Panel panel;
        for (int i=0;i<80;++i) {
            const auto v=glm::vec3(.055f*(float(i%10)-4.5f),.06f*(float(i/10)-3.5f),0);
            panel.strike({id,c+v,{0,0,1},{0,0,-1}},1.f);
        }
        REQUIRE(panel.marks.size()==64);
        const auto mesh=damaged(clean,steel(id) ? "steel" : "ink",id,panel);
        CHECK(mesh.idx.size()%3==0);
        CHECK(mesh.idx.size()<120000);
        CHECK(*std::max_element(mesh.idx.begin(),mesh.idx.end()) < mesh.verts.size());
        for (const auto& v:mesh.verts)
            if (!std::isfinite(glm::dot(v.p,v.n))) FAIL("Non-finite damage vertex");
    }
}

TEST_CASE("Gulls Eye visitors take different sets and lower rifles for a common break", "[places][gallery]") {
    using namespace vibe::npc::gallery;
    for (uint32_t id : {0u,7u,27u,31u,802u}) {
        int total=0;
        for (int set=0;set<3;++set) {
            const double start=set*set_seconds;
            const auto prior=beat(start,id);
            const auto end=beat(start+set_seconds,id);
            const auto count=end.sequence-prior.sequence;
            CHECK(count>=2);
            CHECK(count<=4);
            total+=int(count);
            for (double t=36.;t<60.;t+=.1) {
                const auto quiet=beat(start+t,id);
                REQUIRE_FALSE(quiet.raised);
                REQUIRE(quiet.sequence==end.sequence);
                if (t<58.) REQUIRE(quiet.rest>.99f);
            }
        }
        CHECK(total==9);
    }
}

TEST_CASE("An occupied lane pauses all cues and requires five clear seconds", "[places][gallery]") {
    using namespace vibe::npc::gallery;
    CHECK(downrange({-12,1,25}));
    CHECK(downrange({-25,0,105}));
    CHECK_FALSE(downrange({-10,1,1}));
    CHECK_FALSE(downrange({15,1,5}));
    CHECK_FALSE(downrange({-12,30,25}));
    CHECK(at_bays({-10,0,1}));
    CHECK_FALSE(at_bays({-10,0,3}));
    for (int fps : {24,60,144}) {
        Session s;
        const float dt=1.f/fps;
        for (int i=0;i<int(3.30*fps);++i) s.step(dt,true,false);
        REQUIRE(s.pose(0).raised);
        for (int i=0;i<fps*10;++i) {
            // Someone enters again just before the first hold would expire.
            s.step(dt,true,i<fps || i==5*fps);
            for (uint32_t guest : {0u,1u,2u}) {
                if (s.fired(guest) || (i>fps && s.pose(guest).raised)) {
                    CAPTURE(fps,i,guest);
                    FAIL("A lane resumed early");
                }
            }
        }
        REQUIRE(s.pose(0).sequence==0);
        int shots=0;
        for (int i=0;i<2*fps;++i) {
            s.step(dt,true,false);
            if (s.fired(0)) {
                CHECK(i>=fps);
                CHECK(s.pose(0).lift==1.f);
                ++shots;
            }
        }
        REQUIRE(shots==1);
        s.step(dt,false,false);
        CHECK_FALSE(s.fired(0));
        CHECK_FALSE(s.pose(0).raised);
    }
}

TEST_CASE("Gulls Eye operates by day and plays each cue once across frame rates", "[places][gallery]") {
    using namespace vibe::npc::gallery;
    CHECK_FALSE(open(8.99f));
    CHECK(open(9.f));
    CHECK(open(17.99f));
    CHECK_FALSE(open(18.f));
    for (int fps : {24,60,144}) {
        int count=0;
        for (int i=1;i<=fps*60;++i) {
            const auto prior=beat(double(i-1)/fps,7), current=beat(double(i)/fps,7);
            CHECK(std::abs(prior.lift-current.lift) <= 1.5f/float(fps));
            if (prior.sequence!=current.sequence) { CHECK(current.raised); CHECK(current.lift==1.f); ++count; }
        }
        CHECK(count==int(beat(60,7).sequence-beat(0,7).sequence));
    }
}
TEST_CASE("Westvale keeps the entrance level and the forest outside the working yard", "[places][recycling]") {
    Registry R;
    std::string err;
    REQUIRE(R.parse(test::home_level_text(), &err));
    REQUIRE(R.origin("recycling", glm::vec3(0.f)) == glm::vec3(-930.f, 59.f, 1360.f));
    for (float bed : {37.f, 71.f}) {
        // Both the sorting floor and the landfill fit above the recessed terrain.
        for (float x : {-1026.f, -930.f, -834.f}) {
            for (float z : {1282.f, 1360.f, 1438.f}) {
                CHECK(std::abs(R.ground(bed, x, z) - 58.42f) < .001f);
                CHECK(R.woods(x, z) == 0.f);
            }
        }
        CHECK(std::abs(R.ground(bed, -930.f, 1440.f) - 58.82f) < .001f);
        CHECK(R.ground(bed, -930.f, 1480.f) == bed);
    }
}

TEST_CASE("Westvale Auto Salvage has a clear intake on the way into the dump", "[places][salvage]") {
    place_package::Package pkg;
    std::string err;
    const bool loaded=place_package::load(VIBE_SOURCE_DIR "/levels/city/places/westvale_salvage",pkg,&err,true);
    INFO(err);
    REQUIRE(loaded);
    CHECK(pkg.streamed());
    CHECK(pkg.levels.size()==2);
    Registry R;
    REQUIRE(R.parse(test::home_level_text(),&err));
    REQUIRE(R.find(salvage::place));
    const auto at=R.origin(salvage::place);
    const salvage::Layout s(at);
    const auto dump=R.origin("recycling");
    CHECK(s.top.z>dump.z+80.f);
    CHECK(glm::distance(s.top,dump)<130.f);
    CHECK(s.top.x<s.gate.x);
    CHECK(s.gate.x<s.stand.x);
    game::worldmap::PoiInfo poi{};
    REQUIRE(game::worldmap::poi_for_place(salvage::place,poi));
    CHECK(poi.kind==game::worldmap::Poi::Salvage);
    for (auto b : s.bays) {
        CHECK(b.x>s.stand.x+12.f);
        CHECK(std::abs(b.z-at.z)<4.f);
        for (auto p : {s.stand,glm::vec3(b)}) {
            CHECK(std::abs(R.ground(34.f,p.x,p.z)-(p.y-.58f))<.001f);
            CHECK(std::abs(R.ground(86.f,p.x,p.z)-(p.y-.58f))<.001f);
            CHECK(R.blocked(R.layer("rocks"),p.x,p.z,0.f));
            CHECK(R.woods(p.x,p.z)==0.f);
        }
    }
    // Read the shipped sidecar, including the space swept by the load as
    // it rolls off the truck and the lower clearance underneath the press.
    std::ifstream file(VIBE_SOURCE_DIR "/levels/city/places/westvale_salvage/yard.col");
    REQUIRE(file.good());
    bool floor=false, drive=false;
    int solids=0;
    for (std::string line; std::getline(file,line);) {
        std::istringstream row(line);
        std::string kind;
        row >> kind;
        glm::vec3 a,b;
        if (kind=="pad") {
            REQUIRE(bool(row >> a.x >> a.z >> b.x >> b.z >> a.y >> b.y));
            if (a.x<=-40 && b.x>=-13 && a.z<=-6 && b.z>=6 && a.y==0 && b.y==0) floor=true;
            if (a.x<=-57 && b.x>=-40 && a.z<=0 && b.z>=0 && std::abs(a.y)<.15f && b.y==0) drive=true;
        }
        if (kind!="box") continue;
        REQUIRE(bool(row >> a.x >> a.y >> a.z >> b.x >> b.y >> b.z));
        ++solids;
        if (b.y<=0 || b.x<=-58 || a.x>=-13 || a.z>=6 || b.z<=-6) continue;
        CAPTURE(line);
        CHECK(a.y>=(a.x<-24 ? 4.f : 2.5f));
    }
    CHECK(floor);
    CHECK(drive);
    CHECK(solids>0);
}

TEST_CASE("Southside Auto Repair has its own entrance and a map marker near the fire station", "[garage][places]") {
    place_package::Package pkg;
    std::string err;
    const bool loaded=place_package::load(VIBE_SOURCE_DIR "/levels/city/places/south_garage",pkg,&err,true);
    INFO(err);
    REQUIRE(loaded);
    CHECK(pkg.streamed());
    CHECK(pkg.levels.size()==2);
    Registry R;
    REQUIRE(R.parse(test::home_level_text(), &err));
    REQUIRE(R.find(garage::place));
    const auto shop=R.origin(garage::place);
    const auto fire=R.origin("fire_station");
    CHECK(shop.z-fire.z>60.f);
    CHECK(glm::distance(shop,fire)<125.f);
    CHECK(pkg.file_of("roads")=="garage.roads");
    game::worldmap::PoiInfo poi{};
    REQUIRE(game::worldmap::poi_for_place(garage::place,poi));
    CHECK(poi.kind==game::worldmap::Poi::Garage);
    // A six metre wide, four metre tall route reaches the entire lift
    // and continues to the return lane around the back of the shop.
    std::istringstream col(test::read_text(VIBE_SOURCE_DIR "/levels/city/places/south_garage/garage.col"));
    int boxes=0;
    bool pad=false;
    for (std::string line; std::getline(col,line);) {
        std::istringstream row(line);
        std::string kind;
        row >> kind;
        if (kind=="pad") pad=true;
        if (kind!="box") continue;
        glm::vec3 a,b;
        REQUIRE(bool(row >> a.x >> a.y >> a.z >> b.x >> b.y >> b.z));
        ++boxes;
        if (a.y>=4.f || b.y<=0.f) continue;
        CAPTURE(line);
        CHECK((b.z<=-3.f || a.z>=3.f || a.x>=22.f || b.x<=-26.f));
    }
    REQUIRE(boxes>10);
    REQUIRE(pad);
}

TEST_CASE("A garage visit repairs only a stopped car once, after a continuous stay", "[garage][places]") {
    garage::Visit visit;
    int a=0, b=1;
    auto stop=[&](int& car,int ticks,float axis=1.f) {
        int count=0;
        for (int i=0;i<ticks;++i)
            count+=visit.step(&car,glm::vec3(0.f),1.f,axis,0.f,0.f,.05f);
        return count;
    };
    for (int i=0;i<120;++i) {
        CHECK_FALSE(visit.step(&a,{0,0,0},1,1,1,0,.05f));
        CHECK_FALSE(visit.step(&a,{0,0,0},1,1,0,.5f,.05f));
        CHECK_FALSE(visit.step(&a,{0,0,6},1,1,0,0,.05f));
        CHECK_FALSE(visit.step(&a,{0,3,0},1,1,0,0,.05f));
        CHECK_FALSE(visit.step(&a,{0,0,0},0,1,0,0,.05f));
    }
    CHECK(stop(a,100,0.f)==0);
    CHECK(stop(a,65)==0);
    CHECK_FALSE(visit.step(&a,{6,0,0},1,1,0,0,.05f));
    CHECK(stop(a,60)==0);
    CHECK(stop(b,65)==0);
    CHECK(stop(b,160)==1);
    CHECK(stop(b,150)==0);
    CHECK_FALSE(visit.step(&b,{12,0,0},1,1,0,0,.05f));
    CHECK(visit.phase==garage::Phase::Away);
    CHECK_FALSE(visit.step(&b,{12,0,0},1,-1,0,0,.05f));
    CHECK(visit.phase==garage::Phase::Approach);
    CHECK(stop(b,95,-1.f)==1);
}

TEST_CASE("places: West Court opens onto the hotel and both training rooms", "[places][sports][package]") {
    place_package::Package pkg;
    std::string err;
    INFO(err);
    REQUIRE(place_package::load(VIBE_SOURCE_DIR "/levels/city/places/sports", pkg, &err, true));
    CHECK(pkg.streamed());
    CHECK(pkg.levels.size() == 3);
    for (auto [name, slot] : {std::pair{"turf",-68}, {"lagoon",-69}, {"floor",-70}}) {
        const auto* mat = pkg.material(name);
        REQUIRE(mat);
        CHECK(mat->tex == slot);
    }
    Registry R;
    REQUIRE(R.parse(test::home_level_text(), &err));
    const glm::vec3 p = R.origin("sports", glm::vec3(0.f));
    REQUIRE(p == glm::vec3(1606.f,66.2f,4096.f));
    for (glm::vec2 pt : {glm::vec2{-44,-12}, {-44,55.5f}, {29,-27}, {15,27}, {79,27}}) {
        const float x = p.x + pt.x, z = p.z + pt.y;
        CHECK(R.woods(x,z) == 0.f);
        for (auto layer : {"rocks","trees","props"}) CHECK(R.blocked(R.layer(layer),x,z,0.f));
        for (float bed : {37.f,71.f}) CHECK(std::abs(R.ground(bed,x,z) - 65.55f) < .001f);
    }
    // At the west edge the field blends back into the existing hillside over 34 metres.
    CHECK(std::abs(R.ground(40.f,1509.f,p.z) - 52.775f) < .001f);
    CHECK(R.ground(40.f,1492.f,p.z) == 40.f);
    CHECK_FALSE(R.blocked(R.layer("rocks"),1517.f,p.z,0.f));
    // Keep an adult-width path through the glass walls, desks and structural columns.
    std::ifstream file(VIBE_SOURCE_DIR "/levels/city/places/sports/club.col");
    REQUIRE(file.good());
    int boxes = 0;
    for (std::string line; std::getline(file,line);) {
        if (line.rfind("box ",0) != 0) continue;
        INFO(line);
        std::istringstream in(line.substr(4));
        float x,y,z,X,Y,Z;
        REQUIRE(bool(in >> x >> y >> z >> X >> Y >> Z));
        ++boxes;
        if (y >= 1.9f || Y < .1f) continue;
        CHECK_FALSE((x < 80 && X > -5 && z < 27.4f && Z > 26.6f));
        CHECK_FALSE((x < 44.4f && X > 43.6f && z < 38 && Z > 12));
    }
    CHECK(boxes > 0);
}

TEST_CASE("places: Gannet Rock shelters a deep channel two km east of the pad", "[places][gannet][package]") {
    place_package::Package pkg;
    std::string err;
    const bool loaded = place_package::load(VIBE_SOURCE_DIR "/levels/city/places/gannet", pkg, &err, true);
    INFO(err);
    REQUIRE(loaded);
    CHECK(pkg.streamed());
    CHECK(pkg.levels.size() == 3);
    REQUIRE(pkg.material("schist"));
    CHECK(pkg.material("schist")->bedrock);
    REQUIRE(pkg.material("granite"));
    CHECK_FALSE(pkg.material("granite")->bedrock);
    CHECK(pkg.material("schist")->tex == 7);
    Registry R;
    REQUIRE(R.parse(test::home_level_text(), &err));
    const glm::vec3 p = R.origin("gannet", glm::vec3(0.f));
    REQUIRE(p == glm::vec3(kLaunchSiteX + 2000.f, 22.2f, kLaunchSiteZ));
    for (float bed : {-24.f, 0.f, 14.f}) {
        auto height = [&](float east, float north) { return R.ground(bed, p.x + east, p.z - north); };
        CHECK(height(57,39) > 63.f);
        CHECK(height(0,0) > 25.f);
        CHECK(height(-37,0) == 22.f);
        CHECK(height(-28,65) == 43.5f);
        for (int x = -26; x <= 14; ++x)
            CHECK(std::abs(height(float(x),0) - (22.f + .55f * (x+26))) < .001f);
        for (float x : {14.f, 44.f, 66.f})
            for (float z : {-25.f, 0.f, 25.f}) CHECK(height(x,z) == 44.f);
        CHECK(height(230,0) == bed);
        for (int x = -145; x <= -52; ++x)
            for (float y : {-11.f, 0.f, 11.f}) CHECK(height(float(x), y) == 11.f);
        // The coastal slope must stay beneath the stairs and meet the landing.
        for (int y = 19; y <= 57; ++y) {
            const float top = p.y + (y - 19) * (21.3f / 38.f);
            CHECK(height(-28,float(y)) < top + .01f);
            CHECK(height(-28,float(y)) > top - 2.f);
        }
    }
}

// Not run with the others: writes Gannet Rock's ground, 2 m a step, for tools/gannet/strata.py - the rock beds are laid on it
// (from the project root: build/tests/vibe_tests.exe "[.gannet_ground]"; again after a change to gannet.places).
TEST_CASE("write Gannet Rock's ground for its generator", "[.gannet_ground]") {
    Registry R;
    std::string err;
    REQUIRE(R.parse(test::home_level_text(), &err));
    std::ofstream f(VIBE_SOURCE_DIR "/tools/gannet/ground.txt", std::ios::binary);
    REQUIRE(f.good());
    f << "# metres above the quay (22.2), in centimetres; rows south to north, X -160..180, Y -150..150, 2 m\n";
    for (int y = -150; y <= 150; y += 2) {
        for (int x = -160; x <= 180; x += 2) {
            const float wx = 3500.f + float(x), wz = 830.f - float(y);
            const float bed = vibe::world_ground_height_natural(wx, wz, 20.9f, 9);
            f << (x > -160 ? " " : "") << int(std::lround((R.ground(bed, wx, wz) - 22.2f) * 100.f));
        }
        f << "\n";
    }
}

TEST_CASE("packages: bedrock requires the landscape scan", "[package][gannet]") {
    place_package::Package pkg;
    std::string err;
    const std::string header = "vibe-place 2\nid cliff\nversion 1\nmodel cliff.mesh\n";
    REQUIRE(place_package::parse(header + "material rock 7 1 1 1 bedrock\n", pkg, &err));
    CHECK_FALSE(place_package::parse(header + "material wood 17 1 1 1 bedrock\n", pkg, &err));
    CHECK(err.find("bedrock") != std::string::npos);
}

TEST_CASE("places: harbor raises the quay without filling the basin or entrance", "[places][harbor]") {
    Registry R;
    std::string err;
    REQUIRE(R.parse(test::home_level_text(), &err));
    for (float bed : {-15.f, 8.f, 19.f}) {
        for (float z : {4372.f,4470.f,4548.f}) {
            for (float x : {2162.f,2200.f,2238.f}) {
                CHECK(std::abs(R.ground(bed,x,z)-23.08f)<.001f);
            }
        }
        for (float x : {2250.f,2310.f,2397.f,2410.f}) CHECK(R.ground(bed,x,4460.f)==bed);
    }
}

// The terraces as they were typed into terrain.cpp (wm::pad, wm::tower) against home's file.
TEST_CASE("places: home's ground shapes are the launch site's and the tower's terraces as the code had them", "[places]") {
    std::stringstream ss(test::home_level_text());      // (home.places and the place packages' own blocks: tests/home_level.h)
    Registry R;
    std::string err;
    REQUIRE(R.parse(ss.str(), &err));
    auto sstep = [](float a, float b, float x) { const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); };
    auto pad = [&](float h, glm::vec2 wp) {
        const float r = pad_dist(wp);
        if (r > 270.0f) return h;
        return glm::mix(kLaunchSiteH, h, sstep(150.0f, 270.0f, r));
    };
    auto tower = [&](float h, glm::vec2 wp) {
        auto out = [&](const float* r) {
            const glm::vec2 c(0.5f * (r[0] + r[2]), 0.5f * (r[1] + r[3]));
            const glm::vec2 e(0.5f * (r[2] - r[0]), 0.5f * (r[3] - r[1]));
            return glm::length(glm::max(glm::abs(wp - c) - e, glm::vec2(0.0f)));
        };
        if (std::abs(wp.x - 1781.0f) > 143.0f || std::abs(wp.y - 4036.0f) > 182.0f) return h;
        return glm::mix(kTowerGround, h, sstep(0.0f, 1.0f, std::min(std::min(out(kTowerRect), out(kHospitalRect)) / 45.0f, 1.0f)));
    };
    uint32_t s = 4242u;
    auto rnd = [&]() { s = s * 1664525u + 1013904223u; return float((s >> 8) & 0xFFFFu) / 65535.0f; };
    float worst = 0.0f;
    int changed = 0;
    for (int i = 0; i < 300000; ++i) {
        glm::vec2 wp;
        if (i % 3 == 0) wp = glm::vec2(kLaunchSiteX, kLaunchSiteZ) + glm::vec2(rnd() - 0.5f, rnd() - 0.5f) * 700.0f;
        else if (i % 3 == 1) wp = glm::vec2(1781.0f, 4036.0f) + glm::vec2(rnd() - 0.5f, rnd() - 0.5f) * 500.0f;
        else wp = glm::vec2(rnd() - 0.5f, rnd() - 0.5f) * 12000.0f;
        if (in_shoreside(wp.x, wp.y)) continue;    // (places made after the code's rules)
        const float h = rnd() * 120.0f - 10.0f;
        const float was = tower(pad(h, wp), wp), is = R.ground(h, wp.x, wp.y, R.tag("roadside"));      // (the airfield's and the station's shapes have their own tests)
        worst = std::max(worst, std::abs(was - is));
        changed += was != h ? 1 : 0;
    }
    REQUIRE(worst < 1e-4f);                // (a tenth of a millimetre: rounding only)
    REQUIRE(changed > 50000);
}

// The home tile's stored heights (places/world.cpp) get every drawn shape as far as it reaches: everything that stands on them
// stands on the ground as drawn. (A box of numbers in the code ended 46 m short of the airfield terrace's broken edge.)
TEST_CASE("places: a map of heights gets each drawn shape once and out to its very edge", "[places]") {
    std::stringstream ss(test::home_level_text(false, "airfield_gate"));
    Registry R;
    std::string err;
    REQUIRE(R.parse(ss.str(), &err));
    constexpr int W = 1025;
    constexpr float cell = 2.0f, o = -1024.0f;
    std::vector<float> was(size_t(W) * size_t(W));
    for (size_t i = 0; i < was.size(); ++i) was[i] = 60.0f + 50.0f * std::sin(float(i % size_t(W)) * 0.05f) * std::cos(float(i / size_t(W)) * 0.04f);
    std::vector<float> h = was;
    size_t n = 0;
    for (int z = 0; z < W; z += 100) n += R.lay_rows(h.data(), W, o, o, cell, z, std::min(z + 100, W));
    size_t changed = 0, wrong = 0, past = 0;
    for (int z = 0; z < W; ++z)
        for (int x = 0; x < W; ++x) {
            const size_t k = size_t(z) * size_t(W) + size_t(x);
            const float wx = o + float(x) * cell, wz = o + float(z) * cell, want = R.ground(was[k], wx, wz, 0u, 0u, true);
            changed += want != was[k];
            wrong += h[k] != want;
            past += want != was[k] && wx > 100.0f && wx < 1000.0f && wz > -190.0f && wz < -140.0f;
        }
    CHECK(wrong == 0);
    CHECK(n == changed);
    CHECK(past > 1000);      // (the strip the box of numbers left out)
}

// The airfield's ground as engine/airfield.h had it (ground: the terrace over three rectangles,
// its rise, the dip under the paving) against the two places in home's file.
TEST_CASE("places: home's file gives the airfield the ground the code gave it", "[places]") {
    std::stringstream ss(test::home_level_text(false, "airfield_gate"));      // (home.places and the place packages' own blocks: tests/home_level.h)
    Registry R;
    std::string err;
    REQUIRE(R.parse(ss.str(), &err));
    const uint32_t roadside = R.tag("roadside"), paving = R.tag("paving"), af = R.tag("airfield");
    REQUIRE(roadside != 0u);
    REQUIRE(paving != 0u);
    REQUIRE(af != 0u);
    // (2026-12-08: with the broken edge, `rough 22` in the file - world_places.h ground_rough: the level reaches up to
    //  kRough further out, the blend is 0.6 - 1.4 x kBlend; the outline itself and the terrace on it are as they were)
    auto was = [](float h, float x, float z, bool no_dip) {
        float d = 1e9f;
        for (int k = 0; k < 3; ++k) d = std::min(d, airfield::rect_out(x, z, airfield::kTerrace[k]));
        const glm::vec2 n = ground_rough(glm::vec2(x, z));
        const float band = airfield::kBlend * (0.6f + 0.8f * n.y);
        const float dr = std::max(d - airfield::kRough * n.x, 0.0f);
        if (dr >= band) return h;
        float lv = airfield::level(x);
        if (!no_dip && d <= 0.0f) lv -= airfield::kDip * (1.0f - airfield::sstep(-0.8f, -0.3f, airfield::paved_sd(x, z)));
        return lv + (h - lv) * airfield::sstep(0.0f, band, dr);
    };
    uint32_t s = 777u;
    auto rnd = [&]() { s = s * 1664525u + 1013904223u; return float((s >> 8) & 0xFFFFu) / 65535.0f; };
    float worst = 0.0f, worst_nodip = 0.0f;
    int changed = 0, dipped = 0;
    for (int i = 0; i < 400000; ++i) {
        const float x = -100.0f + rnd() * 1800.0f, z = -800.0f + rnd() * 750.0f, h = 40.0f + rnd() * 60.0f;
        const float a = was(h, x, z, false);
        worst = std::max(worst, std::abs(a - R.ground(h, x, z, 0u, af)));
        worst_nodip = std::max(worst_nodip, std::abs(was(h, x, z, true) - R.ground(h, x, z, paving, af)));
        REQUIRE(R.ground(h, x, z, roadside) == R.ground(h, x, z, roadside | paving));       // (the land as it was: no airfield at all)
        changed += a != h ? 1 : 0;
        dipped += a != was(h, x, z, true) ? 1 : 0;
    }
    REQUIRE(worst < 1e-3f);                // (a millimetre: the rise is worked out along a line now, not from x alone)
    REQUIRE(worst_nodip < 1e-3f);
    REQUIRE(changed > 100000);
    REQUIRE(dipped > 10000);
    // (and nothing of the airfield is left when its tag is skipped)
    for (int i = 0; i < 2000; ++i) {
        const float x = 100.0f + rnd() * 1400.0f, z = -620.0f + rnd() * 360.0f;
        REQUIRE(R.ground(50.0f, x, z, roadside, af) == 50.0f);
    }
    // THE SHADER'S COPY HOLDS EVERY SHAPE OF HOME, wherever the camera stands in it: the cells' ground is the ground as
    // drawn, and the woods, at every point of the print below (world_places.h GpuGround; until 2026-12-09 a list of
    // 40 shapes of 104 outlines that home's file had to fit - it did not, twice).
    {
        int seen = 0;
        for (const Stamp& st : R.stamps()) seen += st.unseen ? 0 : 1;
        REQUIRE(seen < int(R.stamps().size()));         // (the station's ground is walked on, not drawn)
        size_t most = 0, pts = 0;
        for (const glm::vec2 cam : { glm::vec2(0.0f), glm::vec2(1500.0f, 200.0f), glm::vec2(-2000.0f, 3970.0f), glm::vec2(4480.0f, -1920.0f) }) {
            GpuGround g;
            R.fill_gpu_grid(g, cam);
            REQUIRE(g.shapes == seen); REQUIRE(g.left_out == 0); REQUIRE(g.dropped == 0);
            for (size_t c = 0; c < size_t(kGgWin) * kGgWin; ++c) most = std::max(most, size_t(g.cell[c] & 255u));
            for (const Stamp& s : R.stamps()) {
                const float x0 = s.box.x - 2.0f, z0 = s.box.y - 2.0f, x1 = s.box.z + 2.0f, z1 = s.box.w + 2.0f;
                for (int i = 0; i <= 24; ++i)
                    for (int j = 0; j <= 24; ++j) {
                        const float x = x0 + (x1 - x0) * float(i) / 24.0f, z = z0 + (z1 - z0) * float(j) / 24.0f;
                        const float h = 40.0f + 6.0f * std::sin(0.011f * x) + 5.0f * std::cos(0.013f * z);
                        INFO("camera " << cam.x << " " << cam.y << " point " << x << " " << z);
                        REQUIRE(std::abs(R.ground_gpu(g, h, x, z) - R.ground(h, x, z, 0u, 0u, true)) < 1e-3f);
                        REQUIRE(std::abs(R.woods_gpu(g, x, z) - R.woods(x, z)) < 1e-5f);
                        ++pts;
                    }
            }
        }
        INFO("home: " << seen << " drawn shapes, at most " << most << " in a 64 m cell; " << pts << " points");
        REQUIRE(most < size_t(seen));           // (a height walks its cell's shapes, not the level's)
        REQUIRE(most <= 16);
    }
}

// The station's terrace (terrain.cpp wm::station) and the woods' clearings (wm::forest's four
// lines) as the code had them, against home's file.
TEST_CASE("places: home's file gives the station its ground and every place its clearing in the woods", "[places]") {
    std::stringstream ss(test::home_level_text(false, "mall spotting bruna_fuel poppy_cafe pine_ember tide_club river_jetty tower_gate airfield_gate"));      // (home.places and the place packages' own blocks: tests/home_level.h)
    Registry R;
    std::string err;
    REQUIRE(R.parse(ss.str(), &err));
    auto sstep = [](float a, float b, float x) { const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); };
    auto station_out = [](glm::vec2 wp, float b = 22.0f) {      // (b: the blend on its three walled sides - the woods' 22 m)
        const glm::vec2 c(0.5f * (kStationRect[0] + kStationRect[2]), 0.5f * (kStationRect[1] + kStationRect[3]));
        const glm::vec2 e(0.5f * (kStationRect[2] - kStationRect[0]), 0.5f * (kStationRect[3] - kStationRect[1]));
        const glm::vec2 q = glm::max(glm::abs(wp - c) - e, glm::vec2(0.0f));
        const float dx = q.x / (wp.x > c.x ? 5.0f : b), dz = q.y / b;
        return std::min(std::sqrt(dx * dx + dz * dz), 1.0f);
    };
    // (the level that is walked on ends at the walls' outside, 1587.5 508.5 .. 581.5, in 10 cm - place station_terrace, 2027-01-01)
    auto station = [&](float h, glm::vec2 wp) {
        const glm::vec2 c(0.5f * (1587.5f + 1643.0f), 545.0f), e(0.5f * (1643.0f - 1587.5f), 36.5f);
        const glm::vec2 q = glm::max(glm::abs(wp - c) - e, glm::vec2(0.0f));
        const float dx = q.x / (wp.x > c.x ? 5.0f : 0.1f), dz = q.y / 0.1f;
        return glm::mix(kStationH, h, sstep(0.0f, 1.0f, std::min(std::sqrt(dx * dx + dz * dz), 1.0f)));
    };
    auto tower_out = [](glm::vec2 wp) {
        auto out = [&](const float* r) {
            const glm::vec2 c(0.5f * (r[0] + r[2]), 0.5f * (r[1] + r[3]));
            const glm::vec2 e(0.5f * (r[2] - r[0]), 0.5f * (r[3] - r[1]));
            return glm::length(glm::max(glm::abs(wp - c) - e, glm::vec2(0.0f)));
        };
        return std::min(std::min(out(kTowerRect), out(kHospitalRect)) / 45.0f, 1.0f);
    };
    auto woods_was = [&](glm::vec2 wp) {
        float w = 1.0f;
        if (std::abs(wp.x - 1614.5f) < 51.0f && std::abs(wp.y - 545.0f) < 61.0f) w *= sstep(0.3f, 1.0f, station_out(wp));
        if (std::abs(wp.x - 1781.0f) < 143.0f && std::abs(wp.y - 4036.0f) < 182.0f) w *= sstep(0.25f, 0.9f, tower_out(wp));
        w *= airfield::woods(wp.x, wp.y);
        return w * sstep(150.0f, 230.0f, pad_dist(wp));
    };
    const uint32_t af = R.tag("airfield");
    uint32_t s = 31337u;
    auto rnd = [&]() { s = s * 1664525u + 1013904223u; return float((s >> 8) & 0xFFFFu) / 65535.0f; };
    const glm::vec2 near_[4] = { { 1614.5f, 545.0f }, { 1781.0f, 4036.0f }, { 800.0f, -430.0f }, { kLaunchSiteX, kLaunchSiteZ } };
    float worst_g = 0.0f, worst_w = 0.0f;
    int levelled = 0, cleared = 0, part = 0;
    for (int i = 0; i < 400000; ++i) {
        glm::vec2 wp = near_[size_t(i) % 4] + glm::vec2(rnd() - 0.5f, rnd() - 0.5f) * (i % 4 == 2 ? 1900.0f : 700.0f);
        if (i % 9 == 0) wp = glm::vec2(rnd() - 0.5f, rnd() - 0.5f) * 12000.0f;
        const float h = 20.0f + rnd() * 60.0f;
        if (in_shoreside(wp.x, wp.y)) continue;    // (a place made after the code's rules: not in them)
        if (wp.x < -5800.0f && wp.y < -3400.0f && wp.y > -3800.0f) continue;      // (nor the river's pools, 2026-12-31)
        // (nor is the land brought up to the paving: the launch site's car park and road, the hotel's terrace with the hospital, 2026-12-30)
        const bool later = (wp.x > 1505.0f && wp.x < 1690.0f && wp.y > 705.0f && wp.y < 780.0f) || (wp.x > 1510.0f && wp.x < 1925.0f && wp.y > 3885.0f && wp.y < 4210.0f);
        // (the station's ground alone: the launch site's reaches into its box, as it always did - both orders are the same there)
        const float g_was = station(h, wp);
        const float g_is = later ? g_was : R.ground(h, wp.x, wp.y, af, R.tag("roadside"));
        worst_g = std::max(worst_g, std::abs(g_was - g_is));
        levelled += g_was != h ? 1 : 0;
        const float w_was = woods_was(wp), w_is = R.woods(wp.x, wp.y);
        worst_w = std::max(worst_w, std::abs(w_was - w_is));
        cleared += w_was == 0.0f ? 1 : 0;
        part += w_was > 0.0f && w_was < 1.0f ? 1 : 0;
    }
    REQUIRE(worst_g < 1e-3f);
    REQUIRE(worst_w < 2e-3f);
    REQUIRE(levelled > 1500);      // (2000 while the terrace blended over 22 m)
    REQUIRE(cleared > 20000);
    REQUIRE(part > 5000);
    // without the roadside places: the land as it was
    REQUIRE(R.ground(30.0f, 1616.0f, 545.0f, R.tag("roadside")) == 30.0f);
    REQUIRE(R.ground(30.0f, 1616.0f, 545.0f) == kStationH);
    // THE GROUND AS DRAWN (2026-12-07): the station's terrace is `unseen` - walked on, not drawn; the drawn ground is the slope
    REQUIRE(R.ground(30.0f, 1616.0f, 545.0f, 0u, 0u, true) == 30.0f);
    REQUIRE(R.ground(30.0f, kLaunchSiteX, kLaunchSiteZ, 0u, 0u, true) == R.ground(30.0f, kLaunchSiteX, kLaunchSiteZ));      // (a drawn terrace: the same)
    REQUIRE(R.ground(30.0f, 1580.0f, 545.0f) == 30.0f);      // (6 m out of its west wall: the land, not the terrace)
}

TEST_CASE("places: a ground feature is a rule by name, where the file says and in its order", "[places]") {
    Registry R;
    std::string err;
    REQUIRE(R.parse("place hole\n shape rect 0 0 100 100\n tag pits\n ground feature dig\nplace lid\n shape rect 0 0 100 100\n ground flat 7 blend 5\nplace odd\n shape rect 500 0 600 100\n ground feature nobody_gave_this\n", &err));
    REQUIRE(R.ground(50.0f, 50.0f, 50.0f) == 7.0f);                    // (the rule is not given yet: the lid alone)
    R.feature("dig", 9, [](float h, float, float) { return h - 30.0f; });
    REQUIRE(R.ground(50.0f, 50.0f, 50.0f, 0u, R.tag("pits")) == 20.0f);       // the rule, inside its outline
    REQUIRE(R.ground(50.0f, 150.0f, 50.0f, 0u, R.tag("pits")) == 50.0f);      // ... and not outside it
    REQUIRE(R.ground(50.0f, 50.0f, 50.0f) == 7.0f);                    // in the file's order: dug, then levelled
    REQUIRE(R.ground(50.0f, 50.0f, 50.0f, R.tag("pits")) == 7.0f);
    REQUIRE(R.ground(50.0f, 550.0f, 50.0f) == 50.0f);                  // a rule nobody gave changes nothing
    GpuGround g;
    R.fill_gpu_grid(g, glm::vec2(0.0f));
    REQUIRE(g.shapes == 3);
    REQUIRE(std::count(g.v.begin(), g.v.end(), glm::vec4(4.0f, 9.0f, 0.0f, 0.0f)) == 1);      // the shader's number
    REQUIRE(std::count(g.v.begin(), g.v.end(), glm::vec4(4.0f, 0.0f, 0.0f, 0.0f)) == 1);      // (a rule nobody gave: number 0 - the shader knows none by it)
    REQUIRE(R.ground_gpu(g, 50.0f, 50.0f, 50.0f) == 7.0f);             // the shader's walk: dug by rule 9, then levelled
    REQUIRE(R.ground_gpu(g, 50.0f, 550.0f, 50.0f) == 50.0f);
    REQUIRE(!R.parse("place a\n shape rect 0 0 1 1\n ground feature\n", &err));

    // home's quarry: the file's feature is the rule of engine/quarry.h, nothing else
    std::stringstream ss(test::home_level_text());      // (home.places and the place packages' own blocks: tests/home_level.h)
    Registry H;
    REQUIRE(H.parse(ss.str(), &err));
    H.feature("quarry_pit", 1, [](float h, float x, float z) { return quarry::ground(h, x, z); });
    uint32_t s = 5150u;
    auto rnd = [&]() { s = s * 1664525u + 1013904223u; return float((s >> 8) & 0xFFFFu) / 65535.0f; };
    int changed = 0;
    for (int i = 0; i < 200000; ++i) {
        const float x = -900.0f + rnd() * 900.0f, z = 100.0f + rnd() * 700.0f, h = 70.0f + rnd() * 70.0f;
        const float was = quarry::ground(h, x, z);
        REQUIRE(H.ground(h, x, z) == was);
        changed += was != h ? 1 : 0;
    }
    REQUIRE(changed > 5000);
}

// THE ORDER KEY (2026-12-09). A ground shape is laid over what the shapes before it made, so their sequence is part of
// the level. It used to be the file's position; with `order` a block may stand in any file - its package's own.
TEST_CASE("places: `order` says when a shape is laid, wherever its block stands", "[places][order]") {
    // a terrace, a paving's sink on it, a second terrace that overlaps: three results by sequence
    const std::string a = "place terrace\n shape rect 0 0 100 100\n order 10\n ground flat 50 blend 20\n";
    const std::string b = "place paving\n shape rect 20 20 80 80\n order 20\n ground sink 0.4 feather -0.8 -0.3\n";
    const std::string c = "place bench\n shape rect 90 0 190 100\n order 30\n ground flat 60 blend 20\n";
    const std::string orders[6] = { a + b + c, a + c + b, b + a + c, b + c + a, c + a + b, c + b + a };
    Registry R0;
    REQUIRE(R0.parse(orders[0]));
    REQUIRE(std::abs(R0.ground(40.0f, 50.0f, 50.0f) - 49.6f) < 1e-4f);                    // (the sink on the terrace, not under it)
    for (const std::string& t : orders) {
        Registry R;
        std::string err;
        REQUIRE(R.parse(t, &err));
        REQUIRE(R.stamps().size() == 3);
        REQUIRE(R.all()[R.stamps()[0].place].id == "terrace"); REQUIRE(R.all()[R.stamps()[2].place].id == "bench");
        for (float x = -30.0f; x < 220.0f; x += 7.0f)
            for (float z = -30.0f; z < 130.0f; z += 7.0f) REQUIRE(R.ground(40.0f, x, z) == R0.ground(40.0f, x, z));
        // (the shader's list is in the same sequence: what it is given is what the CPU walks)
        GpuGround g, g0;
        R.fill_gpu_grid(g, glm::vec2(0.0f)); R0.fill_gpu_grid(g0, glm::vec2(0.0f));
        REQUIRE(g.shapes == 3);
        REQUIRE(g.cell == g0.cell); REQUIRE(g.v == g0.v);      // (the cells' lists and the records: the same words)
        for (float x = -30.0f; x < 220.0f; x += 7.0f)
            for (float z = -30.0f; z < 130.0f; z += 7.0f) REQUIRE(R.ground_gpu(g, 40.0f, x, z) == R0.ground(40.0f, x, z));
    }
    // without keys: as written (the paving first is then under the terrace: gone)
    Registry R;
    REQUIRE(R.parse("place paving\n shape rect 20 20 80 80\n ground sink 0.4 feather -0.8 -0.3\nplace terrace\n shape rect 0 0 100 100\n ground flat 50 blend 20\n"));
    REQUIRE(R.ground(40.0f, 50.0f, 50.0f) == 50.0f);
    std::string err;
    REQUIRE_FALSE(R.parse("place p\n shape disc 0 0 5\n order 1\n order 2\n", &err));
    REQUIRE_FALSE(R.parse("place p\n shape disc 0 0 5\n order soon\n", &err));
}

namespace {
// The ground and the woods of a registry over every shape's box, as one number (millimetres, FNV-1a).
uint64_t ground_print(const Registry& R, size_t* points = nullptr) {
    uint64_t hsh = 1469598103934665603ull;
    size_t n = 0;
    auto put = [&](float v) { const int32_t q = int32_t(std::lround(double(v) * 1000.0)); for (int k = 0; k < 4; ++k) { hsh ^= uint64_t((q >> (8 * k)) & 0xff); hsh *= 1099511628211ull; } };
    for (const Stamp& s : R.stamps()) {
        const float x0 = s.box.x - 2.0f, z0 = s.box.y - 2.0f, x1 = s.box.z + 2.0f, z1 = s.box.w + 2.0f;
        for (int i = 0; i <= 24; ++i)
            for (int j = 0; j <= 24; ++j) {
                const float x = x0 + (x1 - x0) * float(i) / 24.0f, z = z0 + (z1 - z0) * float(j) / 24.0f;
                const float h = 40.0f + 6.0f * std::sin(0.011f * x) + 5.0f * std::cos(0.013f * z);
                put(R.ground(h, x, z)); put(R.ground(h, x, z, 0u, 0u, true)); put(R.woods(x, z));
                ++n;
            }
    }
    if (points) *points = n;
    return hsh;
}
}  // namespace

TEST_CASE("places: the airfield lookout supports its gravel and slopes down to the strip", "[places][spotting]") {
    Registry R;
    test::home_rules(R);
    std::string err;
    REQUIRE(R.parse(test::home_level_text(false), &err));
    GpuGround g;
    R.fill_gpu_grid(g, {1069.f, -181.f});
    // Start at runway height to isolate the 32 m bank from changes to the natural terrain.
    auto height = [&](float x, float z) {
        const float h = R.ground(66.f, x, z);
        CAPTURE(x, z);
        REQUIRE(std::abs(R.ground_gpu(g, 66.f, x, z) - h) < .001f);
        return h;
    };
    CHECK(std::abs(height(1069.f, -181.f) - 97.6f) < .001f);
    CHECK(std::abs(height(1069.f, -198.f) - 97.6f) < .001f);  // recess runs to the edge of the gravel
    CHECK(height(1050.f, -201.f) == 98.f);    // wider spill and boulders at both corners
    CHECK(height(1090.f, -201.f) == 98.f);
    for (float x : {1050.f, 1069.f, 1090.f}) {
        CAPTURE(x);
        float previous = height(x, -199.f);
        CHECK(previous == 98.f);
        float steepest = 0.f;
        for (int z = -200; z >= -250; --z) {
            const float h = height(x, float(z));
            // From eye level at the central fence (z -196) to runway centre (z -330).
            if (x == 1069.f) CHECK(h < 99.5f + .25f * (float(z) + 196.f));
            steepest = std::max(steepest, std::abs(previous - h));
            previous = h;
        }
        CHECK(steepest < 2.5f);   // the old 12 m blend dropped almost 4 m in a single metre
        CHECK(previous == 66.f);
    }
}

TEST_CASE("places: home's ground is what it was before the packages' blocks moved into their own files", "[places][order]") {
    Registry R, Rr;
    test::home_rules(R); test::home_rules(Rr);
    std::string err;
    REQUIRE(R.parse(test::home_level_text(false), &err));
    REQUIRE(Rr.parse(test::home_level_text(true), &err));
    // THE GROUND ITSELF: this number was taken from origin/main e7f2ccd9, where every block stood in
    // levels/city/world/home.places in the file's order (the ground, the ground as drawn and the woods at 625 points over
    // every shape's box, to the millimetre). A level designer who changes a shape on purpose writes the new number.
    size_t n = 0;
    const uint64_t print = ground_print(R, &n);
    INFO("the ground's print over " << n << " points: " << print << "ull");
    // The northern Shoreside blocks extend to z=2536. Check the terrace and its new sunken street separately.
    CHECK(std::abs(R.ground(40.f, 1900.f, 2545.f) - 48.5f) < .001f);
    CHECK(std::abs(R.ground(40.f, 1900.f, 2563.f) - 48.1f) < .001f);
    // Beyond the longest plate and card the natural hill rises again.
    CHECK(std::abs(R.ground(76.f, 530.f, 2019.f) - 60.48f) < .001f);
    CHECK(R.blocked(R.layer("rocks"),530.f,2019.f,0.f));
    CHECK(R.ground(76.f,530.f,2035.f) > 68.f);
    CHECK(R.ground(76.f,530.f,2045.f) == 76.f);
    CHECK(R.ground(76.f,559.f,1988.f) == 76.f);
    CHECK_FALSE(R.blocked(R.layer("rocks"),532.f,2036.f,0.f));
    CHECK(std::abs(R.ground(40.f,680.f,-3600.f)-60.f)<.001f);
    // The hills beneath the asphalt are independent of the narrow road shelves.
    CHECK(std::abs(R.ground(40.f,1178.f,-3785.f)-72.f)<.001f);
    CHECK(std::abs(R.ground(40.f,863.f,-3931.f)-41.f)<.001f);
    CHECK(std::abs(R.ground(40.f,836.f,-4465.f)-99.f)<.001f);
    CHECK(std::abs(R.ground(40.f,850.f,-4450.f)-97.584f)<.001f);
    CHECK(std::abs(R.ground(40.f,156.f,-4344.f)-113.f)<.001f);
    CHECK(std::abs(R.ground(40.f,351.f,-4184.5f)-91.5f)<.001f);
    CHECK(std::abs(R.ground(40.f,477.f,-3942.f)-63.724f)<.001f);
    CHECK(std::abs(R.ground(40.f,250.f,-3904.f)-50.f)<.001f);
    CHECK(R.woods(680.f,-3600.f)==0);
    // The parking slab reaches z=-3516. Only the ground beneath it is sunk.
    CHECK(std::abs(R.ground(40.f,680.f,-3521.f)-59.68f)<.001f);
    CHECK(std::abs(R.ground(40.f,680.f,-3513.f)-60.f)<.001f);
    // South highway firehouse, with the ground sunk underneath the apron.
    CHECK(std::abs(R.ground(34.f,1551.133f,1827.129f)-65.32f)<.001f);
    CHECK(std::abs(R.ground(36.f,1527.17f,1827.129f)-65.72f)<.001f);
    // The wider lookout bank and the gravel recess are checked above in [spotting].
    // Includes Gannet Rock's coastal shelves, lighthouse path, channel and villa terrace (see [gannet]).
    // West Court extends the hotel's terrace to the west (see [sports]).
    // The Southside service apron is a lowered patch inside the new terrace.
    CHECK(std::abs(R.ground(34.f,1556.f,1925.f)-61.22f)<.001f);
    CHECK(std::abs(R.ground(34.f,1530.03f,1925.f)-61.62f)<.001f);
    CHECK(R.blocked(R.layer("rocks"),1556.f,1925.f,0.f));
    // Bruna Fuel has a level forecourt and a recessed bed under the paving.
    CHECK(std::abs(R.ground(70.f,-1543.f,1541.f) - 67.52f) < .001f);
    CHECK(std::abs(R.ground(70.f,-1543.f,1541.f,R.tag("paving")) - 67.92f) < .001f);
    CHECK(R.blocked(R.layer("rocks"),-1543.f,1541.f,0.f));
    CHECK(R.ground(70.f,-1524.f,1541.f) == 70.f);
    // Raven Point: the car park and the dip under the paving (the levels nearer the edge are in the sea cliffs' rule, engine/russet_point.h).
    CHECK(std::abs(R.ground(40.f,1560.f,-1977.f) - 74.37f) < .001f);
    CHECK(std::abs(R.ground(73.18f,1630.f,-1977.f) - 72.83f) < .001f);
    CHECK(R.ground(73.18f,1645.f,-1965.f) == 73.18f);
    // The hotel's gate plaza: a level bed under its paving, the hillock either side of the road taken off it.
    CHECK(std::abs(R.ground(70.f,1893.f,4096.f) - 65.55f) < .001f);
    CHECK(std::abs(R.ground(70.f,1893.f,4075.f) - 66.04f) < .001f);      // (the lawn beside it: a kerb's height under the paving, 2026-12-30)
    // The airbase's gate plaza and the yard of its bus station, and the green between the buses' lanes.
    CHECK(std::abs(R.ground(70.f,1450.f,-430.f) - 65.70f) < .001f);
    CHECK(std::abs(R.ground(60.f, 1455.f, -470.f) - 65.70f) < .001f);
    CHECK(std::abs(R.ground(70.f, 1478.f, -470.f) - 66.14f) < .001f);
    // The service station is level up to its walls' outside (1587.45, 508.45 .. 581.55), and not a step further: beside them is the slope that is drawn.
    CHECK(R.ground(36.f,1588.f,545.f) == 41.825f); CHECK(R.ground(36.f,1587.3f,545.f) == 36.f);
    CHECK(R.ground(36.f,1600.f,509.f) == 41.825f); CHECK(R.ground(36.f,1600.f,508.3f) == 36.f); CHECK(R.ground(36.f,1600.f,581.7f) == 36.f);
    CHECK(print == 5449546905752987815ull);      // (2027-01-01: that strip round the station)
    // the files in the other order: the same shapes in the same sequence, the same ground
    REQUIRE(R.stamps().size() == Rr.stamps().size());
    for (size_t i = 0; i < R.stamps().size(); ++i) REQUIRE(R.all()[R.stamps()[i].place].id == Rr.all()[Rr.stamps()[i].place].id);
    REQUIRE(ground_print(Rr) == print);
}

TEST_CASE("places: the old cabin has no light of its own", "[places][package][cabin]") {
    place_package::Package pkg;
    std::string err;
    INFO(err);
    REQUIRE(place_package::load(VIBE_SOURCE_DIR "/levels/city/places/old_shed", pkg, &err, true));
    // (2026-12-25, the owner: "make it just dark in the shed": its lantern is lit by hand - levels/city/code/strongbox.cpp)
    CHECK_FALSE(pkg.roomlights);
    std::ifstream file(VIBE_SOURCE_DIR "/levels/city/places/old_shed/old_shed.col");
    REQUIRE(file.good());
    for (std::string line; std::getline(file, line);) CHECK(line.rfind("light", 0) != 0);
    // Every group of both models has its material.
    for (const char* name : {"/levels/city/places/old_shed/old_shed.mesh", "/levels/city/places/old_shed/inside.mesh"}) {
        std::ifstream mesh(std::string(VIBE_SOURCE_DIR) + name);
        REQUIRE(mesh.good());
        for (std::string line; std::getline(mesh, line);) {
            if (line.rfind("mesh ", 0) != 0) continue;
            const std::string g = line.substr(5, line.find(' ', 5) - 5);
            INFO(g);
            CHECK(pkg.material(g.substr(0, g.find('.')), g.substr(g.find('.') + 1)));
        }
    }
}
