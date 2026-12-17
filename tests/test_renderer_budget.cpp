#include <catch2/catch_test_macros.hpp>
#include "engine/veg_groups.h"
#include "engine/pending_handles.h"
#include <array>
#include <algorithm>
#include "engine/render_budget.h"
#include "engine/overlay_center.h"
#include <glm/gtc/matrix_transform.hpp>
#include "engine/render_graph.h"
#include "engine/render_plan.h"
#include "engine/terrain_acceleration.h"
#include "engine/river_table.h"
#include "engine/terrain_patch_nodes.h"
#include <vector>

namespace overlay_test {
using uint = unsigned int;
using glm::vec4;
using glm::clamp;
#include "../shaders/water_hit.glsl"
#include "../shaders/water_overlay.glsl"
}

TEST_CASE("The water pass distinguishes exact levels from wave weights and ground", "[renderer][water]") {
    using namespace overlay_test;
    for (float level : {-1.1367f, 0.f, 20.753f}) {
        auto river = water_hit_record(50.f, level, -1e9f, 0.f, 0.f, -2.5f);
        REQUIRE(water_has_hit(river.y));
        REQUIRE(water_has_level(river.y));
        REQUIRE_FALSE(water_stream_hit(river.y));
        REQUIRE(river.x == 50.f);
        REQUIRE(river.z == level);
        REQUIRE(river.w == -2.5f);
        REQUIRE(water_fft_weight(river.y) == 0.f);
        auto stream = water_hit_record(10.f, level, level+3.f, 0.f, 0.f, 1e4f);
        REQUIRE(water_has_hit(stream.y));
        REQUIRE(water_stream_hit(stream.y));
        REQUIRE(water_has_level(stream.y));
        REQUIRE(stream.z == level+3.f);
        REQUIRE(water_fft_weight(stream.y) == 0.f);
    }
    for (float swell : {0.f, 0.001f, 1.f}) for (float fft : {0.f, .401f, 1.f}) {
        if (swell == 0.f && fft == 0.f) continue;
        auto sea = water_hit_record(51.f, 20.f, -1e9f, swell, fft, 12.f);
        REQUIRE(water_has_hit(sea.y));
        REQUIRE_FALSE(water_has_level(sea.y));
        REQUIRE_FALSE(water_stream_hit(sea.y));
        REQUIRE(sea.z == swell);
        REQUIRE(std::abs(water_fft_weight(sea.y)-fft) < 2e-7f);
    }
    for (float other : {water_overlay_marker(0,0,0), 0.f, 3.f, 3.5f})
        REQUIRE_FALSE(water_has_hit(other));
}

TEST_CASE("Submerged pier overlays keep every frame stamp beyond 204.8 metres", "[renderer][water]") {
    // Exercise the same encoder and decoder as the two shaders, including
    // the 2047/2048 dm transition, frame wrap and saturated far distance.
    for (unsigned dm=0; dm<=4000; ++dm) {
        for (unsigned transmission : {0u, 1u, 127u, 128u, 254u, 255u}) {
            for (unsigned frame=15; frame<31; ++frame) {
                const float y=overlay_test::water_overlay_marker(frame,transmission,dm);
                const unsigned want=(dm<<12) | (transmission<<4) | (frame&15u);
                if (y>=0.f || overlay_test::water_overlay_bits(y)!=want) {
                    CAPTURE(dm,transmission,frame,y);
                    FAIL("Lost the water layer over a submerged object");
                }
            }
        }
    }
    REQUIRE(overlay_test::water_overlay_marker(0,0,0)==-1.f);
}

using namespace vibe;
TEST_CASE("Pending uploads survive duplicate fences and bucket collisions", "[renderer]") {
    PendingHandles handles;
    handles.insert(7);
    handles.insert(7);
    uint64_t other = 8;
    while (other < 30000 && !handles.maybe_pending(other)) ++other;
    REQUIRE(other < 30000);
    REQUIRE_FALSE(handles.count(other));
    handles.insert(other);
    handles.erase(7);
    REQUIRE(handles.count(7));
    handles.erase(7);
    REQUIRE_FALSE(handles.count(7));
    REQUIRE(handles.maybe_pending(other));
    REQUIRE(handles.count(other));
    handles.erase(other);
    REQUIRE_FALSE(handles.maybe_pending(7));
    REQUIRE(handles.size() == 0);
}

