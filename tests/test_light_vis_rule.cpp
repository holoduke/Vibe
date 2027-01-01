// The visibility pass's rules (engine/light_vis_rule.h; shaders/light_vis_common.glsl holds the same lines).
#include <catch2/catch_test_macros.hpp>

#include "engine/light_vis_rule.h"
#include "engine/light_tree.h"
#include "engine/sun_horizon.h"
#include <glm/vec4.hpp>

#include <algorithm>
#include <cmath>
#include <glm/vec2.hpp>
#include <set>
#include <utility>
#include <vector>

using namespace vibe::lv;

TEST_CASE("sun horizon caches static heights only until the terrain changes", "[lighting]") {
    vibe::sun_horizon::HeightCache cache;
    REQUIRE(cache.refresh(5,true,2,17));
    REQUIRE_FALSE(cache.refresh(5,true,2,17));
    REQUIRE(cache.refresh(6,true,2,17));
    cache.age = 7200;
    REQUIRE(cache.refresh(6,true,2,17));
    REQUIRE(cache.refresh(6,false,2,17));
    REQUIRE(cache.refresh(6,false,2,17));
    REQUIRE(cache.refresh(6,true,2,17));
    REQUIRE_FALSE(cache.refresh(6,true,2,17));
    REQUIRE(cache.refresh(6,true,3,17));
    REQUIRE_FALSE(cache.refresh(6,true,3,17));
    REQUIRE(cache.refresh(6,true,3,18));
    REQUIRE_FALSE(cache.refresh(6,true,3,18));
}

TEST_CASE("sun horizon line buffers agree with a full map sweep", "[lighting]") {
    constexpr int n = 37;
    std::vector<float> h(n*n), reference(n*n), result(n*n);
    for (int k = 0; k < n*n; ++k) h[k] = float((k*17 + k*k) % 137) * .19f;
    for (float x : {-1.f,-.62f,0.f,.37f,1.f})
    for (float z : {-1.f,-.33f,0.f,.51f,1.f})
    for (float y : {-.1f,.02f,.8f}) {
        CAPTURE(x,y,z);
        const bool columns = std::abs(x) >= std::abs(z);
        const float ax = columns ? x : z, mag = std::abs(ax);
        reference = h;
        if (mag >= 1e-4f && y > 0.f) {
            for (int j = 1; j < n; ++j) {
                const int line = ax > 0 ? n-1-j : j;
                auto index = [&](int row, int i) { return columns ? i*n+row : row*n+i; };
                const int prev = line + (ax > 0 ? 1 : -1);
                for (int i = 0; i < n; ++i) {
                    const float u = float(i) + (columns ? z : x)/mag;
                    const int a = int(std::floor(u));
                    if (a < 0 || a+1 >= n) continue;
                    const float t = u - float(a);
                    float v = reference[index(prev,a)]*(1.f-t) + reference[index(prev,a+1)]*t;
                    reference[index(line,i)] = std::max(h[index(line,i)], v - 2.f*y/mag);
                }
            }
        }
        vibe::sun_horizon::sweep<n>(h.data(),result.data(),2.f,x,y,z);
        for (size_t i = 0; i < h.size(); ++i)
            REQUIRE(std::abs(reference[i]-result[i]) < 1e-5f);
    }
}

TEST_CASE("light tree skip links preserve leaf and cluster order at each traversal budget", "[lightvis][lighting]") {
    struct Node { glm::ivec4 kids; };
    constexpr int end = 4096;
    // The builder emits parent before children, with consecutive Morton leaves.
    for (int count : {1, 2, 3, 7, 31, 129, 4096}) {
        std::vector<Node> nodes;
        std::vector<uint32_t> next(count);
        auto build = [&](auto& self, int lo, int hi) -> int {
            if (hi-lo == 1) return -lo-1;
            const int here = int(nodes.size());
            nodes.emplace_back();
            const int mid = lo + std::max(1, (hi-lo)/3);
            int left = self(self,lo,mid);
            int right = self(self,mid,hi);
            nodes[here].kids = {left,right,hi-lo,0};
            return here;
        };
        const int root = build(build,0,count);
        vibe::lights::link_tree(nodes.data(),int(nodes.size()),next.data(),root,end);
        for (int pattern : {0, 1, 7, 13, 17}) {
            auto skip = [&](int id) { return pattern && (id+3)%pattern == 0; };
            std::vector<int> stack{root};
            int code = root;
            while (!stack.empty()) {
                REQUIRE(code == stack.back());
                stack.pop_back();
                if (code < 0) {
                    code = int(next[-code-1]);
                } else {
                    auto k = nodes[code].kids;
                    if (skip(code)) code = k.w;
                    else {
                        stack.push_back(k.y);
                        stack.push_back(k.x);
                        code = k.x;
                    }
                }
            }
            REQUIRE(code == end);
        }
    }
}

