// The narrow roads' dry-stone wall (tools/rocks/lane_wall.py, places/lane_edge.cpp): the kit file is whole, and any length
// of it may stand beside any other, begun at its top or a metre down.
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <utility>
#include <vector>

namespace {
struct Part { std::vector<float> v; std::vector<uint32_t> i; };
}

TEST_CASE("the lane wall's kit: whole, and its lengths fit one another", "[lanewall]") {
    std::ifstream f(VIBE_SOURCE_DIR "/assets/terrain_pbr/lane_wall/lane_wall.bin", std::ios::binary);
    REQUIRE(f.good());
    const std::vector<char> b((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    REQUIRE(b.size() > 16);
    REQUIRE(std::memcmp(b.data(), "LWL1", 4) == 0);
    size_t at = 4;
    auto u32 = [&] { uint32_t x = 0; REQUIRE(at + 4 <= b.size()); std::memcpy(&x, b.data() + at, 4); at += 4; return x; };
    const uint32_t faces = u32(), caps = u32(); u32();
    REQUIRE(faces >= 2u); REQUIRE(caps >= 8u);
    auto part = [&](uint32_t floats) {
        Part p; const uint32_t nv = u32(), ni = u32();
        REQUIRE(at + size_t(nv) * floats * 4 + size_t(ni) * 4 <= b.size());
        p.v.resize(size_t(nv) * floats); p.i.resize(ni);
        std::memcpy(p.v.data(), b.data() + at, p.v.size() * 4); at += p.v.size() * 4;
        std::memcpy(p.i.data(), b.data() + at, p.i.size() * 4); at += p.i.size() * 4;
        CHECK(ni % 3 == 0u); CHECK(*std::max_element(p.i.begin(), p.i.end()) < nv);
        return p;
    };
    // (the height and the relief of every point on a length's left or right end)
    std::vector<std::pair<float, float>> first;
    for (uint32_t k = 0; k < faces; ++k) {
        const Part p = part(5);
        for (float x : { 0.0f, 4.0f }) {
            std::vector<std::pair<float, float>> e;
            for (size_t v = 0; v < p.v.size(); v += 5) {
                CHECK(std::abs(p.v[v + 2]) < 0.15f);
                if (std::abs(p.v[v] - x) < 1e-4f) e.push_back({ p.v[v + 1], p.v[v + 2] });
            }
            std::sort(e.begin(), e.end());
            REQUIRE(e.size() == 33u);
            CHECK(e.front().first == 0.0f); CHECK(e.back().first == 2.0f);
            for (size_t i = 0; i < 16; ++i) { CHECK(e[i].first + 1.0f == e[i + 16].first); CHECK(e[i].second == e[i + 16].second); }
            if (first.empty()) first = e;
            CHECK(e == first);
        }
        // (round to the left as seen from before it, its heights counted down: all of it faces the road)
        for (size_t t = 0; t < p.i.size(); t += 3) {
            const float *a = &p.v[size_t(p.i[t]) * 5], *c = &p.v[size_t(p.i[t + 1]) * 5], *d = &p.v[size_t(p.i[t + 2]) * 5];
            CHECK((c[0] - a[0]) * (d[1] - a[1]) - (c[1] - a[1]) * (d[0] - a[0]) < 0.0f);
        }
    }
    for (uint32_t k = 0; k < caps; ++k) {
        const Part p = part(8);
        for (size_t v = 0; v < p.v.size(); v += 8) { CHECK(std::hypot(p.v[v], p.v[v + 1]) < 0.35f); CHECK(p.v[v + 2] >= -10.0f); CHECK(p.v[v + 2] < 0.1f); }
    }
    CHECK(at == b.size());
}