TEST_CASE("First-person overlay stays on the HUD centre at any aspect and pitch", "[renderer]") {
    for (const glm::vec2 size : {glm::vec2(1280,720),glm::vec2(1600,900),glm::vec2(3440,1440),glm::vec2(1919,1079)}) {
        const auto proj=glm::perspective(glm::radians(59.f),size.x/size.y,.01f,50.f);
        for (float pitch : {-1.3f,0.f,.25f,1.3f}) {
            const auto cam=glm::mat3(glm::rotate(glm::rotate(glm::mat4(1),-1.57f,glm::vec3(0,1,0)),pitch,glm::vec3(1,0,0)));
            const glm::vec3 anchor=cam*glm::vec3(-.007f,.006f,-.35f);
            CHECK(render::overlay_shift(cam,anchor,0.f)==glm::vec3(0));
            const auto p=glm::transpose(cam)*(anchor-render::overlay_shift(cam,anchor,1.f));
            const auto clip=proj*glm::vec4(p,1);
            CHECK(glm::length(glm::vec2(clip)*size*.5f/clip.w)<.01f);
            CHECK(std::abs(p.z+.35f)<1e-5f);
        }
    }
}
TEST_CASE("Render dependencies order producers first and reject ambiguous work", "[renderer]") {
    render::Graph<4> g;
    g.add({"world",3,4,2});
    g.add({"shadow",1,2,1});
    g.add({"depth",0,1,0});
    std::vector<int> order;
    g.record(0,[&](auto p) { order.push_back(p.mode); });
    REQUIRE(order == std::vector<int>{0,1,2});
    REQUIRE_THROWS(g.add({"duplicate",0,1,3}));
    REQUIRE_THROWS(g.add({"no output",1,0,3}));
    REQUIRE_THROWS(g.record(2,[](auto){}));
    g.add({"present",4,8,3});
    REQUIRE_THROWS(g.add({"overflow",8,16,4}));
    render::Graph<2> cycle;
    cycle.add({"a",2,1,0});
    REQUIRE_THROWS(cycle.record(0,[](auto){}));
    REQUIRE_NOTHROW(cycle.record(2,[](auto){}));
    cycle.add({"b",1,2,1});
    REQUIRE_THROWS(cycle.record(0,[](auto){}));
}
TEST_CASE("Wind, cuts and altitude invalidate cloud history", "[renderer]") {
    using render::cloud_update;
    auto slow=cloud_update(true,true,.1f,400,.5f,3);
    REQUIRE(slow.history);
    REQUIRE_FALSE(slow.light);
    REQUIRE(slow.partial_shadow);
    REQUIRE(cloud_update(true,true,.1f,400,.5f,4).light);
    REQUIRE_FALSE(cloud_update(true,false,0,500,.5f,3).history);
    REQUIRE_FALSE(cloud_update(true,true,6,500,.5f,3).history);
    REQUIRE_FALSE(cloud_update(true,true,0,300,.5f,3).history);
    REQUIRE_FALSE(cloud_update(true,true,0,500,0,3).partial_shadow);
    REQUIRE(cloud_update(false,true,0,500,.5f,3).light);
}
TEST_CASE("Adaptive canopy retains nearby and large crowns", "[renderer]") {
    using render::canopy_level;
    REQUIRE(canopy_level(0,-1,50,12)==0);
    REQUIRE(canopy_level(1,-1,220,16)==2);
    REQUIRE(canopy_level(1,3,220,16)==3);
    REQUIRE(canopy_level(0,0,250,80)==0);
    REQUIRE(canopy_level(3,3,50,12)==3);
    REQUIRE(canopy_level(0,2,90,35)==2);
    REQUIRE(canopy_level(0,0,90,35)==0);
    REQUIRE(canopy_level(0,3,208,15)==2);
    REQUIRE(canopy_level(0,0,250,15)==3);
}
TEST_CASE("River table preserves the course and all five padded reach groups", "[renderer][water]") {
    const auto& table = river_data::packed();
    for (int i = 0; i < 314; ++i)
        REQUIRE(table.curvature[i/4][i%4] == river_data::kRivKappa[i]);
    for (int c = 0; c < 5; ++c) {
        const auto box = table.box[c];
        for (int i = c*5; i <= c*5 + 5; ++i) {
            CAPTURE(c, i);
            const auto p = table.point[i];
            REQUIRE(glm::vec2(p) == river_data::kRiv[i]);
            REQUIRE(p.z == river_data::kRivCum[i]);
            REQUIRE(p.x >= box.x + 125.f);
            REQUIRE(p.y >= box.y + 125.f);
            REQUIRE(p.x <= box.z - 125.f);
            REQUIRE(p.y <= box.w - 125.f);
            // water_level.glsl rejects outside the 170 m level envelope.
            REQUIRE(p.x - 170.f >= -148.f);
            REQUIRE(p.y - 170.f >= -134.f);
            REQUIRE(p.x + 170.f <= 2120.f);
            REQUIRE(p.y + 170.f <= 804.f);
        }
    }
}

