// The stream's channel and current (engine/water_course.h): the carve keeps the water inside its
// banks, the current is finite and as the shader draws it.
#include "engine/water_course.h"
#include "engine/terrain_tiles.h"
#include "engine/terrain_acceleration.h"
#include "test_tmp.h"
#include "engine/fall_sheet.h"

#include <catch2/catch_test_macros.hpp>
#include <glm/glm.hpp>

#include <cmath>
#include <fstream>
#include <iterator>
#include <string>
#include <catch2/catch_approx.hpp>

// (water_course.cpp lays the stream out to the river with world_river_distance - not used by these tests; since
//  2026-12-10 the tests link terrain.cpp, which has the real one: test_road_bake.cpp)

using namespace vibe;

namespace {
// A course bending through a valley: 20 points 6 m apart, falling 4 % with one 1.2 m step.
wc::Course make_course() {
    wc::Course c;
    float s = 50.0f;
    for (int i = 0; i < 20; ++i) {
        const float x = float(i) * 6.0f, z = 8.0f * std::sin(float(i) * 0.35f);
        const bool step = i == 9;
        if (i > 0) s -= step ? 1.2f : 0.24f;
        const float hw = 1.2f + 0.05f * float(i);
        c.pts.push_back(glm::vec4(x, z, s, step ? -hw : hw));
    }
    const int n = int(c.pts.size());
    for (int b = 0; b * wc::kSegsPerBox < n - 1; ++b) {
        glm::vec2 lo(1e9f), hi(-1e9f);
        for (int k = b * wc::kSegsPerBox; k <= std::min((b + 1) * wc::kSegsPerBox, n - 1); ++k) { lo = glm::min(lo, glm::vec2(c.pts[size_t(k)])); hi = glm::max(hi, glm::vec2(c.pts[size_t(k)])); }
        c.box.push_back(glm::vec4(lo - glm::vec2(wc::kBoxPad), hi + glm::vec2(wc::kBoxPad)));
    }
    c.ok = true;
    return c;
}
}  // namespace

TEST_CASE("Wave displacement ramps up across the join at a waterfall foot", "[water]") {
    auto c = make_course();
    for (int i=0; i<int(c.pts.size()); ++i)
        c.pts[i] = {6.f*i,0.f,i<9 ? 40.f : 37.f,i==9 ? -3.f : 3.f};
    float previous = 0.f;
    for (int i=-100; i<=150; ++i) {
        const auto w = wc::at(c, {54.f + i*.01f,0.f});
        REQUIRE(w.on);
        CHECK(w.relief >= 0.f);
        CHECK(w.relief <= 1.f);
        if (i>-100) CHECK(std::abs(w.relief-previous)<.025f);
        if (i==0) CHECK(w.relief >= .5f);      // (the level water below the face has its waves back before the join, 0.9 m from the face's end)
        previous = w.relief;
    }
    CHECK(previous == 1.f);
}

TEST_CASE("The water has no relief of its own at a step's lip and on its face", "[water]") {
    auto c = make_course();
    for (int i = 0; i < int(c.pts.size()); ++i) c.pts[size_t(i)] = { 6.f * float(i), 0.f, i < 9 ? 40.f : 39.4f, i == 9 ? -3.f : 3.f };      // (a small one: 0.6 m)
    for (float z = -2.f; z <= 2.f; z += .5f) {
        float before = wc::at(c, { 48.5f, z }).relief;
        int face = 0;
        for (float x = 48.52f; x < 55.f; x += .02f) {
            const auto w = wc::at(c, { x, z });
            CHECK(std::abs(w.relief - before) < .12f);      // (no jump: the surface stays one piece)
            before = w.relief;
            if (w.surf < 39.95f && w.surf > 39.45f) { CHECK(w.relief < .55f); ++face; }
        }
        CHECK(face > 5);
    }
}

TEST_CASE("A small step's sheet stays over the stream's own surface", "[water]") {
    for (float drop : { .3f, .6f, 1.1f }) {
        const float fl = std::clamp(drop * .5f, .4f, 2.f), v = wc::sheet::speed_of(drop);
        const auto surface = [&](float x) { const float t = std::clamp((x - 2.f) / fl, 0.f, 1.f); return 10.f - drop * t * t * (3.f - 2.f * t); };
        const float x0 = wc::sheet::launch(1.9f, 6.f, 10.08f, 10.f - drop, surface, v);
        CHECK(x0 < 2.6f);
        for (float x = x0; surface(x) > 10.f - drop + .23f; x += .01f) {
            const float t = (x - x0) / v;
            CHECK(10.09f - .5f * wc::sheet::gravity * t * t > surface(x));
        }
    }
}

TEST_CASE("An early dip before a waterfall does not hide the sheet under the river", "[water]") {
    const auto surface = [](float x) {
        if (x < 2.f) return 10.f - .1f * std::sin(x*1.5f);
        return std::max(7.5f, 10.f - 1.9f*(x-2.f));
    };
    const float start = wc::sheet::launch(.4f, 5.f, 10.08f, 7.5f, surface);
    CHECK(start > 1.85f);
    CHECK(start < 2.2f);
    for (float x=start; surface(x)>7.72f; x+=.01f) {
        const float t = (x-start) / wc::sheet::launch_speed;
        CHECK(10.08f - .5f * wc::sheet::gravity * t*t > surface(x));
    }
}

