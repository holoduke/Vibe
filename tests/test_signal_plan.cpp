// WHAT STANDS AND DRIVES ON THE ROADS LIES ON THE ROADS (2026-12-11, agent "jx": the junctions round moved the tower's,
// the hospital's, Shoreside's, the power station's and the race track's roads by up to 58 m). Everything here is laid
// on the BAKED road network as the game lays it, and held to the roads' own lines and paving - move a road, bake, and
// this says what no longer fits:
//   * the tower's lights (engine/signal_plan.h): its stop lines, poles, the crossing over the mouth and its heads;
//   * the commuters' lanes and turns at the tower's T and at Shoreside's mouth (engine/commute_lanes.h);
//   * the road graph the ambulances, the works' lorries and the guards plan on (npc/road_graph.h), and its ways to the
//     ends of the moved roads.
// (The shopping centre's junctions stand on their place's marks: test_crossing.cpp, test_paint_places.cpp.)
#include <catch2/catch_test_macros.hpp>

#include "engine/commute_lanes.h"
#include "engine/north_commute.h"
#include "npc/commute.h"
#include "engine/highway.h"
#include "engine/highway_roadnet.h"
#include "engine/place_marks.h"
#include "engine/world_places.h"
#include "engine/resource.h"
#include "engine/road_signs.h"
#include "engine/road_post.h"
#include "engine/road_walk.h"
#include "engine/signal_plan.h"
#include "npc/road_graph.h"

#include <cmath>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace vibe;

