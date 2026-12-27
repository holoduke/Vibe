#include "engine/road_signs.h"
#include "engine/vk_engine/sign_kit.h"

#include <catch2/catch_test_macros.hpp>

#include <fstream>
#include <sstream>

using namespace vibe;
using namespace vibe::road_signs;

TEST_CASE("road sign returns join the rounded front to its backing in either orientation", "[signs]") {
    for (float direction : {-1.f,1.f}) {
        game::LevelMesh parts[sign_kit::kCols];
        sign_kit::Pen p;
        p.m = parts;
        p.face.z = direction;
        p.board(sign_kit::White,sign_kit::Blue,-.95f,1.8f,.95f,2.4f,.03f,.08f);
        const auto& steel=parts[sign_kit::Steel];
        const auto& white=parts[sign_kit::White];
        REQUIRE_FALSE(white.verts.empty());
        const auto meets=[&](glm::vec3 q) {
            for (const auto& v : steel.verts)
                if (glm::distance(q,v.p)<1e-5f) return true;
            return false;
        };
        for (const auto& v : white.verts) {
            if (std::abs(v.p.x)<.001f && std::abs(v.p.y-2.1f)<.001f) continue;
            CHECK(meets(v.p));
            CHECK(meets(v.p-p.face*.014f));
        }
        for (size_t i=0;i<steel.idx.size();i+=3) {
            const auto& a=steel.verts[steel.idx[i]];
            const auto& b=steel.verts[steel.idx[i+1]];
            const auto& c=steel.verts[steel.idx[i+2]];
            CHECK(glm::dot(glm::cross(b.p-a.p,c.p-a.p),a.n)>0.f);
        }
    }
}

namespace {
// A straight road from a to b, points 10 m apart, level at y.
Road line(const char* name, glm::vec2 a, glm::vec2 b, float k = 1.0f, int oneway = 0) {
    Road r; r.name = name; r.k = k; r.oneway = oneway;
    const float len = glm::distance(a, b);
    const int n = int(len / 10.0f);
    for (int i = 0; i <= n; ++i) { const glm::vec2 p = glm::mix(a, b, float(i) / float(n)); r.p.push_back(glm::vec3(p.x, 50.0f, p.y)); }
    return r;
}
// A main road west to east along z = 0 (4 km), a side road leaving it northward at x = 2000 to a mine 800 m off,
// an airfield beside the main road at x = 3000 (200 m south of it).
Input country() {
    Input in;
    in.roads.push_back(line("main", { 0.0f, 0.0f }, { 4000.0f, 0.0f }));
    in.roads.push_back(line("mine_road", { 2000.0f, -7.0f }, { 2000.0f, -807.0f }, 0.47f));
    in.place = [](std::string_view id, glm::vec2& at) {
        if (id == "mine") { at = { 2000.0f, -807.0f }; return true; }
        if (id == "airfield") { at = { 3000.0f, 200.0f }; return true; }
        return false;
    };
    return in;
}
const char* kRules =
    "road main speed 80\n"
    "road mine_road speed 30 mouth stop\n"
    "dest mine place mine \"Mine\"\n"
    "dest airfield place airfield \"Airfield\" advance 500\n"
    "ahead aircraft place airfield 600\n"
    "enter unpaved mine_road 40 \"Unpaved road\"\n"
    "end deadend mine_road 60\n";
std::vector<const Sign*> of(const std::vector<Sign>& v, Kind k, int road = -1, int dir = 0) {
    std::vector<const Sign*> o;
    for (const Sign& s : v) if (s.kind == k && (road < 0 || s.road == road) && (dir == 0 || s.dir == dir)) o.push_back(&s);
    return o;
}
const Row* row(const Sign& s, const char* text) { for (const Row& r : s.rows) if (r.text == text) return &r; return nullptr; }
}  // namespace

TEST_CASE("signs: the file is read, its mistakes named with their line", "[signs]") {
    Rules R; std::string err;
    REQUIRE(parse(kRules, R, &err));
    REQUIRE(R.roads.size() == 2);
    REQUIRE(R.roads[1].mouth == 1);
    REQUIRE(R.dests.size() == 2);
    REQUIRE(R.dests[1].label == "Airfield");
    REQUIRE(R.dests[1].advance == 500.0f);
    REQUIRE(R.edges.size() == 2);
    REQUIRE(R.edges[0].plate == "Unpaved road");
    REQUIRE_FALSE(parse("road main speed 80\nsigns everywhere\n", R, &err));
    REQUIRE(err.find("line 2") != std::string::npos);
    REQUIRE_FALSE(parse("ahead nonsense place x 100\n", R, &err));
}

TEST_CASE("signs: a distance as a sign gives it", "[signs]") {
    REQUIRE(fmt_dist(20.0f) == "50 m");
    REQUIRE(fmt_dist(480.0f) == "500 m");
    REQUIRE(fmt_dist(940.0f) == "950 m");
    REQUIRE(fmt_dist(1000.0f) == "1 km");
    REQUIRE(fmt_dist(2340.0f) == "2.3 km");
    REQUIRE(fmt_dist(12400.0f) == "12 km");
}