TEST_CASE("Water grid preserves all potential channel intersections", "[renderer]") {
    terrain_accel::WaterGrid g;
    g.add({-800,-30},{1700,50},41,1);
    g.add({100,-900},{120,1030},145,2);
    for (int i=0;i<=100;++i) {
        float t=i*.01f;
        for (float side : {-1.f,1.f}) {
            REQUIRE((g.at(-800+t*2500,-30+t*80+side*40)&1u));
            REQUIRE((g.at(100+t*20+side*143,-900+t*1930)&2u));
        }
    }
    REQUIRE(g.at(100,0)==3);
    REQUIRE(g.at(900,700)==0);
    REQUIRE(g.at(-1025,700)==~0u);
    REQUIRE(g.at(3072,700)==~0u);
}
TEST_CASE("Height pyramid propagates extrema and missing samples", "[renderer]") {
    terrain_accel::Heights h;
    for (int i=0;i<256;++i) h.range[i]={float(i),float(i+1)};
    h.reduce();
    REQUIRE(h.range[256]==glm::vec2(0,18));
    REQUIRE(h.range.back()==glm::vec2(0,256));
    h.range[255]={1,-1};
    h.reduce();
    REQUIRE(h.range.back().x>h.range.back().y);
    REQUIRE(h.range[256]==glm::vec2(0,18));
}

TEST_CASE("Cloud Lab detail survives upscaling without oversampling the sky", "[renderer]") {
    using render::cloud_side;
    CHECK(cloud_side(640,1280,.5)==640);
    CHECK(cloud_side(360,720,.5)==360);
    CHECK(cloud_side(640,1280,1.)==640);
    CHECK(cloud_side(640,1280,.25)==320);
    CHECK(cloud_side(1920,1920,.5)==960);
    CHECK(cloud_side(0,0,.5)==16);
}

TEST_CASE("Terrain strips cover each quad and skirt once with the same diagonal and winding", "[renderer]") {
    const auto idx = tpnodes::grid_indices<64>();
    constexpr int row = 67;
    REQUIRE(idx.size() == 66 * 66 * 6);
    std::vector<bool> seen(row * row);
    for (size_t t = 0; t < idx.size(); t += 6) {
        const int a = idx[t];
        REQUIRE(a / row < row - 1);
        REQUIRE(a % row < row - 1);
        REQUIRE_FALSE(bool(seen[a]));
        seen[a] = true;
        REQUIRE(idx[t+1] == a + row);
        REQUIRE(idx[t+2] == a + 1);
        REQUIRE(idx[t+3] == a + 1);
        REQUIRE(idx[t+4] == a + row);
        REQUIRE(idx[t+5] == a + row + 1);
    }
}

