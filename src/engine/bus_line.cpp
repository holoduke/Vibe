// THE SHUTTLE BUS'S LINE: which places it has, where their stops stand, and how its riders walk between a stop and where they
// go. One setup for whoever runs the NPC world: the game (vk_engine/npc_world.cpp) and the server with its days of traffic
// (tools/server) - moved here from there on 2026-12-27, so that both drive the same buses. The buses themselves:
// npc/npc_people.cpp "THE BUS", npc/npc_bus_station.cpp.
#include "engine/bus_line.h"

#include "engine/airfield.h"
#include "engine/bus_station.h"
#include "engine/gate_sites.h"
#include "engine/highway.h"
#include "engine/island_traffic.h"
#include "engine/log.h"
#include "engine/mall_park.h"
#include "engine/place_marks.h"
#include "engine/resource.h"
#include "engine/terrain.h"
#include "engine/world_places.h"

#include <cstdlib>

namespace vibe {

// THE BUS'S PLACES on the coast road: the launch pad's car park (kLaunchBusStop) and, since 2026-12-03, one where the mine's haul road leaves the coast road
// ("make also a busstop near exit to mining road") - 60 m along the coast road from that T, on the side of
// it where the ground beside the road lies flatter (a stop either side of the road needs both verges).
// `mine_work`: where who gets out there goes - the haul road's verge, 30 m up it.
std::vector<glm::vec2> bus_stop_hints(glm::vec3* mine_work) {
    static std::vector<glm::vec2> hints;
    static glm::vec3 work(0.0f);
    if (hints.empty()) {
        hints.assign(1, kLaunchBusStop);
        // (signs round 2: WHERE it is - and its bay - is the road's own business now: highway.cpp mine_stop, Junction kBay)
        const int ql = highway::road_line("quarry/haul");
        glm::vec2 at(0.0f);
        if (ql >= 0 && highway::mine_stop(at)) {
            const std::vector<glm::vec3>& Q = highway::line_points(ql);
            auto xz = [](glm::vec3 p) { return glm::vec2(p.x, p.z); };
            hints.push_back(at);
            size_t k = 0; float up = 0.0f;
            while (k + 1 < Q.size() && up < 30.0f) { up += glm::distance(xz(Q[k]), xz(Q[k + 1])); ++k; }
            const glm::vec2 d = glm::normalize(xz(Q[k]) - xz(Q[k > 0 ? k - 1 : 0])), n(-d.y, d.x);
            work = Q[k] + glm::vec3(n.x, 0.0f, n.y) * 7.5f;
        }
    }
    if (mine_work) *mine_work = work;
    return hints;
}


// THE WAY FROM THE SHOPPING CENTRE'S BUS STOP TO ITS DOORS (npc::World::set_bus_routes): from beside each of the two
// stops - the one on the road's far side first over the stop's zebra - along the way the place's script laid down as
// `mark walk .. bus` lines (in order, from the stop's zebra on the centre's side: the coast road's pavement, the west
// road's pavement, the zebra over the ring road at the west gate, the plaza to the doors). Until 2026-12-11 (agent
// "mall4": the centre moved and turned) the way was read off the pavements' boxes and the car park's numbers here.
std::vector<std::vector<glm::vec3>> mall_bus_routes() {
    std::vector<std::vector<glm::vec3>> out;
    const glm::vec3 O = places::home().origin("mall", glm::vec3(0.0f));
    if (O == glm::vec3(0.0f) || res::resolve("pkg:mall/mall.col").empty()) return out;
    const std::vector<place_marks::Mark> marks = place_marks_read("pkg:mall/mall.col", O);
    const place_marks::Mark* zb = place_marks::find(marks, "crossing", "coast:busstop");
    std::vector<glm::vec3> trunk;
    for (const place_marks::Mark& m : marks) if (m.kind == "walk" && m.name == "bus") trunk.push_back(m.p);
    if (!zb || trunk.size() < 4) { log::warnf("[crossing] the shopping centre's way from its bus stop is not in its sidecar (%zu points) - the bus's riders walk straight", trunk.size()); return out; }
    const glm::vec2 zw = zb->fwd(), zc(zb->p.x, zb->p.z);
    const glm::vec2 e0 = zc + zw * (zb->a * 0.5f + 1.2f), e1 = zc - zw * (zb->a * 0.5f + 1.2f);
    const glm::vec2 t0(trunk.front().x, trunk.front().z);
    const bool e0_near = glm::distance(e0, t0) < glm::distance(e1, t0);
    const glm::vec2 ze_near = e0_near ? e0 : e1, ze_far = e0_near ? e1 : e0;
    // from the stop on the trunk's side: straight on to it; from the other: over the zebra first
    std::vector<glm::vec3> a, b;
    for (const place_marks::Mark& m : marks) {
        if (m.kind != "busstop") continue;
        const glm::vec2 k(m.p.x, m.p.z);
        const bool far_side = glm::distance(k, ze_far) < glm::distance(k, ze_near);
        std::vector<glm::vec3>& r = far_side ? b : a;
        if (!r.empty()) continue;
        // (beside the stop: behind its kerb)
        const glm::vec2 back = glm::vec2(-m.fwd().y, m.fwd().x);
        const glm::vec2 s0 = k + back * 2.6f;
        r.push_back(glm::vec3(s0.x, m.p.y, s0.y));
        if (far_side) { r.push_back(glm::vec3(ze_far.x, zb->p.y, ze_far.y)); r.push_back(glm::vec3(ze_near.x, zb->p.y, ze_near.y)); }
        r.insert(r.end(), trunk.begin(), trunk.end());
    }
    if (!a.empty()) out.push_back(a);
    if (!b.empty()) out.push_back(b);
    float len = 0.0f; for (size_t i = 1; i < trunk.size(); ++i) len += glm::distance(trunk[i], trunk[i - 1]);
    log::infof("[crossing] the shopping centre's bus stop: %zu ways to the doors, %.0f m (%zu points)", out.size(), double(len), trunk.size());
    return out;
}


// THE SHUTTLE BUS (npc_people.cpp "THE BUS"): the station before the airbase's gates (engine/bus_station.h; until 2026-12-27 two
// stops by the coast road) and a stop by the launch pad's car park; who gets out goes in to the operations building, or to
// the car park and the pavilion. Four buses each way round the 12 km course: one at a stop every four or five minutes.
// (2026-12-03: a third place, where the mine's haul road leaves the coast road - bus_stop_hints;
//  who gets out there walks up the haul road's verge. The NPC world takes any number of places.)
void npc_bus_set(npc::World& w, const std::function<float(float, float)>& ground) {
        glm::vec3 mine_work(0.0f);
    const std::vector<glm::vec2> hints = bus_stop_hints(&mine_work);
    const glm::vec3 base = gate_junction::airbase_site().at, gate = places::home().origin("launch_gate", glm::vec3(1656.0f, 36.0f, 734.0f));
    std::vector<glm::vec3> stops{ base + glm::vec3(213.0f, 0.0f, -7.0f), glm::vec3(hints[0].x, 36.0f, hints[0].y) };      /* (the airbase's junction; internal.h; clear of the car park ramp at z 730 .. 738) */
    std::vector<glm::vec3> dests{ base + glm::vec3(70.0f, 0.2f, -62.0f), glm::vec3(gate.x - 4.0f, gate.y, gate.z + 5.5f) };
    if (hints.size() > 1) { stops.push_back(glm::vec3(hints[1].x, mine_work.y, hints[1].y)); dests.push_back(mine_work); }
    // (signs round 2: the mine's stop has a bus bay - highway.h Junction kBay; its kerb stands at the bay's back edge,
    //  3.2 m further out than a stop at the lane's edge, whose platform laps 0.2 m onto the shoulder)
    std::vector<float> bays(stops.size(), 0.0f);
    { glm::vec2 ms; bool bay = false; if (hints.size() > 1 && highway::mine_stop(ms, &bay) && bay) bays[2] = highway::kBayDepth + 0.2f; }
    // (2026-12-10: and the stops of the places' roads files - highway::bus_places, engine/place_roads.h `busstop`: the
    //  shopping centre's on the coast road. Its riders go in at the centre's doors, by the pavement and the zebras:
    //  places/crossings.cpp mall_bus_routes. VIBE_NO_MALL_BUS=1: the bus does not stop there.)
    int mall_place = -1;
    if (!std::getenv("VIBE_NO_MALL_BUS"))      // VIBE_NO_MALL_BUS=1: the bus does not stop at the shopping centre (three places, as before)
        for (const highway::BusPlace& b : highway::bus_places()) {
            const bool mall = b.id.find("mall") != std::string::npos || b.id == "coast";
            const glm::vec3 mo = places::home().origin("mall", glm::vec3(0.0f));
            if (mall && mo != glm::vec3(0.0f)) mall_place = int(stops.size());
            stops.push_back(glm::vec3(b.at.x, ground(b.at.x, b.at.y), b.at.y));
            dests.push_back(mall && mo != glm::vec3(0.0f) ? mo + glm::vec3(0.0f, 0.2f, 9.0f * mall_park::kTurn) : b.dest.y != 0.0f ? b.dest : glm::vec3(b.dest.x, ground(b.dest.x, b.dest.z), b.dest.z));
            bays.push_back(b.bay ? highway::kBayDepth + 0.2f : 0.0f);
            log::infof("[npc] the bus stops at %s too: (%.0f, %.0f)%s", b.id.c_str(), double(b.at.x), double(b.at.y), b.bay ? ", a lay-by either side" : "");
        }
    w.set_bus(std::move(stops), std::move(dests), 4, std::move(bays));
    // (2026-12-10: the refuges of the places' crossings that lie on the course - the shopping centre's bus stop zebra: the
    //  lanes run 0.3 m further out beside its island, npc::World::set_islands. The island: the zebra and 5 m either side.)
    {
        const glm::vec3 mo = places::home().origin("mall", glm::vec3(0.0f));
        std::vector<glm::vec3> at; std::vector<float> reach;
        if (mo != glm::vec3(0.0f) && !std::getenv("VIBE_NO_PLACE_PACKAGES"))
            for (const place_marks::Mark& m : place_marks_read("pkg:mall/mall.col", mo))
                if (m.kind == "crossing" && m.refuge && world_highway_distance(m.p.x, m.p.z) < 2.0f) { at.push_back(m.p); reach.push_back(0.5f * m.b + 5.0f); }
        if (!at.empty()) log::infof("[npc] %zu refuge island(s) by the roads: the course's lanes move out 0.3 m beside those on it", at.size());
        w.set_islands(std::move(at), std::move(reach));
    }
    if (mall_place >= 0) { w.set_bus_routes(mall_place, mall_bus_routes(), true); w.set_bus_shops(mall_place); }
    // THE AIRBASE'S BUS STATION: the buses' lines in and out, and its riders' way: along the platform - from the one opposite round the
    // yard's north end -, through the pass control in the fence, behind the staff car park to the operations building's door
    // (tools/airfield/make_air_gate.py, make_airfield.py).
    if (const auto ways_round = bus_station::lines(); !ways_round[0].empty() && places::home().find("airfield_gate")) {
        using namespace bus_station;
        npc::World::BusStation S;
        const auto crosses = [](const std::vector<bus_station::Cross>& v) { std::vector<npc::World::BusStation::Cross> r; for (const bus_station::Cross& x : v) r.push_back({ x.hold, x.over }); return r; };
        for (const auto& L : ways_round) for (const bus_station::Line& l : L) S.line.push_back({ l.in, l.out, crosses(l.cross_in), crosses(l.cross_out), l.home });
        S.kerb = 2.0f; S.top = airfield::kLevel + airfield::kPaveTop + kPlatH;
        w.set_bus_station(0, std::move(S));
        std::vector<std::vector<glm::vec3>> ways;
        for (int k = 0; k < 2; ++k) {
            const float side = k ? 0.4f : -0.4f, frame = kWalkY + (k ? 0.72f : -0.72f), aisle = kOutX - kAside - kPlatEdge - 4.2f + side;      // (behind those who wait, before the columns)
            std::vector<glm::vec2> p;
            if (k) {
                const float far_x = kInX + kAside + kPlatEdge + 3.3f, r = 0.5f * (kInX - kOutX) + kAside + kPlatEdge + 0.5f * kWalkW, cx = 0.5f * (kInX + kOutX);
                p = { { far_x, kBay0 + 0.8f * kPitch }, { far_x, bay_y(kBays) - 3.0f } };
                for (int i = 0; i <= 10; ++i) { const float a = 3.14159265f * float(i) / 10.0f; p.push_back({ cx + r * std::cos(a), kLoopY + r * std::sin(a) }); }
                p.push_back({ aisle, kPlatY1 - 8.0f });
            }
            p.push_back({ aisle, kWalkY + 6.0f }); p.push_back({ aisle, kWalkY + 1.0f });
            for (const glm::vec2& q : { glm::vec2(137.0f, frame), glm::vec2(132.4f, frame), glm::vec2(129.6f, frame), glm::vec2(121.0f, kWalkY + side), glm::vec2(113.0f, 45.5f + side), glm::vec2(74.0f, 45.5f + side),
                                        glm::vec2(70.0f + side, 53.0f), glm::vec2(70.0f + 0.5f * side, 59.0f), glm::vec2(70.0f + 0.5f * side, 63.5f) }) p.push_back(q);
            std::vector<glm::vec3> w;
            for (const glm::vec2& q : p) w.push_back(base + glm::vec3(q.x, q.x < 71.0f && q.y > 60.0f ? 0.2f : 0.05f, -q.y));
            ways.push_back(std::move(w));
        }
        w.set_bus_routes(0, std::move(ways), true);
    } else log::warnf("[npc] the airbase's bus station has no lines (the road airfield/access or the package airfield_gate is missing): the bus stops at the road there");
}

}  // namespace vibe