TEST_CASE("signs: the roads are one graph - a side road joins, a ring is gone round the short way, a ramp is one-way", "[signs]") {
    Input in = country();
    Net N; N.build(in.roads);
    REQUIRE(N.joins.size() == 1);
    REQUIRE(N.joins[0].r == 1);
    REQUIRE(N.joins[0].m == 0);
    REQUIRE(N.joins[0].gap == 7.0f);
    // from the main road's point at x = 1700 to the mine: 300 m on, 7 m across, 800 m up the side road
    const std::vector<float> d = N.to(N.vid(1, N.n(1) - 1));
    REQUIRE(std::abs(d[size_t(N.vid(0, 170))] - 1107.0f) < 1.0f);
    // a ring of 1200 m round: from a quarter to three quarters is 600 m either way, to seven eighths 450 m the short way
    std::vector<Road> ring(1);
    ring[0].name = "ring";
    for (int i = 0; i < 120; ++i) { const float a = 6.2831853f * float(i) / 120.0f; ring[0].p.push_back(glm::vec3(191.0f * std::cos(a), 0.0f, 191.0f * std::sin(a))); }
    Net G; G.build(ring);
    REQUIRE(G.ring[0]);
    const std::vector<float> dr = G.to(G.vid(0, 105));
    REQUIRE(std::abs(dr[size_t(G.vid(0, 30))] - 450.0f) < 6.0f);
    REQUIRE(G.step(0, 118, 1, 25.0f) == 1);
    CHECK(std::abs(G.separation(0,118,1)-30.f)<.1f);
    // a ramp that leaves the main road at x = 1000 and ends on a second road: driven only its own way
    std::vector<Road> rs;
    rs.push_back(line("main", { 0.0f, 0.0f }, { 2000.0f, 0.0f }));
    rs.push_back(line("south", { 1300.0f, 300.0f }, { 1300.0f, 2000.0f }));
    rs.push_back(line("ramp", { 1000.0f, 8.0f }, { 1300.0f, 290.0f }, 0.6f, 1));
    Net M; M.build(rs);
    const std::vector<float> ds = M.to(M.vid(1, M.n(1) - 1));
    REQUIRE(ds[size_t(M.vid(0, 50))] < 3000.0f);             // main -> ramp -> south
    const std::vector<float> dm = M.to(M.vid(0, 0));
    REQUIRE(dm[size_t(M.vid(1, 100))] > 1e29f);             // not back up the ramp
}

TEST_CASE("signs: before a turn - the right side, facing the traffic, the real distance, the arrow", "[signs]") {
    Rules R; REQUIRE(parse(kRules, R));
    const Input in = country();
    std::string log;
    const std::vector<Sign> S = generate(R, in, &log);
    INFO(log);
    // eastbound (along the points): the mine road leaves to the LEFT (north); the board 300 m before it
    const Sign* east = nullptr; const Sign* west = nullptr;
    for (const Sign* s : of(S, Kind::Direction, 0, 1)) if (row(*s, "Mine")) east = s;
    for (const Sign* s : of(S, Kind::Direction, 0, -1)) if (row(*s, "Mine")) west = s;
    REQUIRE(east); REQUIRE(west);
    REQUIRE(std::abs(east->foot.x - 1700.0f) < 60.0f);
    REQUIRE(east->foot.z > 5.5f + 1.0f);                      // south of the road: the right of who drives east
    REQUIRE(east->foot.z < 12.0f);
    REQUIRE(east->face.x < -0.99f);                           // it looks west, at who comes
    REQUIRE(row(*east, "Mine")->arrow == 2);
    const float to_mine = (2000.0f - east->foot.x) + 7.0f + 800.0f;
    REQUIRE(row(*east, "Mine")->dist == fmt_dist(to_mine));
    REQUIRE(west->foot.z < -6.5f);                            // north of the road for who drives west
    REQUIRE(west->face.x > 0.99f);
    REQUIRE(row(*west, "Mine")->arrow == 3);
    // what lies straight on is on the board too: eastbound the airfield, with its distance (to its entrance, then 200 m)
    REQUIRE(row(*east, "Airfield"));
    REQUIRE(row(*east, "Airfield")->arrow == 1);
    REQUIRE(row(*east, "Airfield")->dist == fmt_dist((3000.0f - east->foot.x) + 200.0f));
    REQUIRE_FALSE(row(*west, "Airfield"));                    // (behind who drives west there)
    // the airfield's own board stands 500 m before its entrance (`advance`), and points right for who drives east
    const Sign* af = nullptr;
    for (const Sign* s : of(S, Kind::Direction, 0, 1)) if (row(*s, "Airfield") && row(*s, "Airfield")->arrow == 3) af = s;
    REQUIRE(af);
    REQUIRE(std::abs(af->foot.x - 2500.0f) < 60.0f);
    REQUIRE(row(*af, "Airfield")->dist == fmt_dist((3000.0f - af->foot.x) + 200.0f));
    // a fingerpost at each turn, and past it the board of what comes next
    REQUIRE(of(S, Kind::Turn, 0).size() == 4);
    bool confirm = false;
    for (const Sign* s : of(S, Kind::Confirm, 0, 1)) confirm = confirm || (row(*s, "Airfield") && s->foot.x > 2100.0f && s->foot.x < 2400.0f);
    REQUIRE(confirm);
}

