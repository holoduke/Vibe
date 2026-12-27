// THE JUNCTIONS WITH TWO LANES EACH WAY - the hotel's, the airbase's, and Shoreside's, which has no gates (src/engine/gate_junction.h, gate_lanes.h, gate_sites.h,
// signal_plan.h plan_lanes) - held to the baked roads: two lanes in and two out, the highway two lanes each way there, four gates
// a direction.
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include "engine/commute_lanes.h"
#include "engine/highway.h"
#include "engine/highway_roadnet.h"
#include "engine/gate_junction.h"
#include "engine/bus_station.h"
#include "engine/gate_sites.h"
#include "engine/resource.h"
#include "engine/service_sites.h"
#include "engine/signal_plan.h"
#include "engine/terrain.h"
#include "engine/tower_access.h"
#include "npc/commute.h"
#include "npc/road_graph.h"
#include "npc/vehicle_space.h"

#include <cmath>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using namespace vibe;
namespace hj = vibe::gate_junction;

namespace {
using Way = hj::Way;
glm::vec2 xz(glm::vec3 p) { return glm::vec2(p.x, p.z); }
const glm::vec3 kPlace(kTowerX, kTowerH, kTowerZ);
constexpr hj::Who kHotel = hj::Who::Hotel, kBase = hj::Who::Airbase, kShore = hj::Who::Shoreside;

struct Roads {
    std::vector<glm::vec3> H, T;
    highway::Junction M;
    hj::Lanes L;
    hj::Who who;
    hj::Site S;
    explicit Roads(hj::Who w = hj::Who::Hotel) : who(w), S(hj::site(w)) {
        highway::roadnet::reset();
        std::ifstream f(res::where(highway::roadnet::kFile), std::ios::binary);
        const std::vector<uint8_t> file((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        std::string why;
        if (!highway::roadnet::load(file, highway::roadnet::kWaterLevel, &why)) highway::roadnet::search(highway::roadnet::kWaterLevel);
        INFO(hj::name_of(w));
        REQUIRE(hj::side_line(w) >= 0);
        hj::Built B = hj::build(w);
        M = B.M; H = B.main; T = B.side; L = B.L;
        REQUIRE(L.ok);
    }
    ~Roads() { highway::roadnet::reset(); }
    glm::vec2 plaza(glm::vec3 p) const { return glm::vec2(p.x - S.at.x, S.at.z - p.z); }      // X east, Y north
    glm::vec2 at(float X, float Y) const { return glm::vec2(S.at.x + X, S.at.z - Y); }
};
float to_way(const Way& w, glm::vec2 q) {
    float best = 1e9f;
    for (size_t i = 0; i + 1 < w.size(); ++i) {
        const glm::vec2 a = xz(w[i]), ab = xz(w[i + 1]) - a;
        const float l2 = glm::dot(ab, ab);
        const float t = l2 > 1e-8f ? std::clamp(glm::dot(q - a, ab) / l2, 0.0f, 1.0f) : 0.0f;
        best = std::min(best, glm::distance(q, a + ab * t));
    }
    return best;
}
// The nearest two ways come to each other.
float apart(const Way& a, const Way& b) { float d = 1e9f; for (const glm::vec3& p : a) d = std::min(d, to_way(b, xz(p))); for (const glm::vec3& p : b) d = std::min(d, to_way(a, xz(p))); return d; }
glm::vec2 plaza(glm::vec3 p) { return glm::vec2(p.x - kTowerX, kTowerZ - p.z); }      // (the hotel's)
}  // namespace

TEST_CASE("gate junction: every lane lies on paving wide enough for it, without a kink", "[hotel][roadfit]") {
    const hj::Who who = GENERATE(kHotel, kBase, kShore);
    INFO(hj::name_of(who));
    const Roads R(who);
    struct N { std::string name; const Way* w; };
    std::vector<N> all{ { "south", &R.L.near_way }, { "north", &R.L.far_way }, { "in from the north", &R.L.in[0] }, { "in from the south", &R.L.in[1] },
                        { "out to the north", &R.L.out[0] }, { "out to the south", &R.L.out[1] }, { "merge north", &R.L.merge[0] }, { "merge south", &R.L.merge[1] } };
    if (!R.S.gates) { all.push_back({ "the side road in", &R.L.side_in }); all.push_back({ "the side road out", &R.L.side_out }); }
    for (int g = 0; g < (R.S.gates ? hj::kGates : 0); ++g) { all.push_back({ "gate in " + std::to_string(g), &R.L.gate_in[size_t(g)] }); all.push_back({ "gate out " + std::to_string(g), &R.L.gate_out[size_t(g)] }); }
    for (const N& n : all) {
        INFO(n.name);
        REQUIRE(n.w->size() >= 3);
        glm::vec3 kink(0.0f);
        const float turn = cm_worst_turn(*n.w, &kink);
        INFO("sharpest turn " << turn << " degrees at (" << kink.x << ", " << kink.z << ")");
        CHECK(turn < 22.0f);
        for (size_t i = 0; i < n.w->size(); ++i) {
            const glm::vec3 p = (*n.w)[i];
            const glm::vec2 q = R.plaza(p);
            CAPTURE(p.x, p.y, p.z);
            CHECK(std::isfinite(p.y));
            if (i) CHECK(glm::distance(xz(p), xz((*n.w)[i - 1])) < 14.0f);
            if (!R.S.gates && !(p.z > R.H.back().z - 2.0f && p.z > 5000.0f)) {      // (its road is narrow: a car's half width and a hand to either side is still asphalt)
                const glm::vec2 t = glm::normalize(xz((*n.w)[std::min(i + 1, n.w->size() - 1)]) - xz((*n.w)[i ? i - 1 : 0]));
                for (const float o : { -1.05f, 1.05f }) { CAPTURE(o); CHECK(highway::distance(p.x - t.y * o, p.z + t.x * o) < highway::kPaved); }
            }
            else if (q.x >= hj::kPlazaE || std::abs(q.y) > 40.0f) {      // (on the roads: a car's half width and a hand inside the asphalt's edge)
                if (q.x > hj::kPlazaE + 0.1f || std::abs(q.y) > 40.0f) CHECK(highway::distance(p.x, p.z) < highway::kPaved - 1.2f);
            } else if (q.x > hj::kSlabE + 3.0f) CHECK(std::abs(q.y) < hj::kHalf - 1.2f);
        }
    }
    // the through lane that swings out does it so gently that nobody brakes for it
    float r_min = 1e9f;
    for (size_t i = 2; i + 2 < R.L.far_way.size(); ++i) {
        const glm::vec2 a = xz(R.L.far_way[i - 2]), b = xz(R.L.far_way[i]), c = xz(R.L.far_way[i + 2]);
        const float cr = std::abs((b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x));
        if (glm::distance(b, R.M.j) < 135.0f && cr > 1e-4f) r_min = std::min(r_min, glm::distance(a, b) * glm::distance(b, c) * glm::distance(a, c) / (2.0f * cr));
    }
    INFO("the through lane's tightest radius " << r_min);
    CHECK(r_min > 130.0f);
}

TEST_CASE("gate junction: nobody shares a lane with another stream, and the ways that are always green cross nobody's", "[hotel][roadfit]") {
    const hj::Who who = GENERATE(kHotel, kBase, kShore);
    INFO(hj::name_of(who));
    const Roads R(who);
    const hj::Lanes& L = R.L;
    // in from both sides and out to both sides, side by side on the hotel's road
    if (R.S.gates) CHECK(apart(L.in[0], L.in[1]) > 2.6f);
    else {      // (Shoreside: both turns in end on its one lane in, well apart, and the ways out begin on its one lane out)
        CHECK(to_way(L.side_in, xz(L.in[0].back())) < 0.1f); CHECK(to_way(L.side_in, xz(L.in[1].back())) < 0.1f);
        CHECK(glm::distance(L.in[0].back(), L.in[1].back()) > 5.0f); CHECK(glm::distance(L.out[0].front(), L.out[1].front()) > 5.0f);
        CHECK(glm::distance(L.in[0].back(), L.side_in.front()) < 0.1f); CHECK(glm::distance(L.side_out.back(), L.out[1].front()) < 0.1f);
        CHECK(to_way(L.side_out, xz(L.out[0].front())) < 0.1f);
    }
    if (R.S.gates) CHECK(apart(L.out[0], L.out[1]) > 2.6f);
    CHECK(apart(L.in[0], L.out[0]) > 2.6f);
    CHECK(apart(L.in[0], L.out[1]) > 2.6f);
    CHECK(apart(L.in[1], L.out[1]) > 2.6f);      // (they are green together: phase 1)
    // the far side's through lane
    CHECK(apart(L.far_way, L.out[1]) > 2.6f);
    auto near_j = [&](const Way& w) { Way q; for (const glm::vec3& p : w) if (glm::distance(xz(p), R.M.j) < 45.0f) q.push_back(p); return q; };
    CHECK(apart(near_j(L.far_way), near_j(L.in[1])) > 2.6f);
    CHECK(apart(near_j(L.far_way), near_j(L.out[0])) > 2.6f);
    CHECK(apart(near_j(L.near_way), near_j(L.in[0])) > 2.6f);
    CHECK(apart(near_j(L.near_way), Way(L.out[1].end() - 8, L.out[1].end())) > 2.6f);
    // and the two left turns do cross the southbound lane (else the lights would guard nothing)
    CHECK(apart(L.near_way, L.in[1]) < 0.7f);
    CHECK(apart(L.near_way, L.out[0]) < 0.7f);
}

TEST_CASE("gate junction: six lanes stop at lines of their own, each under its light", "[hotel][signals][roadfit]") {
    const hj::Who who = GENERATE(kHotel, kBase, kShore);
    INFO(hj::name_of(who));
    const Roads R(who);
    const signal_plan::T6 P = hj::lights(who, R.M, who == kHotel ? 2.0f : 0.0f);
    const Way* way[6] = { &R.L.near_way, &R.L.in[0], &R.L.in[1], &R.L.far_way, &R.L.out[0], &R.L.out[1] };
    for (size_t i = 0; i < 6; ++i) {
        const signal_plan::Approach& A = P.lane[i].a;
        INFO(P.lane[i].name);
        CHECK(to_way(*way[i], A.stop) < 0.25f);
        CHECK(highway::distance(A.stop.x, A.stop.y) < highway::kPaved - 1.4f);
        CHECK(highway::distance(A.foot.x, A.foot.y) > highway::kPaved + 0.4f);      // (its mast stands off the asphalt)
        // the way through the middle begins after the line and is held by it: nobody else's lane runs over the same line
        for (size_t k = 0; k < 6; ++k) if (k != i && P.lane[k].mast == P.lane[i].mast) CHECK(to_way(*way[k], A.stop) > 2.9f);
    }
    // two ways that cross are never green together
    auto green = [&](size_t i, int ph) { return P.lane[i].phase == ph || (P.lane[i].also >> ph & 1u) != 0u; };
    auto part = [&](size_t i) { Way q; for (const glm::vec3& p : *way[i]) if (glm::distance(xz(p), R.M.j) < 40.0f) q.push_back(p); return q; };
    for (size_t a = 0; a < 6; ++a) for (size_t b = a + 1; b < 6; ++b) {
        if (P.lane[a].mast == P.lane[b].mast || apart(part(a), part(b)) > 2.2f) continue;
        INFO(P.lane[a].name << " and " << P.lane[b].name);
        for (int ph = 0; ph < 3; ++ph) CHECK_FALSE((green(a, ph) && green(b, ph)));
    }
}

TEST_CASE("gate plaza: each gate has a lane of its own from the road to the car park's aisle", "[hotel][roadfit]") {
    const hj::Who who = GENERATE(kHotel, kBase);
    INFO(hj::name_of(who));
    const Roads R(who);
    for (int g = 0; g < hj::kGates; ++g) {
        INFO("gate " << g);
        const Way &in = R.L.gate_in[size_t(g)], &out = R.L.gate_out[size_t(g)];
        CHECK(to_way(in, R.at(hj::kGateIn, hj::lane_y(g))) < 0.05f);
        CHECK(to_way(out, R.at(hj::kGateOut, -hj::lane_y(g))) < 0.05f);
        // on the road's lane at one end, along the aisle at the other
        const int r = hj::road_lane_of(g);
        CHECK(to_way(R.L.in[r == 0 ? 1 : 0], xz(in.front())) < 0.3f);
        CHECK(std::abs(R.plaza(in.back()).x - R.S.aisle) < 0.3f);
        if (R.S.out_y == 0.0f) CHECK(std::abs(R.plaza(out.front()).x - R.S.aisle) < 0.3f);
        else CHECK(std::abs(R.plaza(out.front()).y - R.S.out_y) < 0.01f);      // (off the base's own road)
        if (g % 2 == 0) CHECK(glm::distance(xz(out.back()), xz(R.L.out[r == 0 ? 0 : 1].front())) < 0.5f);
        else CHECK(to_way(R.L.gate_out[size_t(g - 1)], xz(out.back())) < 0.3f);
        // a gate's lane is alone between its kerbs
        for (int k = 0; k < g; ++k) {
            const Way &o = R.L.gate_in[size_t(k)], &q = R.L.gate_out[size_t(k)];
            for (const glm::vec3& p : in) if (R.plaza(p).x < hj::kFanW && R.plaza(p).x > hj::kGateIn - 1.0f) CHECK(to_way(o, xz(p)) > 4.0f);
            for (const glm::vec3& p : out) if (R.plaza(p).x < hj::kFanOutW && R.plaza(p).x > hj::kGateOut - 4.0f) CHECK(to_way(q, xz(p)) > 4.0f);
        }
    }
}

TEST_CASE("gate junction: the service vehicles' road graph drives in and out by its lanes", "[hotel][roadgraph]") {
    const hj::Who who = GENERATE(kHotel, kBase, kShore);
    INFO(hj::name_of(who));
    const Roads R(who);
    npc::RoadGraph g;
    g.build(service_sites::roads(nullptr, nullptr, true));
    REQUIRE(g.size() > 100);
    const bool near_on = hj::runs_near(R.H, R.T, R.M.j);
    auto on_highway = [&](float past) {      // (metres past J, the near way: at the hotel to the south, at Shoreside to the north)
        const float s = cm_u_near(R.H, R.M.j);
        glm::vec2 f; return cm_at(R.H, s + (near_on ? past : -past), f);
    };
    const int gate = g.nearest(R.T.back()), north = g.nearest(on_highway(-420.0f)), south = g.nearest(on_highway(420.0f));
    const std::vector<Way> W = hj::ways(R.L);
    REQUIRE(W.size() == 5);
    struct Trip { const char* name; int a, b; size_t way; };
    for (const Trip& k : { Trip{ "in from the north", north, gate, 0 }, Trip{ "in from the south", south, gate, 1 }, Trip{ "out to the north", gate, north, 2 }, Trip{ "out to the south", gate, south, 3 } }) {
        INFO(k.name);
        std::vector<int> path; float l = 0.0f;
        REQUIRE(g.route(k.a, k.b, path, &l));
        const Way way = g.lane_points(path);
        REQUIRE(way.size() > 10);
        // round the middle it is that way's own points
        int n = 0;
        for (const glm::vec3& p : way) if (glm::distance(xz(p), R.M.j) < 40.0f) { ++n; CHECK(to_way(W[k.way], xz(p)) < 0.05f); }
        CHECK(n > 8);
        glm::vec3 kink(0.0f);
        // (Shoreside's road is judged near its junction: the graph runs on into the quarter's gate)
        Way bent; for (const glm::vec3& p : way) if (R.S.gates || glm::distance(xz(p), R.M.j) < 110.0f) bent.push_back(p);
        const float turn = cm_worst_turn(bent, &kink);
        INFO("sharpest turn " << turn << " at (" << kink.x << ", " << kink.z << ")");
        CHECK(turn < (R.S.gates ? 25.0f : 30.0f));      // (Shoreside's road bends on 45 m of radius, and the graph has a point every ten metres)
        float off = -1e9f; glm::vec3 at(0.0f);
        for (const glm::vec3& p : way) if (const float o = g.off_road_at(p); o > off) { off = o; at = p; }
        INFO("off the asphalt by " << off << " at (" << at.x << ", " << at.z << ")");
        CHECK(off < 0.5f);
    }
    // straight on along the highway stays straight on, the far way beside who waits to turn left
    std::vector<int> path; float l = 0.0f;
    REQUIRE(g.route(north, south, path, &l));
    for (const glm::vec3& p : g.lane_points(path)) if (glm::distance(xz(p), R.M.j) < 40.0f) CHECK(to_way(R.L.near_way, xz(p)) < 0.6f);
    path.clear();
    REQUIRE(g.route(south, north, path, &l));
    for (const glm::vec3& p : g.lane_points(path)) if (glm::distance(xz(p), R.M.j) < 40.0f) CHECK(to_way(R.L.far_way, xz(p)) < 0.6f);
}

TEST_CASE("hotel plaza: the ambulances drive in and out through a gate's lane", "[hotel][medic]") {
    Roads R;
    npc::MedicSite S;
    tower::add_ambulance_access(S, kPlace);
    REQUIRE(!S.access.empty());
    for (const auto& a : S.access) {
        for (const Way* w : { &a.entry, &a.exit }) {
            CHECK(cm_worst_turn(*w) < 75.0f);
            bool gate = false;
            for (size_t i = 0; i + 1 < w->size(); ++i) for (int k = 0; k <= 10; ++k) {
                const glm::vec2 q = plaza(glm::mix((*w)[i], (*w)[i + 1], float(k) / 10.0f));
                if (q.x < hj::kSlabE + 4.0f || q.x > hj::kPlazaE) continue;
                CHECK(std::abs(q.y) < hj::kHalf - 1.2f);
                const float at = q.y > 0.0f ? hj::kGateIn : hj::kGateOut;
                if (std::abs(q.x - at) < 2.0f) { gate = true; CHECK(std::abs(std::abs(q.y) - hj::lane_y(1)) < 0.3f); }
            }
            CHECK(gate);
        }
    }
}

TEST_CASE("hotel plaza: the trips share out over the gates of the way they come and go", "[hotel][commute]") {
    Roads R;
    npc::Road road{ highway::course_length(), [](float s, glm::vec3& p, glm::vec2& d) { return highway::point_along(s, p, d); } };
    npc::CommuteSetup s;
    auto add = [&](std::string name, Way w, bool minor, bool attach, int rank = 0, int bank = 0) {
        npc::CommuteLane l; l.name = std::move(name); l.pts = std::move(w); l.v_max = 14.0f; l.minor = minor; l.attach = attach; l.rank = rank; l.bank = bank;
        s.lanes.push_back(std::move(l)); return int(s.lanes.size()) - 1;
    };
    const int sb = add("south-sb", R.L.near_way, false, false), nb = add("south-nb", R.L.far_way, false, false);
    add("hotel-from-north", R.L.in[0], false, true); add("hotel-from-south", R.L.in[1], false, true);
    add("hotel-to-north", R.L.out[0], false, true); add("hotel-to-south", R.L.out[1], false, true);
    add("hotel-merge-north", R.L.merge[0], true, true); add("hotel-merge-south", R.L.merge[1], true, true);
    for (int g = 0; g < hj::kGates; ++g) add("hotel-in-" + std::to_string(g + 1), R.L.gate_in[size_t(g)], g > 0, true, g, 1 + hj::road_lane_of(g));
    // (the car park in small: up the east aisle, round a loop and back down it)
    Way loop{ R.L.aisle_in };
    auto P = [&](float X, float Y) { return glm::vec3(kTowerX + X, kTowerH + 0.06f, kTowerZ - Y); };
    for (float Y = 14.0f; Y < 56.0f; Y += 3.0f) loop.push_back(P(100.0f, Y));
    cm_curve(loop, xz(P(90.0f, 67.0f)), glm::vec2(-1.0f, 0.0f), kTowerH + 0.06f);
    cm_curve(loop, xz(P(80.0f, 57.0f)), glm::vec2(0.0f, 1.0f), kTowerH + 0.06f);
    for (float Y = 54.0f; Y > -55.0f; Y -= 3.0f) loop.push_back(P(80.0f, Y));
    cm_curve(loop, xz(P(90.0f, -67.0f)), glm::vec2(1.0f, 0.0f), kTowerH + 0.06f);
    cm_curve(loop, xz(P(100.0f, -57.0f)), glm::vec2(0.0f, -1.0f), kTowerH + 0.06f);
    loop.push_back(R.L.aisle_out);
    const int park = add("park", loop, false, true);
    for (int g = 0; g < hj::kGates; ++g) add("hotel-out-" + std::to_string(g + 1), R.L.gate_out[size_t(g)], g % 2 != 0, true, g, 3 + hj::road_lane_of(g));
    s.homes.push_back({ "north", sb, nb });
    s.homes.push_back({ "south", nb, sb });
    for (float Y : { 30.0f, 0.0f, -20.0f }) s.bays.push_back({ P(75.5f, Y), -1.5707963f, park });
    s.walk = { P(70.0f, 20.0f), P(60.0f, 20.0f) };
    npc::Commute C;
    REQUIRE(C.build(s, road, 1.9f));
    auto gates = [&](const std::string& through) {      // (the gates six trips take)
        std::set<int> seen;
        for (int k = 0; k < 6; ++k) {
            std::vector<glm::vec4> pts;
            REQUIRE(C.route(through, pts));
            Way w; for (const glm::vec4& p : pts) w.push_back(glm::vec3(p));
            for (int g = 0; g < hj::kGates; ++g) {
                if (to_way(w, glm::vec2(kTowerX + hj::kGateIn, kTowerZ - hj::lane_y(g))) < 0.3f) seen.insert(g + 1);
                if (to_way(w, glm::vec2(kTowerX + hj::kGateOut, kTowerZ + hj::lane_y(g))) < 0.3f) seen.insert(-(g + 1));
            }
        }
        return seen;
    };
    CHECK(gates("from:north") == std::set<int>{ 3, 4 });      // (the outer lane in: the right turn)
    CHECK(gates("from:south") == std::set<int>{ 1, 2 });
    CHECK(gates("home") == std::set<int>{ -1, -2 });          // (back to the north: the inner lane out)

    // A SAVE FROM BEFORE THE LANES CHANGED: the same world with two lanes more in front of the others. Its trips name lanes by
    // number, so none may be driven on: every car is at home or in its bay, and the traffic goes on from there.
    npc::CommuteSetup s2 = s;
    npc::CommuteLane extra; extra.name = "new"; extra.attach = false;
    for (int i = 0; i < 20; ++i) extra.pts.push_back(glm::vec3(5000.0f + 5.0f * float(i), 60.0f, 5000.0f));
    s2.lanes.insert(s2.lanes.begin(), 2, extra);
    for (auto& h : s2.homes) { h.out_lane += 2; h.in_lane += 2; }
    for (auto& b : s2.bays) b.aisle += 2;
    s2.homes.push_back({ "late", sb + 2, nb + 2, 0.0f, -1, 5 });
    C.populate(7, 24);
    for (int k = 0; k < 600; ++k) C.step(0.1f, {}, {}, 8.0f);
    npc::Commute D;
    REQUIRE(D.build(s2, road, 1.9f));
    D.populate(7, 24);
    REQUIRE(D.restore_moving(C.moving()));
    for (int k = 0; k < 1200; ++k) D.step(0.1f, {}, {}, 8.0f);
    std::vector<npc::View> V;
    D.views(V, 0);
    for (const npc::View& v : V) if (v.kind == npc::Kind::Car && !v.hidden && plaza(v.pos).x > hj::kPlazaE) {
        CAPTURE(v.pos.x, v.pos.z);
        CHECK(highway::distance(v.pos.x, v.pos.z) < highway::kPaved);
    }
}


// THE BUS STATION IN FRONT OF THE AIRBASE (engine/bus_station.h): for each way round and each bay a line in and a line out.
TEST_CASE("bus station: the buses' lines begin and end in the coast road's lane, never bend sharper than a bus and stay on what is paved", "[hotel][busstation]") {
    const Roads R(kBase);
    const auto ways = bus_station::lines(gate_junction::build(kBase), R.S);
    using namespace bus_station;
    CHECK(R.S.yard_x == kOutX);             // (the road's paint leaves the way out its gap there)
    const float cx = 0.5f * (kInX + kOutX), r = 0.5f * (kInX - kOutX);
    // how far off the yard's paving a point is: the ring from the green's kerb to the platform's
    const auto off_yard = [&](glm::vec2 q) {
        const float d = q.y > kLoopY ? glm::distance(q, glm::vec2(cx, kLoopY)) - r : std::abs(q.x - cx) - r;
        return std::max(d - kAside - 0.05f, -d - 0.05f);
    };
    for (int k = 0; k < 2; ++k) {
        INFO((k ? "to the south" : "to the north"));
        REQUIRE(ways[size_t(k)].size() == size_t(2 * kBays));
        int homes = 0;
        for (const bus_station::Line& B : ways[size_t(k)]) {
            CAPTURE(B.bay);
            homes += B.home;
            CHECK(B.home == ((B.bay < kBays) == (k == 0)));
            REQUIRE(B.in.size() > 20); REQUIRE(B.out.size() > 20);
            // it stands at its bay, in line with the platform, and drives out the way it stands
            const glm::vec2 bay = xz(B.in.back());
            CHECK(glm::distance(bay, R.at(bay_x(B.bay), bay_y(B.bay))) < 0.01f);
            CHECK(glm::distance(bay, xz(B.out.front())) < 0.01f);
            const glm::vec2 e = glm::normalize(bay - xz(B.in[B.in.size() - 2])), f = glm::normalize(xz(B.out[1]) - bay);
            CHECK(std::abs(e.x) < 0.09f); CHECK(std::abs(f.x) < 0.09f); CHECK(glm::dot(e, f) > 0.99f);
            // both ends: a lane of the coast road, 1.9 m from its middle
            for (const glm::vec3& p : { B.in.front(), B.out.back() }) { INFO("end (" << p.x << ", " << p.z << ")"); CHECK(std::abs(to_way(R.H, xz(p)) - hj::kInner) < 0.25f); }
            for (const auto* w : { &B.in, &B.out }) {
                float s = 0.0f;
                for (size_t i = 1; i + 1 < w->size(); ++i) {
                    const glm::vec2 a = xz((*w)[i]) - xz((*w)[i - 1]), b = xz((*w)[i + 1]) - xz((*w)[i]);
                    const float la = glm::length(a), lb = glm::length(b);
                    s += la;
                    const glm::vec2 q = R.plaza((*w)[i]);
                    CAPTURE(q.x, q.y, s, (w == &B.in));
                    CHECK(la < 16.0f);
                    const float turn = std::acos(std::clamp(glm::dot(a / la, b / lb), -1.0f, 1.0f));
                    CHECK((turn < 0.03f || 0.5f * (la + lb) / turn > 5.9f));      // (the radius it is driven at)
                    // on the coast road, the base's road or the yard's paving
                    if (highway::distance((*w)[i].x, (*w)[i].z) > highway::kPaved - 1.3f) CHECK(off_yard(q) < 8.0f * std::max(0.0f, 1.0f - (q.y - 6.0f) / 8.0f));      // (the mouths flare: 14 m wider at the road, make_air_gate.py)
                }
            }
            // the crossings, in order: out of its bay, before the lanes in, and out of them again
            REQUIRE(B.cross_in.size() == 1); REQUIRE(B.cross_out.size() == 3);
            CHECK(B.cross_in[0].hold < B.cross_in[0].over);
            CHECK(B.cross_out[0].hold < B.cross_out[0].over); CHECK(B.cross_out[0].over <= B.cross_out[1].hold); CHECK(B.cross_out[1].hold < B.cross_out[1].over);
            CHECK(B.cross_out[1].over + 10.0f < B.cross_out[2].hold); CHECK(B.cross_out[2].hold + 15.0f < B.cross_out[2].over);      // (into the through lane)
            // the ground it asks for to pull out ends where it is IN the passing lane, not beside it: else who comes past stands before that ground
            // with his tail in its way, for good
            float s = 0.0f;
            for (size_t i = 1; i < B.out.size(); ++i) {
                s += glm::distance(xz(B.out[i]), xz(B.out[i - 1]));
                const glm::vec2 q = R.plaza(B.out[i]);
                if (s < B.cross_out[0].over || s > B.cross_out[1].hold) continue;
                CAPTURE(q.x, q.y, s);
                CHECK(std::abs((q.y > kLoopY ? glm::distance(q, glm::vec2(cx, kLoopY)) : std::abs(q.x - cx)) - r) < 0.6f);
            }
        }
        CHECK(homes == kBays);
    }
    // the platform lies clear of the fence
    CHECK(bay_x(0) - kPlatEdge - kPlatDeep > 131.0f + 2.5f);
}

// Every bay is free of the others: in and out with a bus standing in each of them, never nearer than 0.3 m.
TEST_CASE("bus station: a bus gets into every bay and out of it past the buses that stand in all the others", "[hotel][busstation]") {
    const Roads R(kBase);
    using namespace bus_station;
    constexpr float kHalfL = 4.45f, kHalfW = 1.25f;
    for (const auto& way : bus_station::lines(gate_junction::build(kBase), R.S)) for (const bus_station::Line& B : way) {
        CAPTURE(B.bay);
        for (const auto* w : { &B.in, &B.out }) for (size_t i = 1; i < w->size(); ++i) {
            const glm::vec2 a = xz((*w)[i - 1]), d = xz((*w)[i]) - a;
            for (float t = 0.0f; t < 1.0f; t += 0.25f) {
                const glm::vec2 p = a + d * t;
                const npc::VBox me = npc::vs_box(1, glm::vec3(p.x, 0.0f, p.y), std::atan2(d.x, -d.y), kHalfL, kHalfW);
                for (int b = 0; b < 2 * kBays; ++b) {
                    if (b == B.bay) continue;
                    const glm::vec2 at = R.at(bay_x(b), bay_y(b));
                    const glm::vec2 q = R.plaza(glm::vec3(p.x, 0.0f, p.y));
                    CAPTURE(b, q.x, q.y, (w == &B.in));
                    CHECK(npc::vs_gap(me, npc::vs_box(2, glm::vec3(at.x, 0.0f, at.y), 0.0f, kHalfL, kHalfW)) > 0.3f);
                }
            }
        }
    }
}
