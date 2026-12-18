#pragma once
#include "engine/commute_lanes.h"
#include "engine/highway.h"
#include "engine/northbank_parking.h"
#include "engine/power_station.h"
#include "npc/npc.h"

namespace vibe::north_commute {
using Line = std::vector<glm::vec3>;
constexpr int station = 2, circuit = 3;
constexpr int original_drivers = 250;

// Local coordinates of the painted rows. Leave the accessible and charging
// spaces at the ends of the Northbank half rows for their original users.
inline bool station_bay(float x,float z) {
    return std::abs(z-259.5f)<.1f && x>=73.f && x<=109.f && std::abs(x-86.f)>2.f;
}
inline bool circuit_bay(float x,float z) {
    if (std::abs(z-52.35f)>.1f) return false;
    const float d=std::min(std::abs(x+27.f),std::abs(x-42.f));
    return d>4.f && d<21.f;
}

inline glm::vec2 flat(glm::vec3 p) { return {p.x,p.z}; }

// Both roads are ordered from the parent road to the destination. At
// each junction use the side of the parent facing the first straight.
inline void junction(npc::CommuteSetup& s, const std::string& name, const Line& a,
                     const Line& b, const Line& in, const Line& out) {
    const auto j=flat(in.front());
    glm::vec2 tangent;
    cm_at(a,cm_u_near(a,j),tangent);
    const bool right=glm::dot(flat(in[1])-j,glm::vec2(-tangent.y,tangent.x))>0;
    auto turns=cm_mouth_turns(right?a:b,right?b:a,in,out,j,true);
    s.lanes.push_back({name+"-right-in",std::move(turns.right_in),6.5f,false,true});
    s.lanes.push_back({name+"-left-in",std::move(turns.left_in),6.f,true,true});
    s.lanes.push_back({name+"-right-out",std::move(turns.right_out),6.5f,true,true,1});
    s.lanes.push_back({name+"-left-out",std::move(turns.left_out),6.f,true,true,2});
}

inline void forecourt(npc::CommuteSetup& s,glm::vec3 origin,const Line& in,const Line& out) {
    using namespace power_station;
    const float y=origin.y+kSlabTop+.03f;
    auto p=[&](float x,float z) { return glm::vec3(origin.x+x,y,origin.z+z); };
    // Drive around the three lamp bases on the public side of the barrier.
    Line aisle{in.back(),p(61.72f,286)};
    cm_curve(aisle,flat(p(69,279)),{1,0},y);
    aisle.push_back(p(119,279));
    cm_curve(aisle,flat(p(125.7f,272.25f)),{0,-1},y);
    cm_curve(aisle,flat(p(119,265.5f)),{-1,0},y);
    aisle.push_back(p(63,265.5f));
    cm_curve(aisle,flat(p(58.28f,271)),{0,1},y);
    aisle.push_back(out.front());
    const int lane=int(s.lanes.size()), walk=int(s.walks.size());
    s.lanes.push_back({"power-forecourt",std::move(aisle),4.3f,true,true});
    // Two unmarked spaces in the double row form the walk to reception.
    s.walks.push_back({p(85.5f,265.5f),p(85.5f,248),p(95.6f,248)});
    for (int i=0;i<15;++i) {
        const float x=73.35f+i*2.7f;
        if (station_bay(x,259.5f))
            s.bays.push_back({p(x,259.5f),0,lane,-1,walk,-1,station,true});
    }
    s.staff.insert(s.staff.end(),18,station);
}

inline void paddock(npc::CommuteSetup& s,glm::vec3 origin,const Line& in,const Line& out) {
    const float y=origin.y+northbank::parkingY+.02f;
    auto p=[&](float x,float z) { return glm::vec3(origin.x+x,y,origin.z+z); };
    // Follow the arrows in the public loop. Turn south at the west gate,
    // leaving the pit lane and the two boom lanes clear of through traffic.
    const float cross=northbank::westGateX-1.85f;
    Line aisle{in[in.size()-2],in.back()};
    cm_curve(aisle,flat(p(161,57.1f)),{-1,0},y);
    aisle.push_back(p(cross+7,57.1f));
    cm_curve(aisle,flat(p(cross,64.1f)),{0,1},y);
    aisle.push_back(p(cross,73.9f));
    cm_curve(aisle,flat(p(cross+7,80.9f)),{1,0},y);
    aisle.push_back(p(157,80.9f));
    cm_curve(aisle,flat(p(164,73.9f)),{0,-1},y);
    aisle.push_back(p(164,68));
    cm_curve(aisle,flat(out[0]),flat(out[1]-out[0]),out[0].y);
    const int lane=int(s.lanes.size()), walk=int(s.walks.size());
    s.lanes.push_back({"northbank-parking",std::move(aisle),4.8f,true,true});
    // Walk along the noses of rows B and C, through the gap between
    // the bollards of checkpoint 02, then to the timing building.
    Line path;
    for (int i=-50;i<=74;++i) path.push_back(p(float(i),48.25f));
    const float gate=northbank::eastGateX-9.6f;
    path.insert(path.end(),{p(gate,48.25f),p(gate,44),p(70,41),p(52.4f,41)});
    s.walks.push_back(std::move(path));
    for (float center:{-27.f,42.f}) for (float side:{-1.f,1.f}) for (int k=0;k<8;++k) {
        const float x=center+side*(2.25f+2.9f*k);
        if (circuit_bay(x,52.35f))
            s.bays.push_back({p(x,52.35f),0,lane,-1,walk,-1,circuit});
    }
    s.staff.insert(s.staff.end(),26,circuit);
}

// Append after the original lanes and bays so saved trips retain their indices.
inline void append(npc::CommuteSetup& s,glm::vec3 plant,glm::vec3 track) {
    const auto* road=highway::road_points("power_station/access");
    if (!road || road->size()<6 || plant==glm::vec3(0)) return;
    auto pin=cm_lane(*road,1.72f,false,.03f), pout=cm_lane(*road,1.72f,true,.03f);
    const auto& course=highway::line_points(0);
    junction(s,"power",cm_lane(course,1.9f,false,highway::cross_fall(1.9f)),
             cm_lane(course,1.9f,true,highway::cross_fall(1.9f)),pin,pout);
    forecourt(s,plant,pin,pout);
    const auto* spur=highway::road_points("northbank/access");
    if (spur && spur->size()>=6 && track!=glm::vec3(0)) {
        // Start the low-speed turn at the flared mouth, before the
        // centre line ends diagonally across the forecourt.
        Line access=*spur;
        while (access.size()>6 && glm::distance(access.back(),spur->back())<12.f) access.pop_back();
        auto in=cm_lane(access,1.82f,false,.03f),out=cm_lane(access,1.82f,true,.03f);
        junction(s,"northbank",pin,pout,in,out);
        paddock(s,track,in,out);
        s.lanes.push_back({"northbank-in",std::move(in),16.f,false,false});
        s.lanes.push_back({"northbank-out",std::move(out),16.f,false,false});
    }
    s.lanes.push_back({"power-in",std::move(pin),19.f,false,false});
    s.lanes.push_back({"power-out",std::move(pout),19.f,false,false});
}
} // namespace vibe::north_commute