TEST_CASE("signs: at a mouth, on entering a road, at its end", "[signs]") {
    Rules R; REQUIRE(parse(kRules, R));
    const Input in = country();
    const std::vector<Sign> S = generate(R, in);
    // the mine road meets the main road: a stop sign, on the right of who drives up to it (south: +z), facing him
    const auto stop = of(S, Kind::Stop);
    REQUIRE(stop.size() == 1);
    REQUIRE(stop[0]->road == 1);
    REQUIRE(stop[0]->foot.x < 2000.0f - 2.5f);                // driving south, the right is west
    REQUIRE(stop[0]->foot.z < -5.5f - 1.0f);                  // off the main road's paving
    REQUIRE(stop[0]->foot.z > -20.0f);
    REQUIRE(stop[0]->face.y < -0.99f);                        // it looks north, up the side road
    REQUIRE(of(S, Kind::GiveWay).empty());
    // limits: the side road's on entering it, the main road's past the junction both ways
    const auto sp1 = of(S, Kind::Speed, 1);
    REQUIRE(sp1.size() == 1);
    REQUIRE(sp1[0]->value == 30);
    REQUIRE(sp1[0]->face.y > 0.99f);                          // for who has just turned in (driving north)
    REQUIRE(of(S, Kind::Speed, 0, 1).size() >= 1);
    for (const Sign* s : of(S, Kind::Speed, 0)) REQUIRE(s->value == 80);
    // `enter`: unpaved, for who drives in; `end`: a dead end before the mine
    const auto un = of(S, Kind::Unpaved);
    REQUIRE(un.size() == 1);
    REQUIRE(un[0]->plate == "Unpaved road");
    REQUIRE(un[0]->dir == 1);
    const auto de = of(S, Kind::DeadEnd);
    REQUIRE(de.size() == 1);
    REQUIRE(de[0]->foot.z < -700.0f);
    // `ahead`: low-flying aircraft 600 m before the airfield, both ways
    REQUIRE(of(S, Kind::Aircraft).size() == 2);
    for (const Sign* s : of(S, Kind::Aircraft)) REQUIRE(std::abs(std::abs(s->foot.x - 3000.0f) - 600.0f) < 60.0f);
}

TEST_CASE("signs: an advance board covers a distance reminder 80 m before it", "[signs]") {
    auto in=country();
    Rules rules;
    REQUIRE(parse(kRules,rules));
    rules.dests.at(1).advance=700.f; // Airfield approach at 2300, reminder after the mine at 2220
    const auto signs=generate(rules,in);
    const auto east=of(signs,Kind::Direction,0,1);
    REQUIRE(std::any_of(east.begin(),east.end(),[](const Sign* s) {
        return std::abs(s->foot.x-2300.f)<15.f && row(*s,"Airfield") && row(*s,"Airfield")->arrow==3;
    }));
    for (const auto* s : of(signs,Kind::Confirm,0,1)) CHECK_FALSE(row(*s,"Airfield"));
    CHECK_FALSE(of(signs,Kind::Turn,0,1).empty());
}

TEST_CASE("signs: keep new destinations and compare distance rows along the driver's own road", "[signs]") {
    auto in=country();
    Net net;
    net.build(in.roads);
    Sign advance;
    advance.kind=Kind::Direction;
    advance.road=0;
    advance.at=140;
    advance.rows={{1,"Beach","1.2 km"},{3,"Port","550 m"}};
    Sign reminder;
    reminder.kind=Kind::Confirm;
    reminder.road=0;
    reminder.rows={{0,"Port","600 m"},{0,"Hospital","850 m"},{0,"Beach","1.3 km"}};
    auto candidate=reminder;
    trim_confirmation(net,{advance},candidate,134);
    REQUIRE(candidate.rows.size()==1);
    CHECK(candidate.rows.front().text=="Hospital");
    candidate=reminder;
    trim_confirmation(net,{advance},candidate,175);
    CHECK(candidate.rows.size()==3);
    candidate.dir=-1;
    trim_confirmation(net,{advance},candidate,134);
    CHECK(candidate.rows.size()==3);
    candidate.dir=1;
    advance.road=1;
    advance.at=12;
    trim_confirmation(net,{advance},candidate,12);
    CHECK(candidate.rows.size()==3);
}

TEST_CASE("signs: a short approach keeps the turn arrow without a second distance", "[signs]") {
    auto in=country();
    in.roads[0].k=.7f;
    Rules rules;
    REQUIRE(parse("dest mine place mine \"Mine\"\n",rules));
    const auto signs=generate(rules,in);
    for (int dir : {1,-1}) {
        const auto boards=of(signs,Kind::Direction,0,dir);
        const auto turns=of(signs,Kind::Turn,0,dir);
        REQUIRE(boards.size()==1);
        REQUIRE(turns.size()==1);
        REQUIRE(glm::distance(boards.front()->foot,turns.front()->foot)<120.f);
        const auto* advance=row(*boards.front(),"Mine");
        const auto* turn=row(*turns.front(),"Mine");
        REQUIRE(advance);
        REQUIRE(turn);
        CHECK_FALSE(advance->dist.empty());
        CHECK(turn->arrow==advance->arrow);
        CHECK(turn->dist.empty());
    }
}