TEST_CASE("Medium canopy proxy has distance and pixel hysteresis", "[renderer]") {
    using render::canopy_level;
    REQUIRE(canopy_level(0, -1, 96, 60, true) == 1);
    REQUIRE(canopy_level(0, -1, 96, 60, false) == 0);
    REQUIRE(canopy_level(0, -1, 96, 65, true) == 0);
    REQUIRE(canopy_level(0, 1, 85, 65, true) == 1);
    REQUIRE(canopy_level(0, 1, 80, 65, true) == 0);
    REQUIRE(canopy_level(0, 1, 96, 72, true) == 0);
    REQUIRE(canopy_level(2, 1, 96, 60, true) == 2);
}

TEST_CASE("Patch meshlets cover the indexed grid and skirt with matching winding", "[renderer]") {
    const auto indices = tpnodes::grid_indices<64>();
    using Triangle = std::array<uint16_t,3>;
    std::vector<Triangle> expected, actual;
    for (size_t i = 0; i < indices.size(); i += 3)
        expected.push_back({indices[i], indices[i+1], indices[i+2]});
    for (int tile = 0; tile < 121; ++tile) {
        auto vertex = [&](int lane) {
            REQUIRE(lane < 49);
            const int x = tile % 11 * 6 + lane % 7;
            const int y = tile / 11 * 6 + lane / 7;
            return uint16_t(y * 67 + x);
        };
        for (int q = 0; q < 36; ++q) {
            const int a = q + q / 6;
            actual.push_back({vertex(a),vertex(a+7),vertex(a+1)});
            actual.push_back({vertex(a+1),vertex(a+7),vertex(a+8)});
        }
    }
    std::sort(expected.begin(),expected.end());
    std::sort(actual.begin(),actual.end());
    REQUIRE((expected == actual));
}

TEST_CASE("Vegetation bounds include stretched crowns at every growth factor", "[renderer]") {
    veggroups::Cache cache;
    int calls = 0;
    bool alive = true;
    auto add = [&](veggroups::Box& b, uint32_t i) {
        ++calls;
        if (i == 128 && alive) b.add({1,2,-3,2}, 24, 5, 1.75f);
    };
    cache.refresh(129,add);
    REQUIRE(cache.boxes.size() == 2);
    REQUIRE(cache.boxes[0].lo.w == 0.f);
    auto b = cache.boxes[1];
    REQUIRE(b.lo.w == 1.f);
    for (int i = 0; i <= 35; ++i) {
        float g = 1.f + .01f*i;
        const float radius = 5.f*2*1.75f*g + .6f;
        const glm::vec3 centre(1,2+24*1.75f*g,-3);
        REQUIRE(glm::all(glm::lessThanEqual(glm::vec3(b.lo), centre-radius)));
        REQUIRE(glm::all(glm::greaterThanEqual(glm::vec3(b.hi), centre+radius)));
    }
    calls = 0;
    cache.refresh(129,add);
    REQUIRE(calls == 0);
    alive = false;
    cache.touch(128);
    cache.refresh(129,add);
    REQUIRE(calls == 1);
    REQUIRE(cache.boxes[1].lo.w == 0.f);
    cache.reset();
    cache.refresh(129,add);
    REQUIRE(calls == 130);
}

TEST_CASE("Only the forward pass allocates reservoirs or reads half shadows", "[renderer]") {
    for (unsigned flags = 0; flags < 32; ++flags) {
        const bool deferred = flags & 1, reuse = flags & 2, gi = flags & 4;
        const bool half = flags & 8, trace = flags & 16;
        const auto plan = render::lighting(deferred, reuse, gi, half, trace);
        CHECK(plan.deferred == deferred);
        CHECK(plan.reservoirs == (!deferred && reuse && gi));
        CHECK(plan.shadow_lr == (!deferred && half && trace));
        CHECK(render::reservoir_bytes(3840, 2160, plan.reservoirs) ==
              (plan.reservoirs ? 1194393600ull : 48ull));
    }
    CHECK(render::reservoir_bytes(8192, 8192, true) == 9663676416ull);
}