TEST_CASE("the squares' short lists hold every light that reaches them, in order", "[lightvis][lighting]") {
    struct L { glm::vec4 pos_reach; };
    constexpr int side = 48; constexpr float step = 12.f, cx = -300.f, cz = 120.f;
    uint32_t seed = 7u;
    const auto rnd = [&] { seed = seed * 1664525u + 1013904223u; return float(seed >> 8) / 16777216.f; };
    for (int count : {0, 1, 5, 29, 256}) {
        std::vector<L> light(count);
        const bool inside = count == 5;
        for (auto& l : light)
            l.pos_reach = inside ? glm::vec4(cx + 200.f + 100.f * rnd(), 9.f, cz + 200.f + 100.f * rnd(), 20.f)
                                 : glm::vec4(cx + 700.f * rnd() - 60.f, 50.f * rnd(), cz + 700.f * rnd() - 60.f, 3.f + 61.f * rnd());
        std::vector<glm::uvec2> cell(side * side);
        std::vector<uint32_t> ref(count == 256 ? 900 : 28672);      // (256: too little room for all - the rest must say so)
        const bool beyond = vibe::lights::list_reach(light.data(), count, cell.data(), side, cx, cz, step, ref.data(), 0u, uint32_t(ref.size()), 16u);
        if (count <= 5) CHECK(!beyond);
        if (count == 256) CHECK(beyond);
        int walk = 0;
        for (int i = 0; i < 20000; ++i) {
            const glm::vec3 p(cx + step * side * rnd(), 60.f * rnd() - 5.f, cz + step * side * rnd());
            const auto c = cell[int((p.z - cz) / step) * side + int((p.x - cx) / step)];
            if (c.y == vibe::lights::kReachWalk) { ++walk; continue; }
            REQUIRE(c.y <= 16u);
            REQUIRE(c.x + c.y <= uint32_t(ref.size()));
            for (uint32_t k = 1; k < c.y; ++k) REQUIRE(ref[c.x + k - 1] < ref[c.x + k]);
            for (int l = 0; l < count; ++l)
                if (glm::distance(p, glm::vec3(light[l].pos_reach)) < light[l].pos_reach.w)
                    REQUIRE(std::find(&ref[0] + c.x, &ref[0] + c.x + c.y, uint32_t(l)) != &ref[0] + c.x + c.y);
        }
        if (count <= 5) CHECK(walk == 0);
        if (count == 256) CHECK(walk > 0);
    }
}

TEST_CASE("the lit materials are the ones the lighting pass traces for", "[lightvis]") {
    for (int m : { 1, 2, 3, 4, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19 }) CHECK(lit_material(m));
    for (int m : { 0, 5, 6, 7, 8, 20, 255 }) CHECK_FALSE(lit_material(m));
    CHECK(lit_pixel(1, 0.3f, 0.5f));
    CHECK_FALSE(lit_pixel(1, 0.3f, 1.0f));        // the sky
    CHECK_FALSE(lit_pixel(1, 0.0f, 0.5f));        // nothing written there
    CHECK_FALSE(lit_pixel(8, 0.3f, 0.5f));        // the raymarched ground: lit by its own pass
}

TEST_CASE("Only lit tiles are listed and facing is left to the ray pass", "[lightvis]") {
    CHECK(pixel_class(false, true) == 0u);
    CHECK(pixel_class(true, true) == (kTileLit | kTileSun));
    CHECK(pixel_class(true, false) == kTileLit);
    const uint32_t e = tile_pack(159, 89, kTileLit | kTileSun);
    CHECK(tile_x(e) == 159); CHECK(tile_y(e) == 89); CHECK(tile_class(e) == 3u);
    const uint32_t big = tile_pack(479, 269, kTileLit);                          // 3840 x 2160 in 8-pixel tiles
    CHECK(tile_x(big) == 479); CHECK(tile_y(big) == 269); CHECK(tile_class(big) == 1u);
}

TEST_CASE("the tiles cover the screen and the rows cover the list", "[lightvis]") {
    CHECK(tiles_across(1280, 3) == 160); CHECK(tiles_across(720, 3) == 90);
    CHECK(tiles_across(1280, 4) == 80);  CHECK(tiles_across(720, 4) == 45);
    CHECK(tiles_across(1281, 4) == 81);  CHECK(tiles_across(1, 3) == 1);
    CHECK(rows(0) == 0u); CHECK(rows(1) == 1u); CHECK(rows(256) == 1u); CHECK(rows(257) == 2u);
    // (the shader's own count: the tile at index i asks for i / 256 + 1 rows)
    for (uint32_t n : { 1u, 255u, 256u, 257u, 14400u }) CHECK(rows(n) == (n - 1) / kRow + 1);
}