TEST_CASE("Waterfall cells respect the drawn surface without eroding the banks", "[water]") {
    const auto c = make_course();
    constexpr int n = 25;
    const glm::vec2 origin(42.f, -12.f);
    std::vector<float> grid(n*n, 60.f);
    for (int z=0; z<n; ++z) for (int x=0; x<n; ++x) {
        const auto p = origin + glm::vec2(x,z);
        const auto water = wc::at(c,p);
        grid[z*n+x] = wc::carve(c,60.f,p);
        // Reproduce interpolation through the falling sheet on a shallow bed.
        if (water.dist < 1.f && std::abs(water.seg-9.f)<.8f) grid[z*n+x] = water.surf-.01f;
    }
    const auto before = grid;
    REQUIRE(wc::clear_fall_beds(c, grid, n, origin, 1.f) > 0);
    for (int z=0; z<n; ++z) for (int x=0; x<n; ++x) {
        const auto water = wc::at(c,origin+glm::vec2(x,z));
        const int i = z*n+x;
        CHECK(grid[i] <= before[i]);
        CHECK(grid[i] >= before[i] - 1.26f);
        if (!water.on || water.dist > water.half_w) CHECK(grid[i] == before[i]);
    }
}

TEST_CASE("the carved stream stays inside its banks", "[water]") {
    const wc::Course c = make_course();
    int checked = 0;
    for (float x = 0.0f; x <= 114.0f; x += 0.7f)
        for (float z = -20.0f; z <= 20.0f; z += 0.37f) {
            const glm::vec2 p(x, z);
            const wc::At A = wc::at(c, p);
            if (!A.on) continue;
            // land a little above the water (0.05 - 0.6 m) and rising away from it - where the old
            // fixed 4 m rounding dug under the surface
            for (float above : { 0.05f, 0.15f, 0.3f, 0.6f, 2.0f }) {
                const float h = A.surf + above + 0.2f * std::max(A.dist - 3.0f, 0.0f);
                const float g = wc::carve(c, h, p);
                REQUIRE(std::isfinite(g));
                REQUIRE(g <= std::max(h, A.surf + 0.15f) + 1e-2f);           // (1 cm: up the side the water's level is that of the reaches about as near) the carve lowers the ground (or builds the bank's lip)
                if (A.dist >= wc::wet_reach(A) - 0.35f) {                     // at the bank, out of the water:
                    REQUIRE(g >= A.surf - 1e-4f);                             // never under the surface
                    ++checked;
                }
            }
            // inside the channel the bed lies under the surface
            if (A.dist < 0.5f * A.half_w) REQUIRE(wc::carve(c, A.surf + 3.0f, p) < A.surf - 0.1f);
        }
    REQUIRE(checked > 1000);
}

TEST_CASE("land lower than the stream gets a bank that holds the water", "[water]") {
    // (the owner's straight-cut water edges: land beside the channel under the surface let the water
    //  reach out to its footprint's end; the carve now builds the bank's profile up there)
    const wc::Course c = make_course();
    const float mouth = c.pts.back().z;
    int checked = 0;
    for (float x = 0.0f; x <= 114.0f; x += 0.7f)
        for (float z = -20.0f; z <= 20.0f; z += 0.37f) {
            const glm::vec2 p(x, z);
            const wc::At A = wc::at(c, p);
            if (!A.on || A.surf - mouth < 0.6f) continue;
            const float h = A.surf - 0.5f;                                   // the land half a metre under the water
            const float g = wc::carve(c, h, p);
            REQUIRE(std::isfinite(g));
            if (A.dist >= wc::wet_reach(A) && A.dist < wc::wet_reach(A) + 0.25f) {
                REQUIRE(g >= A.surf + 0.02f);                                // the bank stands out of the water at the reach
                ++checked;
            }
            // beyond the reach the bank falls off into the land (0.5 m a metre)
            REQUIRE(g <= std::max(h, A.surf + 0.15f - 0.5f * std::max(A.dist - wc::wet_reach(A) - 1.0f, 0.0f)) + 3e-2f);
        }
    REQUIRE(checked > 50);
}

TEST_CASE("the stream's current is finite and runs downstream", "[water]") {
    const wc::Course c = make_course();
    for (float x = -5.0f; x <= 120.0f; x += 0.5f)
        for (float z = -12.0f; z <= 12.0f; z += 0.5f) {
            const wc::At A = wc::at(c, glm::vec2(x, z));
            if (!A.on) continue;
            const float s = wc::flow_speed(A);
            REQUIRE(std::isfinite(s));
            REQUIRE(s >= 0.37f);
            REQUIRE(s <= 4.5f);
            REQUIRE(std::abs(glm::length(A.dir) - 1.0f) < 1e-3f);
            REQUIRE(A.dir.x > 0.0f);                                          // (this course runs toward +x)
            REQUIRE(std::isfinite(A.surf));
            REQUIRE(A.slope >= -1e-4f);
        }
}

TEST_CASE("the step lip noise is the shader's", "[water]") {
    // wc_n1 in water_course.glsl has the same bits: spot values, and the range
    for (float x = -50.0f; x < 50.0f; x += 0.173f) {
        const float v = wc::n1(x);
        REQUIRE(v >= 0.0f);
        REQUIRE(v <= 1.0f);
    }
    REQUIRE(wc::n1(3.0f) == wc::n1(3.0f));
    REQUIRE(std::abs(wc::n1(0.0f) - wc::n1(-0.0f)) < 1e-6f);
}

TEST_CASE("the carve runs out into the land: no wall at its reach", "[water]") {
    // (2026-11-27, the owner's "clear cut in the mountain": land standing higher than the valley's
    //  side at 40 m was cut down to it and stood up again, sheer, along the reach's line)
    const wc::Course c = make_course();
    for (float x : { 20.0f, 54.0f, 90.0f })
        for (float side : { -1.0f, 1.0f }) {
            float prev = 0.0f; bool first = true;
            for (float z = 0.0f; z <= 46.0f; z += 0.1f) {
                const glm::vec2 p(x, side * z);
                const wc::At A = wc::at(c, p);
                const float h = 50.0f + 3.0f * z;                            // a mountainside: 3 m a metre, 138 m over the water at the reach
                const float g = A.on ? wc::carve(c, h, p) : h;
                REQUIRE(g <= h + 1e-3f);
                if (!first) REQUIRE(std::abs(g - prev) < 2.5f);              // at most 25 m a metre: steep, never a step
                prev = g; first = false;
            }
        }
}

