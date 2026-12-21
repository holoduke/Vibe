// THE TOW RULES (npc/tow_rule.h, 2026-12-09): which stuck NPC car is towed (the head of what stands, never the
// police), when a player's car left in a lane is towed (2 minutes with every player 150 m away), and a bay in the
// tow yard (the players' cars always find one; NPC cars leave two free).
#include <catch2/catch_test_macros.hpp>

#include "npc/tow_rule.h"
#include "npc/truck_recovery.h"

using namespace vibe;

TEST_CASE("Recovery measures travel instead of counting attempts to steer", "[recovery][tow]") {
    npc::recovery::Progress watch;
    for (int i=0;i<110;++i) watch.sample({100.f+float(i%7),2.f,30.f},1.f,true);
    CHECK(npc::recovery::stranded(watch.elapsed,0.f,false,false));
    CHECK_FALSE(npc::recovery::stranded(watch.elapsed,0.f,true,false));
    CHECK_FALSE(npc::recovery::stranded(400.f,1.f,false,false));
    CHECK_FALSE(npc::recovery::stranded(400.f,0.f,false,true));
    CHECK(npc::recovery::stranded(211.f,0.f,true,false));
    watch.sample({111.f,2.f,30.f},1.f,true);
    CHECK(watch.elapsed==1.f);
    watch.sample({111.f,2.f,30.f},1.f,false);
    CHECK(watch.elapsed==0.f);
}

TEST_CASE("One blocked intersection can recover while another clears", "[recovery][traffic]") {
    npc::Brain brain;
    auto& zones=brain.recovery_zones;
    REQUIRE(zones.claim({100,0,20},brain.steps()));
    CHECK_FALSE(zones.claim({99,0,19},brain.steps()));
    CHECK(zones.claim({170,0,20},brain.steps()));
    for (int i=0;i<149;++i) brain.begin_step();
    CHECK_FALSE(zones.claim({99,0,19},brain.steps()));
    brain.begin_step();
    CHECK(zones.claim({99,0,19},brain.steps()));
    brain.clear();
    CHECK(zones.claim({99,0,19},brain.steps()));
}

TEST_CASE("Wreck recovery respects other observers and a truck arriving to winch", "[recovery][tow]") {
    npc::Brain brain;
    npc::VehicleSpace space;
    npc::recovery::Progress watch;
    const glm::vec3 at(0,0,0);
    const auto key=npc::vs_key(npc::VSys::Works,100);
    auto step=[&](float dt){ return npc::recover_wreck(watch,dt,190.f,60.f,at,brain,&space); };
    brain.set_eyes({{0,0,125},{0,0,-135}},{{0,1},{0,1}});
    CHECK_FALSE(step(15.f));
    brain.set_eyes({{0,0,25}},{{0,1}});
    CHECK_FALSE(step(15.f));
    brain.set_eyes({{0,0,125}},{{0,1}});
    CHECK_FALSE(step(9.f));
    brain.set_eyes({{0,0,125}},{{0,-1}});
    CHECK_FALSE(step(1.f));
    brain.set_eyes({{0,0,125}},{{0,1}});
    CHECK_FALSE(step(9.f));
    space.put(npc::vs_box(key,{8,0,0},0.f,3.f,1.f));
    CHECK_FALSE(step(2.f));
    space.put(npc::vs_box(key,{8,0,0},0.f,3.f,1.f,0.f,npc::kVsParked));
    CHECK(step(1.f));
    CHECK_FALSE(step(1.f));
}

TEST_CASE("Recovery keeps active cases and bodies in view", "[recovery][ragdoll]") {
    using npc::recovery::retire_body;
    CHECK_FALSE(retire_body(500,100,20,true,true));
    CHECK_FALSE(retire_body(500,100,5,false,true));
    CHECK_FALSE(retire_body(500,25,30,false,true));
    CHECK_FALSE(retire_body(55,150,15,false,false));
    CHECK(retire_body(55,150,15,false,true));
    CHECK(retire_body(121,160,20,false,false));
    CHECK_FALSE(retire_body(121,60,20,false,false));
    CHECK(retire_body(241,60,20,false,false));
}

