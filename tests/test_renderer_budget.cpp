#include <catch2/catch_test_macros.hpp>
#include "engine/veg_groups.h"
#include "engine/pending_handles.h"
#include <array>
#include <algorithm>
#include "engine/render_budget.h"
#include "engine/cloud_light.h"
#include "engine/planet_sun.h"
#include "../shaders/sky_math.glsl"
#include "../shaders/cloud_sampling.glsl"
#include "../shaders/planet_detail.glsl"
#include "../shaders/foliage_occlusion.glsl"
#include "../shaders/terrain_patch_tiles.glsl"
#include "engine/overlay_center.h"
#include <glm/gtc/matrix_transform.hpp>
#include "engine/render_graph.h"
#include "engine/render_plan.h"
#include "engine/shader_schedule.h"
#include <filesystem>
#include <fstream>
#include <regex>
#include <set>
#include <sstream>
#include "engine/terrain_acceleration.h"
#include "engine/river_table.h"
#include "engine/water_work.h"
#include <random>
#include <bit>
#include "engine/terrain_patch_nodes.h"
#include <vector>

namespace water_test {
using uint = unsigned int;
using glm::vec3;
#include "../shaders/water_history_rules.glsl"
#include "../shaders/ray_tags.glsl"
}

TEST_CASE("Terrain meshlets retain every visible quad and skirt across tile boundaries", "[upscale][terrain]") {
    for (unsigned group = 0; group < 121; ++group) {
        unsigned mask = 0;
        for (unsigned z = 0; z < 6; ++z) for (unsigned x = 0; x < 6; ++x) {
            const unsigned col = (group % 11 * 6 + x) / 22;
            const unsigned row = (group / 11 * 6 + z) / 22;
            mask |= 1u << (3 * row + col);
        }
        CHECK(vibe::patch_tiles::patch_meshlet_mask(group) == mask);
    }
}

TEST_CASE("A leaf in atlas cell zero is never tagged as a person", "[renderer][forest]") {
    using namespace water_test;
    CHECK(kBodyRayTag != 0u);
    for (uint cell = 0; cell < 8; ++cell) {
        const auto tag = kLeafRayTag + cell;
        CHECK(tag != kBodyRayTag);
        CHECK(tag != 0u);
        CHECK(tag < 100u);
    }
}

TEST_CASE("Water history cannot propagate through skipped draws, cuts or terrain edits", "[renderer][water]") {
    using namespace vibe::water_work;
    using namespace water_test;
    View a{};
    a.frame = 210;
    a.size = {1920, 1080};
    View b = a;
    ++b.frame;
    CHECK(continuous(a, b));
    for (int i = 0; i < 9; ++i) {
        View changed = b;
        switch (i) {
            case 0: ++changed.frame; break;
            case 1: ++changed.upload; break;
            case 2: ++changed.size.x; break;
            case 3: changed.low_res = true; break;
            case 4: changed.eye.x += .01f; break;
            case 5: changed.basis[1][0] += .0001f; break;
            case 6: changed.projection.x += .01f; break;
            case 7: changed.sun.y += .0001f; break;
            case 8: changed.softness.y = 1.f; break;
        }
        CHECK_FALSE(continuous(a, changed));
    }
    for (uint f : {1u, 2u, 1031u, 0x7fffffffu, 0xffffffffu}) {
        for (bool shadow : {false, true}) {
            const uint stamp = water_history_stamp(f - 1, shadow);
            const vec3 p(22, 38, -300);
            CHECK(water_history_match(stamp, f, shadow, p, p, .008f));
            CHECK_FALSE(water_history_match(stamp, f, !shadow, p, p, .008f));
            CHECK_FALSE(water_history_match(stamp, f + 1, shadow, p, p, .008f));
            CHECK_FALSE(water_history_match(stamp, f, shadow, p, p + vec3(.01f,0,0), .008f));
            CHECK_FALSE(water_history_match(0, f, shadow, p, p, .008f));
        }
        for (uint y = 0; y < 24; ++y)
            for (uint x = 0; x < 24; ++x)
                CHECK(water_history_write(x,y,f) != water_history_write(x,y,f+1));
    }
    for (auto size : {glm::uvec2(1), glm::uvec2(1920,1080), glm::uvec2(3840,2160),
                      glm::uvec2(4097,2049), glm::uvec2(7680,4320)}) {
        auto layout = history_layout(size.x, size.y);
        CHECK(layout.bytes <= (96u << 20));
        int last = -1;
        for (uint y = 0; y < size.y; y += 8) for (uint x = 0; x < size.x; x += 8) {
            int k = water_history_slot(x, y, layout.blocks_per_row, layout.stride);
            if (k < 0) continue;
            if (k != last + 1) FAIL("water records overlap or leak extra blocks");
            last = water_history_slot(x+7, y+7, layout.blocks_per_row, layout.stride);
            if (last != k+63) FAIL("invalid 8x8 water record block");
        }
        CHECK(uint64_t(last + 1) * 32 == layout.bytes);
    }
}