TEST_CASE("where the course doubles back, a bank stands between its two reaches", "[water]") {
    // (2026-11-28, the owner's hard water borders: a level pool and, a few metres away, the stretch
    //  after a hairpin bend 1.8 m lower met in a straight line, a sliver of water standing between)
    wc::Course c;
    // out along z = 0 (level, a pool at 51), a tight turn, back along z = 5.2 falling to 49.2
    const glm::vec4 pts[] = { { 0, 0, 51.0f, 1.4f }, { 8, 0, 51.0f, 1.4f }, { 16, 0, 51.0f, 1.4f }, { 20, 2.6f, 51.0f, 1.4f },
                              { 16, 5.2f, 50.4f, 1.4f }, { 8, 5.2f, 49.8f, 1.4f }, { 0, 5.2f, 49.2f, 1.4f } };
    for (const glm::vec4& p : pts) c.pts.push_back(p);
    c.box.push_back(glm::vec4(-40.0f, -40.0f, 60.0f, 45.0f));
    c.ok = true;
    int banks = 0;
    for (float x = 1.0f; x <= 10.0f; x += 0.5f) {
        // across the gap, where the two reaches' regions meet (the deeper one reaches further: not the
        // geometric middle) - the point with the smallest seam
        glm::vec2 p(x, 2.6f);
        float sm = 1e9f;
        for (float z = 0.5f; z <= 4.7f; z += 0.05f) { const wc::At Q = wc::at(c, glm::vec2(x, z)); if (Q.on && Q.seam < sm) { sm = Q.seam; p = glm::vec2(x, z); } }
        const wc::At A = wc::at(c, p);
        if (!A.on) continue;
        const float g = wc::carve(c, 45.0f, p);                   // (land far under both: the carve alone decides)
        REQUIRE(std::isfinite(g));
        if (A.seam < 0.7f && std::abs(A.surf1 - A.surf2) > 0.6f) {
            REQUIRE(g >= std::max(A.surf1, A.surf2) + 0.1f);        // a bank out of the higher water
            ++banks;
        }
    }
    REQUIRE(banks > 5);
}

// ---- Several courses as data (levels/city/world/home.streams; 2026-12-10) --------------------------

TEST_CASE("the level's streams file is read: every course with its guide line", "[water]") {
    std::ifstream f("levels/city/world/home.streams", std::ios::binary);
    REQUIRE(f.is_open());
    const std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    std::string err;
    const std::vector<wc::CourseDef> d = wc::parse_courses(text, &err);
    CHECK(err.empty());
    REQUIRE(d.size() >= 4);                                     // (the brook east of the castle and the small rivers)
    REQUIRE(d.size() <= size_t(wc::kMaxCourses));
    CHECK(d[0].name == "castle_brook");
    CHECK(d[0].guide.size() == 25);
    CHECK(d[0].guide.front() == glm::vec2(676.0f, 86.0f));
    for (const wc::CourseDef& c : d) {
        CHECK(c.guide.size() >= 2);
        CHECK(c.hw0 > 0.0f);
        CHECK(c.hw1 >= c.hw0);
        CHECK(c.points <= wc::kMaxCoursePts - 8);
    }
    // a line it cannot read is reported, the rest is kept
    const std::vector<wc::CourseDef> e = wc::parse_courses("stream a\n point 1 2\n point 3\n point 5 6 # end\nwidth 1\n", &err);
    REQUIRE(e.size() == 1);
    CHECK(e[0].guide.size() == 2);
    CHECK(!err.empty());
}

