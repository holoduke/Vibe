// The traffic centre (src/npc/traffic_centre.h): a T junction with a main stream and a side stream.
#include <catch2/catch_test_macros.hpp>

#include "npc/traffic_centre.h"
#include "npc/vehicle_space.h"

using namespace vibe;
using npc::TcApproach;
using npc::TcJunction;
using npc::TrafficCentre;
using npc::VehicleSpace;
using npc::VSys;

namespace {
// The main road along +z through (0, 0), its stop line at z = -18; the side road along +x, its stop line at x = -11.
TrafficCentre centre() {
    TrafficCentre C;
    TcJunction J; J.name = "test"; J.centre = glm::vec2(0.0f);
    TcApproach m; m.name = "main"; m.stop = glm::vec2(0.0f, -18.0f); m.dir = glm::vec2(0.0f, 1.0f); m.phase = 0;
    TcApproach s; s.name = "side"; s.stop = glm::vec2(-11.0f, 0.0f); s.dir = glm::vec2(1.0f, 0.0f); s.phase = 1;
    J.app = { m, s };
    C.add(J);
    return C;
}
// yaw: forward (sin, -cos). Along +z: pi; along +x: pi / 2.
npc::VBox on_main(uint32_t i, float z, float v, uint8_t flags = 0) { return npc::vs_box(npc::vs_key(VSys::Commute, i), glm::vec3(0.0f, 0.0f, z), 3.14159265f, 2.35f, 1.0f, v, flags); }
npc::VBox on_side(uint32_t i, float x, float v) { return npc::vs_box(npc::vs_key(VSys::Commute, i), glm::vec3(x, 0.0f, 0.0f), 1.5707963f, 2.35f, 1.0f, v); }
void run(TrafficCentre& C, const VehicleSpace& V, float seconds) { for (float t = 0.0f; t < seconds; t += 0.1f) C.tick(0.1f, V); }
}  // namespace

TEST_CASE("nobody waits: the main stream rests on green", "[traffic_centre]") {
    TrafficCentre C = centre();
    VehicleSpace V;
    run(C, V, 120.0f);
    REQUIRE(C.light(0, 0) == 0);
    REQUIRE(C.light(0, 1) == 2);
}

TEST_CASE("a car on the side road gets green, and the main stream gets it back", "[traffic_centre]") {
    TrafficCentre C = centre();
    VehicleSpace V;
    V.put(on_side(1, -14.0f, 0.0f));
    run(C, V, 6.0f + 3.0f + 2.0f + 1.0f);      // (the least green, amber, all red)
    REQUIRE(C.light(0, 1) == 0);
    REQUIRE(C.light(0, 0) == 2);
    V.drop(npc::vs_key(VSys::Commute, 1));     // it drove off
    run(C, V, 20.0f);
    REQUIRE(C.light(0, 0) == 0);
}

TEST_CASE("a busy main stream cannot keep the side road waiting past its longest green", "[traffic_centre]") {
    TrafficCentre C = centre();
    VehicleSpace V;
    V.put(on_main(1, -30.0f, 12.0f));          // always somebody coming
    V.put(on_side(2, -14.0f, 0.0f));
    run(C, V, 20.0f + 3.0f + 2.0f + 1.0f);     // (the first green's longest: 20 s)
    REQUIRE(C.light(0, 1) == 0);
}

