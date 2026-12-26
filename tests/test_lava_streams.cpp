// The lava streams on the volcano's flanks (tools/volcano/lava_streams.py, shaders/lava_stream_flow.glsl, volcano.cpp).
#include "engine/bruna_vent.h"
#include "engine/bruna_relief.h"
#include "engine/volcano.h"
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstring>

using namespace vibe;

TEST_CASE("Bruna: the flank streams run downhill in their beds, keep off the pass and end above the foot", "[volcano][lava_streams]") {
    using namespace volcano;
    int open = 0, stretches = 0;
    for (int k = 0; k < streams::kStreams; ++k) {
        bool was = false; float last = 1e9f;
        for (int i = 0; i < streams::kStreamNodes; ++i) {
            const auto& n = streams::kStreamPath[k * streams::kStreamNodes + i];
            const bool is = n.w > 0.0f;
            stretches += is && !was; was = is;
            CHECK(n.z <= last + 0.01f); last = n.z;
            CHECK(n.z > 250.0f);
            CHECK(std::hypot(n.x, n.y) > 440.0f);
            if (!is) continue;
            ++open;
            const float px = vent.x + n.x, pz = vent.z + n.y;
            const auto s = sample(px, pz, false);
            CAPTURE(k, i, s.height, n.z, s.road);
            CHECK(s.road > 31.5f);          // (it never meets the pass: not over it, not under it)
            // the ground is the liquid's surface there (the bed is flat across; it falls along the stream)
            CHECK(std::abs(s.height - n.z) < 2.0f);
            CHECK(touches_lava(px, pz, 0.0f));
        }
    }
    CHECK(open > 300);
    CHECK(stretches >= 14);         // (many thin ones)
}

TEST_CASE("Bruna: the lamps on the flank streams stand on the liquid near the eye alone", "[volcano][lava_streams]") {
    using namespace volcano;
    int n = 0;
    const auto& a = streams::kStreamPath[4];
    const glm::vec3 eye(vent.x + a.x, a.z + 3.0f, vent.z + a.y);
    stream_points(eye, 200.0f, 1, [&](glm::vec3 p, float w, float, float k) {
        ++n; CHECK(glm::distance(p, eye) < 200.0f); CHECK(w > 0.0f); CHECK(k > 0.0f); CHECK(touches_lava(p.x, p.z, 0.0f));
    });
    CHECK(n > 2);
    stream_points(glm::vec3(0, 30, 0), 260.0f, 1, [&](glm::vec3, float, float, float) { FAIL("a lamp far from the mountain"); });
}

TEST_CASE("Bruna: the shaders read the streams' tables from the volcano's picture exactly as the program has them", "[volcano][lava_streams]") {
    using namespace volcano;
    const auto gpu = relief::field_for_upload();
    REQUIRE(gpu.size() == size_t(side) * relief::brunaRows * 4);
    const auto texel = [&](int t) {          // (lava_stream_flow.glsl streamTexel)
        const size_t at = 4 * (size_t(streams::kStreamTexZ + t / streams::kStreamTexWide) * side + streams::kStreamTexX + t % streams::kStreamTexWide);
        const uint32_t b = gpu[at] | (gpu[at + 1] << 8) | (gpu[at + 2] << 16) | (uint32_t(gpu[at + 3]) << 24);
        float v; std::memcpy(&v, &b, 4); return v;
    };
    int wrong = 0;
    for (int i = 0; i < streams::kStreams * streams::kStreamBlocks; ++i)
        for (int c = 0; c < 3; ++c) wrong += texel(3 * i + c) != streams::kBlockBound[i][c];
    for (int i = 0; i < streams::kStreams * streams::kStreamNodes; ++i)
        for (int c = 0; c < 4; ++c) wrong += texel(streams::kStreamPathTexel + 4 * i + c) != streams::kStreamPath[i][c];
    CHECK(wrong == 0);
}