TEST_CASE("every pixel is traced exactly once in four frames", "[lightvis]") {
    for (int y = 0; y < 6; ++y)
        for (int x = 0; x < 6; ++x)
            for (int f0 : { 0, 1, 2, 3, 61, 1022 }) {
                int n = 0;
                for (int f = f0; f < f0 + 4; ++f) n += traced({ x, y }, f) ? 1 : 0;
                CHECK(n == 1);
            }
    // one pixel of each 2 x 2 block a frame
    for (int f = 0; f < 8; ++f) {
        int n = 0;
        for (int y = 0; y < 2; ++y) for (int x = 0; x < 2; ++x) n += traced({ x, y }, f) ? 1 : 0;
        CHECK(n == 1);
    }
}

TEST_CASE("the tracing threads of a quarter-rate tile are that frame's traced pixels, each once", "[lightvis]") {
    for (int f = 0; f < 4; ++f) {
        std::set<std::pair<int, int>> seen;
        for (int ly = 0; ly < 8; ++ly)
            for (int lx = 0; lx < 8; ++lx) {
                const Px p = trace_pixel(3, 2, lx, ly, true, f);
                CHECK(traced(p, f));
                CHECK(p.x >= 48); CHECK(p.x < 64); CHECK(p.y >= 32); CHECK(p.y < 48);
                seen.insert({ p.x, p.y });
            }
        CHECK(seen.size() == 64u);
    }
    // the full rate: every pixel of the 8 x 8 tile
    std::set<std::pair<int, int>> all;
    for (int ly = 0; ly < 8; ++ly) for (int lx = 0; lx < 8; ++lx) { const Px p = trace_pixel(1, 1, lx, ly, false, 2); all.insert({ p.x, p.y }); }
    CHECK(all.size() == 64u);
}

TEST_CASE("the four samples round a pixel are traced ones and enclose it", "[lightvis]") {
    for (int f = 0; f < 4; ++f)
        for (int y = 0; y < 9; ++y)
            for (int x = 0; x < 9; ++x) {
                const Px b = base({ x, y }, f);
                CHECK(b.x <= x); CHECK(b.x >= x - 1); CHECK(b.y <= y); CHECK(b.y >= y - 1);
                CHECK(((b.x - phase(f).x) & 1) == 0);
                CHECK(((b.y - phase(f).y) & 1) == 0);
                if (b.x >= 0 && b.y >= 0) CHECK(traced(b, f));
                if (traced({ x, y }, f)) { CHECK(b.x == x); CHECK(b.y == y); }
            }
}

TEST_CASE("the stamp keeps the frame and the age apart, exactly in a half float's integers", "[lightvis]") {
    for (int frame : { 0, 1, 63, 64, 65, 100000 })
        for (float age : { 0.0f, 1.0f, 5.0f, 6.0f, 15.0f }) {
            const float s = stamp(frame, age);
            CHECK(s < 2048.0f);                    // integers are exact in a half float up to 2048
            CHECK(s == std::floor(s));
            CHECK(stamp_frame(s) == (frame & 63));
            CHECK(stamp_age(s) == age);
        }
    CHECK(stamp_age(stamp(7, 40.0f)) == 15.0f);
}

TEST_CASE("last frame's value stands in only for the same surface, young, from last frame", "[lightvis]") {
    const int f = 100;
    const float prev = stamp(f - 1, 1.0f);
    CHECK(history_ok(10.0f, 10.1f, stamp_frame(prev), f, stamp_age(prev), 0.99f, false));
    CHECK_FALSE(history_ok(10.0f, 11.0f, stamp_frame(prev), f, stamp_age(prev), 0.99f, false));     // another depth: something else was there
    CHECK_FALSE(history_ok(10.0f, 10.1f, stamp_frame(prev), f, stamp_age(prev), 0.5f, false));      // another way up
    CHECK_FALSE(history_ok(10.0f, 10.1f, stamp_frame(stamp(f - 2, 1.0f)), f, 1.0f, 0.99f, false));  // not last frame's
    CHECK_FALSE(history_ok(10.0f, 10.1f, stamp_frame(prev), f, kMaxAge, 0.99f, false));             // carried too long
    CHECK_FALSE(history_ok(-1.0f, 0.02f, stamp_frame(prev), f, 0.0f, 0.99f, false));                // nothing lit was there
    // what moves on its own is held to half the tolerance
    CHECK(history_ok(10.0f, 10.3f, stamp_frame(prev), f, 1.0f, 0.99f, false));
    CHECK_FALSE(history_ok(10.0f, 10.3f, stamp_frame(prev), f, 1.0f, 0.99f, true));
    // the frame counter wraps at 64
    CHECK(history_ok(5.0f, 5.0f, stamp_frame(stamp(63, 0.0f)), 64, 0.0f, 1.0f, false));
    // the clear value of a new picture (-1, 2000) is never taken
    CHECK_FALSE(history_ok(-1.0f, 5.0f, stamp_frame(2000.0f), f, stamp_age(2000.0f), 1.0f, false));
}