TEST_CASE("signs: never in a junction, on a bridge, on another road's paving or in a bus bay; never on top of each other", "[signs]") {
    Rules R; REQUIRE(parse(std::string(kRules) + "ahead bus points bus_stop 150\nahead warning at 1100 0 50\n", R));
    Input in = country();
    in.points["bus_stop"] = { { 1500.0f, 0.0f } };
    in.on_span = [](int road, int i) { return road == 0 && i > 100 && i < 110; };      // a bridge
    in.keep_clear.push_back(glm::vec3(3400.0f, 0.0f, 30.0f));
    const std::vector<Sign> S = generate(R, in);
    REQUIRE(of(S, Kind::Bus).size() == 2);
    // (the warning for who drives east would stand at 1050 m, on the bridge: it stands before it)
    const auto warn = of(S, Kind::Warning, 0, 1);
    REQUIRE(warn.size() == 1);
    REQUIRE(warn[0]->foot.x <= 1000.0f);
    for (const Sign& s : S) {
        if (s.road != 0) continue;
        INFO(kind_name(s.kind) << " at " << s.foot.x);
        REQUIRE_FALSE((s.foot.x > 1000.0f && s.foot.x < 1100.0f));                       // the bridge
        REQUIRE(std::abs(s.foot.x - 2000.0f) >= 5.5f * 0.47f + 10.0f - 5.0f);            // the junction
        REQUIRE(std::abs(s.foot.x - 1500.0f) >= 26.0f - 5.0f);                           // the bus bay
        REQUIRE(glm::distance(glm::vec2(s.foot.x, s.foot.z), glm::vec2(3400.0f, 0.0f)) >= 30.0f);
    }
    for (size_t a = 0; a < S.size(); ++a)
        for (size_t b = a + 1; b < S.size(); ++b) {
            if (S[a].road != S[b].road || S[a].dir != S[b].dir || S[a].road < 0) continue;
            INFO(kind_name(S[a].kind) << " and " << kind_name(S[b].kind) << " at " << S[a].foot.x << ", " << S[a].foot.z);
            REQUIRE(glm::distance(S[a].foot, S[b].foot) >= 17.0f);
        }
    // every sign of a road stands off its paving, on the right of its traffic, and faces it
    Net N; N.build(in.roads);
    for (const Sign& s : S) {
        if (s.road < 0) continue;
        const glm::vec2 t = N.tangent(s.road, s.at) * float(s.dir), off = glm::vec2(s.foot.x, s.foot.z) - N.pt(s.road, s.at);
        REQUIRE(glm::dot(off, glm::vec2(-t.y, t.x)) * float(s.side) > 5.5f * s.k + 1.0f);
        REQUIRE(glm::dot(s.face, t) < -0.99f);
    }
}

TEST_CASE("signs: a bend is warned of from the line's curvature, the right way round for each traffic", "[signs]") {
    // 600 m east, a quarter circle of 120 m radius to the south, 600 m south
    Input in;
    Road r; r.name = "main";
    for (int i = 0; i <= 60; ++i) r.p.push_back(glm::vec3(10.0f * float(i), 0.0f, 0.0f));
    for (int i = 1; i <= 18; ++i) { const float a = glm::radians(5.0f * float(i)); r.p.push_back(glm::vec3(600.0f + 120.0f * std::sin(a), 0.0f, 120.0f - 120.0f * std::cos(a))); }
    for (int i = 1; i <= 60; ++i) r.p.push_back(glm::vec3(720.0f, 0.0f, 120.0f + 10.0f * float(i)));
    in.roads.push_back(r);
    Rules R; REQUIRE(parse("road main bends 250\n", R));
    const std::vector<Sign> S = generate(R, in);
    REQUIRE(of(S, Kind::BendRight, 0, 1).size() == 1);        // east then south: a right-hand bend
    REQUIRE(of(S, Kind::BendLeft, 0, -1).size() == 1);        // north then west: a left-hand one
    REQUIRE(of(S, Kind::BendRight, 0, 1)[0]->foot.x < 520.0f);
    REQUIRE(of(S, Kind::BendLeft, 0, -1)[0]->foot.z > 200.0f);
    REQUIRE(S.size() == 2);
}

