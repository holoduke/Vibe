#include "engine/island_traffic.h"
#include "engine/airfield.h"
#include "engine/commute_lanes.h"
#include "engine/highway.h"
#include "engine/hotel_lanes.h"
#include "engine/log.h"
#include "engine/mall_park.h"
#include "engine/north_commute.h"
#include "engine/place_package.h"
#include "engine/place_traffic.h"
#include "engine/residential.h"
#include "engine/resource.h"
#include "engine/signal_plan.h"
#include "engine/terrain.h"
#include "engine/tower.h"
#include "engine/world_places.h"
#include "npc/beach_cars.h"
#include <chrono>
#include <cstdio>
#include <sstream>

namespace vibe {
std::vector<place_marks::Mark> place_marks_read(const char* uri, glm::vec3 base) {
    std::vector<place_marks::Mark> out;
    const std::string path = res::resolve(uri);
    if (path.empty()) return out;
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return out;
    std::string text; char buf[65536]; size_t n = 0;
    while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0) text.append(buf, n);
    std::fclose(f);
    return place_marks::parse(text, base);
}

// THE COMMUTERS' ROADS (npc/commute.h; npc.h CommuteSetup): the south highway's two lanes, the interchange's
// four ramps, the side road to the tower and its T junction, the tower's car park (its circulation, aisles,
// bays and the walk to the lobby - tools/tower/make_tower.py site()), the airfield's road to the coast road
// and its mouth, the service station's ways (the site's own paths). The course is the NPC world's road.
static npc::CommuteSetup commute_setup(float wl, bool with_station, bool with_shore) {
    npc::CommuteSetup S;
    S.residential_tower=true;
    int shore_home=-1, harbor_in=-1, harbor_out=-1;
    auto add = [&](const char* name, std::vector<glm::vec3> pts, float v, bool minor, bool attach, int rank = 0) {
        npc::CommuteLane L; L.name = name; L.pts = std::move(pts); L.v_max = v; L.minor = minor; L.attach = attach; L.rank = rank;
        S.lanes.push_back(std::move(L)); return int(S.lanes.size()) - 1;
    };
    float len = 0.0f, lo = 0.0f, hi = 0.0f, steep = 0.0f; int bl = -1;
    if (!highway::south_highway(len, lo, hi, steep, bl) || highway::tower_road_line() < 0) return S;
    const std::vector<glm::vec3>& B = highway::line_points(bl);
    const std::vector<glm::vec3> sb = cm_lane(B, 1.9f, false, highway::cross_fall(1.9f)), nb = cm_lane(B, 1.9f, true, highway::cross_fall(1.9f));
    // (past the hotel's junction the highway has two lanes each way: the northbound through lane swings out along them -
    //  engine/hotel_lanes.h. `sb`, `nb` are the plain lanes, for the junctions further along)
    const std::vector<glm::vec3>& T = highway::line_points(highway::tower_road_line());
    highway::Junction TJ;
    const hotel_junction::Lanes HL = signal_plan::mouth_of(highway::tower_road_line(), TJ) ? hotel_junction::lanes(B, T, TJ.j, glm::vec3(kTowerX, kTowerH, kTowerZ), kTowerH + 0.06f) : hotel_junction::Lanes{};
    if (!HL.ok) return S;
    std::vector<npc::CommuteSetup::Bay> late;      // (bays laid after saves were made: npc.h CommuteSetup::late_bays)
    add("south-sb", HL.south, 24.0f, false, false);
    add("south-nb", HL.north, 24.0f, false, false);
    // the ramps, each in the order it is driven (R4 and R3 have their points the other way: highway.h ramp_line)
    const char* rname[4] = { "R1", "R2", "R4", "R3" };
    for (int r = 0; r < 4; ++r) {
        const int li = highway::ramp_line(r);
        if (li < 0) continue;
        std::vector<glm::vec3> p = highway::line_points(li);
        if (r >= 2) std::reverse(p.begin(), p.end());
        add(rname[r], p, 15.0f, true, true);
    }
    // THE HOTEL'S JUNCTION (2026-12-27, engine/hotel_lanes.h): in from the north and from the south each in a lane of its own from
    // the highway to the gates, out to the north and to the south the same. Its lights decide who goes (signals.cpp): the turns give
    // way to nobody; past the junction the way out runs beside the through lane and joins it where its own lane ends.
    {
        const bool no_lights = std::getenv("VIBE_NO_SIGNALS") != nullptr;
        add("hotel-from-north", HL.in[0], 16.0f, false, true);
        add("hotel-from-south", HL.in[1], 16.0f, no_lights, true);
        add("hotel-to-north", HL.out[0], 16.0f, no_lights, true);
        add("hotel-to-south", HL.out[1], 16.0f, no_lights, true);
        add("hotel-merge-north", HL.merge[0], 22.0f, true, true);
        add("hotel-merge-south", HL.merge[1], 22.0f, true, true);
    }
    // THE CAR PARK (make_tower.py: Blender X east, Y north, from the plot's middle; game x = kTowerX + X, z = kTowerZ - Y)
    {
        const float yv = kTowerH + 0.06f;
        auto G = [&](float X, float Y) { return glm::vec3(kTowerX + X, yv, kTowerZ - Y); };
        auto G2 = [&](float X, float Y) { return glm::vec2(kTowerX + X, kTowerZ - Y); };
        const glm::vec2 kE(1.0f, 0.0f), kW(-1.0f, 0.0f), kN(0.0f, -1.0f), kS(0.0f, 1.0f);
        float AX[5]; for (int k = 0; k < 5; ++k) AX[k] = 13.5f + 15.5f * float(k) + 7.75f;
        // in through one of the four gates (hotel-in-1 .. 4: the two of a road lane are one choice, `bank`), each with its own
        // quarter turn into the east aisle; north up that aisle, west along the north end
        static const char* gin[hotel_junction::kGates] = { "hotel-in-1", "hotel-in-2", "hotel-in-3", "hotel-in-4" };
        static const char* gout[hotel_junction::kGates] = { "hotel-out-1", "hotel-out-2", "hotel-out-3", "hotel-out-4" };
        for (int g = 0; g < hotel_junction::kGates; ++g) {
            const int l = add(gin[g], HL.gate_in[size_t(g)], 5.0f, g > 0, true, g);
            S.lanes[size_t(l)].bank = 1 + hotel_junction::road_lane_of(g);
        }
        std::vector<glm::vec3> pin{ HL.aisle_in, G(100.0f, kTowerZ - HL.aisle_in.z + 2.0f) };
        pin.push_back(G(100.0f, 58.0f));
        cm_curve(pin, G2(93.0f, 67.0f), kW, yv);
        // (it ENDS where aisle-1 begins. A metre short of that it was bent to meet it - 1.6 m off its line past aisle-2, whose lane
        //  was then taken for one BESIDE it and laid as a slip lane: a diagonal over the first bays. 2026-12-27)
        for (float X = 90.0f; X > AX[0] + 7.0f; X -= 3.0f) pin.push_back(G(X, 67.0f));
        pin.push_back(G(AX[0] + 6.0f, 67.0f));
        add("park-in", pin, 4.5f, false, true);
        // down each aisle (it gives way where it runs into the way out)
        const int aisle0 = int(S.lanes.size());
        static const char* an[5] = { "aisle-1", "aisle-2", "aisle-3", "aisle-4", "aisle-5" };
        for (int k = 0; k < 5; ++k) {
            std::vector<glm::vec3> a; a.push_back(G(AX[k] + 6.0f, 67.0f)); a.push_back(G(AX[k] + 5.0f, 67.0f));
            cm_curve(a, G2(AX[k], 60.0f), kS, yv);
            for (float Y = 57.0f; Y > -60.0f; Y -= 3.0f) a.push_back(G(AX[k], Y));
            a.push_back(G(AX[k], -60.0f));
            cm_curve(a, G2(AX[k] + 6.0f, -67.0f), kE, yv);
            add(an[k], a, 4.0f, true, true);
        }
        // out: east along the south end, north up the east aisle, out at the gate (on to the lane out)
        // (it BEGINS where aisle-1 ends, AX[0] + 6 - it began a metre behind that: a car's place along its route can
        //  only go forward, so at that step back every car out of aisle-1 lost its route, stood, and the car park
        //  filled up behind it - 2026-12-01, the owner's "huge traffic jams")
        std::vector<glm::vec3> pout; pout.push_back(G(AX[0] + 6.0f, -67.0f)); pout.push_back(G(AX[0] + 8.0f, -67.0f));
        for (float X = AX[0] + 11.0f; X < 93.0f; X += 3.0f) pout.push_back(G(X, -67.0f));
        pout.push_back(G(93.0f, -67.0f));
        cm_curve(pout, G2(100.0f, -58.0f), kN, yv);
        pout.push_back(HL.aisle_out);
        add("park-out", pout, 4.5f, false, true);
        // (out: from the aisle to a gate of the way one goes - 1 and 2 to the north, 3 and 4 to the south - and on to the road)
        for (int g = 0; g < hotel_junction::kGates; ++g) {
            const int l = add(gout[g], HL.gate_out[size_t(g)], 5.0f, g % 2 != 0, true, g);
            S.lanes[size_t(l)].bank = 3 + hotel_junction::road_lane_of(g);
        }
        // the bays either side of each aisle, not by the walkway (|Y| < 4.5) nor where the aisles turn
        for (int k = 0; k < 5; ++k) {
            const float xr = 13.5f + 15.5f * float(k);
            for (int j = 0; j <= 50; ++j) {
                const float Y = -62.75f + 2.5f * float(j);
                if (std::abs(Y) < 4.5f || std::abs(Y) > 56.0f) continue;
                S.bays.push_back({ G(xr + 2.5f, Y), -1.5707963f, aisle0 + k });            // (row k's east side: nose west)
                S.bays.push_back({ G(xr + 15.5f - 2.5f, Y), 1.5707963f, aisle0 + k });     // (row k + 1's west side: nose east)
            }
        }
        // the walk: along the walkway (Y 0) to the lobby's door (X -29) and in
        for (float X = 100.0f; X > -29.0f; X -= 4.0f) S.walk.push_back(G(X, 0.0f) + glm::vec3(0.0f, X < 4.0f ? 0.14f : 0.0f, 0.0f));
        S.walk.push_back(G(-29.0f, 0.0f) + glm::vec3(0.0f, 0.16f, 0.0f));
        for (const auto& point:tower::kResidentWalk)
            S.walk.push_back(glm::vec3(kTowerX,kTowerH,kTowerZ)+point);
    }
    // THE AIRFIELD: its road from the base (x 1312) to the coast road (x 1534 at z -430), a lane each way, and
    // the mouth: out on a right turn (south), in on a left turn across the southbound lane (it gives way)
    {
        const std::vector<glm::vec3>& C = highway::line_points(0);
        int ci = 0; float cd = 1e30f;
        for (size_t i = 0; i < C.size(); ++i) { const float d = glm::distance(glm::vec2(C[i].x, C[i].z), glm::vec2(1534.0f, -430.0f)); if (d < cd) { cd = d; ci = int(i); } }
        if (cd < 40.0f && C.size() > 20) {
            // the course's two lanes here, 120 m either way of the mouth, in the order they are driven
            std::vector<glm::vec3> piece;
            for (int k = -30; k <= 30; ++k) piece.push_back(C[size_t((ci + k + int(C.size())) % int(C.size()))]);
            const bool line_south = piece.back().z > piece.front().z;
            const std::vector<glm::vec3> csb = cm_lane(piece, 1.9f, !line_south, highway::cross_fall(1.9f)), cnb = cm_lane(piece, 1.9f, line_south, highway::cross_fall(1.9f));
            auto lane_x = [&](float z, float side) {      // (the airfield's road: level with the ground)
                std::vector<glm::vec3> p;
                const float x0 = side > 0.0f ? 1322.0f : 1518.0f, x1 = side > 0.0f ? 1518.0f : 1322.0f, st = side > 0.0f ? 4.0f : -4.0f;      // (2026-12-07: the garage at x 1322, not 1312 by the taxiway - and only when the staff car park is full)
                for (float x = x0; side > 0.0f ? x <= x1 : x >= x1; x += st) p.push_back(glm::vec3(x, world_ground_height(x, z, wl, 9) + 0.04f, z));
                return p;
            };
            const std::vector<glm::vec3> eb = lane_x(-427.5f, 1.0f), wb = lane_x(-432.5f, -1.0f);
            const int l_out = add("base-out", eb, 11.0f, false, false), l_in = add("base-in", wb, 11.0f, false, false);
            float el = 0.0f; for (size_t i = 1; i < eb.size(); ++i) el += glm::distance(eb[i], eb[i - 1]);
            // (2026-12-07: traffic lights at the mouth - signals.cpp - decide who goes: the way out gives way to nobody;
            //  without them, VIBE_NO_SIGNALS, it gives way as before)
            const bool no_field = std::getenv("VIBE_NO_AIRFIELD") != nullptr;      // VIBE_NO_AIRFIELD=1: no airfield - no model, people or aircraft (the ground stays), no lights at its mouth
            const bool split = std::getenv("VIBE_AIRFIELD_LIGHTS_TOWER") == nullptr;      // (2026-12-07, the third round: split phases - signals.cpp; VIBE_AIRFIELD_LIGHTS_TOWER=1: the tower's two, the left turn in giving way to the southbound lane)
            const bool no_lights = std::getenv("VIBE_NO_SIGNALS") || std::getenv("VIBE_NO_AIRFIELD_SIGNALS") || no_field;      // VIBE_NO_AIRFIELD_SIGNALS=1: no traffic lights at the airfield's mouth (its turns give way, as before)
            add("base-mouth-out", cm_join(eb, el, csb, cm_u_near(csb, glm::vec2(1532.0f, -430.0f)) + 14.0f), 7.0f, no_lights, true);
            add("base-mouth-in", cm_join(cnb, cm_u_near(cnb, glm::vec2(1536.0f, -430.0f)) - 16.0f, wb, 0.0f), 7.0f, no_lights || !split, true);      // (the tower's phases: the left turn in goes with the oncoming traffic - it gives way)
            S.homes.push_back({ "airfield", l_out, l_in, 0.8f });
            // THE STAFF CAR PARK (2026-12-07, the owner: "on the airfield cars are driving to the airplanes. add a car park
            // where cars park and people walk to their offices or hangars"; engine/airfield.h kStaff*, the model's
            // make_airfield.py staff_car_park). Those who live at the airfield drove to the end of the road in - by the
            // taxiway, at the apron's corner - and stood there until nobody saw them. Now they turn off it into the car
            // park, park, and walk to the operations building, the tower or the hangar; their cars stand in the bays
            // while seen (npc/commute.cpp "HOME'S OWN CAR PARK"). When full, arrivals wait at their origin.
            // VIBE_NO_STAFF_PARK=1: as before.
            if (!std::getenv("VIBE_NO_STAFF_PARK")) {
                const float yv = airfield::kLevel + airfield::kPaveTop + 0.02f;
                auto G = [&](float X, float Y) { return glm::vec3(airfield::kOriginX + X, yv, airfield::kOriginZ - Y); };
                auto G2 = [&](float X, float Y) { return glm::vec2(airfield::kOriginX + X, airfield::kOriginZ - Y); };
                const float AY = airfield::kStaffAisleY, XI = airfield::kStaffInX, XO = airfield::kStaffOutX;
                const float sg = XO > XI ? 1.0f : -1.0f;      // (the aisle's way along X: west, from the way in at the east end)
                std::vector<glm::vec3> a;      // in at XI, north, along the aisle, south at XO
                for (float Y = -11.0f; Y < AY - 5.0f; Y += 3.0f) a.push_back(G(XI, Y));
                a.push_back(G(XI, AY - 5.0f));
                cm_curve(a, G2(XI + sg * 5.0f, AY), glm::vec2(sg, 0.0f), yv);
                for (float X = XI + sg * 8.0f; sg * (XO - 5.0f * sg - X) > 0.0f; X += sg * 3.0f) a.push_back(G(X, AY));
                a.push_back(G(XO - sg * 5.0f, AY));
                cm_curve(a, G2(XO, AY - 5.0f), glm::vec2(0.0f, 1.0f), yv);
                for (float Y = AY - 8.0f; Y > -11.0f; Y -= 3.0f) a.push_back(G(XO, Y));
                a.push_back(G(XO, -11.0f));
                const int l_aisle = add("staff-park", a, 4.0f, false, true);
                add("staff-in", cm_join(wb, cm_u_near(wb, G2(XI + 9.0f, -17.5f)), a, 0.0f), 5.0f, false, true);      // (a right turn off the lane in)
                float al = 0.0f; for (size_t i = 1; i < a.size(); ++i) al += glm::distance(a[i], a[i - 1]);
                add("staff-out", cm_join(a, al, eb, cm_u_near(eb, G2(XO + 10.0f, -22.5f))), 5.0f, true, true);       // (a left turn across it: gives way)
                // the walks: from the aisle to the operations building's lobby, to the tower's door, to the hangar
                const int w0 = int(S.walks.size());
                // (FOOTPATHS behind the north row, 1.2 m past the cars' noses - a driver walks from his door straight to the path
                //  and along it, never along the aisle: npc/commute.cpp; who parks in the south row crosses the aisle square to it)
                const float FY = AY + airfield::kStaffRow + 3.6f;
                auto path = [&](float x0, float x1) { std::vector<glm::vec3> p; const float st = x1 > x0 ? 2.0f : -2.0f; for (float X = x0; st > 0.0f ? X < x1 : X > x1; X += st) p.push_back(G(X, FY)); p.push_back(G(x1, FY)); return p; };
                std::vector<glm::vec3> w_ops = path(136.0f, airfield::kStaffWalkX), w_tower = path(170.0f, 136.0f), w_hangar = path(156.0f, 132.0f);
                for (const glm::vec3 p : { G(airfield::kStaffWalkX, 24.0f), G(190.0f, 33.0f), G(190.0f, 39.0f), G(190.0f, 44.5f) + glm::vec3(0.0f, 0.2f, 0.0f) }) w_ops.push_back(p);
                for (const glm::vec3 p : { G(125.5f, 25.5f), G(123.0f, 27.5f), G(123.0f, 29.5f) + glm::vec3(0.0f, 0.15f, 0.0f) }) w_tower.push_back(p);
                for (const glm::vec3 p : { G(118.0f, FY), G(104.0f, 22.0f), G(95.0f, 30.0f), G(95.0f, 100.0f), G(0.0f, 100.0f), G(0.0f, 119.0f), G(0.0f, 127.0f) }) w_hangar.push_back(p);
                S.walks.push_back(w_ops); S.walks.push_back(w_tower); S.walks.push_back(w_hangar);
                const int home = int(S.homes.size()) - 1;
                int nb = 0;
                for (int k = 0; k < airfield::kStaffBays; ++k) {
                    const float X = airfield::kStaffBay0 + airfield::kStaffPitch * float(k);
                    const int walk = X > 166.0f ? w0 : X > 152.0f ? w0 + 1 : w0 + 2;
                    if (std::abs(X - airfield::kStaffWalkX) >= 2.0f) { S.bays.push_back({ G(X, AY + airfield::kStaffRow), 0.0f, l_aisle, home, walk }); ++nb; }      // (nose north)
                    S.bays.push_back({ G(X, AY - airfield::kStaffRow), 3.14159265f, l_aisle, home, walk }); ++nb;                                                  // (nose south)
                }
                // THE STAFF LANE (2026-12-07, the third round of "the entrance to the airfield is causing major traffic
                // jams"; engine/airfield.h kStaffLane*, make_airfield.py staff_lane, its boom: places/gates.cpp). Those who
                // live here leave the lane in over the taper before the scanner, wait at their own booth for the badge
                // check and drive on over the forecourt straight into the aisle of their car park; for the garage (a full
                // car park) a merge back onto the lane in, past the booths. The scanner's lane stays for everybody else.
                // The lane in is driven at 8 m/s (it was 11): the base's road; and so the planner (by time) sends every
                // commuter by the staff lane - the commuters are all people who live here.
                if (!std::getenv("VIBE_NO_STAFF_LANE")) {
                    const float zs = airfield::kStaffLaneZ;
                    auto gp = [&](float x, float z) { return glm::vec3(x, world_ground_height(x, z, wl, 9) + 0.04f, z); };
                    std::vector<glm::vec3> sl;
                    sl.push_back(gp(airfield::kStaffTaper1X + 8.0f, -432.5f));
                    sl.push_back(gp(airfield::kStaffTaper1X + 4.0f, -432.5f));
                    cm_curve(sl, glm::vec2(airfield::kStaffTaper0X, zs), glm::vec2(-1.0f, 0.0f), gp(0.5f * (airfield::kStaffTaper0X + airfield::kStaffTaper1X), zs).y);
                    for (float x = airfield::kStaffTaper0X - 4.0f; x > 1420.5f; x -= 4.0f) sl.push_back(x < 1440.0f ? glm::vec3(x, yv, zs) : gp(x, zs));
                    sl.push_back(glm::vec3(1420.0f, yv, zs));
                    cm_curve(sl, G2(XI, 0.0f), glm::vec2(0.0f, -1.0f), yv);      // (into the aisle's way in, 11 m along it)
                    sl.push_back(G(XI, 3.0f));
                    S.lanes[size_t(l_in)].v_max = 8.0f;
                    add("staff-lane", sl, 10.0f, true, true);
                    add("staff-lane-out", cm_join(sl, cm_u_near(sl, glm::vec2(1432.0f, zs)), wb, cm_u_near(wb, glm::vec2(1398.0f, -432.5f))), 8.0f, true, true);
                }
                log::infof("[commute] the airfield's staff car park: %d bays, the aisle %zu points", nb, a.size());
            }
        }
    }
    // THE SHOPPING CENTRE (2026-12-10, the owner: "the entrance to the shopping mall must be much more serious, also
    // from the other side"; the roads: assets/places/mall/mall.roads - since 2026-12-11 (agent "mall4": the centre moved
    // 50 m south and turned to face south) mall/main off the SOUTH HIGHWAY at the road works depot's crossroads, mall/west
    // off the coast road; the car park: engine/mall_park.h, whose layout lies turned half round in the plot: to_plot). A lane each way on both roads, the four turns at each mouth
    // (the left turn in gives way to the oncoming lane - the lights give it a phase of its own when it holds its lane:
    // places/signals.cpp; the ways out give way to nobody with lights), the ring road one way round, and each half
    // aisle's lane in and lane out. Which entrance a car takes is the planner's: the quicker way from where it is.
    // VIBE_NO_MALL_TRAFFIC=1: nobody drives to the shopping centre (its roads and car park as before: empty of traffic).
    if (!std::getenv("VIBE_NO_MALL_TRAFFIC") && !std::getenv("VIBE_NO_PLACE_PACKAGES") && !place_package::hook_names(std::getenv("VIBE_NO_PLACE"), "mall")) {
        const glm::vec3 O = places::home().origin("mall", glm::vec3(0.0f));
        const std::vector<glm::vec3>* Mp = highway::road_points("mall/main");
        const std::vector<glm::vec3>* Ep = highway::road_points("mall/west");
        const std::vector<place_marks::Mark> marks = place_marks_read("pkg:mall/mall.col", O);
        if (O != glm::vec3(0.0f) && Mp && Ep && Mp->size() >= 6 && Ep->size() >= 6) {
            namespace mp = mall_park;
            const float yv = O.y + mp::kTop + 0.02f;
            // (G, G2, P: a point of the layout - mall_park.h's numbers - in the world; kE .. kS: the layout's ways in the world)
            auto G = [&](float x, float z) { return glm::vec3(O.x + mp::to_plot(x), yv, O.z + mp::to_plot(z)); };
            auto G2 = [&](float x, float z) { return glm::vec2(O.x + mp::to_plot(x), O.z + mp::to_plot(z)); };
            auto xz2 = [](glm::vec3 p) { return glm::vec2(p.x, p.z); };
            const glm::vec2 kE(mp::kTurn, 0.0f), kW(-mp::kTurn, 0.0f), kN(0.0f, -mp::kTurn), kS(0.0f, mp::kTurn);
            auto plen = [](const std::vector<glm::vec3>& p) { float l = 0.0f; for (size_t i = 1; i < p.size(); ++i) l += glm::distance(p[i], p[i - 1]); return l; };
            // a road from the public road to the plot: its points in that order, cut `cut` m outside the plot's edge
            auto road_in = [&](const std::vector<glm::vec3>& R, float cut) {
                std::vector<glm::vec3> p = R;
                auto inside = [&](glm::vec3 q, float m) { return std::abs(q.x - O.x) < 78.0f + m && std::abs(q.z - O.z) < 81.0f + m; };
                if (inside(p.front(), 1.0f)) std::reverse(p.begin(), p.end());
                while (p.size() > 4 && inside(p.back(), cut)) p.pop_back();
                return p;
            };
            auto lane_off = [&](const std::vector<glm::vec3>& R, const char* name, float fallback) {      // (the lanes' distance from the middle: where the stop line is marked)
                const place_marks::Mark* m = place_marks::find(marks, "stopline", name);
                if (!m) return fallback;
                float bd = 1e9f; for (const glm::vec3& q : R) bd = std::min(bd, glm::distance(xz2(q), xz2(m->p)));
                return bd > 0.8f && bd < 4.0f ? bd : fallback;
            };
            const bool lights = !std::getenv("VIBE_NO_SIGNALS") && !std::getenv("VIBE_NO_MALL_SIGNALS");
            // the turns at a mouth: `near` is the public road's lane on the side the road leaves it, `far` the other
            auto mouth = [&](const char* nm, const std::vector<glm::vec3>& near_l, const std::vector<glm::vec3>& far_l, const std::vector<glm::vec3>& in, const std::vector<glm::vec3>& out, glm::vec2 j, bool lights, bool corner = false) {
                const std::string n(nm);
                CmMouth mt = cm_mouth_turns(near_l, far_l, in, out, j, corner);      // (engine/commute_lanes.h)
                add((n + "-right-in").c_str(), std::move(mt.right_in), 6.5f, false, true);
                add((n + "-left-in").c_str(), std::move(mt.left_in), 6.0f, true, true);       // (across the oncoming lane: it gives way)
                // (2026-12-12: the ways out rank 1, 2 - where two turns of the mouth cross, who leaves the public road goes first, then
                //  the right turn out, the left turn out last. All three of rank 0, the left turns in and out each waited for the
                //  other for good at Shoreside's mouth: npc.h CommuteLane::rank, tests/test_npc.cpp "[mouth]")
                add((n + "-right-out").c_str(), std::move(mt.right_out), 6.5f, !lights, true, 1);
                add((n + "-left-out").c_str(), std::move(mt.left_out), 6.0f, !lights, true, 2);
            };
            // THE MAIN ROAD off the south highway (the layout's main gate), the WEST ROAD off the coast road (the layout's east gate)
            const std::vector<glm::vec3> M = road_in(*Mp, 2.0f), E = road_in(*Ep, 2.0f);
            const float om = lane_off(M, "main", 2.7f), oe = lane_off(E, "west", 1.75f);
            const std::vector<glm::vec3> m_in = cm_lane(M, om, false, 0.03f), m_out = cm_lane(M, om, true, 0.03f);
            const std::vector<glm::vec3> e_in = cm_lane(E, oe, false, 0.03f), e_out = cm_lane(E, oe, true, 0.03f);
            add("mall-main-in", m_in, 9.0f, false, false); add("mall-main-out", m_out, 9.0f, false, false);
            add("mall-west-in", e_in, 8.0f, false, false); add("mall-west-out", e_out, 8.0f, false, false);
            {
                const std::vector<glm::vec3>& C = highway::line_points(0);
                int ci = 0; float cd = 1e30f;
                for (size_t i = 0; i < C.size(); ++i) { const float d = glm::distance(xz2(C[i]), xz2(E.front())); if (d < cd) { cd = d; ci = int(i); } }
                if (cd < 40.0f && C.size() > 80) {
                    std::vector<glm::vec3> piece;
                    for (int k = -30; k <= 30; ++k) piece.push_back(C[size_t((ci + k + int(C.size())) % int(C.size()))]);
                    const std::vector<glm::vec3> a = cm_lane(piece, 1.9f, false, highway::cross_fall(1.9f)), b = cm_lane(piece, 1.9f, true, highway::cross_fall(1.9f));
                    const glm::vec2 q = xz2(E[std::min<size_t>(3, E.size() - 1)]);
                    auto dmin = [&](const std::vector<glm::vec3>& L) { float d = 1e9f; for (const glm::vec3& p : L) d = std::min(d, glm::distance(xz2(p), q)); return d; };
                    const bool a_near = dmin(a) < dmin(b);
                    mouth("mall-west", a_near ? a : b, a_near ? b : a, e_in, e_out, xz2(E.front()), lights);
                }
                const glm::vec2 q = xz2(M[std::min<size_t>(3, M.size() - 1)]);
                auto dmin = [&](const std::vector<glm::vec3>& L) { float d = 1e9f; for (const glm::vec3& p : L) d = std::min(d, glm::distance(xz2(p), q)); return d; };
                const bool sb_near = dmin(sb) < dmin(nb);
                mouth("mall-main", sb_near ? sb : nb, sb_near ? nb : sb, m_in, m_out, xz2(M.front()), lights);
                // (LIGHTS THERE SINCE 2026-12-26, the owner: "fix rush hour": signals.cpp. VIBE_NO_SHORE_SIGNALS=1: its turns give way as before.)
                // SHORESIDE, A THIRD HOME (the owner: "also from the other side (direction residential town)"): some of the
                // commuters live in the quarter 900 m down the south highway. They leave by its road (a lane each way, the turns
                // at its mouth give way - no lights there) for the tower, or north for the shopping centre, which they enter by
                // its main road at the crossroads (a left turn across the southbound lane - its protected turn: signals.cpp). Home is the road's end at the quarter's gate. VIBE_NO_SHORE_COMMUTE=1: nobody lives there.
                if (with_shore && !std::getenv("VIBE_NO_SHORE_COMMUTE") && !std::getenv("VIBE_NO_SHORESIDE") && highway::shoreside_road_line() >= 0) {
                    const std::vector<glm::vec3>& SR = highway::line_points(highway::shoreside_road_line());      // (from the highway to the gate)
                    if (SR.size() >= 12) {
                        const std::vector<glm::vec3> s_in = cm_lane(SR, 1.5f, false, 0.03f), s_out = cm_lane(SR, 1.5f, true, 0.03f);
                        const int l_in = add("shore-in", s_in, 9.0f, false, false), l_out = add("shore-out", s_out, 9.0f, false, false);
                        const glm::vec2 sq = xz2(SR[3]);
                        auto sdmin = [&](const std::vector<glm::vec3>& L) { float d = 1e9f; for (const glm::vec3& p : L) d = std::min(d, glm::distance(xz2(p), sq)); return d; };
                        const bool s_near = sdmin(sb) < sdmin(nb);
                        mouth("shore", s_near ? sb : nb, s_near ? nb : sb, s_in, s_out, xz2(SR.front()), !std::getenv("VIBE_NO_SIGNALS") && !std::getenv("VIBE_NO_SHORE_SIGNALS"), true);      // (cornered turns: they stay on the mouth's paving)
                        shore_home=int(S.homes.size());
                        S.homes.push_back({ "shoreside", l_out, l_in, 0.3f });
                    }
                }
                // THE HARBOUR, A HOME TO THE SOUTH (2026-12-27: all of them came to the hotel from the north, and its junction has lanes
                // for both ways): some come from the quay, 400 m down the south highway. Home is the end of the harbour's road.
                if (const std::vector<glm::vec3>* HR = highway::road_points("harbor/access"); HR && HR->size() >= 12) {
                    const std::vector<glm::vec3> h_in = cm_lane(*HR, 1.75f, false, 0.03f), h_out = cm_lane(*HR, 1.75f, true, 0.03f);
                    harbor_in = add("harbor-in", h_in, 11.0f, false, false); harbor_out = add("harbor-out", h_out, 11.0f, false, false);
                    const glm::vec2 hq = xz2((*HR)[3]);
                    auto hdmin = [&](const std::vector<glm::vec3>& L) { float d = 1e9f; for (const glm::vec3& p : L) d = std::min(d, glm::distance(xz2(p), hq)); return d; };
                    const bool s_near = hdmin(sb) < hdmin(nb);
                    mouth("harbor", s_near ? sb : nb, s_near ? nb : sb, h_in, h_out, xz2(HR->front()), false, true);
                }
            }
            // THE RING ROAD, one way: west along the north leg, south down the west leg, east before the front, north up the east leg
            const float RN = mp::kRingN, RX = mp::kRingX, FZ = mp::kFrontZ;
            std::vector<glm::vec3> rw, re;
            for (float x = 68.0f; x > -70.0f; x -= 4.0f) rw.push_back(G(x, RN));
            rw.push_back(G(-70.0f, RN));
            cm_curve(rw, G2(-RX, RN + 4.75f), kS, yv);
            for (float z = RN + 8.0f; z < -16.6f; z += 4.0f) rw.push_back(G(-RX, z));
            rw.push_back(G(-RX, -16.5f));
            cm_curve(rw, G2(-69.0f, FZ), kE, yv);
            for (float x = -65.0f; x < 0.0f; x += 4.0f) rw.push_back(G(x, FZ));
            rw.push_back(G(0.0f, FZ));
            re.push_back(G(0.0f, FZ));
            for (float x = 4.0f; x < 69.0f; x += 4.0f) re.push_back(G(x, FZ));
            re.push_back(G(69.0f, FZ));
            cm_curve(re, G2(RX, -16.5f), kN, yv);
            for (float z = -20.0f; z > RN + 4.75f; z -= 4.0f) re.push_back(G(RX, z));
            re.push_back(G(RX, RN + 4.75f));
            cm_curve(re, G2(68.0f, RN), kW, yv);
            const int l_rw = add("mall-ring-west", rw, 5.0f, false, true), l_re = add("mall-ring-east", re, 5.0f, false, true);
            (void)l_rw; (void)l_re;
            // the gates: in from each road onto the ring (giving way to who is on it), out from the ring onto each road
            {
                std::vector<glm::vec3> gi{ m_in[m_in.size() - 2], m_in.back() };
                cm_curve(gi, G2(-69.5f, RN), kW, yv);
                add("mall-gate-main-in", gi, 4.0f, true, true);
                std::vector<glm::vec3> go{ G(-44.0f, RN), G(-47.0f, RN) };
                cm_curve(go, xz2(m_out.front()), glm::normalize(xz2(m_out[1]) - xz2(m_out[0])), yv);
                add("mall-gate-main-out", go, 4.0f, false, true);
                std::vector<glm::vec3> ei{ e_in[e_in.size() - 2], e_in.back() };
                // (2026-12-11, agent "mall5": the gate lies beyond the front road - mall_park.h kWestGateZ. The way in turns onto
                //  the leg BEFORE aisle e3's way in, runs down it beside the ring's own line and merges with the ring past e3's
                //  mouth; `mall-gate-west-e3` is its own turn into aisle e3 - the ring's turn into it begins where the ring's
                //  corner ends, so the two cannot share it. With it all three aisles of this half lie ahead of the gate.)
                cm_curve(ei, G2(mp::kWestInX, mp::kWestInJoinZ), kN, yv);
                for (float z = mp::kWestInJoinZ - 2.0f; z > -19.9f; z -= 2.0f) ei.push_back(G(mp::kWestInX, z));
                ei.push_back(G(mp::kWestInX, -20.0f));
                cm_curve(ei, G2(RX, -27.0f), kN, yv);      // (it ends ON the ring's line: a lane's end off another lane is blended onto it from its middle on)
                add("mall-gate-west-in", ei, 4.0f, true, true);
                const float z3 = mp::kAisleZ[2] + mp::kLaneOff;
                std::vector<glm::vec3> e3{ G(mp::kWestInX, mp::kWestInJoinZ - 2.5f), G(mp::kWestInX, mp::kWestInJoinZ - 4.5f) };
                cm_curve(e3, G2(70.3f, z3), kW, yv);
                e3.push_back(G(67.5f, z3)); e3.push_back(G(64.5f, z3));
                add("mall-gate-west-e3", e3, 3.5f, true, true);
                // (off the front road round the plaza's end, up the leg's inner side and out: the gate lies beyond the front road)
                std::vector<glm::vec3> eo{ G(57.0f, FZ), G(60.0f, FZ), G(66.0f, FZ) };
                cm_curve(eo, G2(mp::kWestOutX, FZ + 5.6f), kS, yv);
                eo.push_back(G(mp::kWestOutX, mp::kWestGateZ + 1.75f - 6.4f));
                cm_curve(eo, xz2(e_out.front()), glm::normalize(xz2(e_out[1]) - xz2(e_out[0])), yv);
                add("mall-gate-west-out", eo, 4.5f, false, true);
            }
            // the half aisles: a lane in and a lane out each, through the outer end's opening between two blocks' kerbed caps (the third
            // round; until then over an island across the aisle). The curves keep 1.85 m between a car's middle and the caps' kerbs.
            int a_in[2][3], a_out[2][3];
            for (int h = 0; h < 2; ++h) for (int k = 0; k < 3; ++k) {
                const float zk = mp::kAisleZ[k], sx = h == 0 ? -1.0f : 1.0f, lo = mp::kLaneOff;
                // (west half: in along its north side from the leg driven south; east half: in along its south side from the leg driven north)
                const float zi = zk + (h == 0 ? -lo : lo), zo = zk + (h == 0 ? lo : -lo), zs = h == 0 ? -8.0f : 8.0f;
                std::vector<glm::vec3> in{ G(sx * RX, zk + zs - (h == 0 ? 2.0f : -2.0f)), G(sx * RX, zk + zs) };
                // (the turn is over before the first bay, x 69.5: a curve that ran on to 67.5 swept the outermost bay - a parked car there held every car that came)
                cm_curve(in, G2(sx * 70.3f, zi), glm::vec2(mp::to_plot(-sx), 0.0f), yv);      // (2026-12-11, agent "jx": the way IN along the layout's x, carried to the plot as the points are - it was the world's (-sx, 0), which since the layout lies turned half round pointed back out of the aisle: the curve ended in a hook)
                for (float x = 67.5f; x > 6.0f; x -= 3.0f) in.push_back(G(sx * x, zi));
                in.push_back(G(sx * 5.8f, zi));
                std::vector<glm::vec3> out;
                for (float x = 6.5f; x < 70.0f; x += 3.0f) out.push_back(G(sx * x, zo));
                out.push_back(G(sx * 70.3f, zo));
                cm_curve(out, G2(sx * RX, zk - zs), h == 0 ? kS : kN, yv);
                static const char* nin[2][3] = { { "mall-aisle-w1-in", "mall-aisle-w2-in", "mall-aisle-w3-in" }, { "mall-aisle-e1-in", "mall-aisle-e2-in", "mall-aisle-e3-in" } };
                static const char* nout[2][3] = { { "mall-aisle-w1-out", "mall-aisle-w2-out", "mall-aisle-w3-out" }, { "mall-aisle-e1-out", "mall-aisle-e2-out", "mall-aisle-e3-out" } };
                a_in[h][k] = add(nin[h][k], in, 3.5f, false, true);
                a_out[h][k] = add(nout[h][k], out, 3.5f, true, true);
            }
            // the walks to the doors: the west half's along the marked walkway (its zebras over every aisle and the road
            // before the front), the east half's down the middle lane to the crossing before the doors
            const int w_west = int(S.walks.size());
            {
                auto P = [&](float x, float z) { return glm::vec3(O.x + mp::to_plot(x), O.y + (z > -7.0f ? mp::kPlaza : mp::kTop) + 0.02f, O.z + mp::to_plot(z)); };
                std::vector<glm::vec3> ww, we;
                for (float z = -72.0f; z < -4.5f; z += 2.0f) ww.push_back(P(mp::kWalkX, z));
                for (float x = mp::kWalkX + 2.0f; x < -4.0f; x += 4.0f) ww.push_back(P(x, -3.5f));
                for (float z = -72.0f; z < -15.0f; z += 2.0f) we.push_back(P(2.0f, z));
                we.push_back(P(0.6f, -13.0f)); we.push_back(P(0.0f, -10.5f)); we.push_back(P(0.0f, -7.0f));
                for (std::vector<glm::vec3>* w : { &ww, &we }) { w->push_back(P(0.0f, -1.0f)); w->push_back(P(0.0f, 4.0f)); w->push_back(P(0.0f, 9.5f)); }
                S.walks.push_back(ww); S.walks.push_back(we);
            }
            int nbay = 0;
            if (const std::string col = res::resolve("pkg:mall/mall.col"); !col.empty())
                if (FILE* f = std::fopen(col.c_str(), "r")) {
                    char line[256];
                    while (std::fgets(line, sizeof(line), f)) {
                        glm::vec3 p; float yaw = 0.0f;
                        if (std::sscanf(line, "bay %f %f %f %f", &p.x, &p.y, &p.z, &yaw) != 4) continue;
                        p.x = mp::from_plot(p.x); p.z = mp::from_plot(p.z);      // (the file's plot frame -> the layout's)
                        const int k = mp::bay_aisle(p.z);
                        if (k < 0) continue;
                        const int h = p.x < 0.0f ? 0 : 1;
                        npc::CommuteSetup::Bay B;
                        // (the file's yaw looks at the aisle: nose first is the other way. Where the car stands: the bay's middle
                        //  across, and along it mall_park::kCarFromAisle from the aisle's middle - squarely in the bay, its nose clear
                        //  of the island's kerb, whatever the file's point; 2026-12-10, a visitor stood across a bay line)
                        // (a bay of the centre's own parked cars: only kept clear of)
                        if (!mp::bay_commuter(p.x, p.z)) {
                            if (!mp::bay_reserved(p.x, p.z)) { const glm::vec3 q = G(p.x, p.z); S.standing.push_back(glm::vec4(q, yaw)); }
                            continue;
                        }
                        const float za = mp::kAisleZ[k] + (p.z > mp::kAisleZ[k] ? 1.0f : -1.0f) * mp::kCarFromAisle;
                        B.p = G(p.x, za); B.yaw = yaw + 3.14159265f;
                        B.aisle = a_in[h][k]; B.aisle_out = a_out[h][k]; B.walk = w_west + h; B.work = 1; B.via_aisle = true;
                        (mp::bay_late(p.x) ? late : S.bays).push_back(B); ++nbay;
                    }
                    std::fclose(f);
                }
            S.work_share = { 0.74f, 0.26f };
            log::infof("[commute] the shopping centre: main road %zu points (lanes %.2f m off its middle), west road %zu points (%.2f m), %d bays for visitors", M.size(), double(om), E.size(), double(oe), nbay);
        }
    }
    // The old third home ended in the public fuel station aisle. Keep its
    // slot and lane numbers for saved trips, but send those residents on
    // to Shoreside. Only traffic with a reserved stop turns in here.
    if (with_station && shore_home>=0) {
        const int l_in = add("site:inpark+aisle", {}, 4.2f, false, true);
        const int l_out = add("site:outpark", {}, 4.2f, true, true);
        add("site-turn:inpark", {}, 6.0f, true, true);         // (in from the far lane: a left turn across the near one)
        S.homes.push_back({ "station", l_out, l_in, 0.2f, shore_home });
    }
    if (harbor_in >= 0) S.homes.push_back({ "harbour", harbor_out, harbor_in, 0.0f, -1, 5 });      // (last: the homes before it keep their numbers)
    north_commute::append(S,places::home().origin("power_station",glm::vec3(0)),places::home().origin("northbank",glm::vec3(0)));
    S.layouts.push_back(int(S.bays.size()));
    S.bays.insert(S.bays.end(), late.begin(), late.end());
    S.layouts.push_back(int(S.bays.size()));
    place_traffic::append_all(S);      // (the packages that say themselves who drives there: after everything a save knows by number)
    // THE LANES ARE LOOKED OVER (2026-12-11, agent "jx"; engine/commute_lanes.h cm_worst_turn): a lane that turns more than
    // 50 degrees from one piece to the next has a kink or a hook in it - a curve given its end\x27s way in the wrong frame,
    // two points in the wrong order. Said once at the start; the lanes on the public roads are also held to the paving
    // by tests/test_signal_plan.cpp.
    {
        static bool said = false;
        int bad = 0;
        for (const npc::CommuteLane& L : S.lanes) {
            glm::vec3 at(0.0f);
            const float t = cm_worst_turn(L.pts, &at);
            if (t > 50.0f) { ++bad; if (!said) log::warnf("[commute] lane %s turns %.0f degrees in one step at (%.1f, %.1f) - a kink or a hook", L.name.c_str(), double(t), double(at.x), double(at.z)); }
        }
        if (!said) log::infof("[commute] %zu lanes looked over: %d with a kink", S.lanes.size(), bad);
        said = true;
    }
    return S;
}
void npc_commute_set(npc::World& w, float wl) {
    if (std::getenv("VIBE_NO_COMMUTE")) return;
    const char* limit = std::getenv("VIBE_COMMUTERS"); // Total including site staff. Default 294 with both coastal roads available. Zero disables commuting.
    if (limit && std::atoi(limit)<=0) return;
    const auto t0 = std::chrono::steady_clock::now();
    int n=0;
    auto install=[&](bool station,bool shore) {
        auto setup=commute_setup(wl,station,shore);
        const int total=north_commute::original_drivers+int(setup.staff.size());
        n=limit ? std::min(npc::kMaxCommuters,std::atoi(limit)) : total;
        if (n<total) {
            std::vector<int> staff;
            for (float i=.5f*total/n;i<float(setup.staff.size());i+=float(total)/n)
                staff.push_back(setup.staff[size_t(i)]);
            setup.staff=std::move(staff);
        }
        return w.set_commute(setup,n);
    };
    bool ok = install(true,true);
    std::string lg = w.commute_log();
    if (!ok) { ok = install(false,true); lg += "[commute] (without the station)\n" + w.commute_log(); }
    if (!ok) { ok = install(false,false); lg += "[commute] (without Shoreside as a home)\n" + w.commute_log(); }
    std::istringstream ls(lg);
    for (std::string line; std::getline(ls, line);) log::infof("%s", line.c_str());
    log::infof("[commute] %s: %d commuters, the graph made in %.1f ms", ok ? "on" : "NOT USABLE", ok ? n : 0,
               std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
}

// THE BEACH GUESTS' CARS (npc/beach_cars.h the geometry, npc/npc_beach.cpp the driving; 2026-12-06): the way from the
// south highway down Shoreside's road (highway.cpp: its line, a lane 1.5 m right of its middle), along the quarter's
// north street and left into the car park's aisle - and the way out again - and the car park's bays
// (assets/places/shoreside/street.col `bay`; residential.cpp place_bay_reserved leaves those a car can use free of the quarter's own cars).
void npc_beach_cars_set(npc::World& w) {
    // VIBE_NO_BEACH_CARS=1: no cars for the beach's guests - everybody comes and goes on foot along the quarter's street
    if (std::getenv("VIBE_NO_BEACH") || std::getenv("VIBE_NO_BEACH_CARS") || std::getenv("VIBE_NO_SHORESIDE")) return;
    const int li = highway::shoreside_road_line();
    if (li < 0 || highway::line_points(li).size() < 4) return;
    const std::vector<glm::vec3>& B = highway::line_points(li);        // (from the highway to the quarter's gate)
    const glm::vec3 o = places::home().origin("shoreside", glm::vec3(resi::kOriginX, resi::kOriginY, resi::kOriginZ));
    const float y = o.y + resi::kStreetTop, zs = o.z + resi::kNorthStreetZ, ax = o.x + resi::kParkMouthX, zm = o.z + resi::kParkMouthZ;
    const float lane = 1.5f, R = 4.5f, gx = B.back().x;
    npc::BeachCarSetup S;
    S.mouth = glm::vec3(ax, y, zm); S.into = glm::vec2(0.0f, -1.0f); S.length = resi::kParkLength;
    auto trim = [](std::vector<glm::vec3>& p, float m) {          // (the first metres off: clear of the highway's asphalt)
        float d = 0.0f; size_t k = 0;
        while (k + 2 < p.size() && d < m) { d += glm::distance(p[k], p[k + 1]); ++k; }
        p.erase(p.begin(), p.begin() + long(k));
    };
    // in: the road's lane down to the gate, the street's south lane east, a quarter circle left into the aisle
    S.way_in = cm_lane(B, lane, false, 0.0f);
    trim(S.way_in, 14.0f);
    for (float x = gx + 6.0f; x < ax - R - 3.0f; x += 8.0f) S.way_in.push_back(glm::vec3(x, y, zs + lane));
    S.way_in.push_back(glm::vec3(ax - R - 3.0f, y, zs + lane));
    for (float a = 0.0f; a <= 90.1f; a += 15.0f) {              // (the circle's middle (ax - R, zs + lane - R): it ends at the mouth, heading in)
        const float r = glm::radians(a);
        S.way_in.push_back(glm::vec3(ax - R + R * std::sin(r), y, zs + lane - R + R * std::cos(r)));
    }
    // out: from the aisle south, a quarter circle right on to the street's north lane, west to the gate, up the road
    for (float a = 0.0f; a <= 90.1f; a += 15.0f) {
        const float r = glm::radians(a);
        S.way_out.push_back(glm::vec3(ax - R * (1.0f - std::cos(r)), y, (zs - lane - R) + R * std::sin(r)));
    }
    for (float x = ax - R - 8.0f; x > gx + 4.0f; x -= 8.0f) S.way_out.push_back(glm::vec3(x, y, zs - lane));
    {
        std::vector<glm::vec3> up = cm_lane(B, lane, true, 0.0f);
        std::reverse(up.begin(), up.end()); trim(up, 14.0f); std::reverse(up.begin(), up.end());
        S.way_out.insert(S.way_out.end(), up.begin(), up.end());
    }
    // who comes on foot: along the road's right edge from the gate, 120 m up it - there they appear and go
    {
        const std::vector<glm::vec3> edge = cm_lane(B, 2.75f, true, 0.0f);
        float d = 0.0f;
        for (size_t i = 0; i < edge.size() && d < 120.0f; ++i) { if (i > 0) d += glm::distance(edge[i - 1], edge[i]); S.walk.push_back(edge[i]); }
    }
    if (FILE* f = std::fopen(res::where("asset:places/shoreside/street.col").c_str(), "r")) {      // (the package's sidecar: bay x y z yaw toward)
        char line[256];
        while (std::fgets(line, sizeof(line), f)) {
            glm::vec3 p; float yaw = 0.0f;
            if (std::sscanf(line, "bay %f %f %f %f", &p.x, &p.y, &p.z, &yaw) != 4) continue;
            S.bays.push_back(glm::vec4(o + p, yaw));
        }
        std::fclose(f);
    }
    int good = 0;
    for (const glm::vec4& b : S.bays) if (npc::beachcars::usable({ S.mouth, S.into, S.length }, glm::vec3(b))) ++good;
    log::infof("[beach] the guests' cars: way in %zu points from (%.0f, %.1f, %.0f), way out %zu points to (%.0f, %.1f, %.0f), %zu bays of the car park, %d a car can use", S.way_in.size(),
               S.way_in.front().x, S.way_in.front().y, S.way_in.front().z, S.way_out.size(), S.way_out.back().x, S.way_out.back().y, S.way_out.back().z, S.bays.size(), good);
    w.set_beach_cars(S);
}
} // namespace vibe