TEST_CASE("Pier masks include every foam support, preserving both words at tile boundaries", "[renderer][water]") {
    using namespace vibe::water_work;
    using glm::vec2;
    glm::vec4 piers[64]{};
    PierGrid grid{};
    std::mt19937 rng(1739);
    std::uniform_real_distribution<float> offset(-390.f, 390.f);
    std::uniform_real_distribution<float> width(0.f, 2.f);
    for (const vec2 eye : {vec2(0), vec2(-32.001f, 64.01f), vec2(1300.7f, -933.1f)}) {
        for (auto& p : piers) p = {eye + vec2(offset(rng), offset(rng)), width(rng), 1.f};
        for (int count : {64, 32, 33, 9}) {
            build(grid, piers, count, eye);
            int tested = 0;
            for (int y = 0; y < 16; ++y) for (int x = 0; x < 16; ++x) {
                const auto& c = grid.cells[8 * y + x / 2];
                const uint64_t bits = c[2*(x&1)] | (uint64_t(c[2*(x&1)+1]) << 32);
                if (count < 64) REQUIRE((bits >> count) == 0u);
                tested += std::popcount(bits);
                const vec2 lo = vec2(grid.domain) + vec2(x,y) / grid.domain.z;
                for (int i = 0; i < count; ++i) {
                    const vec2 p(piers[i]);
                    const float distance = glm::distance(p, glm::clamp(p, lo, lo + 1.f / grid.domain.z));
                    for (float speed : {.15f, 1.4f, grid.domain.w}) {
                        const float a = std::max(.2f, piers[i].z);
                        const float reach = std::max(a * (5.f+4.f*speed)+5.f, 2.f*(a*(6.f+4.f*speed)+4.f));
                        if (distance <= reach) REQUIRE((bits & (uint64_t(1) << i)) != 0u);
                    }
                }
            }
            CHECK(tested < 256 * count / 3);
        }
    }
    for (auto& p : piers) p = {0, 0, 1, 0};
    build(grid, piers, 64, vec2(0));
    CHECK(grid.cells[8*8+4].x == 0xffffffffu);
    CHECK(grid.cells[8*8+4].y == 0xffffffffu);
}

TEST_CASE("The relief's stones: every one that can lift the water at a place is in its cell", "[renderer][water]") {
    using namespace vibe::water_work;
    using glm::vec2;
    glm::vec4 piers[64]{}, current[16]{};
    PierGrid grid{};
    std::mt19937 rng(77);
    std::uniform_real_distribution<float> offset(-75.f, 75.f), width(0.f, 3.f), speed(0.75f, 4.5f), at(-70.f, 70.f);
    const vec2 eye(814.f, -410.5f);
    for (int i = 0; i < 64; ++i) { piers[i] = {eye + vec2(offset(rng), offset(rng)), width(rng), 1.f}; current[i >> 2][i & 3] = speed(rng); }
    build_relief(grid, piers, current, 64, eye);
    int in_all = 0, places = 0;
    for (int n = 0; n < 20000; ++n) {
        const vec2 p = eye + vec2(at(rng), at(rng)), c = (p - vec2(grid.domain)) * grid.domain.z;
        if (glm::any(glm::lessThan(c, vec2(0))) || glm::any(glm::greaterThanEqual(c, vec2(16)))) continue;
        const auto& q = grid.cells[8 * int(c.y) + int(c.x) / 2];
        const int x = int(c.x) & 1;
        const uint64_t bits = q[2 * x] | (uint64_t(q[2 * x + 1]) << 32);
        for (int i = 0; i < 64; ++i)
            if (glm::distance(p, vec2(piers[i])) <= relief_reach(piers[i].z, current[i >> 2][i & 3])) REQUIRE((bits & (uint64_t(1) << i)) != 0u);
        in_all += std::popcount(bits); ++places;
    }
    CHECK(in_all < places * 16);      // (and few others)
}

TEST_CASE("Reflection bounds cover bilinear neighbours in the full quadrant after reupload", "[renderer][water]") {
    using namespace vibe::water_work;
    std::mt19937 rng(41);
    std::uniform_real_distribution<float> unit(0,1);
    std::array<float, 1024> bounds;
    for (int width : {64, 257, 2049}) {
        std::vector<float> heights(width * width, -2.f);
        // Spikes immediately either side of a cell border, with no large safety margin.
        for (int i = 0; i < 16; ++i) {
            const int pos = i * width / 16;
            heights[pos * width + (width - 1 - pos)] = 100.f + i;
        }
        for (int edit = 0; edit < 2; ++edit) {
            if (edit) heights[0] = 900.f;
            reflection_bounds(bounds, heights.data(), width);
            CHECK(bounds[4 * 255 + 3] == (edit ? 900.25f : 115.25f));
            CHECK(bounds[4 * 255] == -1.75f);
            for (int z = 0; z < 16; ++z) for (int x = 0; x < 16; ++x) for (int q = 0; q < 4; ++q) {
                float bound = bounds[(16 * z + x) * 4 + q];
                for (int k = 0; k < 48; ++k) {
                    auto texel = [&](int c, int negative) {
                        float lo = negative ? 0.f : float(c)/16;
                        float hi = negative ? float(c+1)/16 : 1.f;
                        float uv = k == 0 ? lo : k == 1 ? hi : glm::mix(lo, hi, unit(rng));
                        return int(std::floor(uv * width - .5f));
                    };
                    const int u = texel(x, q & 1), v = texel(z, q & 2);
                    for (int j = 0; j < 2; ++j) for (int i = 0; i < 2; ++i)
                        REQUIRE(heights[std::clamp(v+j,0,width-1)*width + std::clamp(u+i,0,width-1)] <= bound);
                }
            }
        }
    }
}

