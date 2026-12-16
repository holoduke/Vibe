// The HUD's set per view (engine/vk_engine/hud_mode.h): what each mode shows - since the 2026-12-07
// restyle also the wallet's amount (top right), which every playing view shows and the full-screen
// and rocket views hide.
#include <catch2/catch_test_macros.hpp>

#include "engine/vk_engine/hud_mode.h"
#include "engine/ar_focus.h"

using namespace vibe;

TEST_CASE("hud: the cash shows in every playing view, not over a map or the rocket's camera", "[hud]") {
    for (HudMode m : { HudMode::OnFoot, HudMode::Driving, HudMode::Riding, HudMode::Boarding }) CHECK(hud_set_for(m).cash);
    CHECK_FALSE(hud_set_for(HudMode::FullScreen).cash);
    CHECK_FALSE(hud_set_for(HudMode::RocketView).cash);
}

TEST_CASE("hud: the weapon bar only where a weapon can be in the hand", "[hud]") {
    CHECK(hud_set_for(HudMode::OnFoot).weapon);
    CHECK(hud_set_for(HudMode::Riding).weapon);
    CHECK_FALSE(hud_set_for(HudMode::Driving).weapon);
    CHECK_FALSE(hud_set_for(HudMode::Boarding).weapon);
    CHECK_FALSE(hud_set_for(HudMode::FullScreen).weapon);
    // (health and minimap stay at the wheel)
    CHECK(hud_set_for(HudMode::Driving).health);
    CHECK(hud_set_for(HudMode::Driving).minimap);
}

TEST_CASE("AR ranks centred candidates and bounds visibility queries", "[hud][ar]") {
    arhud::Scan scan{{},glm::mat4(1.f),1.78f};
    scan.consider({0,0,33},-1,1,0);
    scan.consider({.5f,0,4},1,-1,0);
    scan.consider({0,0,0},1,-1,0);
    REQUIRE(scan.count==0);
    for (int i=10;i>0;--i) scan.consider({0,0,float(i)},-1,i,0);
    REQUIRE(scan.count==6);
    for (int i=0;i<6;++i) CHECK(scan.targets[i].person==i+1);
    arhud::Scan close{{},glm::mat4(1.f),1.78f};
    close.consider({0,-.43f,2},1,-1,0);
    CHECK(close.count==1);
    glm::mat4 projection(1.f);
    projection[2].w=1.f;
    projection[3].w=0.f;
    arhud::Scan row{{},projection,1.78f};
    row.consider({0,0,6},1,-1,0);
    row.consider(row.car_point(glm::mat4(1.f),{.5f,-.5f,3},{.8f,.68f,1.5f}),2,-1,0);
    CHECK(row.targets[0].model==2);
    scan.vp[3].w=-1;
    scan.consider({0,0,.8f},1,-1,0);
    CHECK(scan.targets[0].person==1);
}

#include "engine/harbor_crane.h"
TEST_CASE("Port shuttles keep their loads attached and reset without jumping", "[place][harbor]") {
    using namespace harbor_crane;
    for (int n=0;n<3600;++n) {
        const float t=float(n);
        const auto lift=shuttle(Part::LiftA,t), cargo=shuttle(Part::PalletA,t);
        REQUIRE(lift.south==cargo.south);
        REQUIRE(cargo.south>=-50.f);
        REQUIRE(cargo.south<=0.f);
        if (cargo.south<0.f && cargo.south>-50.f) REQUIRE(cargo.up==.54f);
        const auto ship=shuttle(Part::Feeder,t);
        REQUIRE(ship.east>=0.f);
        REQUIRE(ship.east<=420.f);
        REQUIRE(std::abs(ship.east-shuttle(Part::Feeder,t+1).east)<5.5f);
    }
    REQUIRE(shuttle(Part::Feeder,150).east==0.f);
    REQUIRE(shuttle(Part::LiftB,0).south==0.f);
}