// ---------------------------------------------------------------- signs round 2 (2026-12-03)
TEST_CASE("signs: a bend is judged by what the limit lets a driver take, not by a fixed radius", "[signs][bends]") {
    // the comfortable speed grows with the radius; the pull accepted falls with speed
    REQUIRE(comfortable_kmh(50.0f) < comfortable_kmh(100.0f));
    REQUIRE(comfortable_kmh(100.0f) < comfortable_kmh(400.0f));
    REQUIRE(comfortable_pull(30.0f) > comfortable_pull(90.0f));
    // the coast road's tightest bend, 196 m: some 63 km/h - advised 60; 120 m: advised 50
    REQUIRE(advised_kmh(196.0f) == 60);
    REQUIRE(advised_kmh(120.0f) == 50);
    // a line: 300 m straight, 200 m at radius R, 300 m straight (points 10 m apart)
    auto line_with = [](float radius, float sign) {
        std::vector<float> s, c;
        for (int i = 0; i <= 80; ++i) { s.push_back(10.0f * float(i)); c.push_back((i >= 30 && i < 50) ? sign / radius : 0.0f); }
        return std::make_pair(s, c);
    };
    {   // 196 m at 80 km/h: a bend, advised 60; the same line at 50 km/h: none; 350 m at 80: none
        const auto [s, c] = line_with(196.0f, 1.0f);
        const std::vector<Bend> b = find_bends(s, c, 80.0f);
        REQUIRE(b.size() == 1);
        REQUIRE(b[0].i0 == 30); REQUIRE(b[0].i1 == 49);
        REQUIRE(b[0].advised == 60);
        REQUIRE(b[0].turn > 0.9f);
        REQUIRE(find_bends(s, c, 50.0f).empty());
        const auto [s2, c2] = line_with(350.0f, 1.0f);
        REQUIRE(find_bends(s2, c2, 80.0f).empty());
        REQUIRE(find_bends(s2, c2, 100.0f).size() == 1);      // (but it is one at 100)
    }
    {   // a kink of 40 m at 150 m radius turns 15 degrees: just a bend; 30 m of it: not; left is negative
        std::vector<float> s, c;
        for (int i = 0; i <= 60; ++i) { s.push_back(10.0f * float(i)); c.push_back((i >= 20 && i < 23) ? -1.0f / 150.0f : 0.0f); }
        REQUIRE(find_bends(s, c, 80.0f).empty());
        c[23] = -1.0f / 150.0f;
        const std::vector<Bend> b = find_bends(s, c, 80.0f);
        REQUIRE(b.size() == 1);
        REQUIRE(b[0].turn < 0.0f);
    }
    {   // an S: two bends, one each way; a short straight inside one bend does not split it
        std::vector<float> s, c;
        for (int i = 0; i <= 90; ++i) { s.push_back(10.0f * float(i)); c.push_back((i >= 20 && i < 35) ? 1.0f / 120.0f : (i >= 35 && i < 50) ? -1.0f / 120.0f : 0.0f); }
        REQUIRE(find_bends(s, c, 80.0f).size() == 2);
        c[27] = c[28] = 0.0f;
        REQUIRE(find_bends(s, c, 80.0f).size() == 2);
    }
    // the warning stands further back the more speed has to go, and never nearer than 40 m
    REQUIRE(bend_warn_metres(80.0f, 40.0f) > bend_warn_metres(80.0f, 60.0f));
    REQUIRE(bend_warn_metres(80.0f, 60.0f) > 90.0f);
    REQUIRE(bend_warn_metres(30.0f, 20.0f) == 40.0f);
    REQUIRE(bend_warn_metres(130.0f, 30.0f) == 250.0f);
    // on a road: the quarter circle of 120 m - at 80 km/h a sign with "50 km/h" under it, at 40 km/h none
    Input in;
    Road r; r.name = "main";
    for (int i = 0; i <= 60; ++i) r.p.push_back(glm::vec3(10.0f * float(i), 0.0f, 0.0f));
    for (int i = 1; i <= 18; ++i) { const float a = glm::radians(5.0f * float(i)); r.p.push_back(glm::vec3(600.0f + 120.0f * std::sin(a), 0.0f, 120.0f - 120.0f * std::cos(a))); }
    for (int i = 1; i <= 60; ++i) r.p.push_back(glm::vec3(720.0f, 0.0f, 120.0f + 10.0f * float(i)));
    in.roads.push_back(r);
    Rules R; REQUIRE(parse("road main speed 80 bends auto\n", R));
    REQUIRE(R.roads[0].bends < 0.0f);
    std::vector<Sign> S = generate(R, in);
    const auto e = of(S, Kind::BendRight, 0, 1), w = of(S, Kind::BendLeft, 0, -1);
    REQUIRE(e.size() == 1); REQUIRE(w.size() == 1);
    REQUIRE(e[0]->plate == "50 km/h");
    REQUIRE(e[0]->foot.x < 600.0f - 100.0f);                  // (80 -> 50: well over a hundred metres before it)
    REQUIRE(e[0]->foot.x > 600.0f - 260.0f);
    REQUIRE(parse("road main speed 40 bends auto\n", R));
    S = generate(R, in);
    REQUIRE(of(S, Kind::BendRight).empty());
    REQUIRE(of(S, Kind::BendLeft).empty());
}

TEST_CASE("signs: who drives up a side road to its main road is told which way each place lies", "[signs]") {
    Rules R; REQUIRE(parse(kRules, R));
    const Input in = country();
    const std::vector<Sign> S = generate(R, in);
    // the mine road's points run north from the main road: its traffic toward the main road is dir -1, heading south
    const Sign* b = nullptr;
    for (const Sign* s : of(S, Kind::Direction, 1, -1)) b = s;
    REQUIRE(b);
    REQUIRE(b->face.y < -0.99f);                              // it looks north, at who comes down
    REQUIRE(b->foot.x < 2000.0f);                             // on his right: west
    REQUIRE(b->foot.z < -30.0f); REQUIRE(b->foot.z > -110.0f);
    REQUIRE(row(*b, "Airfield"));
    REQUIRE(row(*b, "Airfield")->arrow == 2);                 // heading south, east is to the left
    REQUIRE(row(*b, "Airfield")->dist == fmt_dist(-b->foot.z + 1000.0f + 200.0f));
    REQUIRE_FALSE(row(*b, "Mine"));                           // (behind him)
}

TEST_CASE("signs: no place on the right for a left turn's fingerpost - it stands across the road at the mouth's far corner; a board that is moved gives the distance from where it stands", "[signs]") {
    Rules R; REQUIRE(parse(kRules, R));
    Input in = country();
    in.on_span = [](int road, int i) { return road == 0 && i >= 190 && i < 199; };      // a bridge right up to the junction
    bool checked_left = false;
    in.supports_sign = [&](const Sign& s) {
        if (s.road == 0 && s.kind == Kind::Turn && s.dir == 1 && s.foot.z < 0.f) {
            checked_left = true;
            CHECK(s.side == -1);
        }
        return true;
    };
    std::string log;
    const std::vector<Sign> S = generate(R, in, &log);
    CHECK(checked_left);
    INFO(log);
    const Sign* f = nullptr;
    for (const Sign* s : of(S, Kind::Turn, 0, 1)) if (row(*s, "Mine")) f = s;
    REQUIRE(f);
    REQUIRE(f->side == -1);
    REQUIRE(f->foot.z < -6.5f);                               // the north side: the side the mine road leaves on
    REQUIRE(f->foot.x > 2000.0f + 5.5f * 0.47f + 4.0f);       // past the mouth and its corner
    REQUIRE(f->foot.x < 2040.0f);
    REQUIRE(f->face.x < -0.99f);                              // facing who drives east
    REQUIRE(row(*f, "Mine")->arrow == 2);
    // a bridge where the advance board would stand (1650 .. 1750): it goes back up the road and says the distance from there
    in.on_span = [](int road, int i) { return road == 0 && i >= 165 && i < 175; };
    const std::vector<Sign> T = generate(R, in);
    const Sign* east = nullptr;
    for (const Sign* s : of(T, Kind::Direction, 0, 1)) if (row(*s, "Mine") && row(*s, "Mine")->arrow == 2) east = s;
    REQUIRE(east);
    REQUIRE(east->foot.x < 1650.0f);
    REQUIRE(row(*east, "Mine")->dist == fmt_dist((2000.0f - east->foot.x) + 7.0f + 800.0f));
}