TEST_CASE("Repeated tow recoveries preserve the parked car clocks and start new clocks at zero", "[tow][drivex]") {
    std::vector<float> clocks(42,95.f);
    for (int pass=0;pass<250;++pass) {
        for (size_t cars=43;cars<=64;++cars) {
            const auto count=npc::prepare_tow_clocks(clocks,cars);
            REQUIRE(count==cars);
            REQUIRE(clocks.size()==count);
            CHECK(clocks[41]==95.f);
            CHECK(clocks[count-1]==0);
            clocks[count-1]=120;
        }
        REQUIRE(npc::prepare_tow_clocks(clocks,42)==42);
    }
}

TEST_CASE("Five-minute truck recovery counts failed manoeuvres and releases only stalled trips", "[tow]") {
    npc::TruckRecovery r;
    for (int i=0;i<299;++i) CHECK_FALSE(r.due({100.0f+float(i%2),50},1,true));
    CHECK(r.due({100,50},1,true));
    CHECK_FALSE(r.due({103,50},1,true));
    CHECK_FALSE(r.due({103,50},400,false));
    CHECK_FALSE(r.due({103,50},299,true));
    CHECK_FALSE(npc::truck_wreck_due(240,59));
    CHECK(npc::truck_wreck_due(240,60));
    CHECK(npc::truck_wreck_due(0,300));
    CHECK_FALSE(npc::truck_wreck_due(500,0));
}

TEST_CASE("tow: a stuck NPC car is towed only as the head of what stands, after four minutes", "[tow]") {
    npc::TowSeen s;
    s.stood = npc::kTowStuck - 1.0f;
    REQUIRE_FALSE(npc::tow_stuck(s));                 // not yet
    s.stood = npc::kTowStuck;
    REQUIRE(npc::tow_stuck(s));                       // the head, stuck four minutes
    { npc::TowSeen t = s; t.behind_queue = true; REQUIRE_FALSE(npc::tow_stuck(t)); }      // in the queue: the head goes first
    { npc::TowSeen t = s; t.behind_wreck = true; REQUIRE_FALSE(npc::tow_stuck(t)); }      // behind a wreck: that is towed
    { npc::TowSeen t = s; t.by_rule = true; REQUIRE_FALSE(npc::tow_stuck(t)); }           // a red light, a boom, giving way
    { npc::TowSeen t = s; t.in_lane = false; REQUIRE_FALSE(npc::tow_stuck(t)); }          // in a bay, an aisle
    { npc::TowSeen t = s; t.exempt = true; REQUIRE_FALSE(npc::tow_stuck(t)); }            // the police, a bus
}

TEST_CASE("tow: a player's car left in a lane - two minutes with everybody 150 m away", "[tow]") {
    float t = 0.0f;
    const float dt = 0.5f;
    // everybody far, in a lane, standing, empty: due after two minutes
    for (float s = 0.0f; s < npc::kTowLeft - 1.0f; s += dt) t = npc::tow_left_clock(t, dt, true, false, 0.0f, 400.0f);
    REQUIRE_FALSE(npc::tow_left_due(t));
    for (int i = 0; i < 4; ++i) t = npc::tow_left_clock(t, dt, true, false, 0.0f, 400.0f);
    REQUIRE(npc::tow_left_due(t));
    // a player comes within 150 m: the clock starts again
    REQUIRE(npc::tow_left_clock(t, dt, true, false, 0.0f, 120.0f) == 0.0f);
    REQUIRE(npc::tow_left_clock(t, dt, true, true, 0.0f, 400.0f) == 0.0f);      // somebody in it
    REQUIRE(npc::tow_left_clock(t, dt, false, false, 0.0f, 400.0f) == 0.0f);    // off the road: never
    REQUIRE(npc::tow_left_clock(t, dt, true, false, 3.0f, 400.0f) == 0.0f);     // it rolls
}

TEST_CASE("tow: the yard - players' cars always find a bay, NPC cars leave two free", "[tow]") {
    std::vector<bool> taken(6, false);
    REQUIRE(npc::tow_yard_bay(taken, false) == 0);
    taken[0] = taken[1] = taken[2] = true;
    REQUIRE(npc::tow_yard_bay(taken, false) == 3);     // three free: one more NPC car
    taken[3] = true;
    REQUIRE(npc::tow_yard_bay(taken, false) == -1);    // two free: kept for the players
    REQUIRE(npc::tow_yard_bay(taken, true) == 4);
    taken[4] = taken[5] = true;
    REQUIRE(npc::tow_yard_bay(taken, true) == -1);     // full: it stands at the gate
    taken[1] = false;                                  // a player fetched his car
    REQUIRE(npc::tow_yard_bay(taken, true) == 1);
}