TEST_CASE("a carried value cannot differ where this frame's samples agree: nothing trails", "[lightvis]") {
    // the shadow has left: every sample of now says lit (0) - a carried 1 becomes 0
    CHECK(clamp_carried(1.0f, 0.0f, 0.0f) == 0.0f);
    // the shadow has arrived
    CHECK(clamp_carried(0.0f, 1.0f, 1.0f) == 1.0f);
    // at an edge the samples differ: the carried value is kept
    CHECK(clamp_carried(0.3f, 0.0f, 1.0f) == 0.3f);
    // a carried value walked through four frames of samples that all say lit stays lit
    float v = 1.0f;
    for (int i = 0; i < 4; ++i) v = clamp_carried(v, 0.0f, 0.0f);
    CHECK(v == 0.0f);
}

TEST_CASE("a carried value gives way to this frame's samples as its surface moves", "[lightvis]") {
    CHECK(carry_share(0.0f) == 1.0f);
    CHECK(carry_share(0.5f) == 1.0f);          // the picture's own jitter: still
    CHECK(carry_share(1.6f) > 0.3f); CHECK(carry_share(1.6f) < 0.7f);
    CHECK(carry_share(2.5f) == 0.0f);
    CHECK(carry_share(30.0f) == 0.0f);         // a fast turn: nothing of last frame
    for (float m = 0.0f; m < 4.0f; m += 0.1f) CHECK(carry_share(m + 0.1f) <= carry_share(m));
}

TEST_CASE("this frame's samples are joined only along one surface", "[lightvis]") {
    CHECK(join_w(10.0f, 10.0f, 1.0f) == 1.0f);
    CHECK(join_w(10.0f, 10.05f, 0.98f) > 0.5f);          // the same wall, a pixel on
    CHECK(join_w(10.0f, 12.0f, 1.0f) < 0.05f);           // a depth edge: left out (the join's threshold is 0.05)
    CHECK(join_w(10.0f, 10.0f, 0.5f) < 0.05f);           // a corner: the other face
    CHECK(join_w(10.0f, 10.0f, -0.3f) == 0.0f);
    CHECK(join_w(1.0f, 1.2f, 1.0f) < join_w(100.0f, 100.2f, 1.0f));      // the same step is a jump close by, nothing far off
}

TEST_CASE("the lamps' pick record keeps the ids, the count, the pick and this frame's stamp", "[lightvis]") {
    const uint32_t w0 = sel_ids(0, 4095), w1 = sel_ids(17, -1);
    CHECK(sel_id(w0, 0) == 0); CHECK(sel_id(w0, 1) == 4095);
    CHECK(sel_id(w1, 0) == 17); CHECK(sel_id(w1, 1) == -1);
    for (int f : { 0, 1, 63, 64, 1000 }) {
        const uint32_t h = sel_head(f, 3, 2);
        CHECK(sel_now(h, f)); CHECK_FALSE(sel_now(h, f + 1)); CHECK_FALSE(sel_now(h, f - 1));
        CHECK(sel_count(h) == 3); CHECK(sel_pick(h) == 2);
    }
    CHECK(sel_pick(sel_head(5, 4, -1)) == -1);
    CHECK(sel_count(sel_head(5, 0, -1)) == 0);
    CHECK_FALSE(sel_now(0u, 0));            // a cleared picture is never this frame's (frame 0 included)
    CHECK_FALSE(sel_now(0u, 64));
}

