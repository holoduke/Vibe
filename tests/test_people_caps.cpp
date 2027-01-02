// People's capsules for the light (engine/people_caps.h, shaders/people_caps.glsl): the closed-form shade of a
// capsule on a point, and the capsules of a standing pose.
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "engine/people_caps.h"

using namespace vibe;
namespace pk = vibe::people_caps;

namespace {
// A person standing at the origin, facing -z, arms hanging (metres, y up).
std::array<glm::vec3, pk::kJoints> standing() {
    std::array<glm::vec3, pk::kJoints> j{};
    j[pk::Hips] = { 0.0f, 0.95f, 0.0f };   j[pk::Spine] = { 0.0f, 1.02f, 0.0f };  j[pk::Spine2] = { 0.0f, 1.25f, 0.0f };
    j[pk::Neck] = { 0.0f, 1.45f, 0.0f };   j[pk::Head] = { 0.0f, 1.55f, 0.0f };   j[pk::HeadTop] = { 0.0f, 1.75f, 0.0f };
    for (int s = 0; s < 2; ++s) {
        const float x = s == 0 ? 0.19f : -0.19f, hx = s == 0 ? 0.09f : -0.09f;
        j[s == 0 ? pk::LArm : pk::RArm] = { x, 1.40f, 0.0f };   j[s == 0 ? pk::LFore : pk::RFore] = { x, 1.12f, 0.0f };
        j[s == 0 ? pk::LHand : pk::RHand] = { x, 0.88f, 0.0f }; j[s == 0 ? pk::LFinger : pk::RFinger] = { x, 0.80f, 0.0f };
        j[s == 0 ? pk::LUpLeg : pk::RUpLeg] = { hx, 0.92f, 0.0f }; j[s == 0 ? pk::LLeg : pk::RLeg] = { hx, 0.50f, 0.0f };
        j[s == 0 ? pk::LFoot : pk::RFoot] = { hx, 0.08f, 0.0f };   j[s == 0 ? pk::LToe : pk::RToe] = { hx, 0.02f, -0.13f };
    }
    return j;
}
}

TEST_CASE("people caps: a capsule's shade by where it is", "[peoplecaps]") {
    const pk::Capsule arm{ { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.3f, 0.0f }, 0.04f };
    const glm::vec3 n(-1.0f, 0.0f, 0.0f);
    // a point on the chest, facing an arm 6 cm off its axis: much of its sky is the arm
    const float close = pk::occlusion({ 0.06f, 0.15f, 0.0f }, n, arm);
    // ... 40 cm off: little
    const float far = pk::occlusion({ 0.40f, 0.15f, 0.0f }, n, arm);
    REQUIRE(close > 0.25f);
    REQUIRE(far < 0.05f);
    REQUIRE(far < close);
    // facing away from it: nothing
    REQUIRE(pk::occlusion({ 0.06f, 0.15f, 0.0f }, -n, arm) < 0.01f);
    // the capsule's own surface, facing out: nothing (a body does not shade itself where it is round)
    REQUIRE(pk::occlusion({ 0.04f, 0.15f, 0.0f }, { 1.0f, 0.0f, 0.0f }, arm) < 0.01f);
    // inside it (radii are guesses): as on its surface, never more than all
    const float in = pk::occlusion({ 0.02f, 0.15f, 0.0f }, n, arm);
    REQUIRE(in >= 0.0f);
    REQUIRE(in <= 1.0f);
}

