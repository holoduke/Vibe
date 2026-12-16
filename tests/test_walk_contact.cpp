#include "anim/sole_contact.h"
#include "anim/climb_contact.h"
#include "game/slope_contact.h"
#include "anim/walk_contact.h"
#include "anim/posture.h"
#include <catch2/catch_test_macros.hpp>

using vibe::anim::WalkContact;

TEST_CASE("Walking remains supported on steep faces and obstacle edges", "[movement]") {
    for (int fps : {30,60,120}) {
        WalkContact c;
        for (int frame=0; frame<fps*2; ++frame) {
            float y=3.f*frame/fps;
            // The uphill edge touches a 60-degree slope, the centre is
            // just above it and the drawn root trails behind the capsule.
            auto slope=[&](float x,float) { return y+1.73205f*(x-.3f); };
            REQUIRE(c.grounded(frame%17==0,false,3.f,1.f/fps,y,.27f,slope));
            auto edge=[&](float,float z) { return z<-.2f ? y : y-4.f; };
            REQUIRE(c.grounded(false,false,-2.f,1.f/fps,y,.27f,edge));
        }
    }
}

TEST_CASE("A seam is bridged but a drop releases contact until landing", "[movement]") {
    auto low=[](float,float){return -20.f;};
    auto floor=[](float,float){return 0.f;};
    for (int fps : {30,60,120}) {
        WalkContact c;
        float dt=1.f/fps;
        for (int i=0;i<fps/20;++i) REQUIRE(c.grounded(false,false,-1,dt,0,.27f,low));
        REQUIRE(c.grounded(false,false,0,dt,0,.27f,floor));
        int frames=0;
        while (frames<fps && c.grounded(false,false,-2,dt,0,.27f,low)) ++frames;
        CHECK(frames*dt<.0751f);
        CHECK((frames+1)*dt>=.075f);
        CHECK_FALSE(c.grounded(false,false,-6,dt,.1f,.27f,floor));
        CHECK(c.grounded(true,false,0,dt,0,.27f,floor));
        CHECK_FALSE(c.grounded(false,true,8.5f,dt,.05f,.27f,floor));
        CHECK_FALSE(c.grounded(false,false,-1,dt,.2f,.27f,floor));
        CHECK(c.grounded(true,false,0,dt,0,.27f,floor));
    }
}

TEST_CASE("Spine transitions apply a shared turn once across the chain", "[anim]") {
    const glm::quat rest(1,0,0,0);
    const auto turn=glm::angleAxis(.6f,glm::vec3(0,1,0));
    for (float w : {0.f,.25f,.5f,.75f,1.f}) {
        auto parent=glm::angleAxis(.15f,glm::vec3(1,0,0));
        for (int j=0;j<3;++j) {
            parent=parent*vibe::anim::blend_model_joint(rest,j==1 ? -turn : turn,parent,w);
            auto expected=glm::angleAxis(w*.6f,glm::vec3(0,1,0));
            REQUIRE(glm::abs(glm::dot(parent,expected))>.999999f);
        }
    }
}


TEST_CASE("Steep contact follows continuous ground and rejects cliffs and takeoff", "[movement]") {
    const auto normal=glm::normalize(glm::vec3(1.7f,1,0));
    const glm::vec3 a(0,.9f,0), b(.05f,.898f,0);
    auto slope=[](float x,float){return -1.7f*x;};
    REQUIRE(vibe::game::follows_slope(a,b,.9f,-.085f,normal,-.2f,slope));
    REQUIRE_FALSE(vibe::game::follows_slope(a,b,.9f,-.085f,normal,8.f,slope));
    REQUIRE_FALSE(vibe::game::follows_slope(a,b,.9f,-.085f,normal,-5.f,slope));
    REQUIRE_FALSE(vibe::game::follows_slope(a,b,.9f,-.8f,normal,-.2f,slope));
    REQUIRE_FALSE(vibe::game::follows_slope(a,b,.9f,-.085f,normal,-.2f,
        [](float,float){return -2.f;}));
}

TEST_CASE("diagonal support survives repeated gaps without hiding a jump", "[movement]") {
    for (int fps : {30, 60, 120}) {
        WalkContact c;
        auto edge = [](float x, float z) { return x < -.1f && z > .1f ? 3.f : -10.f; };
        for (int i = 0; i < fps; ++i)
            REQUIRE(c.grounded(false, false, -.2f, 1.f/fps, 3.f, .27f, edge));
        CHECK_FALSE(c.grounded(false, true, 6.f, 1.f/fps, 3.05f, .27f, edge));
        CHECK_FALSE(c.grounded(false, false, -2.f, 1.f/fps, 3.1f, .27f, edge));
    }
}

TEST_CASE("ankles follow continuous ramps but stay level over a stair edge", "[movement]") {
    using vibe::anim::sole_tilt;
    for (float direction : {-1.f, 1.f}) {
        for (float span : {.1f, .16f}) {
            float rise = direction * .19f;
            CHECK(sole_tilt(0.f, rise, span, .5f, [&]{ return rise * .5f; }) == direction * .5f);
            CHECK(sole_tilt(0.f, rise, span, .5f, [&]{ return rise; }) == 0.f);
            CHECK(sole_tilt(0.f, rise, span, .5f, []{ return 0.f; }) == 0.f);
            float rough = sole_tilt(0.f, rise, span, .5f, [&]{ return rise * .5f + .035f; });
            CHECK(direction * rough > 0.f);
            CHECK(direction * rough < .5f);
        }
    }
    int samples = 0;
    CHECK(sole_tilt(.01f, .02f, .16f, .5f, [&]{ ++samples; return 0.f; }) > 0.f);
    CHECK(samples == 0);
}

TEST_CASE("Climb grips stay on supported terrain within reach", "[movement][climb]") {
    for (float side : {-1.f,1.f}) {
        glm::vec3 shoulder(.2f*side,1.12f,-.5f);
        glm::vec3 p(.26f*side,0,-.94f);
        int reads=0;
        REQUIRE(vibe::anim::climb_grip(p,shoulder,.73f,[&](glm::vec3 v){++reads; return -v.z;}));
        CHECK(reads==3);
        CHECK(std::abs(p.y-1.005f)<.001f);
        // A spike directly under the palm, but no support across its width.
        auto ledge=[](glm::vec3 v) {
            return v.z<-.91f && std::abs(std::abs(v.x)-.26f)<.02f ? 1.15f : .91f;
        };
        REQUIRE(vibe::anim::climb_grip(p,shoulder,.73f,ledge));
        CHECK(p.z>-.91f);
        CHECK(std::abs(p.y-.975f)<.001f);
        CHECK_FALSE(vibe::anim::climb_grip(p,shoulder,.73f,[](glm::vec3){return 3.f;}));
        CHECK_FALSE(vibe::anim::climb_grip(p,shoulder,.73f,[](glm::vec3){return -2.f;}));
    }
}

TEST_CASE("A missing surface retains a reliable support sample for one tick only","[movement]") {
    WalkContact c;
    auto absent=[](float,float){ return std::numeric_limits<float>::quiet_NaN(); };
    REQUIRE(c.grounded(true,false,0,.016f,0,.27f,absent));
    CHECK(c.grounded(false,false,-.1f,.016f,0,.27f,absent));
    CHECK_FALSE(c.grounded(false,false,-.1f,.016f,0,.27f,absent));
    CHECK(c.grounded(true,false,0,.016f,0,.27f,absent));
    CHECK_FALSE(c.grounded(false,true,3,.016f,0,.27f,absent));
}