TEST_CASE("a pixel takes the pick of the most alike near sample, never one of another surface", "[lightvis]") {
    // its own 2 x 2's traced pixel (offset 0 / -1) before the far ones (+2), at equal likeness
    {
        const float w[4] = { 1.0f, 1.0f, 1.0f, 1.0f }, dx[4] = { -1, 1, -1, 1 }, dy[4] = { 0, 0, 2, 2 };
        CHECK(sel_choose(w, dx, dy) == 0);
    }
    {
        const float w[4] = { 1.0f, 1.0f, 1.0f, 1.0f }, dx[4] = { 0, 2, 0, 2 }, dy[4] = { 0, 0, 2, 2 };
        CHECK(sel_choose(w, dx, dy) == 0);  // the traced pixel itself
    }
    // the near sample on another surface (a depth edge): a farther one of this surface
    {
        const float w[4] = { 0.02f, 0.9f, 0.0f, 0.0f }, dx[4] = { 0, 2, 0, 2 }, dy[4] = { -1, -1, 1, 1 };
        CHECK(sel_choose(w, dx, dy) == 1);
    }
    // a sample at the far corner still serves when it is the only one of this surface
    {
        const float w[4] = { 0.0f, 0.0f, 0.0f, 0.8f }, dx[4] = { -1, 1, -1, 1 }, dy[4] = { -1, -1, 1, 1 };
        CHECK(sel_choose(w, dx, dy) == 3);
        const float w2[4] = { 0.0f, 0.0f, 0.0f, 0.8f }, ex[4] = { -1, 2, -1, 2 }, ey[4] = { -1, -1, 2, 2 };
        CHECK(sel_choose(w2, ex, ey) == 3);
    }
    // none alike enough: the pixel picks for itself
    {
        const float w[4] = { 0.29f, 0.1f, 0.0f, 0.05f }, dx[4] = { 0, 2, 0, 2 }, dy[4] = { 0, 0, 2, 2 };
        CHECK(sel_choose(w, dx, dy) == -1);
    }
    CHECK(join_w(10.0f, 10.05f, 0.98f) >= kSelMinW);     // the same wall a pixel on: taken
    CHECK(join_w(10.0f, 12.0f, 1.0f) < kSelMinW);        // a depth edge: not
    CHECK(join_w(10.0f, 10.0f, 0.8f) < kSelMinW);        // a corner: not
}

TEST_CASE("a light-sprite sum far brighter than its alike neighbours is left out of their join", "[lightvis]") {
    {
        const float l[4] = { 0.10f, 0.11f, 0.09f, 0.10f }, w[4] = { 1, 1, 1, 1 };
        CHECK(spr_outlier(l, w) == -1);     // the same light everywhere
    }
    {
        const float l[4] = { 0.10f, 0.11f, 2.50f, 0.10f }, w[4] = { 1, 1, 1, 1 };
        CHECK(spr_outlier(l, w) == 2);      // one rare draw scaled up
    }
    {
        const float l[4] = { 0.10f, 2.50f, 0.0f, 0.0f }, w[4] = { 1, 1, 0, 0 };
        CHECK(spr_outlier(l, w) == -1);     // two alike: no majority to tell
    }
    {
        const float l[4] = { 0.0f, 0.0f, 0.0015f, 0.0f }, w[4] = { 1, 1, 1, 1 };
        CHECK(spr_outlier(l, w) == -1);     // near dark: under the floor
    }
    {
        const float l[4] = { 0.10f, 0.9f, 0.10f, 0.12f }, w[4] = { 1, 0, 1, 1 };
        CHECK(spr_outlier(l, w) == -1);     // the bright one is another surface (weight 0): not counted
    }
}

TEST_CASE("Quarter-rate scratch coordinates preserve every phase and edge pixel", "[lightvis]") {
    for (Px size : { Px{1,1}, Px{2,3}, Px{15,16}, Px{17,19}, Px{63,37}, Px{128,72} }) {
        const int w = sample_extent(size.x), h = sample_extent(size.y);
        int covered = 0;
        for (int f = 0; f < 4; ++f) {
            std::vector<int> samples(w*h, -1);
            for (int y = 0; y < size.y; ++y)
                for (int x = 0; x < size.x; ++x) {
                    if (!traced({x,y}, f)) continue;
                    const Px q = sample_xy({x,y});
                    REQUIRE(q.x < w);
                    REQUIRE(q.y < h);
                    REQUIRE(samples[q.y*w+q.x] == -1);
                    samples[q.y*w+q.x] = y*size.x+x;
                    ++covered;
                }
            for (int y = 0; y < size.y; ++y)
                for (int x = 0; x < size.x; ++x) {
                    const Px b = base({x,y}, f);
                    for (int j : {0,2}) for (int i : {0,2}) {
                        const Px c{b.x+i,b.y+j};
                        if (c.x < 0 || c.y < 0 || c.x >= size.x || c.y >= size.y) continue;
                        const Px q = sample_xy(c);
                        REQUIRE(samples.at(q.y*w+q.x) == c.y*size.x+c.x);
                    }
                }
        }
        CHECK(covered == size.x*size.y);
    }
}