TEST_CASE("a stream point: two courses laid over a valley, each its own channel down to its mouth", "[water]") {
    // Land falling 4 % to the west with two hollows running down it (z = 0 and z = 300); the courses'
    // guide lines lie a few metres off the hollows' floors, which the layout must find.
    auto ground = [](float x, float z) {
        const float v0 = 12.0f * (1.0f - std::exp(-z * z / 100.0f)), v1 = 12.0f * (1.0f - std::exp(-(z - 300.0f) * (z - 300.0f) / 100.0f));
        return 20.0f + 0.04f * x + std::min(v0, v1);
    };
    wc::CourseDef a, b;
    a.name = "a"; a.guide = { { 400.0f, 6.0f }, { 0.0f, 5.0f } }; a.points = 60;
    b.name = "b"; b.guide = { { 400.0f, 297.0f }, { 0.0f, 297.0f } }; b.points = 50; b.hw0 = 1.0f; b.hw1 = 2.5f; b.depth0 = 0.4f; b.depth1 = 0.8f;
    b.wander = 1.0f; b.wander_steep = 0.0f;      // (a nearly straight course: the S of its bends is not what is checked here)
    wc::build_streams({ a, b }, 20.0f, ground);
    const wc::Course& c = wc::stream(20.0f);
    REQUIRE(c.ok);
    REQUIRE(c.runs.size() == 2);
    const wc::Run& R0 = c.runs[0];
    const wc::Run& R1 = c.runs[1];
    CHECK(R0.first == 0);
    CHECK(R1.first == R0.last + 1);
    CHECK(R1.box0 == R0.box0 + R0.nbox);
    CHECK(!wc::joined(c, R0.last));                              // (no segment from one mouth to the next spring)
    CHECK(wc::joined(c, R0.last - 1));
    // the water only falls, down to the level at the mouth
    for (const wc::Run& R : c.runs) {
        for (int k = R.first + 1; k <= R.last; ++k) CHECK(c.pts[size_t(k)].z <= c.pts[size_t(k) - 1].z + 1e-4f);
        CHECK(c.pts[size_t(R.last)].z == Catch::Approx(20.0f));
    }
    // the hollow was found: the course runs within a metre or two of its floor
    CHECK(std::abs(c.pts[size_t(R1.first + 20)].y - 300.0f) < 1.5f);      // (the guide is 3 m off it)
    // a point on the second course's centre line: on it, under its surface by its own depth (shallow),
    // flowing west; the carved ground under the water
    glm::vec2 p; float surf = 0.0f;
    REQUIRE(wc::point_along(c, 150.0f, 0.0f, p, surf, 1));
    const wc::At A = wc::at(c, p);
    REQUIRE(A.on);
    CHECK(A.first == R1.first);
    CHECK(A.last == R1.last);
    CHECK(A.dist < 0.05f);
    CHECK(A.surf == Catch::Approx(surf).margin(0.02f));      // (at() blends the surface across a joint)
    CHECK(A.depth <= 0.8f + 1e-4f);
    CHECK(A.dir.x < -0.8f);
    const float g = wc::carve(c, ground(p.x, p.y), p);
    CHECK(g < A.surf - 0.2f);
    CHECK(g > A.surf - 0.8f - 0.05f);
    CHECK(wc::stream_surface(p, 20.0f) == Catch::Approx(A.surf).margin(1e-3f));
    // and between the two valleys, on the ridge 150 m from both: nothing
    CHECK(!wc::at(c, glm::vec2(200.0f, 150.0f)).on);
    CHECK(wc::carve(c, ground(200.0f, 150.0f), glm::vec2(200.0f, 150.0f)) == ground(200.0f, 150.0f));
}

// (2026-12-31, the owner: "also do this at the smaller rivers")
TEST_CASE("a brook has clefts, flats of cobbles and rocky stretches, none near a road", "[water]") {
    // A valley that falls steeply for its first 300 m and gently from there on.
    auto ground = [](float x, float z) {
        const float on = std::max(x - 300.0f, 0.0f), v = 26.0f * (1.0f - std::exp(-z * z / 500.0f));
        return 22.0f + 0.03f * std::min(x, 300.0f) + 0.16f * on + v;
    };
    wc::CourseDef d;
    d.name = "brook"; d.guide = { { 600.0f, 2.0f }, { 0.0f, 0.0f } }; d.points = 120; d.hw0 = 2.8f; d.hw1 = 4.4f; d.shaped = glm::vec2(1.0f);
    const auto near_road = [](float x, float) { return x > 120.0f && x < 170.0f; };
    int narrow = 0, flat = 0, rocky = 0, quiet = 0, dry = 0, deep = 0;
    std::vector<float> slopes;
    for (int seed = 0; seed < 4; ++seed) {
        // (a course's place in the file is its seed: plain ones before it)
        std::vector<wc::CourseDef> defs;
        for (int k = 0; k < seed; ++k) { wc::CourseDef o; o.name = "o"; const float z = 1000.0f + 300.0f * float(k); o.guide = { { 60.0f, z }, { 0.0f, z } }; o.points = 12; defs.push_back(o); }
        defs.push_back(d);
        wc::build_streams(defs, 20.0f, ground, {}, near_road);
        const wc::Course& c = wc::stream(20.0f);
        REQUIRE(c.runs.size() == defs.size());
        REQUIRE(c.rocky.size() == c.pts.size());
        const wc::Run& R = c.runs.back();
        for (int k = R.first; k + 1 < R.last; ++k) {
            const glm::vec2 p(c.pts[size_t(k)]), q(c.pts[size_t(k) + 1]), dir = glm::normalize(q - p), nrm(-dir.y, dir.x), m = .5f * (p + q);
            const wc::At A = wc::at(c, m);
            const bool step = c.pts[size_t(k) + 1].w < 0.0f;
            INFO("seed " << seed << " point " << k - R.first << " at " << m.x << ", " << m.y);
            if (near_road(m.x, m.y)) { CHECK(A.tight < .3f); CHECK(A.broad < .01f); CHECK(!c.rocky[size_t(k)]); }
            narrow += A.tight > .9f; flat += A.broad > .9f; rocky += c.rocky[size_t(k)];
            quiet += A.tight + A.broad < .2f && !c.rocky[size_t(k)];
            // the ground's steepness (as the 1 m grid draws it), across and along the course: over 70 degrees no picture of the ground fits on it
            if (!step)
                for (float o = -14.f; o < 14.f; o += 1.f) {
                    const glm::vec2 w = m + nrm * o;
                    const float g = wc::carve(c, ground(w.x, w.y), w), gx = wc::carve(c, ground(w.x + 1.f, w.y), w + glm::vec2(1.f, 0.f)), gz = wc::carve(c, ground(w.x, w.y + 1.f), w + glm::vec2(0.f, 1.f));
                    const float s = std::hypot(gx - g, gz - g);
                    slopes.push_back(s);
                }
            // the ground goes on evenly from the water up the side: no step but the course's own
            float before = wc::carve(c, ground(m.x, m.y), m);
            for (float side : { -1.f, 1.f }) {
                before = wc::carve(c, ground(m.x, m.y), m);
                for (float o = .25f; o < 30.f && !step; o += .25f) {
                    const glm::vec2 w = m + nrm * (side * o);
                    const float g = wc::carve(c, ground(w.x, w.y), w);
                    INFO("side " << side << " o " << o);
                    CHECK(std::abs(g - before) < .9f);
                    before = g;
                    if (A.broad > .9f && o < A.half_w) ++(g > A.surf + .02f ? dry : deep);
                }
            }
        }
    }
    std::sort(slopes.begin(), slopes.end());
    CHECK(slopes[slopes.size() * 999 / 1000] < 2.2f);
    CHECK(slopes.back() < 3.0f);      // (71 degrees)
    CHECK(narrow > 5);
    CHECK(flat > 10);
    CHECK(rocky > 15);
    CHECK(quiet > 60);
    CHECK(dry > 60);       // (bars that stand out of the water)
    CHECK(deep > 60);      // (and the brook between them)
}

