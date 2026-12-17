// Crashes round 5 (2026-12-14; src/engine/car_tilt.h): a struck car's pitch and roll. A blow under the tip settles back on
// its wheels with no energy put in; a harder one tips it on to its side and it stays; still turning fast at the side it goes
// on to its roof; pitch is held.
#include "engine/car_tilt_pose.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <cstdio>

using namespace vibe;

namespace {
float glm_deg(float r) { return r * 57.2957795f; }
// The roll after a sideways angular impulse `L` (N m s), stepped 4 s; the most it reached.
car_tilt::State roll_of(float L, float& most) {
    car_tilt::State s; car_tilt::Car c;
    car_tilt::impulse(s, c, 0.0f, L);
    most = 0.0f;
    for (int i = 0; i < 480; ++i) { car_tilt::step(s, c, 1.0f / 120.0f); most = std::max(most, std::abs(s.roll)); }
    return s;
}
}  // namespace

TEST_CASE("On either side of the tipping point gravity acts about the wheels on the ground", "[crash5]") {
    const car_tilt::Car c;
    for (float sign:{-1.f,1.f}) for (bool over:{false,true}) {
        car_tilt::State s;
        s.roll=sign*(car_tilt::tip_angle(c,true)+(over?.08f:-.08f));
        car_tilt::step(s,c,1.f/120);
        CHECK((sign*s.wr>0)==over);
        for (int i=0;i<720;++i) car_tilt::step(s,c,1.f/120);
        CHECK(s.lying==over);
        if (over) CHECK(sign*s.roll>1.5f);
        else CHECK(std::abs(s.roll)<.01f);
    }
}

TEST_CASE("A released crash partner keeps its last pose on a slope and a roof landing stays down", "[crash5]") {
    using namespace glm;
    const auto road=rotate(rotate(translate(mat4(1),vec3(73,5,-12)),.65f,vec3(0,1,0)),.18f,vec3(1,0,0));
    const auto expect_pose=[](mat4 a,mat4 b) {
        for (int i=0;i<4;++i) CHECK(distance(a[i],b[i])<.0001f);
    };
    for (float roll:{-.23f,.23f,-1.55f,1.56f,3.14159265f}) {
        const bool resting=std::abs(roll)>1.3f;
        const auto local=rotate(translate(mat4(1),vec3(0,resting?1.35f:.1f,0)),roll,vec3(0,0,1));
        car_tilt::Handoff h;
        const auto s=h.capture(road,road*local,mat3(road)*vec3(.5f,0,-.7f));
        CHECK(s.lying==resting);
        expect_pose(h.draw(mat4(1)),local);
        h.advance(.5f*h.duration);
        if (!resting) {
            CHECK(std::abs(s.wp-.5f)<.001f);
            CHECK(std::abs(s.wr+.7f)<.001f);
            CHECK(std::abs(h.draw(mat4(1))[3].y-.05f)<.001f);
        }
        h.advance(1.f);
        expect_pose(h.draw(mat4(1)),resting?local:mat4(1));
    }
}

TEST_CASE("crash5: a struck car rolls back on to its wheels, or over on to its side, or its roof", "[crash5]") {
    const car_tilt::Car c;
    const float I = car_tilt::inertia(c, true);
    // (the rate it needs to reach the tip angle from the lift angle by gravity's work: 0.5 I w2 = m g (r - h0), r the centre's
    //  distance from the wheel line)
    const float r = std::sqrt(c.half_track * c.half_track + c.com_h * c.com_h);
    const float w_tip = std::sqrt(2.0f * c.mass * car_tilt::kG * (r - (c.half_track * std::sin(car_tilt::kLift) + c.com_h * std::cos(car_tilt::kLift))) / I);
    std::printf("[crash5] tip angle %.0f deg, rate to tip from the lift ~%.2f rad/s, inertia %.0f kg m2\n", double(glm_deg(car_tilt::tip_angle(c, true))), double(w_tip), double(I));
    float most = 0.0f;
    const car_tilt::State a = roll_of(0.5f * I * 1.0f, most);      // (0.5 rad/s: a hard side blow at a door's height)
    std::printf("[crash5] 0.5 rad/s: at most %.1f deg, after 4 s %.2f deg, lying %d\n", double(glm_deg(most)), double(glm_deg(a.roll)), int(a.lying));
    CHECK(!a.lying);
    CHECK(std::abs(a.roll) < 0.01f);
    CHECK(most < 0.6f);
    // (the least roll rate given at once that lays it on its side, and on its roof)
    float side = -1.0f, roof = -1.0f;
    for (float w = 0.5f; w < 30.0f; w += 0.25f) {
        const car_tilt::State s = roll_of(I * w, most);
        if (side < 0.0f && s.lying) side = w;
        if (roof < 0.0f && s.lying && std::abs(s.roll) > 3.0f) { roof = w; break; }
        if (!s.lying) CHECK(std::abs(s.roll) < 0.01f);      // (not over: back on its wheels)
        if (s.lying) CHECK((std::abs(std::abs(s.roll) - 1.5708f) < 0.01f || std::abs(std::abs(s.roll) - 3.1416f) < 0.01f));
    }
    std::printf("[crash5] given at once, it lies on its side from %.2f rad/s, on its roof from %.2f rad/s\n", double(side), double(roof));
    CHECK(side > 1.0f);
    CHECK(roof > side);
}

TEST_CASE("crash5: pitch dips and settles, never past its stop", "[crash5]") {
    car_tilt::State s; const car_tilt::Car c;
    car_tilt::impulse(s, c, -car_tilt::inertia(c, false) * 3.0f, 0.0f);      // (nose down hard)
    float most = 0.0f;
    for (int i = 0; i < 600; ++i) { car_tilt::step(s, c, 1.0f / 120.0f); most = std::max(most, std::abs(s.pitch)); }
    std::printf("[crash5] pitch: at most %.1f deg, after 5 s %.2f\n", double(glm_deg(most)), double(glm_deg(s.pitch)));
    CHECK(most <= car_tilt::kPitchMax + 1e-4f);
    CHECK(car_tilt::settled(s));
}