namespace overlay_test {
using uint = unsigned int;
using glm::vec2;
using glm::vec4;
using glm::clamp;
using glm::uintBitsToFloat;
using glm::floatBitsToUint;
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

TEST_CASE("The bed's slope at the shore comes out of the water record as it went in", "[renderer][water]") {
    using namespace overlay_test;
    REQUIRE_FALSE(water_has_shore(kNoShore));
    for (int i = -400; i <= 400; ++i) for (int j = -400; j <= 400; ++j) {
        const glm::vec2 g(float(i) * 0.01f, float(j) * 0.01f), in = glm::clamp(g, glm::vec2(-3.0f), glm::vec2(3.0f));
        const float w = water_shore_pack(g);
        if (!std::isnormal(w) || !water_has_shore(w) || glm::length(water_shore_slope(w) - in) > 2e-4f) {
            CAPTURE(g.x, g.y, w);
            FAIL("The slope is lost or the number is one a card may change");
        }
    }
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

TEST_CASE("One solar direction and a local clock follow a complete orbit", "[renderer][planet]") {
    const glm::dvec3 home(0.,1.,0.);
    for (double yaw : {0., -16., 85., 180.}) {
        const solar::Frame sky(yaw);
        const auto sun = sky.direction(0.,glm::radians(16.));
        CHECK(glm::length(sun - solar::manual_sun(59.,yaw)) < 1e-10);
        CHECK(sky.local_minute(12.,home) == 720);
        CHECK(sky.local_minute(12.,-home) == 0);
        CHECK(sky.local_minute(12.,sky.pole) == 720);
        CHECK(sky.local_minute(23.,sky.east) == 300);
        CHECK(sky.local_minute(1.,-sky.east) == 1140);
        for (int degree = -180; degree <= 180; degree += 3) {
            double a = glm::radians(double(degree));
            const auto up = sky.noon * std::cos(a) + sky.east * std::sin(a);
            const auto east = sky.east * std::cos(a) - sky.noon * std::sin(a);
            const glm::dmat3 observer(east,up,-sky.pole);
            const auto local = glm::transpose(observer) * sun;
            CHECK(sky.local_minute(12.,up) == (720+4*degree)%1440);
            CHECK(std::abs(local.y - std::cos(a)*std::cos(glm::radians(16.))) < 1e-10);
            CHECK(glm::length(observer * local - sun) < 1e-10);
            CHECK(std::abs(glm::dot(-up,sun) + local.y) < 1e-10);
        }
    }
}

TEST_CASE("Planet detail follows the projected pixel size through the terrain fade", "[renderer][planet]") {
    using namespace planet_detail;
    constexpr float ray = .001f;
    CHECK(std::abs(planet_footprint(40000.f,ray,1.f)-40.f) < .001f);
    CHECK(planet_footprint(40000.f,ray,.25f) == planet_footprint(80000.f,ray,1.f));
    CHECK(planet_footprint(40000.f,ray,0.f) == planet_footprint(40000.f,ray,.04f));
    CHECK(planet_footprint(40000.f,ray,1.f) == planet_footprint(80000.f,ray*.5f,1.f));
    CHECK(planet_horizon(0.f,.2f,0.f) == 1.f);
    CHECK(planet_horizon(0.f,12.f,0.f) == 0.f);
    CHECK(planet_horizon(.14f,12.f,0.f) == 1.f);
    CHECK(planet_horizon(0.f,110.f,1.f) == 1.f);
    CHECK(planet_skyline(6360.f,6360.f) == 0.f);
    CHECK(std::abs(planet_skyline(12720.f,6360.f) + std::sqrt(.75f)) < 1e-6f);
    for (int i=0; i<=20; ++i) {
        float space = float(i) * .05f;
        CHECK(std::abs(planet_horizon(0.f,70.f,space) - space) < 1e-6f);
    }
    for (float period : {20.f, 250.f, 1800.f, 9000.f, 120000.f}) {
        float last = 1.f;
        for (int i=0; i<=100; ++i) {
            const float w = planet_resolve(period * float(i) * .01f, period);
            REQUIRE(w <= last);
            REQUIRE(last - w < .036f);
            last = w;
        }
        CHECK(last == 0.f);
    }
}

TEST_CASE("Cloud shell entry stays precise within centimetres of the layer", "[renderer][cloudlight]") {
    constexpr float R = 6360000.f;
    for (float layer : {400.f, 1397.f, 8381.f, 20000.f}) {
        for (float offset : {-.02f, .02f, -100.f, 100.f}) {
            float eye = layer + offset;
            for (float vertical : {.02f, .23f, .91f, 1.f}) {
                float v = offset < 0.f ? vertical : -vertical;
                auto roots = sky_math::cloud_shell(R, eye, v, layer);
                double b = (double(R) + eye) * v;
                double c = (double(eye) - layer) * (2. * R + eye + layer);
                double delta = std::sqrt(b*b-c);
                double expected = offset < 0.f ? -b + delta : -b - delta;
                CHECK(roots.x <= roots.y);
                float entry = offset < 0.f ? roots.y : roots.x;
                CHECK(std::abs(entry - expected) < .00001 + .000002 * expected);
            }
        }
    }
    CHECK(sky_math::cloud_shell(R, 2100.f, 0.f, 1800.f) == glm::vec2(-1.f));
    CHECK(sky_math::cloud_shell(R, 1800.f, 0.f, 1800.f) == glm::vec2(0.f));
}

TEST_CASE("A cloud hit keeps its weather coordinates from an aircraft to orbit", "[renderer][cloudlight]") {
    constexpr float R = 6360000.f, layer = 6150.f;
    for (glm::vec2 cell : {glm::vec2(0), glm::vec2(7000,-3000), glm::vec2(-82000,42000)}) {
        const double arc = glm::length(glm::dvec2(cell)) / R;
        const double k = arc > 0. ? std::sin(arc) / (R * arc) : 0.;
        const glm::dvec3 target = glm::dvec3(cell.x*k,std::cos(arc),cell.y*k) * double(R+layer);
        for (float height : {10000.f, 16000.f, 24300.f, 100000.f, 620000.f, 10600000.f}) {
            const glm::dvec3 camera(0., R+height, 0.);
            const glm::vec3 ray(glm::normalize(target-camera));
            const auto shell = sky_math::cloud_shell(R,height,ray.y,layer);
            REQUIRE(shell.x > 0.f);
            const glm::vec3 n = glm::normalize(glm::vec3(camera) + ray*shell.x);
            const auto hit = sky_math::cloud_home({n.x,n.z}, n.y, R);
            CHECK(glm::length(hit-cell) < 3.f);
        }
    }
}

TEST_CASE("The cloud weather map stays anchored across wind and chart motion", "[renderer][cloudlight]") {
    using namespace cloud_sampling;
    constexpr float side=cloud_weather_side;
    const auto sample=[&](glm::vec2 p) { return cloud_weather_uv(p)*side-.5f; };
    for (float a : {-7.37f,-3.33f,0.f,.3f,3.8f,7.37f}) for (float eye : {0.f,.9999f}) {
        const glm::vec2 fromEye{a,-a*.5f};
        const glm::vec2 p=fromEye+eye;
        REQUIRE(cloud_weather_weight(fromEye)>0.f);
        const auto texel=sample(p);
        REQUIRE(glm::length(cloud_weather_offset(texel)-p)<1.e-5f);
        REQUIRE(glm::all(glm::greaterThanEqual(texel,glm::vec2(0))));
        REQUIRE(glm::all(glm::lessThan(texel,glm::vec2(side-1))));
        // A re-centre by one cell shifts by a whole number of texels.
        const glm::vec2 delta=sample(p-glm::vec2(1,0))-texel;
        CHECK(glm::length(delta-glm::round(delta))<1.e-4f);
    }
    CHECK(cloud_weather_weight({0,0})==1.f);
    CHECK(cloud_weather_weight({7.f,0})==.5f);
    CHECK(cloud_weather_weight({0,-8})==0.f);
    CHECK(cloud_weather_weight({1000,0})==0.f);
}

TEST_CASE("A cloud ray ends at the visible surface even inside a march step", "[renderer][cloudlight]") {
    using cloud_sampling::cloud_segment;
    // The camera uses scene depth until it leaves the top of the layer.
    for (float altitude : {67.f,1397.f,2280.f,8381.f})
        CHECK_FALSE(cloud_sampling::cloud_above_layer(altitude,1397.f,6984.f));
    CHECK(cloud_sampling::cloud_above_layer(8382.f,1397.f,6984.f));
    CHECK(std::exp(-cloud_sampling::cloud_shadow_limit)<1.f/4096.f);
    for (float length : {0.f,1.f,55.f,56.f,57.f,1000.f}) {
        float sum=0;
        for (float t=0;t<length;t+=56.f) sum+=cloud_segment(t,length,56.f);
        CHECK(sum==length);
        CHECK(cloud_segment(length+1,length,56.f)==0.f);
    }
}

TEST_CASE("Orbital clouds retain their opacity and are filtered by projected size", "[renderer][cloudlight]") {
    using namespace sky_math;
    CHECK(cloud_air_path(45000.f,-500.f,.2f) == 45000.f);
    CHECK(cloud_air_path(9000000.f,9000000.f,1.f) == 8000.f);
    CHECK(cloud_air_path(9000000.f,9000000.f,.25f) == 32000.f);
    CHECK(cloud_unresolved(300.f,1.f,11000.f) == 0.f);
    CHECK(cloud_unresolved(1400.f,1.f,11000.f) > .5f);
    CHECK(cloud_far_weight(1.57f) == 0.f);
    CHECK(cloud_far_weight(2.4f) == 1.f);
    for (float a : {1.6f,2.f,2.5f,3.1f,3.14159265f}) {
        glm::vec2 p = glm::vec2(.6f,-.8f)*a;
        const auto far = cloud_far_chart(p,a);
        CHECK(std::abs(glm::length(far)+a-3.14159265f) < 1e-6f);
        CHECK(glm::length(cloud_far_chart(-p,a)+far) < 1e-6f);
    }
    CHECK(cloud_unresolved(2400.f,1.f,11000.f) == 1.f);
    CHECK(cloud_unresolved(10000.f,1.f,11000.f) == 1.f);
    CHECK(cloud_unresolved(1500.f,.2f,11000.f) > cloud_unresolved(1500.f,1.f,11000.f));
    for (float path : {300.f, 2500.f, 6984.f, 12000.f}) {
        CHECK(cloud_step(56.f,0.f,path) == 56.f);
        const float step = cloud_step(56.f,300000.f,path);
        CHECK(step > 0.f);
        CHECK(step <= path/13.f + .001f);
    }
}

TEST_CASE("Sky quadrature follows the dense air and preserves the full path", "[renderer][cloudlight]") {
    for (float bend : {-1.f, -.5f, 0.f, .5f, 1.f}) {
        float start = 0.f;
        double depth = 0.;
        for (int i = 1; i <= 30; ++i) {
            float end = 100.f * sky_math::sky_slice(float(i)/30.f, bend);
            REQUIRE(end > start);
            double h = .5 * (start + end);
            depth += (end - start) * std::exp(-(bend < 0.f ? 100. - h : h) / 1.2);
            start = end;
        }
        CHECK(start == 100.f);
        // The integral of the Mie profile over 100 km is almost 1.2 km.
        if (std::abs(bend) == 1.f) CHECK(std::abs(depth - 1.2) < .02);
    }
}

TEST_CASE("The horizon penumbra follows altitude and stays continuous at sunset", "[renderer][cloudlight]") {
    constexpr float ground = 6360.f;
    for (float h : {0.f, .1f, 1.4f, 11.f, 80.f}) {
        float r = ground + h;
        float horizon = -float(std::sqrt(1. - double(ground)*ground / (double(r)*r)));
        CHECK(sky_math::sky_sun_visibility(r, ground, horizon - .005f) == 0.f);
        CHECK(std::abs(sky_math::sky_sun_visibility(r, ground, horizon) - .5f) < .0001f);
        CHECK(sky_math::sky_sun_visibility(r, ground, horizon + .005f) == 1.f);
        float previous = 0.f;
        for (int i = -50; i <= 50; ++i) {
            float lit = sky_math::sky_sun_visibility(r, ground, horizon + .0001f*i);
            CHECK(lit >= previous);
            CHECK(lit - previous < .017f);
            previous = lit;
        }
    }
}

TEST_CASE("Cloud lighting follows the solar horizon through the ground light change", "[renderer][cloudlight]") {
    const glm::vec3 moon(0.f, 1.f, 0.f);
    auto sun = [](float e) { return glm::vec3(std::cos(glm::radians(e)), std::sin(glm::radians(e)), 0.f); };
    auto light = [&](float e, float sky) {
        return render::cloud_light(e, sun(e), moon, 0.f, false, 1.f, sky, 0.f);
    };
    const auto before = light(0.601f, 0.99f);
    const auto after = light(0.599f, 0.99f);
    CHECK(glm::distance(before.direction, after.direction) < 0.0001f);
    CHECK(std::abs(before.direct - after.direct) < 0.001f);
    CHECK(light(20.f, 1.4f).direct == 1.f);
    CHECK(light(-1.f, 1.f).direction.y < 0.f);

    // The atmosphere boosts the dim sky after sunset. The direct beam must still fade.
    float last = 1.f;
    for (int step = 0; step <= 100; ++step) {
        const float e = -0.05f * step;
        const float sky = 1.f + 1.2f * glm::smoothstep(0.f, 2.f, -e);
        const float beam = light(e, sky).direct * sky;
        CHECK(beam <= last + 0.00001f);
        last = beam;
    }
    CHECK(last == 0.f);
    CHECK(light(-25.f, 0.005f).direct == 0.f);
}

TEST_CASE("Cloud highlights require a visible moon once twilight is gone", "[renderer][cloudlight]") {
    auto night = [](float height, float brightness, float ease, float deck) {
        const glm::vec3 moon(std::sqrt(1.f - height * height), height, 0.f);
        return render::cloud_light(-20.f, {0.f, -1.f, 0.f}, moon, brightness, true, ease, 0.02f, deck);
    };
    CHECK(night(0.5f, 0.f, 1.f, 0.f).direct == 0.f);
    CHECK(night(-0.2f, 1.f, 1.f, 0.f).direct == 0.f);
    CHECK(night(0.5f, 1.f, 0.f, 0.f).direct == 0.f);
    const auto full = night(0.5f, 1.f, 1.f, 0.f);
    CHECK(full.direction.y == 0.5f);
    CHECK(full.direct > 0.f);
    CHECK(full.direct < 0.2f);
    CHECK(full.sky_gain > 1.f);
    CHECK(night(0.5f, 0.f, 1.f, 0.f).sky_gain == 1.f);
    CHECK(night(0.5f, 1.f, 1.f, 1.f).sky_gain == 1.f);
    CHECK(night(0.5f, 0.3f, 1.f, 0.f).direct < full.direct);
    CHECK(night(0.5f, 1.f, 1.f, 1.f).direct < full.direct);
}

TEST_CASE("Wind, cuts and altitude invalidate cloud history", "[renderer]") {
    using render::cloud_update;
    auto slow=cloud_update(true,true,.1f,400,.5f,3);
    REQUIRE(slow.history);
    REQUIRE_FALSE(slow.light);
    REQUIRE(slow.partial_shadow);
    REQUIRE(cloud_update(true,true,.1f,400,.5f,4).light);
    REQUIRE_FALSE(cloud_update(true,false,0,500,.5f,3).history);
    REQUIRE(cloud_update(true,true,6,500,.5f,3).history);                // (a fast aircraft: moved by the clouds' distance)
    REQUIRE(cloud_update(true,true,6,-200,.5f,3).light);
    REQUIRE_FALSE(cloud_update(true,true,30,500,.5f,3).history);
    REQUIRE(cloud_update(true,true,30,-6000,.5f,3).history);             // (high over them they pass slowly)
    REQUIRE_FALSE(cloud_update(true,true,0,300,.5f,3).partial_shadow);
    REQUIRE_FALSE(cloud_update(true,true,0,500,0,3).partial_shadow);
    REQUIRE(cloud_update(false,true,0,500,.5f,3).light);
}
// In flight the light of the clouds near the eye may not change because the eye moves: the grid it is worked out on stands
// still in the world, and moves on by whole cells.
TEST_CASE("The clouds' light grid stands still in the world", "[renderer]") {
    using namespace cloud_sampling;
    float last = cloud_light_middle(-5000.f);
    int moved = 0;
    for (float eye = -5000.f; eye < 5000.f; eye += 6.7f) {
        const float mid = cloud_light_middle(eye);
        CHECK(std::abs(eye - mid) <= .5f * cloud_light_cell + .01f);
        const float step = (mid - last) / cloud_light_cell;
        CHECK((step == 0.f || step == 1.f));
        moved += step != 0.f;
        last = mid;
    }
    CHECK(moved > 50);
}
// Ground further off than some kilometres is stored with one depth, "that far or further". The occlusion test has to know that
// number: with another one a piece of land at 5 km was hidden behind its own last picture, a hole in the landscape (2026-12-28).
TEST_CASE("The occlusion test knows how far the ground's depth goes", "[renderer]") {
    const auto text = [](const std::filesystem::path& p) {
        std::ifstream f(p, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(f), {});
    };
    const std::filesystem::path dir = VIBE_SOURCE_DIR "/shaders";
    const std::string hiz = text(dir / "hiz_test.glsl");
    std::smatch m;
    REQUIRE(std::regex_search(hiz, m, std::regex(R"(HIZ_GROUND_END = ([0-9.]+);)")));
    const std::string end = m[1];
    CHECK(hiz.find("min(hiz_std_at(kc, wmin / 1.003), HIZ_GROUND_END)") != std::string::npos);
    int caps = 0;
    const std::regex cap(R"(gl_FragDepth = dz_cap\(.*, ([0-9.]+)\);)");
    for (const auto& e : std::filesystem::directory_iterator(dir)) {
        const auto ext = e.path().extension();
        if (ext != ".glsl" && ext != ".frag") continue;
        const std::string s = text(e.path());
        if (s.find("dz_cap(") == std::string::npos) continue;
        for (std::sregex_iterator it(s.begin(), s.end(), cap), none; it != none; ++it, ++caps) {
            INFO(e.path().filename().string());
            CHECK((*it)[1].str() == end);
        }
    }
    CHECK(caps >= 5);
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

TEST_CASE("The highest land round the eye is known, or said not to be", "[renderer]") {
    terrain_accel::Heights h;
    for (int i=0;i<256;++i) h.range[size_t(i)]={0.f,float(i%16)*10.f};      // (rises to +x)
    const glm::vec2 org(-2048.f,-2048.f);
    CHECK(h.top(org,{0.f,0.f},10.f)==80.f);            // (cells 7 and 8)
    CHECK(h.top(org,{100.f,0.f},300.f)==90.f);
    CHECK(h.top(org,{1900.f,0.f},300.f)==1e9f);        // (out of the window)
    h.range[size_t(8*16+8)]={1.f,-1.f};
    CHECK(h.top(org,{100.f,100.f},10.f)==1e9f);        // (a cell not sampled yet)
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

TEST_CASE("Nine indexed terrain tiles reproduce the full patch including the skirt", "[renderer]") {
    using namespace vibe::patch_tiles;
    const auto full = tpnodes::grid_indices<64>();
    const auto tile = tpnodes::grid_indices<64, 3>();
    REQUIRE(tile.size() * kTileCount == full.size());
    using Triangle = std::array<unsigned, 3>;
    std::vector<Triangle> expected, actual;
    for (size_t i = 0; i < full.size(); i += 3)
        expected.push_back({full[i], full[i+1], full[i+2]});
    for (unsigned t = 0; t < kTileCount; ++t) {
        const auto base = patch_tile_base(t);
        for (size_t i = 0; i < tile.size(); i += 3)
            actual.push_back({base + tile[i], base + tile[i+1], base + tile[i+2]});
    }
    std::sort(expected.begin(), expected.end());
    std::sort(actual.begin(), actual.end());
    CHECK(actual == expected);
}

TEST_CASE("Terrain tile masks keep grazing corners and the entire lowered skirt", "[renderer]") {
    using namespace vibe::patch_tiles;
    const vec3 lo(-32.f, -8.f, -32.f);
    CHECK(patch_tile_plane(vec4(1,0,0,-12), lo, 12, 1) == 0b100100100u);
    CHECK(patch_tile_plane(vec4(0,0,-1,-12), lo, 12, 1) == 0b000000111u);
    CHECK(patch_tile_plane(vec4(0,-1,0,-8), lo, 12, 1) == 0x1ffu);
    CHECK(patch_tile_plane(vec4(0,1,0,-13), lo, 12, 1) == 0u);
    std::mt19937 rng(1701);
    std::uniform_real_distribution<float> sample(-1.f, 1.f);
    for (int level = 0; level < 8; ++level) {
        float s = 0.25f * float(1 << level), side = 64.f * s;
        const float h = 610.f;
        float skirt = tpnodes::skirt_depth(lo.x, lo.z, side, h);
        for (int i = 0; i < 80; ++i) {
            vec3 normal = glm::normalize(vec3(sample(rng), sample(rng), sample(rng)));
            vec4 p(normal, -glm::dot(normal, lo) + side * sample(rng));
            const auto mask = patch_tile_plane(p, lo, 12.f, s);
            for (unsigned t = 0; t < kTileCount; ++t) {
                if (mask & (1u << t)) continue;
                for (int c = 0; c < 8; ++c) {
                    int x = int(t % 3) * 22 + (c & 1 ? 22 : 0) - 1;
                    int z = int(t / 3) * 22 + (c & 2 ? 22 : 0) - 1;
                    vec3 corner(lo.x + float(std::clamp(x,0,64))*s, c & 4 ? 12.f : lo.y,
                                lo.z + float(std::clamp(z,0,64))*s);
                    REQUIRE(glm::dot(p, vec4(corner,1)) < 0.f);
                    float distance = glm::length(vec3(corner.x,h,corner.z));
                    REQUIRE(30.f * std::min(distance/2048.f,1.f) + 0.05f <= skirt + 1e-5f);
                }
            }
        }
    }
}

TEST_CASE("Terrain tile range keeps interior tangencies and the extended height chart", "[renderer]") {
    using namespace vibe::patch_tiles;
    CHECK(patch_tile_range(vec3(1499.f, 0.f, -32.f), 1.f, 1500.f) == 0b001001001u);
    CHECK(patch_tile_range(vec3(-32.f, 0.f, -1564.f), 1.f, 1500.f) == 0b111000000u);
    CHECK(patch_tile_range(vec3(1502.f, 0.f, -32.f), 1.f, 1500.f) == 0u);
    CHECK(patch_tile_range(vec3(1502.f, 0.f, -32.f), 1.f, 6144.f) == 0x1ffu);
    std::mt19937 rng(919);
    std::uniform_real_distribution<float> sample(-1.f, 1.f);
    for (float reach : {1500.f, 6144.f}) {
        for (int level = 0; level < 8; ++level) {
            const float s = .25f * float(1 << level);
            for (int i = 0; i < 80; ++i) {
                const float a = sample(rng) * 3.141593f;
                const vec3 lo(reach * std::cos(a) - 32.f*s, 0.f, reach * std::sin(a) - 32.f*s);
                const auto mask = patch_tile_range(lo, s, reach);
                for (unsigned t = 0; t < kTileCount; ++t) {
                    if (mask & (1u << t)) continue;
                    auto nearest = [&](float origin, int col) {
                        const float l = origin + s * float(std::max(0, 22 * col - 1));
                        const float h = origin + s * float(std::min(64, 22 * col + 21));
                        return std::clamp(0.f, l, h);
                    };
                    const float x = nearest(lo.x, t % 3), z = nearest(lo.z, t / 3);
                    REQUIRE(x*x + z*z > reach*reach);
                }
            }
        }
    }
}

TEST_CASE("Foliage depth and screen bounds enclose moving crowns across the frustum", "[renderer]") {
    using namespace vibe::foliage_occlusion;
    std::mt19937 rng(756);
    std::uniform_real_distribution<float> sample(-1.f, 1.f);
    CHECK(foliage_nearest(vec3(0,0,1), 0.9f, 1.f, 0.f) <= 0.f);
    CHECK(foliage_nearest(vec3(0,-1,0), 1.4f, 1.f, 0.5f) <= 0.f);
    for (float lift : {0.f, 0.5f}) {
        for (int i = 0; i < 120; ++i) {
            const vec3 den = glm::normalize(vec3(sample(rng), sample(rng), sample(rng)));
            const vec3 num = vec3(sample(rng), sample(rng), sample(rng)) + 0.0007f * den;
            const float radius = 0.1f + 12.f * std::abs(sample(rng));
            const float depth = radius + 0.6f + float(i % 20) * 7.f;
            const float u = 1.5f * sample(rng);
            float nearest = foliage_nearest(den, depth, radius, lift);
            REQUIRE(nearest > 0.f);
            auto bounds = foliage_interval(num, den, u, nearest, radius, lift);
            for (int j = 0; j < 80; ++j) {
                vec3 q = radius * glm::normalize(vec3(sample(rng), sample(rng), sample(rng)));
                if (j & 1) q.y += lift;
                float w = depth + glm::dot(den, q);
                float screen = (depth * u + glm::dot(num, q)) / w;
                REQUIRE(w >= nearest - 1e-5f);
                REQUIRE(screen >= bounds.x - 1e-5f);
                REQUIRE(screen <= bounds.y + 1e-5f);
            }
        }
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
    for (bool lamps : {false,true}) for (bool mirrors : {false,true}) for (bool glossy : {false,true}) {
        std::vector<int> events{kLight}, actual;
        if (lamps) { events.push_back(-int(Hdr | Jobs)); events.push_back(kLampFilter); }
        if (mirrors) {
            if (!lamps) events.push_back(-int(Jobs));
            events.push_back(kReflList);
            events.push_back(-int((lamps ? Lamp : Hdr) | RayList));
            events.push_back(kReflTrace);
            if (glossy) { events.push_back(-int(Mirrored)); events.push_back(kReflFilter); }      // (the filter reads what the rays left: never without them)
        }
        record(lamps, mirrors, glossy, [&](render::Mask m){ actual.push_back(-int(m)); },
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

TEST_CASE("small windows limit bloom and local tone mapping to valid mip levels", "[render]") {
    CHECK(render::mip_levels(1, 1, 6) == 1);
    CHECK(render::mip_levels(1, 31, 6) == 5);
    CHECK(render::mip_levels(32, 1, 6) == 6);
    CHECK(render::mip_levels(240, 135, 6) == 6);
    for (uint32_t edge = 1; edge <= 16384; ++edge) {
        const auto levels = render::mip_levels(edge, 1, 6);
        CHECK((1u << (levels - 1)) <= edge);
        CHECK((levels == 6 || (1u << levels) > edge));
    }
}

TEST_CASE("First frame only requires the selected lighting and terrain variants", "[render][startup]") {
    using namespace vibe::render;
    for (bool deferred : {false, true}) {
        auto jobs = startup_shaders(deferred, false);
        CHECK(jobs.gbuffer == deferred);
        CHECK(jobs.forward == !deferred);
        CHECK_FALSE(jobs.wire(true, true));
        CHECK_FALSE(jobs.wire(false, false));
        CHECK(jobs.wire(false, true));
        CHECK_FALSE(jobs.low_lite(terrain_path(true, true, .5f)));
        CHECK_FALSE(jobs.low_lite(terrain_path(true, true, 1.f)));
        CHECK_FALSE(jobs.low_lite(terrain_path(true, false, 1.f)));
        CHECK_FALSE(jobs.low_lite(terrain_path(false, false, .5f)));
        CHECK(jobs.low_lite(terrain_path(true, false, .5f)));
        auto all = startup_shaders(deferred, true);
        CHECK(all.gbuffer);
        CHECK(all.forward);
        CHECK(all.low_lite(TerrainPath::PatchGrid));
        CHECK(all.wire(true, false));
    }
}

TEST_CASE("Compile history survives the header, broken lines and missing final newline", "[render][startup]") {
    using namespace vibe::vkpipe;
    std::istringstream input(
        "# Vibe: the last real compile time (s) of each background pipeline build on this machine (vk_pipelines.cpp)\r\n"
        "terrain.frag:4v 19.5\r\n"
        "broken\n  # 87\ninvalid nope\nnegative -10\nzero 0\nhuge 3600\n\n"
        "veg.frag:4 4.5\nterrain.frag:4v 16.25");
    std::unordered_map<std::string, double> times;
    read_compile_times(input, times);
    REQUIRE(times.size() == 2);
    CHECK(times.at("terrain.frag:4v") == 16.25);
    CHECK(times.at("veg.frag:4") == 4.5);
}

TEST_CASE("A second big shader build waits unless the machine has room for it", "[render][startup]") {
    using namespace vibe::vkpipe;
    const uint64_t landscape = 5548824, cube = 2156804;
    CHECK(is_big(landscape)); CHECK_FALSE(is_big(cube));
    CHECK_FALSE(starts_beside(true, 1, 3000, 6144, 9000));      // 16 GB machine
    CHECK(starts_beside(true, 1, 3000, 6144, 21000));           // 32 GB
    CHECK(starts_beside(true, 2, 9000, 6144, 14000));           // ... a third, over the budget, while there is room
    CHECK_FALSE(starts_beside(true, 2, 9000, 6144, 12000));
    CHECK_FALSE(starts_beside(true, 1, 3000, 6144, 0));         // unknown: one at a time
    CHECK(starts_beside(true, 0, 3000, 6144, 0));
    CHECK(starts_beside(false, 1, 3000, 6144, 9000));           // a small one beside it
    CHECK_FALSE(starts_beside(false, 1, 5000, 6144, 9000));     // the budget
    CHECK(guess_seconds(landscape) > 90); CHECK(guess_seconds(cube) < 40); CHECK(guess_seconds(0) == 2.0);
}

TEST_CASE("Longest required shader first, equal costs and background jobs stay FIFO", "[render][startup]") {
    using namespace vibe::vkpipe;
    std::set<BuildOrder> waiting{
        {0, 0, 12}, {0, 1, 38}, {-1, 2, 1}, {startup_priority, 3, 5},
        {startup_priority, 4, 25}, {startup_priority, 5, 25}, {1, 6, 90}};
    const uint64_t expected[] = {4, 5, 3, 2, 0, 1, 6};
    REQUIRE(waiting.size() == std::size(expected));
    size_t i = 0;
    for (auto job : waiting) {
        CHECK(job.ticket == expected[i]);
        CHECK(job.required() == (i < 3));
        ++i;
    }
}

TEST_CASE("Terrain march is required only by active consumers", "[render]") {
    using vibe::render::needs_march;
    CHECK_FALSE(needs_march(false,true,false,true,true));
    CHECK_FALSE(needs_march(true,false,false,true,true));
    CHECK_FALSE(needs_march(true,true,true,false,false));
    CHECK(needs_march(true,true,false,false,false));
    CHECK(needs_march(true,true,true,true,false));
    CHECK(needs_march(true,true,true,false,true));
}
