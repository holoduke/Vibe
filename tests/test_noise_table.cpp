// The numbers of the water's noise picture (src/engine/noise_table.h, shaders/noise_table.glsl).
#include <catch2/catch_test_macros.hpp>

#include "engine/noise_table.h"
#include "engine/terrain_noise.h"

#include <cmath>
#include <fstream>
#include <sstream>
#include <string>

using namespace vibe;

TEST_CASE("The noise table holds the formula's own numbers, one a cell", "[noisetable]") {
    const auto px = noise_table::pixels();
    REQUIRE(px.size() == size_t(noise_table::kSide) * noise_table::kSide);
    double sum = 0.0, sq = 0.0;
    float worst = 0.0f;
    for (int y = 0; y < noise_table::kSide; ++y)
        for (int x = 0; x < noise_table::kSide; ++x) {
            const float got = float(px[size_t(y) * noise_table::kSide + size_t(x)]) / 65535.0f;
            const float want = terrain_noise::rm_hash21(glm::vec2(float(x), float(y)));
            worst = std::fmax(worst, std::fabs(got - want));
            sum += got;
            sq += double(got) * got;
        }
    const double n = double(px.size()), mean = sum / n, spread = std::sqrt(sq / n - mean * mean);
    CHECK(worst < 2.0f / 65535.0f);
    CHECK(std::fabs(mean - 0.5) < 0.01);      // (even between 0 and 1: every threshold in the water's patterns is set for that)
    CHECK(std::fabs(spread - 0.2887) < 0.01);
}

TEST_CASE("The noise table's side and place are the shader's", "[noisetable]") {
    std::ifstream f(std::string(VIBE_SOURCE_DIR) + "/shaders/noise_table.glsl", std::ios::binary);
    REQUIRE(f.good());
    std::stringstream ss;
    ss << f.rdbuf();
    const std::string s = ss.str();
    CHECK(s.find("binding = " + std::to_string(noise_table::kBinding)) != std::string::npos);
    CHECK(s.find(std::to_string(noise_table::kSide)) != std::string::npos);
}
