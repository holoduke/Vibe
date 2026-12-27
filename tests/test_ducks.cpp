// The mallards (engine/ducks.h).
#include <catch2/catch_test_macros.hpp>
#include "engine/ducks.h"
using namespace vibe;
namespace {
// a river along x, 24 m wide, 1.2 m deep, its surface at 5 m; meadow either side
ducks::Water river(glm::vec2 p) { const float d = std::abs(p.y - 40.0f); return d < 14.0f ? ducks::Water{ 5.0f, 1.2f * (1.0f - (d / 12.0f) * (d / 12.0f) * (d / 12.0f)), 0.4f } : ducks::Water{}; }
float land(glm::vec2) { return 5.2f; }
void run(ducks::World& W, float& t, float s, glm::vec3 eye, const std::vector<glm::vec3>& feared) { for (float e = t + s; t < e; t += 1.0f / 30.0f) W.step(1.0f / 30.0f, t, eye, feared, river, land); }
}
TEST_CASE("Ducks: families on calm water only, always afloat, no faster than they paddle", "[outdoor][ducks]") {
    ducks::World W; float t = 50; const glm::vec3 eye(0, 7, 70); run(W, t, 6, eye, {});
    int families = 0;
    for (int n = 0; n < 1500; ++n) {
        glm::vec3 was[ducks::kFamilies][ducks::kMost]; for (int f = 0; f < ducks::kFamilies; ++f) for (int i = 0; i < ducks::kMost; ++i) was[f][i] = W.live[f].b[i].at;
        run(W, t, 0.03f, eye, {}); families = 0;
        for (int f = 0; f < ducks::kFamilies; ++f) if (const auto& L = W.live[f]; L.on) {
            ++families; CHECK(L.r >= 4.0f);
            for (int i = 0; i < L.f.count; ++i) { const auto& b = L.b[i]; const glm::vec2 p(b.at.x, b.at.z); CHECK(river(p).deep > 0.1f); CHECK(std::abs(b.at.y - 5.0f) < 0.05f); CHECK_FALSE(b.flying); CHECK(glm::distance(b.at, was[f][i]) < 0.07f); }
        }
    }
    CHECK(families >= 1);
}
TEST_CASE("Ducks: they swim off, fly up from a shot, mothers stay with their young, and nobody is back at once", "[outdoor][ducks]") {
    int flew = 0, stayed = 0;
    for (int x = 0; x < 12; ++x) {
        ducks::World W; float t = 50; const glm::vec3 eye(400.0f * float(x), 7, 70); run(W, t, 6, eye, {});
        int before = 0; for (auto& L : W.live) before += L.on; if (!before) continue;
        W.scare(eye, 400.0f); run(W, t, 3, eye, {});
        for (auto& L : W.live) if (L.on) { if (L.f.young) { ++stayed; CHECK(L.away < 0); for (int i = 0; i < L.f.count; ++i) CHECK(river({ L.b[i].at.x, L.b[i].at.z }).deep > 0.0f); } else { ++flew; CHECK(L.away > 2.0f); CHECK(L.b[0].at.y > 7.0f); CHECK(L.b[0].flying); } }
        run(W, t, 40, eye, {}); for (auto& L : W.live) if (L.on) CHECK(L.f.young);
    }
    CHECK(flew > 2); CHECK(stayed > 0);
}
TEST_CASE("Ducks: who they are", "[outdoor][ducks]") {
    int there = 0, young = 0;
    for (int x = 0; x < 50; ++x) for (int z = 0; z < 50; ++z) { const auto f = ducks::of(x, z); if (!f.there) continue; ++there; young += f.young; CHECK(f.count >= 2); CHECK(f.count <= ducks::kMost); if (f.young) { CHECK(f.sort[0] == ducks::Hen); CHECK(f.sort[1] == ducks::Duckling); } else CHECK(f.sort[0] == ducks::Drake); }
    CHECK(there > 1600); CHECK(there < 2000); CHECK(young > 450);
}