TEST_CASE("signs: a single speed post moves along the road if its verge is blocked", "[signs]") {
    Rules rules;
    REQUIRE(parse("road main speed 40\n",rules));
    Input in;
    in.roads.push_back(line("main",{0,0},{4000,0}));
    in.supports_sign = [](const Sign& s) {
        return s.kind != Kind::Speed || s.foot.x < 370.f || s.foot.x > 410.f;
    };
    const auto signs = generate(rules,in);
    const auto east = of(signs,Kind::Speed,0,1);
    REQUIRE(east.size()==2);
    CHECK(std::any_of(east.begin(),east.end(),[](const Sign* s) {
        return s->foot.x>=340.f && s->foot.x<370.f && s->value==40;
    }));
    for (const auto* s : east) CHECK(in.supports_sign(*s));
}

TEST_CASE("signs: a cutting gets its falling-rocks sign from the land beside the road", "[signs]") {
    Input in = country();
    in.land = [](float x, float) { return (x > 600.0f && x < 900.0f) ? 62.0f : 50.0f; };      // 12 m banks for 300 m
    Rules R; REQUIRE(parse("rocks 6 60\n", R));
    const std::vector<Sign> S = generate(R, in);
    const auto e = of(S, Kind::Rocks, 0, 1), w = of(S, Kind::Rocks, 0, -1);
    REQUIRE(e.size() == 1); REQUIRE(w.size() == 1);
    REQUIRE(e[0]->foot.x < 600.0f); REQUIRE(e[0]->foot.x > 400.0f);
    REQUIRE(w[0]->foot.x > 900.0f);
    REQUIRE(e[0]->plate == "300 m");
}

