#include "engine/rocket_vent.h"
#include "engine/rocket_exhaust.h"
#include <catch2/catch_test_macros.hpp>
#include <glm/gtc/matrix_transform.hpp>

using namespace vibe;

TEST_CASE("Pad blast turns outward, cools and yields to existing smoke grids", "[rocket][smokevol]") {
    smokevol::Inputs sv{};
    const glm::vec3 pad(50,36,14), wind(6,0,1);
    auto apply=[&](float k,float coast) {return rocket_exhaust::feed(sv,pad,wind,k,0,1,coast);};
    sv.volume=false;
    CHECK_FALSE(apply(1,0));
    sv.volume=true;
    REQUIRE(apply(1,0));
    REQUIRE(sv.src.size()==8);
    CHECK(sv.wheels<=smokevol::kMaxWheels);
    for (const auto& q:sv.src) {
        CHECK(glm::dot(q.throw_vel,q.patch-pad)>0);
        CHECK(q.heat>0);
        CHECK(q.smoke>0);
        CHECK(q.patch.y>sv.floor_d);
    }
    CHECK_FALSE(apply(0,2));
    sv.on=false;
    REQUIRE(apply(0,2));
    CHECK(sv.src.empty());
    sv.on=false;
    CHECK_FALSE(apply(0,13));
    const glm::vec3 v(0,-30,0);
    CHECK(rocket_exhaust::transport(pad,v,wind,0,0)==pad);
    const auto young=rocket_exhaust::transport(pad,v,wind,1,0);
    const auto old=rocket_exhaust::transport(pad,v,wind,35,0);
    CHECK(young.y<pad.y);
    CHECK(old.x>young.x+100);
    CHECK(old.y>rocket_exhaust::transport(pad,v,wind,8,0).y);
}

TEST_CASE("rocket vents stay open on the mount and shut at liftoff", "[rocket][smokevol]") {
    using namespace rocket_vent;
    REQUIRE(flow_rate(0, 0) == 1.0f);
    REQUIRE(flow_rate(1, 10) == 1.0f);
    REQUIRE(flow_rate(1, 5) > 1.0f);
    REQUIRE(flow_rate(1, 1) < 1.0f);
    REQUIRE(flow_rate(1, 0) == 0.0f);
    REQUIRE(flow_rate(2, 5) == 0.0f);
    REQUIRE(flow_rate(3, 5) == 0.0f);
    for (int i = 0; i < 2; ++i) for (int t = 0; t < 300; ++t) {
        const auto q = port(glm::vec3(0), i, t * 0.1f, 1);
        REQUIRE(q.smoke > 1.9f);
        REQUIRE(q.smoke < 5.0f);
        REQUIRE(q.soot == 0);
        REQUIRE(q.heat == 0);
        REQUIRE(q.patch.y == kRing);
        const auto radial = q.patch - glm::vec3(0, kRing, 0);
        REQUIRE(glm::length(radial) > 4.56f);
        REQUIRE(glm::dot(radial, q.throw_vel) > 0);
    }
}

TEST_CASE("rocket vapour uses only an idle grid and lets the last puff disperse", "[rocket][smokevol]") {
    smokevol::Inputs sv;
    const glm::vec3 base(1600, 56, 770), wind(-30, 0, 10);
    auto feed = [&](float rate, bool tail) { return rocket_vent::feed(sv, base, 36, wind, 4, rate, tail); };
    REQUIRE_FALSE(feed(1, false));
    sv.volume = true;
    sv.on = true;
    sv.src.emplace_back();
    REQUIRE_FALSE(feed(1, false));
    REQUIRE(sv.src.front().kind == smokevol::KTyre);
    sv.on = false;
    REQUIRE(feed(1, false));
    REQUIRE(sv.src.size() == 2);
    REQUIRE(sv.wheels == 2);
    REQUIRE(sv.boxes.size() <= smokevol::kMaxBoxes);
    REQUIRE(sv.plume.alone);
    REQUIRE(sv.focus_outer.x < sv.src[0].patch.x);
    REQUIRE(sv.focus_outer.z > sv.src[0].patch.z);
    // The outlets in its one grid: clear of the sides' and the top's fade, room under them for what sinks.
    const auto lo = smokevol::origin_world_outer(smokevol::origin_cell_outer(sv.focus_outer, sv.floor_y)), e = smokevol::extent_outer();
    for (const auto& q : sv.src) {
        const auto p = q.patch - lo;
        REQUIRE(glm::all(glm::greaterThan(p, glm::vec3(smokevol::kOuterFadeSide, 8, smokevol::kOuterFadeSide))));
        REQUIRE(glm::all(glm::lessThan(p, e - glm::vec3(smokevol::kOuterFadeSide, smokevol::kOuterFadeTop, smokevol::kOuterFadeSide))));
    }
    REQUIRE_FALSE(sv.plume.rest);
    sv.on = false;
    REQUIRE(rocket_vent::feed(sv, base, 36, wind, 4, 1, false, false));
    REQUIRE(sv.plume.rest);
    sv.on = false;
    REQUIRE(feed(0, true));
    REQUIRE_FALSE(sv.plume.rest);
    REQUIRE(sv.src.empty());
    REQUIRE(sv.boxes.empty());
    sv.on = false;
    REQUIRE_FALSE(feed(0, false));
}