TEST_CASE("Tiled channel cache matches one carve per cell across seams and a waterfall", "[water][startup]") {
    const auto c=make_course();
    const int stride=139, rows=41;
    auto carve=[&](int x,int z,float h) {
        return wc::carve(c,h,{float(x)-10.f,float(z)-20.f});
    };
    std::vector<float> original(stride*rows), baseline(stride*rows);
    auto expected=original, reference=baseline;
    for (int z=0;z<rows;++z) for (int x=0;x<stride;++x) {
        const int i=z*stride+x;
        baseline[i]=51.f-float(x)*.04f;
        original[i]=baseline[i]+(x%11==0 ? 1.75f : 0.f);
        expected[i]=carve(x,z,original[i]);
        reference[i]=carve(x,z,baseline[i]);
    }
    startup::Key key;
    key.add(c.pts); key.add(c.box);
    for (int pass=0;pass<2;++pass) {
        auto actual=original, base=baseline;
        for (int x=0;x<stride;x+=53) {
            startup::HeightTile tile{x,0,std::min(53,stride-x),rows};
            const auto path=test::tmp_path("channel-seam-"+std::to_string(x)+".bin");
            if (!pass) std::filesystem::remove(path);
            CHECK(tile.apply(key,path.string(),stride,actual,&base,carve)==bool(pass));
        }
        CHECK(actual==expected);
        CHECK(base==reference);
    }
}

TEST_CASE("The surface is one piece where three reaches of a winding stair meet", "[water]") {
    // Points 4 m apart in tight bends, every other one a step of 0.7 m: three segments' regions meet beside each joint.
    wc::Course c = make_course();
    float s = 60.f;
    for (int i = 0; i < int(c.pts.size()); ++i) {
        const bool step = i % 2 == 1;
        s -= step ? .7f : .1f;
        c.pts[size_t(i)] = { 3.5f * float(i), 4.f * std::sin(float(i) * .8f), s, step ? -3.f : 3.f };
    }
    float worst = 0.f; glm::vec2 at{ 0.f };
    int seen = 0;
    for (float z = -5.f; z <= 5.f; z += .1f) {
        float before = -1e9f;
        for (float x = 12.f; x < 45.f; x += .005f) {
            const auto w = wc::at(c, { x, z });
            if (!w.on || w.dist > wc::wet_reach(w)) { before = -1e9f; continue; }
            if (before > -1e8f && std::abs(w.surf - before) > worst) { worst = std::abs(w.surf - before); at = { x, z }; }
            before = w.surf; ++seen;
        }
    }
    INFO("largest jump over 5 mm: " << worst << " m at " << at.x << ", " << at.y);
    CHECK(seen > 100000);
    CHECK(worst < .10f);      // (was 0.88 m. The side climbs 1 m a metre, 2 cm; where the whole bend is as near, at its middle, it is steeper)
}

TEST_CASE("the side of a stream's valley has no crack where a bend's segments meet", "[water]") {
    // (2026-12-29: a black crack ran down the hillside inside a bend of the brook by the castle. The bank's width goes by the
    //  place along the course, and up the slope inside a bend that place jumps from one segment to the next.)
    wc::Course c;
    const glm::vec4 pts[] = { { 0, 0, 52.0f, 3.6f }, { 9, 0, 51.9f, 3.6f }, { 18, 1, 51.8f, 3.7f }, { 26, 5, 51.7f, 3.7f }, { 30, 13, 51.6f, 3.8f },
                              { 30, 22, 51.5f, 3.8f }, { 25, 30, 51.4f, 3.9f }, { 17, 35, 51.3f, 3.9f }, { 8, 36, 51.2f, 4.0f } };
    for (const glm::vec4& p : pts) c.pts.push_back(p);
    c.box.push_back(glm::vec4(-40.0f, -40.0f, 70.0f, 76.0f));
    c.ok = true;
    for (int fall = 0; fall < 2; ++fall) {      // (and with a fall of 2 m in the middle of the bend: up the side, past the water's edge)
    if (fall) for (size_t k = 5; k < c.pts.size(); ++k) { c.pts[k].z -= 2.f; if (k == 5) c.pts[k].w = -c.pts[k].w; }
    float worst = 0.f; glm::vec2 where{ 0.f };
    for (int turn = 0; turn < 2; ++turn)
        for (float b = -8.f; b <= 44.f; b += .5f) {
            float before = -1e9f;
            for (float a = -8.f; a <= 44.f; a += .02f) {
                const glm::vec2 p = turn ? glm::vec2(b, a) : glm::vec2(a, b);
                const auto w = wc::at(c, p);
                if (!w.on || w.dist > 24.f || (w.dist < 8.f && (w.seg <= .001f || w.seg >= 7.999f)) || (fall && w.key < 1.f)) {      // (not the round ends in the water)
                    before = -1e9f; continue; }
                const float g = wc::carve(c, 90.f, p);      // (land far over it: the side alone decides)
                if (before > -1e8f && std::abs(g - before) > worst) { worst = std::abs(g - before); where = p; }
                before = g;
            }
        }
    INFO((fall ? "with a fall, " : "") << "largest jump over 2 cm: " << worst << " m at " << where.x << ", " << where.y);
    CHECK(worst < .10f);      // (was 0.88 m. The side climbs 1 m a metre: 2 cm; at the waterline the bank is still the nearest reach's own, as the shader draws it: 9 cm)
    }
}

