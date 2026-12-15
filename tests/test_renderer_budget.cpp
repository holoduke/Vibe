#include <catch2/catch_test_macros.hpp>
#include "engine/render_budget.h"
#include "engine/render_graph.h"
#include "engine/terrain_acceleration.h"
#include "engine/terrain_patch_nodes.h"
#include <vector>

using namespace vibe;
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
