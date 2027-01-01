#pragma once
#include "engine/highway.h"
#include "engine/gate_sites.h"
#include "engine/quarry.h"
#include "engine/terrain.h"
#include "engine/works_depot.h"
#include "engine/world_places.h"
#include "npc/medic.h"
#include "npc/quarry.h"
#include "npc/works.h"
#include <algorithm>
#include <cstdio>

// Keep the driving order of the ramps, the last metres of the hospital
// approach and the haul routes identical on graphical and headless hosts.
namespace vibe::service_sites {
inline bool hospital_line(npc::MedicSite& S,const char* line,glm::vec3 base) {
    char kind[16] = {};
    float x = 0.0f, y = 0.0f, z = 0.0f, w = 0.0f;
    const int n = std::sscanf(line, "%15s %f %f %f %f", kind, &x, &y, &z, &w);
    if (n < 4) return false;
    const glm::vec3 p = base + glm::vec3(x, y, z);
    const std::string k = kind;
    if (k == "bay" && n == 5) S.bays.push_back(glm::vec4(p, w));
    else if (k == "out") S.out.push_back(p);
    else if (k == "in") S.in.push_back(p);
    else if (k == "apron") S.apron.push_back(p);
    else if (k == "stop" && n == 5) S.stop = glm::vec4(p, w);
    else if (k == "door") S.door = p;
    else if (k == "triage") S.triage = p;
    else return false;
    S.plot = glm::vec4(kHospitalRect[0], kHospitalRect[1], kHospitalRect[2], kHospitalRect[3]);
    return true;
}

// How one drives through the junctions with two lanes each way (engine/gate_sites.h: the hotel's, the airbase's): every list of lines a road
// graph is built from ends with these.
inline void add_ways(std::vector<npc::RoadGraph::LineIn>& lines) {
    for (const auto who:gate_junction::kSites) for (auto& w:gate_junction::ways(gate_junction::build(who).L)) {
        npc::RoadGraph::LineIn W;
        W.way=true; W.pts=std::move(w);
        lines.push_back(std::move(W));
    }
}

inline auto roads(npc::QuarrySite* haul=nullptr,int* lane=nullptr,bool medical=false) {
    std::vector<npc::RoadGraph::LineIn> lines;
    for (int li=0;li<highway::line_count();++li) {
        npc::RoadGraph::LineIn L;
        L.pts=highway::line_points(li);
        L.closed=li==0;
        const float w=highway::line_width(li);
        L.lane=highway::line_is_ramp(li)?0.f:w<.45f?(medical?0.f:1.5f):w<.9f?1.4f:1.9f;
        L.half_w=5.5f*w;
        for(int r=0;r<4;++r) if(highway::ramp_line(r)==li) {
            L.oneway=true;
            if(r>=2) std::reverse(L.pts.begin(),L.pts.end());
        }
        if(haul && !highway::line_is_ramp(li) && w<.45f) {
            haul->narrow.push_back(L.pts);
            if(lane) *lane=li;
        }
        lines.push_back(std::move(L));
    }
    add_ways(lines);
    return lines;
}

// EVERY ROAD THE GAME HAS AS ONE NETWORK, for the police (npc.h set_road_lines): the course closed, the ramps one-way in their driving order, each
// road's own lane and width. The game gives it (people/security_world.cpp) and so does a server without one (tools/server): until 2027-01-01 that had
// none, its posts' cars stood on the course's own shoulder, 0.6 m from the lane, and the coast road stood still behind them.
inline auto police_lines() { return roads(nullptr,nullptr,true); }
template<class Point>
npc::QuarrySite quarry_site(Point G) {
    npc::QuarrySite S;
    // THE YARD'S WAYS (engine/quarry.h; the model leaves them clear: tools/quarry/make_quarry.py LOAD,
    // WEIGH, LANES): in along z 388 from the gate, round at the west end, east along z 400 to the
    // loading bay at x -445; on over the weighbridge at x -363; out of the gate onto the road's out-lane.
    for (glm::vec2 p : { glm::vec2(-343.0f, 388.6f), glm::vec2(-352.0f, 388.2f), glm::vec2(-420.0f, 388.0f), glm::vec2(-458.0f, 388.0f), glm::vec2(-466.0f, 389.5f),
                         glm::vec2(-470.5f, 394.0f), glm::vec2(-466.0f, 398.5f), glm::vec2(-458.0f, 400.0f), glm::vec2(-450.0f, 400.0f), glm::vec2(-445.0f, 400.0f) })
        S.in.push_back(G(p.x, p.y));
    for (glm::vec2 p : { glm::vec2(-430.0f, 400.0f), glm::vec2(-400.0f, 400.0f), glm::vec2(-363.0f, 400.0f) }) S.out.push_back(G(p.x, p.y));
    for (glm::vec2 p : { glm::vec2(-354.0f, 400.0f), glm::vec2(-347.0f, 398.5f), glm::vec2(-342.5f, 393.5f), glm::vec2(-341.5f, 391.4f) }) S.exit.push_back(G(p.x, p.y));
    S.yard = glm::vec4(quarry::kYard[0], quarry::kYard[1], quarry::kYard[2], quarry::kYard[3]);
    // THE DROPS: building works at the far end of the south highway, and a lay-by far out on the course
    float len = 0.0f, lo = 0.0f, hi = 0.0f, st = 0.0f; int south = -1;
    if (highway::south_highway(len, lo, hi, st, south) && south >= 0) S.drops.push_back(highway::line_points(south)[highway::line_points(south).size() - 12]);
    // (2026-12-01: NOT the tower's side road any more - the owner: "lots of mine trucks near the four luxury
    //  buildings, why is that?" - ten lorries queued and tipped sand in front of the houses. The second drop is a
    //  lay-by far out on the course, 55 % of the way round from its start: open country.)
    { const auto& P = highway::line_points(0); if (P.size() > 100) S.drops.push_back(P[size_t(double(P.size()) * 0.55)]); }
    if (S.drops.empty()) S.drops.push_back(highway::line_points(0).front());
    return S;
}

template<class Ground>
void depot(npc::WorksSite& S,glm::vec3 base,int road,Ground ground) {
    const auto& RP = highway::line_points(road);
    S.road = RP[RP.size() > 5 ? RP.size() - 5 : 0];                  // (on the depot's road, 16 m outside the gate)
    S.yard = glm::vec4(base.x - works_depot::kHalfX, base.z - works_depot::kHalfZ, base.x + works_depot::kHalfX, base.z + works_depot::kHalfZ);
    // (2026-12-05: the recovery trucks' two bays - the free strip by the gate, facing the yard's far end: npc/works.h Tow)
    for (const glm::vec2 o : { glm::vec2(-30.5f, 9.0f), glm::vec2(-26.0f, 9.0f) }) { const float x = base.x + o.x, z = base.z + o.y; S.tow_bays.push_back(glm::vec4(x, ground(x, z), z, 0.0f)); }
}
}