TEST_CASE("after a protected turn the side road that waited longest comes before the main road's new queue", "[traffic_centre]") {
    // phase 0 both ways of the main road, 1 the protected turn (the first way alone), 2 the side road
    TrafficCentre C;
    TcJunction J; J.name = "test"; J.centre = glm::vec2(0.0f); J.n_phase = 3;
    TcApproach a; a.name = "turning"; a.stop = glm::vec2(0.0f, -18.0f); a.dir = glm::vec2(0.0f, 1.0f); a.phase = 0; a.also = 2u; a.turn = 1;
    TcApproach b; b.name = "oncoming"; b.stop = glm::vec2(4.0f, 18.0f); b.dir = glm::vec2(0.0f, -1.0f); b.phase = 0;
    TcApproach s; s.name = "side"; s.stop = glm::vec2(-11.0f, 0.0f); s.dir = glm::vec2(1.0f, 0.0f); s.phase = 2;
    J.app = { a, b, s };
    C.add(J);
    VehicleSpace V;
    V.put(on_side(1, -14.0f, 0.0f));                                                  // waits from the start
    for (uint32_t i = 0; i < 4; ++i) V.put(on_main(10 + i, -20.5f - 6.0f * float(i), 0.0f));      // the first cannot turn: the lane stands at green
    for (uint32_t i = 0; i < 5; ++i) V.put(npc::vs_box(npc::vs_key(VSys::Commute, 20 + i), glm::vec3(4.0f, 0.0f, 20.5f + 6.0f * float(i)), 0.0f, 2.35f, 1.0f, 0.0f, 0));
    float t = 0.0f;
    while (t < 40.0f && C.light(0, 1) == 0) { C.tick(0.1f, V); t += 0.1f; }           // (until the oncoming way is stopped for the turn)
    REQUIRE(t < 40.0f);
    while (t < 90.0f && C.light(0, 2) != 0) { C.tick(0.1f, V); t += 0.1f; }
    INFO("the side road's green after " << t << " s");
    CHECK(t < 40.0f);
}

TEST_CASE("nobody gets green while a vehicle is in the middle", "[traffic_centre]") {
    TrafficCentre C = centre();
    VehicleSpace V;
    V.put(on_side(1, -14.0f, 0.0f));
    V.put(on_main(2, 0.0f, 0.0f));             // caught in the middle
    run(C, V, 6.0f + 3.0f + 2.0f + 5.0f);
    REQUIRE(C.light(0, 0) == 2);
    REQUIRE(C.light(0, 1) == 2);
    V.drop(npc::vs_key(VSys::Commute, 2));
    run(C, V, 1.0f);
    REQUIRE(C.light(0, 1) == 0);
}

TEST_CASE("nor while one has crossed his line and is not in the middle yet", "[traffic_centre]") {
    TrafficCentre C = centre();                // (the main road's line is 18 m before the centre)
    VehicleSpace V;
    V.put(on_side(1, -14.0f, 0.0f));
    const float over = C.junctions()[0].app[0].stop.y + 1.5f;      // (his nose 4 m over it)
    REQUIRE(-over > C.junctions()[0].box_r);
    V.put(on_main(2, over, 1.5f));             // over it on amber, slowly
    run(C, V, 6.0f + 3.0f + 2.0f + 5.0f);
    CHECK(C.light(0, 1) == 2);
    V.put(on_main(2, 30.0f, 8.0f));            // he is through
    run(C, V, 1.0f);
    CHECK(C.light(0, 1) == 0);
}

TEST_CASE("a stalled siren cannot lock the pedestrian phase out of the junction", "[traffic_centre][crossing]") {
    auto C=centre();
    VehicleSpace V;
    V.put(on_main(1,-22.f,0.f,npc::kVsSiren));
    C.ped(0,0,true,2u);
    run(C,V,1.f);
    REQUIRE(C.junctions()[0].app[0].siren);
    bool served=false;
    for (int i=0;i<350;++i) {
        C.tick(.1f,V);
        served |= C.light(0,1)==0;
    }
    CHECK(served);
    CHECK_FALSE(C.junctions()[0].app[0].siren);
    V.put(on_main(2,-80.f,15.f,npc::kVsSiren));
    C.tick(.1f,V);
    CHECK(C.junctions()[0].app[0].siren);
}

TEST_CASE("a siren gets green at once", "[traffic_centre]") {
    TrafficCentre C = centre();
    VehicleSpace V;
    V.put(on_side(1, -14.0f, 0.0f));
    run(C, V, 12.5f);
    REQUIRE(C.light(0, 1) == 0);               // the side road's green has just begun
    V.put(on_main(2, -120.0f, 20.0f, npc::kVsSiren));
    run(C, V, 3.0f + 3.0f + 2.0f + 0.5f);
    REQUIRE(C.light(0, 0) == 0);
}