// Compile the same pure rules the GPU uses, including the lamp filter's packing.
namespace lighting_policy {
using uint = uint32_t;
using std::min;
using std::max;
#include "../shaders/lighting_budget.glsl"
#include "../shaders/canopy_reuse.glsl"
using vec2 = glm::vec2;
using std::sqrt;
#include "../shaders/gbuffer_material.glsl"
#include "../shaders/character_blur.glsl"
#include "../shaders/fire_reflection.glsl"
}

TEST_CASE("a fire reflected in wet asphalt broadens with its apparent size", "[fire][lightvis]") {
    using lighting_policy::fire_reflection_width;
    const glm::vec2 pool(.035f, .11f), film(.09f, .30f);
    const auto point = fire_reflection_width(pool, 0.f, .2f);
    const auto far_flame = fire_reflection_width(pool, .32f / 12.f, .2f);
    const auto near_flame = fire_reflection_width(pool, .32f / 2.f, .2f);
    CHECK(std::abs(point.x - pool.x) < 1e-6f);
    CHECK(std::abs(point.y - pool.y) < 1e-6f);
    CHECK(far_flame.x > pool.x);
    CHECK(near_flame.x > far_flame.x);
    CHECK(near_flame.y > far_flame.y);
    // At a shallow viewing angle the same fire covers a wider stripe.
    const auto overhead = fire_reflection_width(pool, .16f, 1.f);
    CHECK(near_flame.x > overhead.x);
    CHECK(near_flame.y == overhead.y);
    const auto rough = fire_reflection_width(film, .16f, .2f);
    CHECK(rough.x > near_flame.x);
    CHECK(rough.y > near_flame.y);
    const auto grazing = fire_reflection_width(pool, 200.f, 0.f);
    CHECK(grazing.x < .4f);
    CHECK(grazing.y < .3f);
}

TEST_CASE("Terrain quad flags and lamp selection leave the GI period intact", "[lightvis]") {
    for (int period = 5; period <= 127; period += 2) {
        const int flags = gi_period_bits(period) | kOn | kQuarter | 16 | 8192;
        for (int switches = 0; switches < 8; ++switches) {
            const bool share = switches & 1, lone = switches & 2, lamps = switches & 4;
            int budget = 31 | terrain_shadow_flags(true, share, lone);
            if (pick_lamps(flags, 1, lamps)) budget |= kLampPick;
            CHECK((budget & 31) == 31);
            CHECK(bool(budget & 32) == share);
            CHECK(bool(budget & 64) == lone);
            CHECK(bool(budget & 128) == lamps);
            CHECK(lighting_policy::indirect_period(flags, 10, true, true) == unsigned(period));
        }
    }
    CHECK(terrain_shadow_flags(false, true, true) == 0);
    CHECK(gi_period_bits(0) == (5 << 24));
    CHECK(gi_period_bits(64) == (65 << 24));
    CHECK(gi_period_bits(128) == (127 << 24));
    CHECK_FALSE(pick_lamps(kQuarter | 16, 0, true));
    CHECK_FALSE(pick_lamps(kQuarter, 1, true));
    CHECK_FALSE(pick_lamps(kOn | 16, 1, true));
}

TEST_CASE("Rotating tires shade as solids and confine blur to the wheel", "[lightvis][car_hub]") {
    using namespace lighting_policy;
    CHECK(lit_material(kRollingWheel));
    CHECK(surface_material(kRollingWheel) == 1);
    CHECK(blur_same_surface(true, true, true));
    CHECK(blur_same_surface(false, false, false));
    CHECK_FALSE(blur_same_surface(true, false, false));
    CHECK_FALSE(blur_same_surface(false, true, true));
    CHECK_FALSE(blur_same_surface(true, true, false));
    CHECK_FALSE(blur_same_surface(false, true, false));
    for (int id = 0; id < 256; ++id) {
        if (id == kRollingWheel) continue;
        CHECK(surface_material(id) == id);
    }
}

TEST_CASE("Motion blur excludes character surfaces and mixed silhouette taps", "[lightvis][motionblur]") {
    using namespace lighting_policy;
    for (int id = 0; id < 256; ++id) {
        const bool person = id == 4 || id == 9 || id == 10 || id == 11 || id == 17 || id == 18;
        CHECK(blur_person(id) == person);
        CHECK(blur_touches_person(id, 1, 16, 0) == person);
        CHECK(blur_touches_person(12, id, 13, kRollingWheel) == person);
        CHECK(blur_touches_person(16, 2, id, 3) == person);
        CHECK(blur_touches_person(0, 0, 0, id) == person);
    }
}

