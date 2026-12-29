// THE RIVER'S BLUFF below the race circuit (engine/river_bluff.h): pieces of 30 m along the edge of a plain a river has cut -
// level beds, no gap between two pieces, nothing of the ground through them, both ends in the hill.
#include "engine/river_bluff.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <filesystem>
#include <fstream>
#include <regex>
#include <sstream>

using namespace vibe;

namespace {
// A plain at 60 m, its edge a wavy line across x (the river north of it, +z), 23 m down at 57 degrees, then a gentle apron;
// beyond |x| 330 the wall sinks into an easy slope.
struct Land {
    float bend = 40.0f;
    float edge(float x) const { return bend * std::sin(x / 120.0f) + 3.0f * std::sin(x / 17.0f); }
    float operator()(float x, float z) const {
        const float e = z - edge(x);
        const float k = 1.0f - glm::smoothstep(330.0f, 420.0f, std::abs(x));
        const float steep = std::min(std::max(e, 0.0f) * 1.55f, 23.0f) + std::max(e - 14.8f, 0.0f) * 0.35f;
        const float easy = std::max(e, 0.0f) * 0.30f;
        return 60.0f - (easy + (steep - easy) * k);
    }
};
std::vector<bluff::Placed> laid(const Land& g) {
    const auto L = bluff::trace(g, glm::vec2(0.0f, g.edge(0.0f) + 1.0f), 60.0f);
    return bluff::lay(g, L, 60.0f);
}
}

TEST_CASE("the bluff runs along the whole wall without a gap, its beds level", "[river_bluff]") {
    const Land g{ GENERATE(0.0f, 25.0f, 45.0f) };
    const auto P = laid(g);
    REQUIRE(P.size() >= 20);
    CHECK(std::min(P.front().a.x, P.back().b.x) < -300.0f);
    CHECK(std::max(P.front().a.x, P.back().b.x) > 300.0f);
    for (size_t i = 0; i < P.size(); ++i) {
        CHECK(P[i].y == 60.0f - bluff::kH);                                   // (one height: the beds run on)
        CHECK(std::cos(P[i].yaw) > 0.3f);                                     // (looking out over the river)
        const float len = glm::length(P[i].b - P[i].a);
        CHECK(len > 4.0f);
        CHECK(len < 2.0f * bluff::kHalf + 0.6f);                              // (no gap: a piece reaches from node to node)
        if (i) CHECK(glm::length(P[i].a - P[i - 1].b) < 1e-3f);
        if (i) CHECK(P[i].piece != P[i - 1].piece);
        for (size_t j = 1; j <= 4 && j <= size_t(i); ++j) CHECK(P[i].piece != P[i - j].piece);
    }
}

TEST_CASE("the bluff's pieces close down to their foot, also on a nose", "[river_bluff]") {
    const Land g{ GENERATE(0.0f, 25.0f, 45.0f, 70.0f) };
    const auto P = laid(g);
    REQUIRE(P.size() >= 20);
    for (size_t i = 1; i + 2 < P.size(); ++i) CHECK(bluff::opens(P[i].a, P[i].b, P[i + 1].b) < 0.03f);
    // by the pieces themselves: straight down the join, at the foot, one of the two is there
    for (size_t i = 1; i + 2 < P.size(); ++i) {
        const auto front = [](const bluff::Placed& Q) { return glm::vec2(std::sin(Q.yaw), std::cos(Q.yaw)); };
        const glm::vec2 o = glm::normalize(front(P[i]) + front(P[i + 1])), q = P[i].b + o * 16.5f;
        const auto within = [&](const bluff::Placed& Q) { const glm::vec2 f = front(Q); return std::abs(glm::dot(q - Q.at, glm::vec2(f.y, -f.x))) < bluff::kHalf + 0.5f; };
        CHECK((within(P[i]) || within(P[i + 1])));
    }
}

TEST_CASE("the bluff's section covers the ground behind it", "[river_bluff]") {
    const Land g{ GENERATE(0.0f, 25.0f, 45.0f) };
    const auto P = laid(g);
    REQUIRE(P.size() >= 20);
    int seen = 0, through = 0;
    for (size_t i = 2; i + 2 < P.size(); ++i) {
        const glm::vec2 o(std::sin(P[i].yaw), std::cos(P[i].yaw)), t(o.y, -o.x);
        for (float x = -12.0f; x <= 12.0f; x += 3.0f)
            for (float h = -3.0f; h > -20.0f; h -= 1.5f) {
                const glm::vec2 q = P[i].at + t * x + o * bluff::section(h);
                ++seen; through += g(q.x, q.y) > 60.0f + h + 0.05f;
            }
    }
    CHECK(through * 50 < seen);                                               // (a bump of the slope here and there, as slumped soil)
}

TEST_CASE("the bluff ends inside the hill and keeps others out of its footprint", "[river_bluff]") {
    const Land g{ 25.0f };
    const auto P = laid(g);
    REQUIRE(P.size() >= 20);
    for (const auto& e : { std::pair(P.front(), P.front().a), std::pair(P.back(), P.back().b) }) {
        const glm::vec2 o(std::sin(e.first.yaw), std::cos(e.first.yaw));
        for (const float h : { -5.0f, -7.4f, -13.0f }) { const glm::vec2 q = e.second + o * bluff::section(h); CHECK(g(q.x, q.y) > 60.0f + h - 1.0f); }
    }
    CHECK(bluff::covers(P, P[5].at, 0.5f));
    CHECK_FALSE(bluff::covers(P, P[5].at + 60.0f * glm::vec2(std::sin(P[5].yaw), std::cos(P[5].yaw)), 2.0f));
    // no bluff on level ground
    CHECK(bluff::trace([](float, float) { return 60.0f; }, glm::vec2(0.0f), 60.0f).empty());
}

TEST_CASE("the bluff's section and size are the modeller's", "[river_bluff][assets]") {
    std::ifstream f(VIBE_SOURCE_DIR "/tools/rocks/make_formations.py");
    REQUIRE(f);
    std::stringstream ss; ss << f.rdbuf();
    const std::string s = ss.str();
    const size_t at = s.find("BANK_SEC = [");
    REQUIRE(at != std::string::npos);
    const std::string line = s.substr(at, s.find(']', at) - at);
    const std::regex pair(R"(\((-?[0-9.]+), (-?[0-9.]+)\))");
    size_t n = 0;
    for (auto it = std::sregex_iterator(line.begin(), line.end(), pair); it != std::sregex_iterator(); ++it, ++n) {
        REQUIRE(n < std::size(bluff::kSec));
        CHECK(std::abs(std::stof((*it)[1]) - bluff::kSec[n][0]) < 1e-4f);
        CHECK(std::abs(std::stof((*it)[2]) - bluff::kSec[n][1]) < 1e-4f);
    }
    CHECK(n == std::size(bluff::kSec));
    CHECK(s.find("BANK_H = 25.0") != std::string::npos);
    std::ifstream g(VIBE_SOURCE_DIR "/shaders/rock_form.glsl");
    REQUIRE(g);
    std::stringstream gs; gs << g.rdbuf();
    const size_t pl = gs.str().find("kRfBluffPlain = ");                       // (the shader's turf goes by the height under the plain)
    REQUIRE(pl != std::string::npos);
    CHECK(std::stof(gs.str().substr(pl + 16)) == bluff::kPlain);
    CHECK(std::filesystem::exists(VIBE_SOURCE_DIR "/assets/river/banks.rockf"));
    CHECK(std::filesystem::exists(VIBE_SOURCE_DIR "/assets/river/banks_bake.bin"));
}