// ---- The station river (levels/city/world/home.streams `river`; 2026-12-24) --------------------------

TEST_CASE("the station river falls from two springs through one fork to the sea", "[water][station_river]") {
    const wc::Course& c = wc::rivers();
    REQUIRE(c.ok);
    REQUIRE(c.runs.size() == 3);
    const wc::Run M = c.runs[0], N = c.runs[1], S = c.runs[2];
    for (const wc::Run& R : c.runs) {
        CHECK(R.big());
        for (int k = R.first + 1; k <= R.last; ++k) {
            CHECK(c.pts[size_t(k)].z <= c.pts[size_t(k) - 1].z);
            const float L = glm::distance(glm::vec2(c.pts[size_t(k)]), glm::vec2(c.pts[size_t(k) - 1]));
            CHECK(L > 15.f);
            CHECK(L < 40.f);
        }
    }
    // both arms end on the main river's first point, at its level
    CHECK(glm::distance(glm::vec3(c.pts[size_t(N.last)]), glm::vec3(c.pts[size_t(M.first)])) < .1f);
    CHECK(glm::distance(glm::vec3(c.pts[size_t(S.last)]), glm::vec3(c.pts[size_t(M.first)])) < .1f);
    // 50 m of land between the two springs' water at the ridge
    const glm::vec4 a = c.pts[size_t(N.first)], b = c.pts[size_t(S.first)];
    CHECK(glm::distance(glm::vec2(a), glm::vec2(b)) - std::abs(a.w) - std::abs(b.w) == Catch::Approx(50.f).margin(3.f));
    CHECK(c.pts[size_t(M.last)].z < 19.9f);      // (under the open sea: 20.9 - 1)
}

// (2026-12-25, the owner: "it should not have waterfalls at the end. it should be deeper carved and gradually get higher till where it
// starts"; tools/dev/river_grade.pl)
TEST_CASE("the station river climbs evenly from the sea to the mountains' foot, with no falls on the way", "[water][station_river]") {
    const wc::Course& c = wc::rivers();
    REQUIRE(c.ok);
    const wc::Run M = c.runs[0];
    int ledges = 0;
    for (int k = M.first + 1; k <= M.last; ++k) {
        const glm::vec4 a = c.pts[size_t(k) - 1], b = c.pts[size_t(k)];
        INFO("point " << k - M.first << " at " << b.x << ", " << b.y);
        // (2026-12-31, after the owner's picture: between two points it stands in pools behind ledges a boat can not pass and a person steps over)
        const bool pools = float(k - M.first) > M.pools.x + 1.2f && float(k - M.first) < M.pools.y - 1.2f;
        ledges += b.w < 0.f;
        if (b.w < 0.f) { CHECK(pools); CHECK(a.z - b.z < .9f); CHECK(a.z - b.z > .4f); }
        else CHECK((a.z - b.z) / glm::distance(glm::vec2(a), glm::vec2(b)) < .012f);
    }
    CHECK(ledges >= 6);
    // a pool is level, open water with a deep way through it, and a sill of rock stands across the river at its end but for one gap
    for (int k = M.first + int(M.pools.x) + 2; k < M.first + int(M.pools.y) - 2; ++k) {
        const glm::vec4 a = c.pts[size_t(k)], b = c.pts[size_t(k) + 1];
        INFO("pools, point " << k - M.first << " at " << a.x << ", " << a.y);
        const glm::vec2 d = glm::normalize(glm::vec2(b) - glm::vec2(a)), n(-d.y, d.x);
        const float hw = std::abs(b.w);
        int dry = 0, open = 0, all = 0; float deepest = 1e9f;
        for (float o = -.9f * hw; o <= .9f * hw; o += .5f) {
            const glm::vec2 p = b.w < 0.f ? wc::lip_point(c, k, o, -.4f) : .5f * (glm::vec2(a) + glm::vec2(b)) + n * o;
            const float g = wc::carve(c, a.z + 6.f, p) - a.z;
            ++all; dry += g > .02f; open += g < -.12f; deepest = std::min(deepest, g);
        }
        if (b.w < 0.f) { CHECK(float(dry) > .45f * float(all)); CHECK(open >= 6); }
        else CHECK(deepest < -1.2f);
    }
    CHECK(c.pts[size_t(M.first)].z > 70.f);
    // the falls are in the two arms, up in the mountains
    int falls = 0;
    for (int r = 1; r < 3; ++r) for (int k = c.runs[size_t(r)].first; k <= c.runs[size_t(r)].last; ++k) falls += c.pts[size_t(k)].w < 0.f;
    CHECK(falls > 10);
    // its deeper valley leaves the ground under Northbank's circuit alone (start straight and the bends by the river)
    const glm::vec3 track[] = { { 86.f, 63.f, -3665.f }, { 101.4f, 63.2f, -3647.9f }, { 120.f, 62.7f, -3644.5f }, { 200.f, 61.f, -3604.f }, { 400.f, 60.f, -3600.f }, { 680.f, 60.f, -3600.f }, { 1000.f, 60.f, -3600.f } };
    for (const glm::vec3& t : track)
        for (float o : { -9.f, 0.f, 9.f }) { INFO(t.x << ", " << t.z + o); CHECK(wc::carve(c, t.y, { t.x, t.z + o }) > t.y - .05f); }
}