TEST_CASE("signs: distance boards follow the winding pass in both directions", "[signs]") {
    Rules R;
    REQUIRE_FALSE(parse("road pass repeat -5", R));
    REQUIRE(parse(R"(road main label "Coast Road"
road pass repeat 5000
dest top at 6000 -8007 "Summit"
dest town at 500 0 "Town"
confirm 220)",R));
    auto in = country();
    auto& pass = in.roads[1];
    pass = line("pass",{2000,-7},{2000,-8007},.84f);
    const auto last = line("last",{2000,-8007},{6000,-8007});
    pass.p.insert(pass.p.end(),last.p.begin()+1,last.p.end());
    // The first shoulder on the climb is too steep. Move the board
    // and measure from the replacement site.
    in.supports_sign = [](const Sign& s) {
        if (s.dir < 0 || s.kind != Kind::Confirm) return true;
        if (std::abs(s.foot.z + 5227.f) < 420.f) return false;
        return s.foot.z > -180.f || s.foot.z < -240.f;
    };
    const auto signs = generate(R,in);
    bool moved = false;
    for (int dir : {1,-1}) {
        const auto boards = of(signs,Kind::Confirm,1,dir);
        REQUIRE(boards.size() == 3);
        for (auto* board : boards) {
            REQUIRE(board->rows.size() == 1);
            CHECK(in.supports_sign(*board));
            const float s = float(board->at)*10.f;
            if (dir > 0 && s < 180.f) moved = true;
            CHECK(board->rows[0].text == (dir > 0 ? "Summit" : "Coast Road"));
            CHECK(board->rows[0].dist == fmt_dist(dir > 0 ? 12000.f-s : s));
        }
    }
    CHECK(moved);
}

TEST_CASE("signs: a busy exit keeps the nearest four names on the turn sign", "[signs]") {
    Rules R;
    REQUIRE(parse(R"(dest e at 2000 -807 "Last"
dest d at 2000 -707 "Fourth"
dest b at 2000 -507 "Second"
dest c at 2000 -607 "Third"
dest a at 2000 -407 "First")",R));
    const auto signs = generate(R,country());
    for (int dir : {1,-1}) {
        const auto boards=of(signs,Kind::Direction,0,dir);
        REQUIRE(boards.size()==2);
        CHECK(glm::distance(boards[0]->foot,boards[1]->foot)>=120.f);
        CHECK((row(*boards[0],"Last") || row(*boards[1],"Last")));
    }
    const auto turns = of(signs,Kind::Turn,0);
    REQUIRE(turns.size() == 2);
    for (const auto* p : turns) {
        REQUIRE(p->rows.size() == 4);
        CHECK(p->rows.front().text == "First");
        CHECK(p->rows.back().text == "Fourth");
    }
}

TEST_CASE("signs: home's own file is read", "[signs]") {
    std::ifstream f(std::string(VIBE_SOURCE_DIR) + "/levels/city/world/home.signs");
    REQUIRE(f.good());
    std::stringstream ss; ss << f.rdbuf();
    Rules R; std::string err;
    INFO(err);
    REQUIRE(parse(ss.str(), R, &err));
    for (const auto* id : {"bruna","lookout","northbank","sports","tow","beach","gallery","fire","harbor"}) {
        INFO(id);
        CHECK(std::any_of(R.dests.begin(),R.dests.end(),[&](const DestRule& d){ return d.id == id; }));
    }
    REQUIRE(R.def.speed > 0);
}

// ---------------------------------------------------------------- the bus line's places (npc.cpp "THE BUS")
#include "npc/npc.h"

TEST_CASE("bus: a line of three places - a stop either side at each, and riders get out at every one of them", "[bus][signs]") {
    npc::Road road;
    road.length = 3000.0f;
    const float R = 3000.0f / 6.2831853f;
    road.at = [R](float s, glm::vec3& pos, glm::vec2& dir) {
        const float a = s / R;
        pos = glm::vec3(R * std::sin(a), 0.0f, -R * std::cos(a));
        dir = glm::vec2(std::cos(a), std::sin(a));
        return true;
    };
    npc::World w;
    w.set_road(road);
    std::vector<glm::vec3> hints, dests;
    for (int k = 0; k < 3; ++k) {
        const float a = 6.2831853f * float(k) / 3.0f;
        hints.push_back(glm::vec3(R * std::sin(a), 0.0f, -R * std::cos(a)));
        dests.push_back(glm::vec3((R + 30.0f) * std::sin(a), 0.0f, -(R + 30.0f) * std::cos(a)));
    }
    w.set_bus(hints, dests, 2);
    w.populate(11);
    glm::vec3 kerb; float yaw = 0.0f;
    for (int i = 0; i < 6; ++i) REQUIRE(w.bus_stop(i, kerb, yaw));
    REQUIRE_FALSE(w.bus_stop(6, kerb, yaw));
    // twenty minutes: at every place somebody has come to where its riders go (they began at their stops, by the road)
    bool seen[3] = { false, false, false };
    for (int step = 0; step < 20 * 60 * 20; ++step) {
        w.update(0.05f);
        if (step % 20) continue;
        for (const npc::View& v : w.state())
            if (v.kind == npc::Kind::Person && !v.hidden)
                for (int k = 0; k < 3; ++k) seen[k] = seen[k] || glm::distance(v.pos, dests[size_t(k)]) < 9.0f;
    }
    REQUIRE(w.sane());
    REQUIRE(seen[0]); REQUIRE(seen[1]); REQUIRE(seen[2]);
}

// (2026-12-10, the shopping centre's stop) a place whose riders have a way of their own: they walk it point after point,
// over a zebra on it (npc/crossing.h asks nothing of an empty road), are indoors at its end, and walk it back.
#include "npc/crossing.h"
#include "npc/vehicle_space.h"

TEST_CASE("bus: a place's riders walk the way given for it, over its zebra, and back", "[bus][crossing]") {
    npc::Road road;
    road.length = 3000.0f;
    const float R = 3000.0f / 6.2831853f;
    road.at = [R](float s, glm::vec3& pos, glm::vec2& dir) {
        const float a = s / R;
        pos = glm::vec3(R * std::sin(a), 0.0f, -R * std::cos(a));
        dir = glm::vec2(std::cos(a), std::sin(a));
        return true;
    };
    npc::World w;
    w.set_road(road);
    std::vector<glm::vec3> hints, dests;
    for (int k = 0; k < 3; ++k) {
        const float a = 6.2831853f * float(k) / 3.0f;
        hints.push_back(glm::vec3(R * std::sin(a), 0.0f, -R * std::cos(a)));
        dests.push_back(glm::vec3((R + 30.0f) * std::sin(a), 0.0f, -(R + 30.0f) * std::cos(a)));
    }
    w.set_bus(hints, dests, 2);
    w.populate(11);
    // place 0 lies at (0, -R): its way runs outward (toward -z) from beside each stop, through W1 and W2 to the door E
    glm::vec3 k0, k1; float yaw = 0.0f;
    REQUIRE(w.bus_stop(0, k0, yaw)); REQUIRE(w.bus_stop(1, k1, yaw));
    const glm::vec3 W1(0.0f, 0.0f, -R - 20.0f), W2(0.0f, 0.0f, -R - 40.0f), E(0.0f, 0.0f, -R - 70.0f);
    w.set_bus_routes(0, { { k0 + glm::vec3(0.0f, 0.0f, k0.z < -R ? -2.0f : 2.0f), W1, W2, E }, { k1 + glm::vec3(0.0f, 0.0f, k1.z < -R ? -2.0f : 2.0f), W1, W2, E } }, true);
    // a zebra between W1 and W2 (one walks along z over a road that runs along x there)
    npc::Crossings X;
    npc::CrossingDef d; d.name = "way"; d.c = glm::vec3(0.0f, 0.0f, -R - 30.0f); d.walk = glm::vec2(0.0f, -1.0f); d.across = 7.0f; d.width = 3.0f;
    X.add(d);
    w.set_crossings(&X);
    npc::VehicleSpace V;
    bool at_w2 = false, at_door = false; int stood_at_door = 0;
    for (int step = 0; step < 30 * 60 * 20; ++step) {
        w.update(0.05f);
        if (step % 2 == 0) X.tick(0.1f, V, nullptr);
        if (step % 20) continue;
        for (const npc::View& v : w.state()) {
            if (v.kind != npc::Kind::Person || v.hidden) continue;
            at_w2 = at_w2 || glm::distance(v.pos, W2) < 2.0f;
            if (glm::distance(v.pos, E) < 1.0f) { at_door = true; if (v.pose == npc::Pose::Stand) ++stood_at_door; }
            // nobody of place 0 goes straight to where its riders went before it had a way (dests[0] is 30 m out, on the way's line: within 9 m of nothing else)
        }
    }
    REQUIRE(w.sane());
    REQUIRE(at_w2);                          // they came along the way
    REQUIRE(X.stat(0).walked >= 2);          // over the zebra, there and back
    CAPTURE(X.stat(0).walked);
    REQUIRE(stood_at_door * 4 < X.stat(0).walked);      // indoors at its end: nobody stands there for his stay of a minute and more (a moment as he arrives or leaves)
    (void)at_door;
}

// ---------------------------------------------------------------- a bus bay (signs round 2, 2026-12-03)
#include "engine/highway.h"

TEST_CASE("bay: beside a bus bay the paving reaches further out - the lane itself is untouched", "[bay][signs]") {
    using highway::bay_ad;
    // no bay: nothing changes; inside the lane (to 4 m): nothing changes whatever the bay
    for (float ad = 0.0f; ad < 30.0f; ad += 0.37f) REQUIRE(bay_ad(ad, 0.0f) == ad);
    for (float ad = 0.0f; ad <= highway::kBayIn; ad += 0.25f) REQUIRE(bay_ad(ad, highway::kBayDepth) == ad);
    // a full bay: the asphalt's edge (5.5 in the road's measure) lies 3 m further from the centre line, and so does the verge's
    REQUIRE(bay_ad(highway::kPaved + highway::kBayDepth, highway::kBayDepth) == highway::kPaved);
    REQUIRE(bay_ad(highway::kVerge + 1.5f * highway::kBayDepth, highway::kBayDepth) == highway::kVerge);        // (the verge: half the depth wider too)
    REQUIRE(bay_ad(highway::kPaved + highway::kBayDepth - 0.5f, highway::kBayDepth) < highway::kPaved);      // (still asphalt)
    // it never runs backwards and never jumps (the ground's height and the paint go by it)
    for (float w = 0.0f; w <= 3.0f; w += 0.5f)
        for (float ad = 0.0f; ad < 20.0f; ad += 0.05f) {
            const float a = bay_ad(ad, w), b = bay_ad(ad + 0.05f, w);
            REQUIRE(b >= a);
            REQUIRE(b - a <= 0.0501f);
        }
}

TEST_CASE("bus: at a place with a bay the kerb stands back and the bus stands out of the lane", "[bus][bay][signs]") {
    npc::Road road;
    road.length = 3000.0f;
    const float R = 3000.0f / 6.2831853f;
    road.at = [R](float s, glm::vec3& pos, glm::vec2& dir) {
        const float a = s / R;
        pos = glm::vec3(R * std::sin(a), 0.0f, -R * std::cos(a));
        dir = glm::vec2(std::cos(a), std::sin(a));
        return true;
    };
    npc::World w;
    w.set_road(road);
    std::vector<glm::vec3> hints, dests;
    for (int k = 0; k < 3; ++k) {
        const float a = 6.2831853f * float(k) / 3.0f;
        hints.push_back(glm::vec3(R * std::sin(a), 0.0f, -R * std::cos(a)));
        dests.push_back(glm::vec3((R + 30.0f) * std::sin(a), 0.0f, -(R + 30.0f) * std::cos(a)));
    }
    w.set_bus(hints, dests, 2, { 0.0f, 0.0f, 3.2f });
    w.populate(11);
    auto off = [R](glm::vec3 p) { return std::abs(glm::length(glm::vec2(p.x, p.z)) - R); };      // metres from the centre line
    glm::vec3 k0, k4, k5; float yaw = 0.0f;
    REQUIRE(w.bus_stop(0, k0, yaw)); REQUIRE(w.bus_stop(4, k4, yaw)); REQUIRE(w.bus_stop(5, k5, yaw));
    REQUIRE(std::abs(off(k4) - off(k0) - 3.2f) < 0.05f);
    REQUIRE(std::abs(off(k5) - off(k0) - 3.2f) < 0.05f);
    // fifteen minutes: a vehicle has stood in each of the place's two bays, clear of the lane (its middle 5.5 m and
    // more from the centre line; the lane's is at 1.9), and nothing ever stood that far out anywhere else
    float far_out[2] = { 0.0f, 0.0f };
    for (int step = 0; step < 15 * 60 * 20; ++step) {
        w.update(0.05f);
        if (step % 10) continue;
        for (const npc::View& v : w.state()) {
            if (v.kind != npc::Kind::Car || std::abs(v.speed) > 0.05f) continue;
            const bool a = glm::distance(v.pos, k4) < 9.0f, b = glm::distance(v.pos, k5) < 9.0f;
            if (a) far_out[0] = std::max(far_out[0], off(v.pos));
            if (b) far_out[1] = std::max(far_out[1], off(v.pos));
            if (off(v.pos) < 5.0f) continue;
            INFO("a vehicle stands " << off(v.pos) << " m from the centre line at " << v.pos.x << ", " << v.pos.z);
            REQUIRE((a || b));
        }
    }
    REQUIRE(w.sane());
    // (the bus is 2.5 m wide: its middle 5.5 m out, its lane-side flank is 4.25 m out - clear of the lane, whose edge line is at 3.75)
    REQUIRE(far_out[0] > 5.5f); REQUIRE(far_out[1] > 5.5f);
}
