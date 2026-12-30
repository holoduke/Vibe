// The cells that say where a stream's water can stand round the eye (engine/stream_near.h) leave nothing out: every wet place is
// in a wet cell, no higher than its cell says, and the cell's few segments give what a look at all of them gives.
#include "engine/stream_near.h"

#include <catch2/catch_test_macros.hpp>
#include <random>

using namespace vibe;

namespace {
struct Pick { float key[4] = { 1e18f, 1e18f, 1e18f, 1e18f }; int k[4] = { -1, -1, -1, -1 }; };
void look(Pick& P, const wc::Course& c, const wc::Run& R, int k0, int k1, glm::vec2 p) {      // (water_course.glsl wc_stream_at's pick)
    const float inv_n = 1.0f / float(std::max(R.last - R.first, 1));
    for (int k = k0; k < k1; ++k) {
        const glm::vec2 a(c.pts[size_t(k)]), ab = glm::vec2(c.pts[size_t(k) + 1]) - a;
        const float u = std::clamp(glm::dot(p - a, ab) / std::max(glm::dot(ab, ab), 1e-6f), 0.0f, 1.0f);
        const float key = glm::distance(p, a + ab * u) - (glm::mix(std::abs(c.pts[size_t(k)].w), std::abs(c.pts[size_t(k) + 1].w), u)
                        + 1.18f * glm::mix(R.depth0, R.depth1, (float(k - R.first) + u) * inv_n) + 0.35f);
        for (int i = 0; i < 4; ++i)
            if (key < P.key[i]) {
                for (int j = 3; j > i; --j) { P.key[j] = P.key[j - 1]; P.k[j] = P.k[j - 1]; }
                P.key[i] = key; P.k[i] = k; break;
            }
    }
}
wc::Course brook() {      // (two of them, the second running into the first; bends, steps, one reach doubling back)
    wc::Course c;
    for (int b = 0; b < 2; ++b) {
        wc::Run R;
        R.first = int(c.pts.size()); R.box0 = 0; R.nbox = 1;
        float s = 60.0f;
        for (int i = 0; i < 60; ++i) {
            const bool step = i % 13 == 9;
            s -= step ? 1.6f : 0.15f;
            const float t = float(i) * 0.31f;
            c.pts.push_back(glm::vec4(float(i) * 5.0f + 14.0f * std::sin(t * 1.7f), (b == 0 ? 0.0f : 90.0f - 1.5f * float(i)) + 16.0f * std::sin(t), s, (step ? -1.0f : 1.0f) * (1.6f + 0.05f * float(i))));
        }
        R.last = int(c.pts.size()) - 1;
        c.runs.push_back(R);
    }
    c.box.push_back(glm::vec4(-1e4f, -1e4f, 1e4f, 1e4f));
    c.ok = true;
    return c;
}
void check(const wc::Course& c, uint32_t seed, int& wet, int& listed, int& dry) {
    std::mt19937 rng(seed);
    std::uniform_int_distribution<size_t> pt(0, c.pts.size() - 1);
    std::uniform_real_distribution<float> off(-60.0f, 60.0f), in(0.0f, 256.0f), by(-11.0f, 11.0f);
    static stream_near::Cells g;
    for (int e = 0; e < 40; ++e) {
        const glm::vec2 eye = glm::vec2(c.pts[pt(rng)]) + glm::vec2(off(rng), off(rng));
        stream_near::build(g, c, eye);
        for (int n = 0; n < 2500; ++n) {
            glm::vec2 p = glm::vec2(g.domain) + glm::vec2(in(rng), in(rng));
            if (n % 2) p = glm::vec2(c.pts[pt(rng)]) + glm::vec2(by(rng), by(rng));      // (most of them by the water)
            const glm::vec2 q = (p - glm::vec2(g.domain)) * g.domain.z;
            if (glm::any(glm::lessThan(q, glm::vec2(0.0f))) || glm::any(glm::greaterThanEqual(q, glm::vec2(32.0f)))) continue;
            const int i = int(q.y) * 32 + int(q.x);
            const uint32_t v = g.cells[i >> 2][i & 3];
            const wc::At A = wc::at(c, p);
            const bool is_wet = A.on && A.dist - wc::wet_reach(A) < 1.5f;
            if (v == 0u) { ++dry; REQUIRE(!is_wet); continue; }
            if (is_wet) { ++wet; REQUIRE(A.surf + 1.05f <= float(v >> 17) / 32.0f); }
            const int cnt = int(v >> 13) & 15, first = int(v >> 3) & 1023;
            if (cnt == 0) continue;
            const wc::Run& R = c.runs[v & 7u];
            Pick all, few;
            for (const wc::Run& S : c.runs) look(all, c, S, S.first, S.last, p);
            look(few, c, R, first, first + cnt, p);
            const float past = R.big() ? stream_near::kPastRiver : stream_near::kPastBrook;
            if (few.key[0] > past) { REQUIRE(!is_wet); continue; }
            ++listed;
            for (int j = 0; j < 4; ++j) {
                if (all.key[j] - all.key[0] >= 1.6f) break;
                REQUIRE(few.key[j] == all.key[j]);
                if (j == 0 || all.key[j] != all.key[j - 1]) REQUIRE(few.k[j] == all.k[j]);
            }
        }
    }
}
}  // namespace

TEST_CASE("The cells round the eye know every place a stream's water can stand", "[streamnear][water]") {
    int wet = 0, listed = 0, dry = 0;
    check(brook(), 5u, wet, listed, dry);
    CHECK(wet > 1500); CHECK(listed > 3000); CHECK(dry > 10000);
    const wc::Course& rivers = wc::rivers();
    if (rivers.ok) {
        wet = listed = dry = 0;
        check(rivers, 9u, wet, listed, dry);
        CHECK(wet > 3000); CHECK(listed > 3000);
    }
}