TEST_CASE("Terrain selects the correct shading targets at native and reduced scales", "[renderer]") {
    using Path = render::TerrainPath;
    for (bool patches : {false,true}) {
        for (float scale : {.5f, .75f, 1.f}) {
            CHECK(render::terrain_path(false, patches, scale) == Path::Full);
            CHECK(render::terrain_path(true, patches, scale) ==
                  (patches ? (scale < 1.f ? Path::PatchGrid : Path::Patch) :
                             (scale < 1.f ? Path::Low : Path::Full)));
        }
    }
    CHECK(render::scaled_extent(1919, .75f) == 1439);
    CHECK(render::scaled_extent(1079, .5f) == 540);
    CHECK(render::scaled_extent(1, .25f) == 1);
    CHECK(render::scaled_extent(101, 2.f) == 101);
    CHECK(render::tiles(1919, 16) == 120);
    CHECK(render::tiles(1079, 16) == 68);
}

TEST_CASE("Filter graph removes unused jobs and publishes each HDR version once", "[renderer]") {
    using namespace render::filters;
    for (bool lamps : {false,true}) for (bool glossy : {false,true}) {
        std::vector<int> events{0}, actual;
        if (lamps || glossy) events.push_back(-int(Hdr | Jobs));
        if (lamps) events.push_back(1);
        if (lamps && glossy) events.push_back(-int(Lamp));
        if (glossy) events.push_back(2);
        record(lamps, glossy, [&](render::Mask m){ actual.push_back(-int(m)); },
               [&](const render::Pass& pass){ actual.push_back(pass.mode); });
        CHECK(actual == events);
    }
    render::Graph<4> graph;
    graph.add({"resolve", 1, 2, 0});
    graph.add({"unused", 16, 8, 1});
    graph.add({"producer", 32, 1 | 4, 2});
    std::vector<int> order;
    graph.record_for(32, 2 | 4, [&](auto p){ order.push_back(p.mode); });
    CHECK(order == std::vector<int>{2,0});
    REQUIRE_THROWS(graph.record_for(32, 8, [](auto){}));
    REQUIRE_THROWS(graph.record_for(32, 64, [](auto){}));
    graph.record_for(32, 32, [](auto){ FAIL("imported output was already available"); });
}

TEST_CASE("Indirect filter lists fit dispatch limits and do not alias history", "[renderer]") {
    for (auto size : {glm::uvec2(1,1), {9,5}, {1919,1079}, {2561,1441},
                      {3840,2160}, {7680,4320}, {16384,16384}}) {
        const auto [w,h] = std::array{size.x, size.y};
        const auto g = render::filter_grid(w,h);
        CHECK(g.count <= 65535u);
        CHECK(g.groups() <= 65535u);
        CHECK(g.groups() * 64 == g.side * g.side);
        CHECK(g.words() == 12 + 3 * g.count + 4 * g.mask_words);
        CHECK(((h-1) / 4) * render::tiles(w,8) + (w-1) / 8 == g.mask_words-1);
        CHECK(((h-1) / g.side) * g.columns + (w-1) / g.side == g.count-1);
        // Dispatch every tile, including the last partial row and column.
        uint64_t covered = 0;
        for (uint32_t t = 0; t < g.count; ++t) {
            uint32_t x = t % g.columns * g.side, y = t / g.columns * g.side;
            covered += std::min(w-x, g.side) * std::min(h-y, g.side);
        }
        CHECK(covered == uint64_t(w) * h);
    }
}

TEST_CASE("Depth snapshots and compute timestamps tolerate cold starts and wrap", "[renderer]") {
    using render::Snapshot;
    CHECK(render::snapshot(false, false) == Snapshot::Initialize);
    CHECK(render::snapshot(false, true) == Snapshot::Skip);
    CHECK(render::snapshot(true, false) == Snapshot::Copy);
    CHECK(render::snapshot(true, true) == Snapshot::Copy);
    CHECK(render::timestamp_delta(0xfffffffeu, 3, 32) == 5);
    CHECK(render::timestamp_delta((1ull << 36) - 7, 9, 36) == 16);
    CHECK(render::timestamp_delta(UINT64_MAX, 0, 64) == 1);
    CHECK(render::timestamp_delta(100, 400, 0) == 0);
}