TEST_CASE("people caps: a standing body shades the armpit and the floor at its feet, not its own front", "[peoplecaps]") {
    const auto caps = pk::capsules(standing());
    // the side of the chest under the arm, facing the arm
    const float pit = pk::ambient_left({ 0.135f, 1.20f, 0.0f }, { 1.0f, 0.0f, 0.0f }, caps.data(), pk::kCaps);
    // the middle of the chest's front, facing ahead: nothing in front of it
    const float front = pk::ambient_left({ 0.0f, 1.25f, -0.12f }, { 0.0f, 0.0f, -1.0f }, caps.data(), pk::kCaps);
    // the floor beside a foot, and a metre away
    const float foot = pk::ambient_left({ 0.09f + 0.07f, 0.0f, -0.03f }, { 0.0f, 1.0f, 0.0f }, caps.data(), pk::kCaps);
    const float away = pk::ambient_left({ 1.2f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, caps.data(), pk::kCaps);
    REQUIRE(pit < 0.75f);
    REQUIRE(front > 0.9f);
    REQUIRE(foot < 0.85f);
    REQUIRE(away > 0.97f);
    // a stouter build shades more
    const auto big = pk::capsules(standing(), pk::girth(2));
    REQUIRE(pk::ambient_left({ 0.135f, 1.20f, 0.0f }, { 1.0f, 0.0f, 0.0f }, big.data(), pk::kCaps) < pit);
}

TEST_CASE("people caps: a tile knows every capsule whose reach is drawn in it", "[peoplecaps]") {
    uint32_t seed = 7u; const auto r = [&] { seed = seed * 1664525u + 1013904223u; return float(seed >> 8) / 16777216.0f; };
    const float w = 1280.0f, h = 720.0f, tile = 40.0f, px = 1.43f, py = -2.54f; int drawn = 0; double tiles = 0.0; int balls = 0;
    for (int k = 0; k < 4000; ++k) {
        const glm::vec3 c(6.0f * r() - 3.0f, 3.0f * r() - 1.5f, 0.6f - 9.0f * r()); const float R = 0.1f + 0.7f * r(); const pk::Rect t = pk::tiles_of(c, R, px, py, w, h, tile);
        if (c.z < -3.0f) { ++balls; tiles += double(std::max(t.x1 - t.x0 + 1, 0)) * double(std::max(t.y1 - t.y0 + 1, 0)); }
        for (int i = 0; i < 40; ++i) {
            glm::vec3 d(2.0f * r() - 1.0f, 2.0f * r() - 1.0f, 2.0f * r() - 1.0f); if (glm::length(d) > 1.0f) d = glm::normalize(d); const glm::vec3 p = c + d * R;
            if (p.z > -0.05f) continue;
            const float x = (0.5f + 0.5f * p.x * px / -p.z) * w, y = (0.5f + 0.5f * p.y * py / -p.z) * h; if (x < 0.0f || y < 0.0f || x >= w || y >= h) continue;
            const int tx = int(x / tile), ty = int(y / tile); ++drawn; CAPTURE(c.x, c.y, c.z, R, x, y, t.x0, t.x1, t.y0, t.y1);
            CHECK((tx >= t.x0 && tx <= t.x1 && ty >= t.y0 && ty <= t.y1));
        }
    }
    CHECK(drawn > 20000); CHECK(tiles / double(balls) < 120.0);      // (and not simply everywhere: 576 tiles)
}

TEST_CASE("people caps: a lamp's shade - an arm between, a body beside, its own limb never", "[peoplecaps]") {
    const pk::Capsule arm{ { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.3f, 0.0f }, 0.04f };
    const glm::vec3 to_lamp(1.0f, 0.0f, 0.0f);
    const float cone = 0.10f;
    // a point 20 cm behind the arm, the lamp beyond it: mostly shaded
    REQUIRE(pk::cone_occlusion({ -0.20f, 0.15f, 0.0f }, to_lamp, 3.0f, arm, cone) > 0.6f);
    // the lamp off to the side (90 degrees): nothing
    REQUIRE(pk::cone_occlusion({ -0.20f, 0.15f, 0.0f }, { 0.0f, 0.0f, 1.0f }, 3.0f, arm, cone) < 0.01f);
    // the arm behind the point, away from the lamp: nothing
    REQUIRE(pk::cone_occlusion({ 0.20f, 0.15f, 0.0f }, to_lamp, 3.0f, arm, cone) < 0.01f);
    // a point on the arm's own skin, lit from its side: its own limb does not shade it
    REQUIRE(pk::cone_occlusion({ 0.045f, 0.15f, 0.0f }, to_lamp, 3.0f, arm, cone) < 0.01f);
    REQUIRE(pk::cone_occlusion({ -0.045f, 0.15f, 0.0f }, -to_lamp, 3.0f, arm, cone) < 0.01f);
    // beyond the reach: nothing (contact shade, not a long shadow)
    REQUIRE(pk::cone_occlusion({ -3.5f, 0.15f, 0.0f }, to_lamp, 3.0f, arm, cone) < 0.01f);
    // past the arm's end along its line: half in, then out
    REQUIRE(pk::cone_occlusion({ -0.20f, 0.60f, 0.0f }, to_lamp, 3.0f, arm, cone) < 0.01f);
    // a softer (wider) cone: the shade's middle is lighter
    REQUIRE(pk::cone_occlusion({ -0.20f, 0.15f, 0.0f }, to_lamp, 3.0f, arm, 0.6f) < pk::cone_occlusion({ -0.20f, 0.15f, 0.0f }, to_lamp, 3.0f, arm, cone));
    // a whole standing body between the floor beside it and a lamp low on the far side
    const auto caps = pk::capsules(standing());
    const glm::vec3 lamp_dir = glm::normalize(glm::vec3(1.0f, 0.6f, 0.0f));
    REQUIRE(pk::light_left({ -0.45f, 0.0f, 0.0f }, lamp_dir, 4.0f, cone, caps.data(), pk::kCaps) < 0.5f);
    // ... and the floor on the lamp's side of it: lit
    REQUIRE(pk::light_left({ 0.45f, 0.0f, 0.0f }, lamp_dir, 4.0f, cone, caps.data(), pk::kCaps) > 0.95f);
}

// (review 2026-12-10) the table of the MetaHumans' girths holds every identity the engine holds: it was 32 long while
// mhp::kMaxIds went to 48 - the cast's identities from 32 on were written past it and read as "no girth".
#include "engine/mh_people.h"
TEST_CASE("people caps: a girth for every MetaHuman identity", "[people_caps]") {
    static_assert(vibe::people_caps::kMhGirths >= vibe::mhp::kMaxIds);
    const int last = vibe::mhp::kMaxIds - 1;
    const float was = vibe::people_caps::g_mh_girth[last];
    vibe::people_caps::g_mh_girth[last] = 1.31f;
    CHECK(vibe::people_caps::girth(7 + last) == 1.31f);
    vibe::people_caps::g_mh_girth[last] = was;
}

// Compile the actual shader policy so that its thresholds and the tests agree.
namespace people_quality {
using std::ceil;
using std::max;
using std::min;
using glm::smoothstep;
#include "../shaders/people_quality.glsl"
}

TEST_CASE("People lighting keeps wrapped eyes in shadow and scales the filters by screen size", "[people]") {
    using namespace people_quality;
    CHECK(people_wrap_lit(10, -0.25f));
    CHECK_FALSE(people_wrap_lit(10, -0.26f));
    for (int id : {4,9}) {
        CHECK(people_wrap_lit(id, -0.19f));
        CHECK_FALSE(people_wrap_lit(id, -0.21f));
    }
    CHECK_FALSE(people_wrap_lit(11, -0.1f));
    CHECK(people_ao_count(2) == 0);
    CHECK(people_ao_count(4) == 6);
    CHECK(people_ao_count(8) == 9);
    CHECK(people_ao_count(20) == 12);
    CHECK(people_contact_count(0.f) == 6);
    CHECK(people_contact_count(.5f) == 8);
    CHECK(people_contact_count(1.f) == 10);
    CHECK(people_skin_variance(1) == 0);
    CHECK(people_skin_variance(.95f) > 0);
    CHECK(people_skin_variance(.7f) == 0);
    for (int cap : {9,12}) {
        for (int i = 1; i <= 400; ++i) {
            float radius = float(i) * .1f;
            int n = people_filter_count(radius,cap);
            REQUIRE(n <= cap);
            int previous = 0;
            for (int j = 1; j <= n; ++j) {
                int offset = int(std::round(j*std::max(1.f,radius/cap)));
                REQUIRE(offset > previous);
                previous = offset;
            }
        }
    }
}

TEST_CASE("Foot contact fades as the ankle rises and stays off raised receivers", "[people]") {
    using namespace people_quality;
    CHECK(people_sole_weight(.06f,0,.034f) == 1.f);
    CHECK(people_sole_weight(.22f,0,.034f) == 0.f);
    CHECK(people_sole_weight(-.05f,0,.034f) == 0.f);
    CHECK(people_sole_weight(.06f,.18f,.034f) == 0.f);
    float previous = 1.f;
    for (int i = 8; i <= 25; ++i) {
        float w = people_sole_weight(.01f*i,0,.034f);
        REQUIRE(w <= previous);
        previous = w;
    }
}

TEST_CASE("Early lamp rejection preserves every intersecting capsule disc", "[people]") {
    using namespace people_quality;
    int skipped = 0;
    for (float cone : {.10f,.25f,.6f,1.1f,1.5f})
        for (float radius : {.025f,.045f,.12f})
            for (float dist : {.14f,.38f,1.f,2.9f})
                for (int i = 0; i <= 1500; ++i) {
                    const float along = dist * std::cos(i*.001f);
                    if (!people_miss_cone(dist*dist,along,radius,std::sin(cone),std::cos(cone))) continue;
                    ++skipped;
                    REQUIRE(std::acos(along/dist) >= std::asin(radius/dist) + cone);
                }
    REQUIRE(skipped > 10000);
}