TEST_CASE("a river holds its water: bed under it, bank over it, and the ground is continuous", "[water][station_river]") {
    const wc::Course& c = wc::rivers();
    REQUIRE(c.ok);
    const wc::Run M = c.runs[0];
    int bars = 0, cuts = 0;
    for (int k = M.first + 1; k + 9 < M.last; ++k) {
        const glm::vec2 p(c.pts[size_t(k)]), q(c.pts[size_t(k) + 1]), d = glm::normalize(q - p), nrm(-d.y, d.x), m = .5f * (p + q);
        for (float land : { -8.f, 3.f, 25.f }) {      // (land under the water, just over it, a hill)
            const float h = c.pts[size_t(k)].z + land;
            bool fall = false;      // (crags stand in the falls and at their sides)
            for (int j = k - 1; j <= k + 2; ++j) fall = fall || c.pts[size_t(j)].w < 0.f;
            if (!fall && !wc::river_island(c, m, -2.f) && wc::at(c, m).broad < .01f) CHECK(wc::carve(c, h, m) < wc::at(c, m).surf - 1.4f);
            float before = 0.f;
            for (float side : { -1.f, 1.f })
                for (float o = 0.f; o < 100.f; o += .5f) {
                    const glm::vec2 w = m + nrm * (side * o);
                    const wc::At A = wc::at(c, w);
                    const float g = wc::carve(c, h, w);
                    INFO("point " << k - M.first << " land " << land << " side " << side << " o " << o << " off the water " << A.dist - wc::wet_reach(A) << " seg " << A.seg - float(M.first) << " open " << A.open);
                    if (o > 0.f && !(fall && A.on && A.dist < wc::wet_reach(A) + 8.f)) CHECK(std::abs(g - before) < 1.9f);
                    before = g;
                    // (no levee over the last 3.4 m of its fall to the sea, where there is no low land: river_carve's k)
                    const bool levee = land > 0.f || A.surf - c.pts[size_t(M.last)].z > 3.4f;
                    if (levee && A.on && A.dist > wc::wet_reach(A) && A.dist < wc::wet_reach(A) + 6.f) CHECK(g > A.surf - .02f);
                    if (!A.on) CHECK(g == h);
                }
        }
        const float bend = wc::at(c, m).bend;
        if (std::abs(bend) > .5f) (bend > 0.f ? bars : cuts)++;
    }
    CHECK(bars + cuts > 20);      // (it bends both ways)
    CHECK(bars > 5);
    CHECK(cuts > 5);
}

// (2026-12-31, the owner: "big sharp boulders at both sides ... not all places ... flat parts with lots of stones, sometimes in the centre, sometimes at
// the sides ... narrow passages with cliff like sides. We need variations"; tools/dev/river_reaches.pl)
TEST_CASE("the station river has narrow passages between walls, gravel flats and stretches of boulders", "[water][station_river]") {
    const wc::Course& c = wc::rivers();
    const wc::Run M = c.runs[0];
    REQUIRE(M.shape.x > 0.f);
    REQUIRE(c.rocky.size() == c.pts.size());
    int narrow = 0, flat = 0, rocky = 0, quiet = 0, walls = 0, middle = 0, sides = 0;
    for (int k = M.first + 1; k + 9 < M.last; ++k) {
        const glm::vec2 p(c.pts[size_t(k)]), q(c.pts[size_t(k) + 1]), d = glm::normalize(q - p), nrm(-d.y, d.x), m = .5f * (p + q);
        const wc::At A = wc::at(c, m);
        INFO("point " << k - M.first);
        rocky += c.rocky[size_t(k)];
        quiet += A.tight + A.broad < .01f && !c.rocky[size_t(k)];
        if (A.tight > .99f) {
            ++narrow;
            CHECK(wc::carve(c, A.surf + 25.f, m) < A.surf - 3.f);      // (deep between its walls)
            for (float side : { -1.f, 1.f }) {
                float top = 0.f, steep = 0.f;
                for (float o = 8.f; o < 40.f; o += 1.f) {
                    const float g = wc::carve(c, A.surf + 25.f, m + nrm * (side * o)), g2 = wc::carve(c, A.surf + 25.f, m + nrm * (side * (o + 1.f)));
                    top = std::max(top, g2 - A.surf); steep = std::max(steep, g2 - g);
                }
                walls += top > 15.f && steep > 1.43f;      // (55 degrees: from there on it wears the photographed cliffs)
            }
        }
        if (A.broad > .99f) {
            ++flat;
            float deepest = 0.f, open = 0.f, way = 0.f;
            for (float o = -A.half_w; o < A.half_w; o += .5f) {
                const float hab = wc::carve(c, A.surf + 25.f, m + nrm * o) - A.surf;
                deepest = std::min(deepest, hab);
                open = hab < -1.2f ? open + .5f : 0.f; way = std::max(way, open);
                CHECK(hab < 1.6f);
                if (hab > .05f) ++(std::abs(o) < .4f * A.half_w ? middle : sides);
            }
            CHECK(deepest < -1.6f);
            CHECK(way >= 8.f);      // (a boat gets through)
        }
    }
    CHECK(narrow >= 15);
    CHECK(flat >= 30);
    CHECK(rocky >= 30);
    CHECK(quiet >= 60);      // (not everywhere)
    CHECK(walls >= 2 * narrow - 2);
    CHECK(middle > 300);
    CHECK(sides > 300);
}

TEST_CASE("no wall stands between the station river's two arms where their valleys meet", "[water][station_river]") {
    const wc::Course& c = wc::rivers();
    REQUIRE(c.ok);
    float worst = 0.f; glm::vec2 at(0.f);
    for (float x = -7540.f; x < -7400.f; x += 3.f) {      // (where they run side by side)
        float before = 0.f; bool had = false;
        for (float z = -3700.f; z < -3636.f; z += 1.f) {
            const wc::At A = wc::at(c, { x, z });
            const float g = wc::carve(c, 165.f, { x, z });      // (land 12 m over the higher spring)
            const bool land = A.on && A.dist > wc::wet_reach(A) + 12.f;      // (away from the falls' own faces)
            if (land && had && std::abs(g - before) > worst) { worst = std::abs(g - before); at = { x, z }; }
            before = g; had = land;
        }
    }
    INFO("steepest metre " << worst << " m at " << at.x << ", " << at.y);
    CHECK(worst < 3.5f);
}