TEST_CASE("Motion blur keeps mixed wheel, livery and road samples on their own side", "[lightvis][carpaint]") {
    using namespace lighting_policy;
    for (int id=0;id<256;++id) {
        const bool wheel=id==kRollingWheel, body=id==12 || id==13;
        CHECK(blur_compatible(id,false,false,true,true)==body);
        CHECK(blur_compatible(id,true,true,false,false)==wheel);
        CHECK(blur_compatible(id,false,false,false,false)==(!wheel && !body));
        CHECK_FALSE(blur_compatible(id,false,false,true,false));
        CHECK_FALSE(blur_compatible(id,true,false,true,false));
    }
}

TEST_CASE("Ray reconstruction and lighting agree on material IDs and brushed roughness", "[lightvis]") {
    using namespace lighting_policy;
    for (int id = 0; id < 256; ++id) CHECK(lv_lit_material(id) == lit_material(id));
    for (int angle = 0; angle < 256; ++angle) {
        CHECK(bm_roughness(bm_widths(angle)) == std::sqrt(0.12f * 0.26f));
        CHECK(bm_roughness(bm_widths(256 + angle)) == std::sqrt(0.12f * 0.40f));
    }
}

TEST_CASE("Canopy budgets preserve close detail and never raise requested sample counts", "[lightvis]") {
    using namespace lighting_policy;
    for (int n = 1; n <= 32; ++n) {
        int b = n, s = n, g = n;
        for (int i = 0; i <= 400; ++i) {
            const float d = float(i);
            CHECK(canopy_blockers(n, d) <= b);
            CHECK(canopy_shadows(n, d) <= s);
            CHECK(canopy_indirect(n, d) <= g);
            b = canopy_blockers(n, d);
            s = canopy_shadows(n, d);
            g = canopy_indirect(n, d);
            if (i <= 24) CHECK(b + s + g == 3*n);
        }
        CHECK(b + s + g == 3);
    }
    CHECK(canopy_blockers(4, 60.f) == 2);
    CHECK(canopy_shadows(9, 60.f) == 2);
    CHECK(canopy_indirect(12, 35.f) == 2);
}

TEST_CASE("Sun samples grazing a player still reach the hall behind them", "[lightvis]") {
    using namespace lighting_policy;
    // At West Court a close camera sees turf, a player and a hall across
    // the pitch. The wide search can hit the player or miss both casters.
    const float search = mesh_blocker_reach(4.f, 0.f);
    CHECK(search == 30.f);
    const float reach = mesh_sun_reach(0.f);
    for (float hall : {26.f, 45.f, 150.f}) {
        for (bool hits_player : {false, true}) {
            const float first_hit = hits_player ? 2.f : hall;
            CHECK(first_hit <= reach);
        }
    }
    CHECK(reach == 200.f);
    CHECK(mesh_blocker_reach(25.f, 0.f) == 100.f);
    CHECK(mesh_blocker_reach(95.f, 0.f) == reach);
    CHECK(mesh_blocker_reach(4.f, 380.f) == 380.f);
    CHECK(mesh_sun_reach(380.f) == 380.f);
}

TEST_CASE("Distant search reuse always alternates on the next visit to a traced pixel", "[lightvis]") {
    using namespace lighting_policy;
    for (int f = 0; f < 64; ++f)
        for (int x = 0; x < 32; ++x)
            for (int y = 0; y < 32; ++y)
                if (traced({x,y}, f))
                    CHECK(clear_cone_turn(x,y,f) != clear_cone_turn(x,y,f+4));
}

TEST_CASE("A carried blocker distance is searched afresh on one visit in four", "[lightvis]") {
    using namespace lighting_policy;
    for (int x = 0; x < 40; x += 3)
        for (int y = 0; y < 40; y += 5)
            for (int f = 0; f < 64; ++f) {
                if (!traced({x,y}, f)) continue;
                // (a traced pixel comes round every four frames: of four visits in a row exactly one searches)
                int fresh = 0;
                for (int v = 0; v < 4; ++v) fresh += blocker_reuse_turn(x, y, f + 4 * v) ? 0 : 1;
                CHECK(fresh == 1);
            }
    // (a block keeps one answer over the four frames in which its pixels are traced once each)
    for (int f = 0; f < 64; f += 4)
        for (int k = 1; k < 4; ++k) CHECK(blocker_reuse_turn(9, 17, f) == blocker_reuse_turn(15, 23, f + k));
    // (neighbouring blocks do not all search in the same frames)
    CHECK(blocker_reuse_turn(0, 0, 0) != blocker_reuse_turn(8, 0, 0));
    CHECK(blocker_reuse_turn(0, 0, 0) != blocker_reuse_turn(0, 8, 0));
}