TEST_CASE("tow: a place of the yard is free only when its outline touches nothing - no car is stood into another", "[tow]") {
    // the yard's bays are 3.2 m apart, a car in each faces -z (yaw pi)
    const glm::vec3 bay(0.0f, 0.0f, 7.0f);
    const float yaw = 3.14159f;
    std::vector<npc::VBox> there;
    REQUIRE(npc::tow_spot_free(bay, yaw, there));
    there.push_back(npc::vs_box(1u, glm::vec3(3.2f, 0.0f, 7.0f), yaw, 2.3f, 0.95f));       // a car in the next bay
    there.push_back(npc::vs_box(1u, glm::vec3(-3.2f, 0.0f, 7.0f), yaw, 2.3f, 0.95f));      // ... and the other one
    REQUIRE(npc::tow_spot_free(bay, yaw, there));
    // a car left across the aisle, its middle 3.5 m from the bay's (the old rule: 2 m between middles - "free")
    { auto t = there; t.push_back(npc::vs_box(1u, glm::vec3(0.5f, 0.0f, 3.5f), 1.5708f, 2.3f, 0.95f)); REQUIRE_FALSE(npc::tow_spot_free(bay, yaw, t)); }
    // somebody standing in the bay
    { auto t = there; t.push_back(npc::vs_box(2u, glm::vec3(0.4f, 0.0f, 8.5f), 0.0f, 0.35f, 0.35f)); REQUIRE_FALSE(npc::tow_spot_free(bay, yaw, t)); }
    // ... and beside the fence behind it, well clear
    { auto t = there; t.push_back(npc::vs_box(2u, glm::vec3(0.0f, 0.0f, 11.5f), 0.0f, 0.35f, 0.35f)); REQUIRE(npc::tow_spot_free(bay, yaw, t)); }
    // the gate's one place: the second car there finds it taken
    const glm::vec3 gate(0.0f, 0.0f, -6.0f);
    REQUIRE(npc::tow_spot_free(gate, yaw, there));
    there.push_back(npc::vs_box(1u, gate, yaw, 2.3f, 0.95f));
    REQUIRE_FALSE(npc::tow_spot_free(gate, yaw, there));
}

TEST_CASE("tow: a reported wreck near a player waits for the truck; far from everybody it goes - into a bay of the yard", "[tow]") {
    // a player within 400 m: not taken off the road by other means, however long ago it was reported ...
    REQUIRE_FALSE(npc::tow_may_clear(61.0f, 60.0f, true));
    REQUIRE_FALSE(npc::tow_may_clear(600.0f, 60.0f, true));
    // ... until no truck came for a quarter of an hour (nothing stands for ever)
    REQUIRE(npc::tow_may_clear(npc::kTowWaitMax + 1.0f, 60.0f, true));
    // far from every player: as before, after its minute - not earlier
    REQUIRE_FALSE(npc::tow_may_clear(59.0f, 60.0f, false));
    REQUIRE(npc::tow_may_clear(61.0f, 60.0f, false));
    // ... and then it stands in a bay of the yard: the first free one, two kept for the players; a full yard - scrap
    std::vector<bool> taken(8, false);
    taken[0] = true;
    REQUIRE(npc::tow_yard_bay(taken, false) == 1);
    REQUIRE(npc::tow_yard_bays(taken) == std::vector<int>{ 1, 2, 3, 4, 5 });      // (five more NPC cars; 6 and 7 stay free)
    for (int b = 1; b <= 5; ++b) taken[size_t(b)] = true;
    REQUIRE(npc::tow_yard_bay(taken, false) == -1);
    REQUIRE(npc::tow_yard_bays(taken).empty());
    // ... put there only while nobody is near the yard to see it appear
    REQUIRE_FALSE(npc::tow_yard_unseen(60.0f));
    REQUIRE(npc::tow_yard_unseen(300.0f));
}