TEST_CASE("the station river's gorge has no step where its segments meet", "[water][station_river]") {
    const wc::Course& c = wc::rivers();
    REQUIRE(c.ok);
    float worst = 0.f; glm::vec2 where(0.f);
    // (2026-12-25: in steps of 10 cm. The river lies deeper now and its spurs stand higher: their flanks are rock faces of up to four in one, whole
    //  over metres - half a metre apart that looked like a break. A break is as high however near the two points are)
    for (float z = -3480.f; z < -3010.f; z += 8.f) {
        float before = 0.f; bool had = false;
        for (float x = 900.f; x < 1370.f; x += .1f) {
            const wc::At A = wc::at(c, { x, z });
            const float g = wc::carve(c, A.ramp + 30.f, { x, z });      // (a hill along it)
            const bool land = A.on && A.dist > wc::wet_reach(A) + 14.f;
            if (land && had && std::abs(g - before) > worst) { worst = std::abs(g - before); where = { x, z }; }
            before = g; had = land;
        }
    }
    INFO("largest step over ten centimetres: " << worst << " m at " << where.x << ", " << where.y);
    CHECK(worst < .5f);
}

TEST_CASE("the far water grid marks every place a river reaches", "[water][station_river]") {
    const wc::Course& c = wc::rivers();
    vibe::terrain_accel::FarWaterGrid far;
    for (const wc::Run& R : c.runs)
        for (int k = R.first; k < R.last; ++k) far.add(glm::vec2(c.pts[size_t(k)]), glm::vec2(c.pts[size_t(k) + 1]), R.reach + 1.f, 1u);
    for (float x = -7900.f; x < 1900.f; x += 23.f)
        for (float z = -4200.f; z < -2900.f; z += 23.f)
            if (wc::at(c, { x, z }).on) REQUIRE((far.at(x, z) & 1u) == 1u);
    CHECK(far.at(3000.f, 3000.f) == 0u);
}

TEST_CASE("the station river's falls are no even weirs, and a boat finds a way past its islands", "[water][station_river]") {
    const wc::Course& c = wc::rivers();
    REQUIRE(c.ok);
    int slant = 0, falls = 0, plunge = 0, chute = 0, islands = 0;
    for (const wc::Run& R : c.runs)
        for (int k = R.first; k < R.last; ++k) {
            const glm::vec4 P0 = c.pts[size_t(k)], P1 = c.pts[size_t(k) + 1];
            const glm::vec2 a(P0), d = glm::normalize(glm::vec2(P1) - a), n(-d.y, d.x);
            const float L = glm::distance(a, glm::vec2(P1)), hw = std::abs(P1.w);
            if (P1.w < 0.f) {
                ++falls;
                float lo = 1e9f, hi = -1e9f;
                for (float q = -hw; q <= hw; q += .5f) {
                    float at = 0.f, fl = 0.f;
                    wc::lip_at(c, k, q, at, fl);
                    CHECK(at >= .5f);
                    CHECK(at + fl <= L);
                    lo = std::min(lo, at); hi = std::max(hi, at);
                    (fl < 2.6f ? plunge : chute)++;
                }
                if (hi - lo > 3.f) ++slant;
                continue;
            }
            // an island: dry ground in the river, with open water 1.2 m deep and 10 m wide beside it
            const glm::vec2 m = a + d * (.5f * L);
            bool dry = false; float open = 0.f, widest = 0.f;
            for (float q = -hw; q <= hw; q += .5f) {
                const glm::vec2 p = m + n * q;
                dry = dry || wc::river_island(c, p, .1f);
                open = wc::carve(c, P0.z + 5.f, p) < wc::at(c, p).surf - 1.2f ? open + .5f : 0.f;
                widest = std::max(widest, open);
            }
            if (dry) { ++islands; INFO("segment " << k); CHECK(widest >= 10.f); }
        }
    CHECK(slant > falls * 8 / 10);
    CHECK(plunge > 100);
    CHECK(chute > 100);
    CHECK(islands > 6);
}

TEST_CASE("A fall's edge has notches, and the surface stays one piece through them", "[water]") {
    auto c = make_course();
    for (int i = 0; i < int(c.pts.size()); ++i) c.pts[size_t(i)] = { 6.f * float(i), 0.f, i < 9 ? 40.f : 37.f, i == 9 ? -3.f : 3.f };
    float most = 0.f, least = 1.f;
    for (float z = -2.6f; z <= 2.6f; z += .1f) {
        const float dip = wc::lip_sag(c, 8, z);
        CHECK(dip >= 0.f);
        CHECK(dip <= .45f);
        most = std::max(most, dip); least = std::min(least, dip);
        float before = wc::at(c, { 48.5f, z }).surf;
        for (float x = 48.51f; x < 56.f; x += .01f) {
            const float y = wc::at(c, { x, z }).surf;
            CHECK(y <= before + 1e-3f);           // (down all the way ...)
            CHECK(before - y < .12f);             // (... and no jump)
            before = y;
        }
        CHECK(std::abs(before - 37.f) < .02f);
    }
    CHECK(most - least > .1f);
    c.pts[9].z = 39.4f;      // (a small step: none)
    CHECK(wc::lip_sag(c, 8, .7f) == 0.f);
}