TEST_CASE("rocket vapour rests only where none of it can be in the picture", "[rocket][smokevol]") {
    const glm::vec3 base(1500, 56, 827), eye(1406, 40, 824);
    auto sees = [&](glm::vec3 from, glm::vec3 to, glm::vec3 wind) {
        const auto vp = glm::perspective(glm::radians(59.0f), 16.0f / 9.0f, 0.05f, 20000.0f) * glm::lookAt(from, to, glm::vec3(0, 1, 0));
        return rocket_vent::in_view(vp, base, wind);
    };
    const glm::vec3 vent = base + glm::vec3(0, rocket_vent::kRing, 0), calm(1, 0, 1), gale(9, 0, 15);
    REQUIRE(sees(eye, vent, calm));
    REQUIRE(sees(eye, vent, gale));
    REQUIRE_FALSE(sees(eye, glm::vec3(1500, 36, 827), calm));          // (level, at the pad: it hangs over the picture's upper edge)
    REQUIRE_FALSE(sees(eye, glm::vec3(1300, 40, 824), gale));          // (the other way)
    REQUIRE_FALSE(sees(eye, glm::vec3(1300, 10, 824), gale));
    // Wherever a parcel of it is in the picture, the plume is (within its grid: nothing is drawn outside): every way one can look from the ground.
    int missed = 0;
    for (const glm::vec3 wind : { calm, gale })
        for (int a = 0; a < 72; ++a) for (int p = -3; p <= 8; ++p) {
            const float yaw = glm::radians(5.0f * a), pitch = glm::radians(10.0f * p);
            const glm::vec3 fwd(std::cos(pitch) * std::sin(yaw), std::sin(pitch), -std::cos(pitch) * std::cos(yaw));
            const auto vp = glm::perspective(glm::radians(59.0f), 16.0f / 9.0f, 0.05f, 20000.0f) * glm::lookAt(eye, eye + fwd, glm::vec3(0, 1, 0));
            bool parcel = false;
            for (int i = 0; i < 2; ++i) for (float s = 0.0f; s < smokevol::clear_after(glm::length(wind)); s += 0.25f) {
                const auto q = rocket_vent::port(base, i, 0, 1);
                const glm::vec3 at = q.patch + q.throw_vel * (1.0f - std::exp(-s)) + glm::vec3(wind.x, 0, wind.z) * (smokevol::kWindShareMid * s) - glm::vec3(0, 0.6f * s, 0);
                const glm::vec3 lo = smokevol::origin_world_outer(smokevol::origin_cell_outer(rocket_vent::outlets(base) + rocket_vent::drift(wind) * 1.25f,
                    rocket_vent::outlets(base).y - rocket_vent::kUnder));
                if (!glm::all(glm::greaterThan(at, lo)) || !glm::all(glm::lessThan(at, lo + smokevol::extent_outer()))) continue;
                const glm::vec4 c = vp * glm::vec4(at, 1);
                parcel |= c.w > 0.0f && std::abs(c.x) < c.w && std::abs(c.y) < c.w;
            }
            if (parcel && !rocket_vent::in_view(vp, base, wind)) ++missed;
        }
    REQUIRE(missed == 0);
}

TEST_CASE("the smoke of a plume is drawn in the patch of the picture its grid can be in", "[rocket][smokevol]") {
    auto proj = glm::perspective(glm::radians(59.0f), 1720.0f / 700.0f, 0.05f, 20000.0f); proj[1][1] *= -1.0f;
    const glm::vec3 lo(1484, 104, 814), e = smokevol::extent_outer();
    auto rect = [&](glm::vec3 eye, glm::vec3 to) { return smokevol::picture_rect(proj * glm::lookAt(eye, to, glm::vec3(0, 1, 0)), lo, e, 1720, 700, 4); };
    // From far off a small patch, and every point of the grid in the picture is in it.
    const glm::vec3 eye(1180, 84, 824), to(1505, 100, 830);
    const auto r = rect(eye, to);
    REQUIRE(r.z > 40); REQUIRE(r.z < 400); REQUIRE(r.w > 20); REQUIRE(r.w < 200);
    const auto vp = proj * glm::lookAt(eye, to, glm::vec3(0, 1, 0));
    for (int i = 0; i < 1000; ++i) {
        const glm::vec3 p = lo + e * glm::vec3(float(i % 10), float((i / 10) % 10), float(i / 100)) / 9.0f;
        const glm::vec4 q = vp * glm::vec4(p, 1);
        const glm::vec2 px((q.x / q.w * 0.5f + 0.5f) * 1720.0f, (q.y / q.w * 0.5f + 0.5f) * 700.0f);
        REQUIRE(px.x >= float(r.x)); REQUIRE(px.x <= float(r.x + r.z));
        REQUIRE(px.y >= float(r.y)); REQUIRE(px.y <= float(r.y + r.w));
    }
    // Looked up at, it is in the upper half (the rows count down).
    const auto up = rect(glm::vec3(1180, 84, 824), glm::vec3(1505, 84, 824));
    REQUIRE(up.y + up.w < 350);
    // The eye in it or at it: everything. Past the picture's edge: nothing.
    REQUIRE(rect(lo + e * 0.5f, to) == glm::ivec4(0, 0, 1720, 700));
    const auto off = rect(eye, glm::vec3(1380, 84, 424));
    REQUIRE(off.z * off.w == 0);
}