namespace {
glm::vec2 xz(glm::vec3 p) { return glm::vec2(p.x, p.z); }

void roads() {
    constexpr float kWl = highway::roadnet::kWaterLevel;
    highway::roadnet::reset();
    std::ifstream f(res::where(highway::roadnet::kFile), std::ios::binary);
    const std::vector<uint8_t> file((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    std::string why;
    if (!highway::roadnet::load(file, kWl, &why)) highway::roadnet::search(kWl);      // (the shipped bake not today's: the search)
}
// How far q lies from the line P (metres, on the plan), the line's way there, and which side (> 0: right of its way).
float off_line(const std::vector<glm::vec3>& P, glm::vec2 q, glm::vec2* way = nullptr, float* side = nullptr) {
    float best = 1e9f;
    for (size_t i = 0; i + 1 < P.size(); ++i) {
        const glm::vec2 a = xz(P[i]), ab = xz(P[i + 1]) - a;
        const float l2 = glm::dot(ab, ab);
        if (l2 < 1e-8f) continue;
        const float t = std::clamp(glm::dot(q - a, ab) / l2, 0.0f, 1.0f);
        const float d = glm::distance(q, a + ab * t);
        if (d < best) {
            best = d;
            const glm::vec2 w = ab / std::sqrt(l2);
            if (way) *way = w;
            if (side) *side = glm::dot(q - a, glm::vec2(-w.y, w.x));
        }
    }
    return best;
}
float worst_turn(const std::vector<glm::vec3>& L, glm::vec3* at = nullptr) { return cm_worst_turn(L, at); }      // (engine/commute_lanes.h)
// The lane's point furthest from the middle of the paving, in a road's measure (highway::distance: 5.5 = the asphalt's edge).
float worst_paving(const std::vector<glm::vec3>& L, glm::vec3* at = nullptr) {
    float worst = 0.0f;
    for (const glm::vec3& p : L) { const float d = highway::distance(p.x, p.z); if (d > worst) { worst = d; if (at) *at = p; } }
    return worst;
}
float tower_walk() {
    std::ifstream f(res::where("assets/world/home.signs"), std::ios::binary);
    std::stringstream ss; ss << f.rdbuf();
    road_signs::Rules R;
    if (!road_signs::parse(ss.str(), R, nullptr)) return 0.0f;
    for (const road_signs::RoadRule& rr : R.roads) if (rr.name == "tower_road") return rr.walk;
    return 0.0f;
}
constexpr float kLaneEdge = 3.75f;      // a highway's edge line from its middle (highway.h)
}  // namespace

TEST_CASE("Coastal staff drive the baked approaches, walk to work and return to the course", "[northjobs][roadfit]") {
    roads();
    REQUIRE(highway::ready());
    npc::Road road{highway::course_length(),[](float s,glm::vec3& p,glm::vec2& d) {
        return highway::point_along(s,p,d);
    }};
    // A short service lane leaves and rejoins the course. Its bay is the
    // old workplace. Load that day before the two new drivers set off.
    npc::CommuteSetup s;
    npc::CommuteLane drive;
    drive.name="garage";
    for (int i=0;i<=100;++i) {
        glm::vec3 p;
        glm::vec2 d;
        REQUIRE(road.at(1200.f+2.f*i,p,d));
        const float side=1.9f+20.f*glm::smoothstep(0.f,25.f,float(std::min(i,100-i)));
        drive.pts.push_back(p+side*glm::vec3(-d.y,0,d.x));
    }
    s.lanes.push_back(drive);
    s.homes.push_back({"home",0,0});
    const auto along=glm::normalize(xz(drive.pts[51]-drive.pts[49]));
    s.bays.push_back({drive.pts[50]+5.5f*glm::vec3(-along.y,0,along.x),std::atan2(-along.y,-along.x),0});
    s.walk={drive.pts[43],drive.pts[46]};
    npc::Commute before;
    REQUIRE(before.build(s,road,1.9f));
    before.populate(24,1);
    const auto saved=before.moving();
    auto frozen=before.capture_moving();

    const auto plant=places::home().origin("power_station",glm::vec3(0));
    const auto track=places::home().origin("northbank",glm::vec3(0));
    north_commute::append(s,plant,track);
    REQUIRE(s.staff.size()==44);
    int power=0,circuit=0;
    for (const auto& b:s.bays) {
        if (b.work<2) continue;
        const auto q=b.p-(b.work==2 ? plant:track);
        if (b.work==2) { CHECK(north_commute::station_bay(q.x,q.z)); ++power; }
        else { CHECK(north_commute::circuit_bay(q.x,q.z)); ++circuit; }
        REQUIRE(b.walk>=0);
        CHECK(s.walks[b.walk].size()>1);
    }
    CHECK(power==12);
    CHECK(circuit==24);
    for (const auto& l:s.lanes) {
        CAPTURE(l.name);
        REQUIRE(l.pts.size()>1);
        CHECK(cm_worst_turn(l.pts)<50.f);
        if (l.name.find("-left-")!=std::string::npos || l.name.find("-right-")!=std::string::npos)
            CHECK(worst_paving(l.pts)<5.5f);
    }

    // Load the previous population at its real size. Every existing
    // car and driver must keep their slot and position in the new world.
    constexpr int old_count=north_commute::original_drivers;
    before.populate(24,old_count);
    before.step(.1f,{}, {},8.f);
    REQUIRE(frozen);
    CHECK(frozen()==saved);
    npc::Commute fleet;
    REQUIRE(fleet.build(s,road,1.9f));
    fleet.populate(24,old_count+int(s.staff.size()));
    REQUIRE(fleet.counts().total==294);
    REQUIRE(fleet.restore_moving(before.moving()));
    std::vector<npc::View> old_views,new_views;
    before.views(old_views,0);
    fleet.views(new_views,0);
    REQUIRE(old_views.size()==2*old_count);
    REQUIRE(new_views.size()==2*294);
    for (size_t i=0;i<old_views.size();++i) {
        CAPTURE(i);
        CHECK(new_views[i].hidden==old_views[i].hidden);
        CHECK(new_views[i].pos==old_views[i].pos);
    }
    CHECK(fleet.restore_moving(fleet.moving()));

    // Follow one employee from each site for a complete shift.
    s.staff={2,3};
    npc::Commute traffic;
    REQUIRE(traffic.build(s,road,1.9f));
    const auto log=traffic.take_log();
    INFO(log);
    REQUIRE(log.find("power station: 12 bays")!=std::string::npos);
    REQUIRE(log.find("Northbank: 24 bays")!=std::string::npos);
    traffic.populate(24,3);
    REQUIRE(traffic.restore_moving(saved));
    std::vector<npc::View> views;
    bool inbound[2]{},arrived[2]{},walked[2]{},left[2]{},home[2]{};
    for (int step=0;step<60000 && !(home[0] && home[1]);++step) {
        traffic.step(.1f,{}, {},16.f);
        if (step%5) continue;
        views.clear();
        traffic.views(views,0);
        for (int i=0;i<2;++i) {
            const auto& car=views[2+i*2];
            const auto& person=views[3+i*2];
            const auto q=car.pos-(i ? track:plant);
            if (car.hidden) {
                if (left[i]) home[i]=true;
                continue;
            }
            // A new employee can already be at work on load. Count only
            // a full trip from the course, through the access road.
            if (car.pos.z<-2950.f && car.pos.z>-3200.f) inbound[i]=true;
            if (inbound[i] && car.pose==npc::Pose::Park && (i ? north_commute::circuit_bay(q.x,q.z) :
                                                   north_commute::station_bay(q.x,q.z))) arrived[i]=true;
            const auto door=i ? track+glm::vec3(52.4f,0,41):plant+glm::vec3(95.6f,0,248);
            if (arrived[i] && !person.hidden && glm::distance(person.pos,door)<2.5f) walked[i]=true;
            if (walked[i] && car.pos.z>-2600.f) left[i]=true;
        }
    }
    INFO(traffic.take_log());
    INFO(traffic.census());
    CHECK(traffic.counts().stuck==0);
    CHECK(traffic.counts().off_road==0);
    for (int i=0;i<2;++i) {
        CAPTURE(i);
        CHECK(inbound[i]);
        CHECK(arrived[i]);
        CHECK(walked[i]);
        CHECK(left[i]);
        CHECK(home[i]);
    }
    CHECK(traffic.restore_moving(traffic.moving()));
    highway::roadnet::reset();
}

TEST_CASE("signal plan: the tower's lights, stop lines and crossing lie on the baked roads", "[signals][roadfit]") {
    roads();
    REQUIRE(highway::ready());
    float len = 0, lo = 0, hi = 0, steep = 0; int bl = -1;
    REQUIRE(highway::south_highway(len, lo, hi, steep, bl));
    const int tl = highway::tower_road_line();
    REQUIRE(tl >= 0);
    highway::Junction M;
    REQUIRE(signal_plan::mouth_of(tl, M));
    CHECK(M.stop_side > 1.5f);      // (a T with lights: the road's own paint has no give-way dashes - our stop line is the only one)
    const std::vector<glm::vec3>& B = highway::line_points(bl);
    const std::vector<glm::vec3> T = highway::tower_road_to_gate();
    const float walk = tower_walk();
    const signal_plan::T P = signal_plan::plan(M, 1.5f, walk);
    const float half = P.side_half;

    // the middle: on the highway's centre line, the side road square to it and on its own line
    glm::vec2 hw_way;
    CHECK(off_line(B, P.jc, &hw_way) < 0.3f);
    CHECK(std::abs(glm::dot(hw_way, P.out)) < 0.05f);
    CHECK(std::abs(glm::dot(hw_way, P.d_sb)) > 0.998f);
    CHECK(off_line(T, P.jc + P.out * 12.0f) < 0.2f);

    // the highway's two stop lines: in their lane (right of the middle, inside the edge line), the same distance either side of the mouth
    for (int a = 0; a < 2; ++a) {
        const signal_plan::Approach& A = P.app[a];
        INFO("approach " << a << " stop (" << A.stop.x << ", " << A.stop.y << ")");
        glm::vec2 way; float side = 0.0f;
        const float d = off_line(B, A.stop, &way, &side);
        CHECK(d > 0.9f);
        CHECK(d < kLaneEdge - 0.9f);                                   // (the lane's middle: a car's width inside the edge line)
        CHECK(side * glm::dot(way, A.f) > 0.0f);                       // (right of the way it is driven)
        CHECK(std::abs(glm::dot(way, A.f)) > 0.995f);                  // (the line lies square across the lane)
        CHECK(highway::distance(A.stop.x, A.stop.y) < kLaneEdge);
        CHECK(std::abs(std::abs(glm::dot(A.stop - P.jc, P.d_sb)) - signal_plan::kMainBack) < 0.5f);
        // its pole: off the lanes, on the verge side of its lane, not on the side road's pavement
        const float fd = off_line(B, A.foot);
        CHECK(fd > kLaneEdge + 0.8f);
        CHECK(fd < highway::kPaved + 3.0f);
        CHECK(std::abs(glm::dot(A.foot - P.jc, P.d_sb)) > half + 4.0f + road_walk::kRunOn + 1.0f);      // (clear of the corner's kerb and its run along the highway)
    }
    // the side road's way out: in its lane on the side road, before the mouth's corners end - and before the crossing
    {
        const signal_plan::Approach& A = P.app[2];
        INFO("side road stop (" << A.stop.x << ", " << A.stop.y << "), pole (" << A.foot.x << ", " << A.foot.y << ")");
        glm::vec2 way; float side = 0.0f;
        const float d = off_line(T, A.stop, &way, &side);
        CHECK(d > 0.9f);
        CHECK(d < half - 0.9f);
        CHECK(side * glm::dot(way, A.f) > 0.0f);
        CHECK(std::abs(glm::dot(way, A.f)) > 0.995f);
        CHECK(highway::distance(A.stop.x, A.stop.y) < highway::kPaved - 1.0f);
        const float u = glm::dot(A.stop - P.jc, P.out);
        CHECK(u >= P.main_half + 4.0f);                                // (behind the corners: the road has its own width there)
        CHECK(u < 24.0f);                                              // (and still at the mouth)
        const float fd = off_line(T, A.foot);
        CHECK(fd > half + (walk > 0.0f ? walk - road_walk::kKerbIn : 0.5f));      // (off the asphalt; behind the footway where there is one)
        CHECK(fd < half + walk + 2.0f);
    }
    // the crossing: where the pavements' kerbs are dropped, kerb to kerb, square over the road
    CHECK(P.zebra.on == (walk > 0.0f));
    if (P.zebra.on) {
        const signal_plan::Zebra& Z = P.zebra;
        INFO("zebra (" << Z.c.x << ", " << Z.c.y << ")");
        glm::vec2 way;
        CHECK(off_line(T, Z.c, &way) < 0.2f);
        CHECK(std::abs(glm::dot(way, Z.walk)) < 0.05f);
        CHECK(Z.across <= 2.0f * half);
        CHECK(Z.across >= 2.0f * half - 1.0f);
        // (asphalt under the whole zebra - its four corners -, none a metre past the kerbs: the road's own width, not the corners' flare)
        for (float sw : { -1.0f, 1.0f }) for (float sr : { -1.0f, 1.0f }) {
            const glm::vec2 in = Z.c + Z.walk * (sw * (0.5f * Z.across - 0.1f)) + P.out * (sr * 0.5f * Z.width);
            const glm::vec2 out = Z.c + Z.walk * (sw * (0.5f * Z.across + 1.2f)) + P.out * (sr * 0.5f * Z.width);
            CHECK(highway::distance(in.x, in.y) <= highway::kPaved);
            CHECK(highway::distance(out.x, out.y) > highway::kPaved);
        }
        // the kerbs road_walk lays are dropped along the zebra, both sides - and full height at the stop line's pole
        std::vector<glm::vec2> road;
        for (const glm::vec3& p : T) road.push_back(xz(p));
        road_walk::Mouth RM;
        RM.on = true; RM.j = M.j; RM.w = M.w; RM.half = half; RM.main_half = P.main_half; RM.r = M.flare > 0.0f ? M.flare : highway::kJnFlare;
        const std::vector<road_walk::Kerb> K = road_walk::kerbs(road, half, RM);
        REQUIRE(K.size() == 2);
        for (const road_walk::Kerb& k : K) {
            int dropped = 0, raised_on_zebra = 0;
            for (size_t i = 0; i < k.p.size(); ++i) {
                const float al = glm::dot(k.p[i] - Z.c, P.out);
                if (k.drop[i] > 0.99f) { ++dropped; CHECK(std::abs(al) <= 0.5f * Z.width + 0.6f); }
                if (std::abs(al) < 0.5f * Z.width - 0.6f && std::abs(glm::dot(k.p[i] - Z.c, Z.walk)) < half + 1.0f && k.drop[i] < 0.5f) ++raised_on_zebra;
            }
            CHECK(dropped >= 2);
            CHECK(raised_on_zebra == 0);
        }
        // the side road's stop line: before the zebra, the same line the crossing holds its cars at
        CHECK(glm::dot(P.app[2].stop - Z.c, P.out) >= 0.5f * Z.width + 1.0f);
        CHECK(std::abs(glm::dot(P.app[2].stop - Z.c, P.out) - Z.line) < 0.01f);
        // ... and the way in's line (Z.line before the zebra, toward the highway) is past the highway's edge line: who waits there is out of its lane's middle
        CHECK(glm::dot(Z.c - P.out * Z.line - P.jc, P.out) > kLaneEdge + 3.0f);
        // the walkers' heads: on the footway, beside the zebra, not on the asphalt
        for (int k = 0; k < 2; ++k) {
            const float fd = off_line(T, Z.head[k]);
            CHECK(fd > half);
            CHECK(fd < half + walk);
            CHECK(std::abs(glm::dot(Z.head[k] - Z.c, P.out)) > 0.5f * Z.width);
        }
        CHECK(glm::dot(Z.head[0] - Z.c, Z.walk) * glm::dot(Z.head[1] - Z.c, Z.walk) < 0.0f);
        // the stop line's pole is not on the zebra's approach to the kerb
        CHECK(std::abs(glm::dot(P.app[2].foot - Z.c, P.out)) > 0.5f * Z.width);
    }
    highway::roadnet::reset();
}

TEST_CASE("roadfit: the commuters' lanes and turns at the tower's T and Shoreside's mouth stay on the paving, without a kink", "[roadfit]") {
    roads();
    REQUIRE(highway::ready());
    float len = 0, lo = 0, hi = 0, steep = 0; int bl = -1;
    REQUIRE(highway::south_highway(len, lo, hi, steep, bl));
    const std::vector<glm::vec3>& B = highway::line_points(bl);
    const std::vector<glm::vec3> sb = cm_lane(B, 1.9f, false, 0.0f), nb = cm_lane(B, 1.9f, true, 0.0f);
    struct Named { std::string name; std::vector<glm::vec3> pts; const std::vector<glm::vec3>* from; const std::vector<glm::vec3>* to; };
    std::vector<Named> lanes;
    // the tower's road and its turns (npc_world.cpp commute_setup)
    REQUIRE(highway::tower_road_line() >= 0);
    const std::vector<glm::vec3> T = highway::tower_road_to_gate();
    const std::vector<glm::vec3> tin = cm_lane(T, 1.5f, false, 0.0f), tout = cm_lane(T, 1.5f, true, 0.0f);
    const CmTurns tt = cm_t_turns(sb, nb, tin, tout, xz(T.front()));
    lanes.push_back({ "tower-in", tin, nullptr, nullptr });
    lanes.push_back({ "tower-out", tout, nullptr, nullptr });
    lanes.push_back({ "turn-in", tt.in, &sb, &tin });
    lanes.push_back({ "turn-out", tt.out, &tout, &nb });
    // Shoreside's road and the four turns at its mouth
    std::vector<glm::vec3> s_in, s_out;
    if (highway::shoreside_road_line() >= 0) {
        const std::vector<glm::vec3>& SR = highway::line_points(highway::shoreside_road_line());
        REQUIRE(SR.size() >= 12);
        s_in = cm_lane(SR, 1.5f, false, 0.0f); s_out = cm_lane(SR, 1.5f, true, 0.0f);
        const glm::vec2 sq = xz(SR[3]);
        auto dmin = [&](const std::vector<glm::vec3>& L) { float d = 1e9f; for (const glm::vec3& p : L) d = std::min(d, glm::distance(xz(p), sq)); return d; };
        const bool s_near = dmin(sb) < dmin(nb);
        const std::vector<glm::vec3>& nl = s_near ? sb : nb;
        const std::vector<glm::vec3>& fl = s_near ? nb : sb;
        const CmMouth m = cm_mouth_turns(nl, fl, s_in, s_out, xz(SR.front()), true);      // (cornered: npc_world.cpp)
        // (the two turns in end, the two out begin, well apart: a lane's end joins the nearest lane - npc/commute.cpp find_join)
        CHECK(glm::distance(m.right_in.back(), m.left_in.back()) > 5.0f);
        CHECK(glm::distance(m.right_out.front(), m.left_out.front()) > 5.0f);
        lanes.push_back({ "shore-in", s_in, nullptr, nullptr });
        lanes.push_back({ "shore-out", s_out, nullptr, nullptr });
        lanes.push_back({ "shore-right-in", m.right_in, &nl, &s_in });
        lanes.push_back({ "shore-left-in", m.left_in, &fl, &s_in });
        lanes.push_back({ "shore-right-out", m.right_out, &s_out, &nl });
        lanes.push_back({ "shore-left-out", m.left_out, &s_out, &fl });
        // (the gate: the road's last piece runs straight into it - no bend in the last 12 m, where the queue stands)
        float d = 0.0f; size_t k = SR.size() - 1;
        while (k > 1 && d < 12.0f) { d += glm::distance(xz(SR[k]), xz(SR[k - 1])); --k; }
        const std::vector<glm::vec3> last(SR.begin() + long(k), SR.end());
        CHECK(worst_turn(last) < 3.0f);
    }
    for (const Named& L : lanes) {
        REQUIRE(L.pts.size() >= 2);
        glm::vec3 at(0.0f), kink(0.0f);
        const float pv = worst_paving(L.pts, &at), tn = worst_turn(L.pts, &kink);
        INFO(L.name << ": furthest from the paving's middle " << pv << " of 5.5 at (" << at.x << ", " << at.z << "); sharpest turn " << tn << " deg at (" << kink.x << ", " << kink.z << ")");
        // (a car's middle at least 1.1 m - in a 6 m road's measure 2 - inside the asphalt's edge: its wheels on the paving)
        CHECK(pv < highway::kPaved - 2.0f);
        CHECK(tn < 20.0f);
        if (L.from) CHECK(off_line(*L.from, xz(L.pts.front())) < 0.3f);       // (a turn begins on the lane it leaves ...)
        if (L.to) CHECK(off_line(*L.to, xz(L.pts.back())) < 0.3f);            // (... and ends on the lane it joins)
    }
    highway::roadnet::reset();
}

TEST_CASE("roadfit: the road graph of the ambulances and lorries lies on the baked roads, and reaches the ends of the moved roads", "[roadfit]") {
    roads();
    REQUIRE(highway::ready());
    // (the lines as medic_world.cpp gives them)
    std::vector<npc::RoadGraph::LineIn> lines;
    for (int li = 0; li < highway::line_count(); ++li) {
        npc::RoadGraph::LineIn L;
        L.pts = highway::line_points(li);
        L.closed = li == 0;
        const float w = highway::line_width(li);
        L.lane = highway::line_is_ramp(li) || w < 0.45f ? 0.0f : (w < 0.9f ? 1.4f : 1.9f);
        L.half_w = 5.5f * w;
        for (int r = 0; r < 4; ++r) if (highway::ramp_line(r) == li) { L.oneway = true; if (r >= 2) std::reverse(L.pts.begin(), L.pts.end()); }
        lines.push_back(std::move(L));
    }
    npc::RoadGraph g;
    g.build(lines);
    REQUIRE(g.size() > 100);
    glm::vec3 where(0.0f);
    const float off = g.off_road(&where, 1.0f);
    INFO("the graph leaves the asphalt by " << off << " m at (" << where.x << ", " << where.z << ")");
    CHECK(off < 0.5f);
    // from the south highway's middle to the far end of each moved road, and back
    float len = 0, lo = 0, hi = 0, steep = 0; int bl = -1;
    REQUIRE(highway::south_highway(len, lo, hi, steep, bl));
    const std::vector<glm::vec3>& B = highway::line_points(bl);
    const int from = g.nearest(B[B.size() / 2]);
    struct End { const char* name; int line; };
    for (const End& e : { End{ "tower", highway::tower_road_line() }, End{ "hospital", highway::hospital_road_line() }, End{ "shoreside", highway::shoreside_road_line() },
                          End{ "power station", highway::power_road_line() } }) {      // Circuit staff take a separate commuter lane off this road.
        if (e.line < 0) continue;
        const std::vector<glm::vec3>& P = highway::line_points(e.line);
        // (its end away from the road it leaves: the one further from every other line's start is not known here - take both, the far one is the longer way)
        for (const glm::vec3& endp : { P.front(), P.back() }) {
            float nd = 0.0f;
            const int to = g.nearest(endp, &nd);
            INFO(e.name << ": end (" << endp.x << ", " << endp.z << "), the graph's nearest node " << nd << " m off");
            CHECK(nd < 12.0f);
            std::vector<int> path; float l = 0.0f;
            REQUIRE(g.route(from, to, path, &l));
            const std::vector<glm::vec3> way = g.lane_points(path);
            REQUIRE(way.size() >= 2);
            float worst = -1e9f; glm::vec3 at(0.0f);
            for (size_t i = 1; i < way.size(); ++i)
                for (int k = 0; k <= 4; ++k) { const glm::vec3 q = glm::mix(way[i - 1], way[i], float(k) / 4.0f); const float o = g.off_road_at(q); if (o > worst) { worst = o; at = q; } }
            INFO("its way leaves the asphalt by " << worst << " m at (" << at.x << ", " << at.z << ")");
            CHECK(worst < 0.5f);
        }
    }
    highway::roadnet::reset();
}

TEST_CASE("signal plan: Shoreside's lights hold the highway and the way out at lines on their lanes", "[signals][roadfit]") {
    roads();
    REQUIRE(highway::ready());
    highway::Junction M;
    REQUIRE(signal_plan::mouth_of(highway::shoreside_road_line(), M));
    CHECK(M.stop_side > 1.5f);                                     // (its mouth has no give-way dashes)
    const signal_plan::T P = signal_plan::plan(M, 1.5f, 0.0f);
    float len = 0, lo = 0, hi = 0, steep = 0; int bl = -1;
    REQUIRE(highway::south_highway(len, lo, hi, steep, bl));
    for (int a = 0; a < 2; ++a) CHECK(std::abs(off_line(highway::line_points(bl), P.app[a].stop) - signal_plan::kMainLane) < 0.4f);
    CHECK(std::abs(off_line(highway::line_points(highway::shoreside_road_line()), P.app[2].stop) - 1.5f) < 0.3f);
    // the quarter lies east of the highway: who drives south turns left into it, across the oncoming lane
    CHECK(P.out.x > 0.7f);
    CHECK(signal_plan::turner(P) == 0);
    CHECK(P.app[0].f.y > 0.7f);
    highway::roadnet::reset();
}

TEST_CASE("roadfit: all signal bases and cabinets clear the paving and slip lanes", "[signals][roadfit]") {
    roads();
    REQUIRE(highway::ready());
    int checked=0;
    auto verify=[&](const std::string& name, glm::vec2 foot, glm::vec2 f, bool ped=false) {
        INFO(name << " (" << foot.x << ", " << foot.y << ")");
        // Check the authored site itself so the runtime fallback cannot hide a bad export.
        CHECK(signal_plan::base_clear(foot,f,ped));
        ++checked;
    };
    for (const char* id : {"mall","works_depot"}) {
        const auto* place=places::home().find(id);
        REQUIRE(place);
        const auto data=res::read(std::string("asset:places/")+id+(std::string(id)=="mall" ? "/mall.col":"/depot.col"));
        REQUIRE(data.ok);
        for (const auto& m:place_marks::parse(data.text(),place->at)) {
            if (m.kind!="signal") continue;
            verify(m.name,xz(m.p),m.fwd(),m.name.ends_with(":walk"));
            if (m.name=="west:near") {
                const float offset=off_line(highway::line_points(0),xz(m.p));
                CHECK(offset>8.8f+.35f); // beyond the barrier and its footing
                CHECK(offset<10.f);      // the overhead head still serves the exit lane
            }
        }
    }
    highway::Junction M;
    REQUIRE(signal_plan::mouth_of(highway::tower_road_line(), M));
    const auto T=signal_plan::plan(M,1.5f,tower_walk());
    for (const auto& a:T.app) verify("tower",a.foot,a.f);
    REQUIRE(T.zebra.on);
    for (const auto& p:T.zebra.head) verify("tower:walk",p,T.zebra.walk,true);
    REQUIRE(signal_plan::mouth_of(highway::shoreside_road_line(), M));
    for (const auto& a:signal_plan::plan(M,1.5f,0.f).app) verify("shoreside",a.foot,a.f);
    for (const auto& J:highway::junctions()) {
        if (!J.on || J.kind!=highway::Junction::kMouth || J.tag!=highway::Junction::kTagAirfield) continue;
        const auto& P = highway::line_points(0);
        size_t ci=1;
        for (size_t i=2;i+1<P.size();++i)
            if (glm::distance(xz(P[i]),J.j)<glm::distance(xz(P[ci]),J.j)) ci=i;
        const auto d=glm::normalize(xz(P[ci+1])-xz(P[ci-1]));
        const auto f=-glm::normalize(J.w);
        for (const auto& a:signal_plan::approaches(J.j,d,J.j-f*11.f,f,2.5f))
            verify("airfield",a.foot,a.f);
    }
    CHECK(checked==32);

    // From Bruna Pass the old mast cleared the two through lanes but sat
    // almost on the centre of the Kestrel Court exit lane.
    const glm::vec2 old(1246.06f,1545.62f), f(std::sin(1.318f),-std::cos(1.318f));
    REQUIRE(highway::slip_lane_at(old.x,old.y,.3f));
    CHECK_FALSE(signal_plan::base_clear(old,f));
    const auto moved=signal_plan::site(old,f,signal_plan::right_of(f));
    REQUIRE(moved);
    CHECK(signal_plan::base_clear(*moved,f));
    CHECK(glm::distance(old,*moved)>2.5f);
    CHECK(std::abs(glm::dot(*moved-old,f))<.01f);
    highway::roadnet::reset();
}

TEST_CASE("roadfit: a clear board centre can leave a support on an exit lane", "[roadfit][signs]") {
    roads();
    REQUIRE(highway::ready());
    const glm::vec2 along(std::sin(1.318f),-std::cos(1.318f));
    const auto out=signal_plan::right_of(along);
    constexpr float half=.09f, spread=1.6f;
    const glm::vec2 exit(1246.06f,1545.62f);
    const auto centre=road_post::site(exit,out,half);
    REQUIRE(centre);
    CHECK(road_post::clear(*centre,half));
    CHECK_FALSE(road_post::clear(*centre-out*spread,half));
    const auto site=road_post::site(*centre,out,half,spread);
    REQUIRE(site);
    CHECK(glm::dot(*site-*centre,out)>0.f);
    CHECK(std::abs(glm::dot(*site-*centre,along))<.001f);
    for (float side : {-spread,spread}) {
        const auto foot=*site+out*side;
        for (float dx : {-half,half}) for (float dz : {-half,half})
            CHECK(highway::distance(foot.x+dx,foot.y+dz)>highway::kPaved);
    }
    CHECK(road_post::site(*site,out,half,spread)==site);

    highway::roadnet::reset();
}

TEST_CASE("roadfit: the 40 km/h sign at the Bruna hairpin stays on the verge", "[roadfit][signs]") {
    roads();
    REQUIRE(highway::ready());
    // The pass is baked into the volcano survey outside the traffic graph.
    const auto& pass=volcano::route();
    REQUIRE(pass.size()>2);
    const glm::vec2 old(-2537.44f,3190.34f);
    REQUIRE(highway::distance(old.x,old.y)>highway::kPaved);
    CHECK_FALSE(road_post::site(old,{1.f,0.f},.45f));
    road_signs::Input in;
    in.roads.push_back({"bruna_pass",pass,volcano::half_width/highway::kPaved});
    road_signs::Rules rules;
    REQUIRE(road_signs::parse("road bruna_pass speed 40\n",rules));
    in.supports_sign=[](const road_signs::Sign& s) {
        return road_post::site(xz(s.foot),{s.face.y,-s.face.x},.45f).has_value();
    };
    const auto signs=road_signs::generate(rules,in);
    int found=0;
    for (const auto& s : signs) {
        if (s.kind!=road_signs::Kind::Speed || s.dir!=1 || glm::distance(xz(s.foot),old)>30.f) continue;
        CHECK(s.value==40);
        CHECK(glm::distance(xz(s.foot),old)>10.f);
        CHECK(volcano::sample(s.foot.x,s.foot.z,false).road>volcano::half_width+.45f);
        ++found;
    }
    CHECK(found==1);
    highway::roadnet::reset();
}

// The shopping centre's authored stop lines and crossings must follow the baked roads.
TEST_CASE("roadfit: the shopping centre's stop lines, zebras and poles lie on the baked roads", "[roadfit][signals]") {
    roads();
    REQUIRE(highway::ready());
    const glm::vec3 O = places::home().origin("mall", glm::vec3(0.0f));
    const std::vector<glm::vec3>* Mp = highway::road_points("mall/main");
    const std::vector<glm::vec3>* Wp = highway::road_points("mall/west");
    std::ifstream f(res::where("assets/places/mall/mall.col"), std::ios::binary);
    if (O == glm::vec3(0.0f) || !Mp || !Wp || !f) { WARN("no shopping centre in this level - nothing checked"); highway::roadnet::reset(); return; }
    std::stringstream ss; ss << f.rdbuf();
    const std::vector<place_marks::Mark> marks = place_marks::parse(ss.str(), O);
    float len = 0, lo = 0, hi = 0, steep = 0; int bl = -1;
    REQUIRE(highway::south_highway(len, lo, hi, steep, bl));
    const std::vector<glm::vec3>& B = highway::line_points(bl);
    const std::vector<glm::vec3>& C = highway::line_points(0);
    auto p2 = [](const place_marks::Mark& m) { return glm::vec2(m.p.x, m.p.z); };
    struct Side { const char* mk; const std::vector<glm::vec3>* road; const std::vector<glm::vec3>* main; float half; };
    for (const Side& s : { Side{ "main", Mp, &B, highway::kPaved * highway::road_width("mall/main") }, Side{ "west", Wp, &C, highway::kPaved * highway::road_width("mall/west") } }) {
        // the way out's stop line: in the half of the side road that drives out, square across it
        const place_marks::Mark* sl = place_marks::find(marks, "stopline", s.mk);
        REQUIRE(sl);
        INFO(s.mk << ": stop line (" << sl->p.x << ", " << sl->p.z << "), the road's asphalt " << s.half << " m either side");
        glm::vec2 way; float side = 0.0f;
        const float d = off_line(*s.road, p2(*sl), &way, &side);
        CHECK(d < s.half - 0.8f);
        CHECK(std::abs(glm::dot(way, sl->fwd())) > 0.97f);
        CHECK(side * glm::dot(way, sl->fwd()) > 0.0f);                 // (right of the way it is driven)
        // its zebra: on the side road, square over it, no wider than the mouth
        const place_marks::Mark* zb = place_marks::find(marks, "crossing", s.mk);
        REQUIRE(zb);
        CHECK(off_line(*s.road, p2(*zb), &way) < 1.5f);
        CHECK(std::abs(glm::dot(way, zb->fwd())) < 0.2f);
        // the poles of the public road's two ways: on a verge, not in a lane, within the junction
        for (const char* suf : { ":near", ":far", ":corner_near", ":corner_far", ":out" }) {
            const place_marks::Mark* pm = place_marks::find(marks, "signal", (std::string(s.mk) + suf).c_str());
            if (!pm) continue;
            INFO("pole " << s.mk << suf << " (" << pm->p.x << ", " << pm->p.z << ")");
            CHECK(off_line(*s.main, p2(*pm)) > kLaneEdge + 0.5f);
            CHECK(off_line(*s.main, p2(*pm)) < 40.0f);
            CHECK(off_line(*s.road, p2(*pm)) > s.half - 0.3f);         // (not on the side road's asphalt)
        }
    }
    // the crossroads on the south highway: its two stop lines in their lanes, each way's own pole a little past its line
    for (const char* nm : { "main:sb", "main:nb" }) {
        const place_marks::Mark* sl = place_marks::find(marks, "stopline", nm);
        REQUIRE(sl);
        INFO(nm << " (" << sl->p.x << ", " << sl->p.z << ")");
        glm::vec2 way; float side = 0.0f;
        const float d = off_line(B, p2(*sl), &way, &side);
        CHECK(d > 0.5f);
        CHECK(d < kLaneEdge);
        CHECK(std::abs(glm::dot(way, sl->fwd())) > 0.98f);
        CHECK(side * glm::dot(way, sl->fwd()) > 0.0f);
        const place_marks::Mark* pole = place_marks::find(marks, "signal", std::string(nm) == "main:sb" ? "main:near" : "main:far");
        REQUIRE(pole);
        const float past = glm::dot(p2(*pole) - p2(*sl), sl->fwd());
        INFO("its pole " << past << " m past the line");
        CHECK(past > -0.5f);
        CHECK(past < 4.0f);
        CHECK(glm::dot(p2(*pole) - p2(*sl), glm::vec2(-sl->fwd().y, sl->fwd().x)) > 1.5f);      // (on its right-hand verge)
        CHECK(glm::dot(pole->fwd(), sl->fwd()) > 0.9f);                                           // (and faces its traffic)
    }
    highway::roadnet::reset();
}