TEST_CASE("A carried blocker distance waits 16 frames after a camera cut or a sun move", "[lightvis]") {
    const int budget = 7 | kBlockerReuse;
    for (std::uint64_t f = 0; f < 16; ++f) CHECK(settle_blocker_reuse(budget, f) == 7);
    CHECK(settle_blocker_reuse(budget, 16) == budget);
    CHECK(settle_blocker_reuse(budget, 1000) == budget);
    // (the engine's own bits never come from VIBE_LIGHT_BUDGET: the lamp pick is added, so a second 128 would carry)
    const int env = 511 & ~kEngineBudgetBits;
    CHECK((env & kLampPick) == 0);
    CHECK(((env + kLampPick) & kBlockerReuse) == kBlockerReuse);
    CHECK(((env + kLampPick) & kLampPick) == kLampPick);
}

TEST_CASE("Only a real blocker distance is carried", "[lightvis]") {
    using namespace lighting_policy;
    CHECK(blocker_reusable(0.4f, 12.f, 200.f));
    CHECK(blocker_reusable(0.f, 200.f, 200.f));
    CHECK_FALSE(blocker_reusable(-1.f, 12.f, 200.f));        // the sun was not asked there
    CHECK_FALSE(blocker_reusable(0.f, 6.0e4f, 200.f));       // nothing was found
    CHECK_FALSE(blocker_reusable(0.5f, 3.0e4f, 200.f));      // a join of a hit and "nothing found"
    CHECK_FALSE(blocker_reusable(0.5f, 0.f, 200.f));         // no record
}

TEST_CASE("Only calm distant cells extend their feed period within the cache lifetime", "[lightvis][gicache]") {
    using namespace lighting_policy;
    const int flags = (65 << 24) | 8192;
    CHECK(indirect_period(flags, 100, true, true) == 65u);
    CHECK(indirect_period(flags, 101, true, true) == 97u);
    CHECK(indirect_period(flags, 241, true, true) == 127u);
    CHECK(indirect_period(flags, 241, true, false) == 17u);
    CHECK(indirect_period(flags, 241, false, true) == 65u);
    CHECK(indirect_period(65 << 24, 241, true, true) == 65u);
    CHECK(indirect_period((31 << 24) | 8192, 241, true, true) == 31u);
}

TEST_CASE("Lamp tags are unique and leave the filter length intact", "[lightvis]") {
    using namespace lighting_policy;
    std::set<int> tags;
    for (int slot = 0; slot < 24; ++slot) {
        const auto mask = 1u << slot;
        CHECK(lamp_cacheable(slot, mask, 1, -1));
        CHECK_FALSE(lamp_cacheable(slot, 0, 1, -1));
        CHECK_FALSE(lamp_cacheable(slot, mask, 2, -1));
        CHECK_FALSE(lamp_cacheable(slot, mask, 1, 0));
        for (int f = 0; f < 4; ++f) {
            const int tag = lamp_tag(slot, f);
            CHECK(tags.insert(tag).second);
            CHECK(tag > 0);
            for (int age = 1; age <= 10; ++age) {
                const int packed = tag*16 + age;
                CHECK(packed <= 2048);
                CHECK((packed & 15) == age);
                CHECK((packed >> 4) == tag);
            }
        }
    }
    CHECK_FALSE(lamp_cacheable(-1, ~0u, 1, -1));
    CHECK_FALSE(lamp_cacheable(24, ~0u, 1, -1));
    CHECK(lamp_settled(6,1,1,3));
    CHECK_FALSE(lamp_settled(5,1,1,3));
    CHECK_FALSE(lamp_settled(6,0.5f,1,3));
    CHECK_FALSE(lamp_settled(6,1,0.8f,3));
    CHECK_FALSE(lamp_settled(6,1,1,1));
}

TEST_CASE("Distant canopy AO reuses only a fully open hemisphere", "[lighting]") {
    using namespace lighting_policy;
    REQUIRE_FALSE(canopy_open_ao(130, 1, 0));
    REQUIRE_FALSE(canopy_open_ao(180, 0.999f, 0));
    REQUIRE_FALSE(canopy_open_ao(180, 1, 0.001f));
    REQUIRE(canopy_open_ao(180, 1, 0));
    REQUIRE(canopy_far_samples(false, true, 180, 180) == 4);
    REQUIRE(canopy_far_samples(true, false, 90, 90) == 4);
    REQUIRE(canopy_far_samples(true, true, 90, 70) == 4);
    REQUIRE(canopy_far_samples(true, true, 90, 90) == 2);
    REQUIRE(canopy_far_samples(true, false, 120, 90) == 2);
}

TEST_CASE("A swaying plant keeps its bounce-light cell, a moving object does not", "[lighting][gicache]") {
    using namespace lighting_policy;
    CHECK(cache_place(false, false));
    CHECK(cache_place(false, true));
    CHECK(cache_place(true, true));
    CHECK_FALSE(cache_place(true, false));
}
