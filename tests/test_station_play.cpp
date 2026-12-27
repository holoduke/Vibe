// THE POLICE STATION'S GAMEPLAY (2026-12-13): the ways made of the place's anchors (npc/station_fleet.h) keep clear of its
// colliders and its fence; one car a bay; a car leaves its bay, drives out by the gate and the road to its beat, and one
// on patrol drives home into a free bay (npc_station.cpp); a car in its bay answers a call. The people's site file is what
// the anchors make. The arrest's rules: game/custody.h, tests/test_custody.cpp.
#include "engine/police_station.h"
#include "npc/npc.h"
#include "npc/station_fleet.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace vibe;
namespace st = vibe::npc::station;
namespace ps = vibe::police_station;

namespace {
std::string slurp(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    std::stringstream ss; ss << f.rdbuf();
    return ss.str();
}
std::string root_of(const char* rel) {
    for (const char* r : { "", "../", "../../" }) { std::ifstream f(std::string(r) + rel); if (f) return std::string(r) + rel; }
    return rel;
}
std::string col_text() { return slurp(root_of("levels/city/places/police_station/police.col")); }
struct Box { glm::vec3 lo, hi; };
std::vector<Box> boxes(const std::string& text) {
    std::vector<Box> out;
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        glm::vec3 a, b;
        if (std::sscanf(line.c_str(), "box %f %f %f %f %f %f", &a.x, &a.y, &a.z, &b.x, &b.y, &b.z) == 6) out.push_back({ glm::min(a, b), glm::max(a, b) });
    }
    return out;
}
// A car's outline (4.7 x 1.9 m, a hand's width of room) at p, turned yaw: does it touch a collider that stands on the ground?
bool car_hits(const std::vector<Box>& bx, glm::vec3 p, float yaw, std::string* what = nullptr) {
    const glm::vec2 f(std::sin(yaw), -std::cos(yaw)), r(std::cos(yaw), std::sin(yaw));
    for (float a = -2.35f; a <= 2.36f; a += 0.47f)
        for (float b = -0.95f; b <= 0.96f; b += 0.475f) {
            const glm::vec2 q = glm::vec2(p.x, p.z) + f * a + r * b;
            for (const Box& x : bx) {
                if (x.lo.y > p.y + 1.6f || x.hi.y < p.y + 0.25f) continue;      // (over its roof - a canopy, a gate's beam - or a kerb under its floor)
                if (q.x > x.lo.x && q.x < x.hi.x && q.y > x.lo.z && q.y < x.hi.z) {
                    if (what) { char s[160]; std::snprintf(s, sizeof(s), "at (%.1f, %.1f) the box (%.1f..%.1f, %.1f..%.1f)", double(q.x), double(q.y), double(x.lo.x), double(x.hi.x), double(x.lo.z), double(x.hi.z)); *what = s; }
                    return true;
                }
            }
        }
    return false;
}
// Along a way, the car's middle on it, a step of 0.4 m: clear of every collider?
bool way_clear(const std::vector<Box>& bx, const std::vector<glm::vec3>& w, bool rear_axle, std::string& what) {
    for (size_t i = 1; i < w.size(); ++i) {
        const glm::vec3 d = w[i] - w[i - 1];
        const float l = glm::length(glm::vec2(d.x, d.z));
        if (l < 1e-4f) continue;
        // (driven forwards the car looks along the way; backwards its nose points against the rear axle's travel)
        const float yaw = rear_axle ? std::atan2(-d.x, d.z) : std::atan2(d.x, -d.z);
        const glm::vec2 fw(std::sin(yaw), -std::cos(yaw));
        for (float t = 0.0f; t <= l; t += 0.4f) {
            glm::vec3 p = w[i - 1] + d * (t / l);
            if (rear_axle) p += glm::vec3(fw.x, 0.0f, fw.y) * st::kRearAxle;
            if (car_hits(bx, p, yaw, &what)) return false;
        }
    }
    return true;
}
float min_radius(const std::vector<glm::vec3>& w) {
    float best = 1e9f;
    for (size_t i = 1; i + 1 < w.size(); ++i) {
        const glm::vec2 a(w[i].x - w[i - 1].x, w[i].z - w[i - 1].z), b(w[i + 1].x - w[i].x, w[i + 1].z - w[i].z);
        const float la = glm::length(a), lb = glm::length(b);
        if (la < 0.05f || lb < 0.05f) continue;
        const float ang = std::acos(std::clamp(glm::dot(a, b) / (la * lb), -1.0f, 1.0f));
        if (ang > 1e-3f) best = std::min(best, 0.5f * (la + lb) / ang);
    }
    return best;
}

// A WORLD FOR THE DRIVING: the ring as the course (2 km round), a side road 300 m long that leaves it at s = 400 straight
// outward and ends at the plot; the plot's ways from a few anchors laid out as the real ones are (the road comes in along
// +x here: the frame is turned so that the side road's end is the plot's west edge).
const float kRingR = 2000.0f / 6.2831853f;
npc::Road ring_road() {
    npc::Road r;
    r.length = 2000.0f;
    r.at = [](float s, glm::vec3& pos, glm::vec2& dir) {
        const float a = s / kRingR;
        pos = glm::vec3(40.0f + kRingR - kRingR * std::cos(a), 0.0f, kRingR * std::sin(a));
        dir = glm::vec2(std::sin(a), std::cos(a));
        return true;
    };
    return r;
}
float off_ring(glm::vec3 p) { return std::abs(glm::distance(glm::vec2(p.x, p.z), glm::vec2(40.0f + kRingR, 0.0f)) - kRingR); }
struct Rig {
    std::vector<npc::RoadGraph::LineIn> lines;
    st::Plan plan;
    glm::vec3 end{0.0f};
};
Rig make_rig() {
    Rig R;
    R.lines.resize(2);
    glm::vec3 p; glm::vec2 d;
    for (float s = 0.0f; s < 2000.0f; s += 10.0f) { ring_road().at(s, p, d); R.lines[0].pts.push_back(p); }
    R.lines[0].closed = true; R.lines[0].lane = 1.9f; R.lines[0].half_w = 5.5f;
    ring_road().at(400.0f, p, d);
    const glm::vec3 mid(40.0f + kRingR, 0.0f, 0.0f);
    glm::vec3 o(-d.y, 0.0f, d.x);
    if (glm::dot(o, p - mid) < 0.0f) o = -o;
    for (float t = 0.0f; t <= 300.0f; t += 10.0f) R.lines[1].pts.push_back(p + o * t);
    R.lines[1].lane = 1.4f; R.lines[1].half_w = 3.6f;
    R.end = R.lines[1].pts.back();
    // the real place's anchors, turned and moved so that its road end (between entry_in and entry_out) is the side
    // road's end and its spine runs on the way the side road came
    const std::vector<ps::Anchor> A = ps::parse_anchors(col_text(), glm::vec3(0.0f));
    const ps::Anchor* ei = ps::find(A, "entry_in"); const ps::Anchor* eo = ps::find(A, "entry_out");
    REQUIRE(ei); REQUIRE(eo);
    const glm::vec3 e0 = 0.5f * (ei->p + eo->p);
    const float turn = std::atan2(o.x, -o.z) - ei->yaw;      // (yaw: forward = (sin, -cos))
    const float c = std::cos(turn), s = std::sin(turn);
    std::vector<ps::Anchor> B = A;
    for (ps::Anchor& a : B) {
        const glm::vec3 q = a.p - e0;
        a.p = R.end + glm::vec3(q.x * c - q.z * s, 0.0f, q.x * s + q.z * c) + o * 3.0f;
        a.yaw += turn;
    }
    R.plan = st::plan(B);
    return R;
}
void run(npc::World& w, float seconds) { for (float t = 0.0f; t < seconds; t += 0.05f) w.update(0.05f); }
}  // namespace

TEST_CASE("station play: the ways into and out of every bay are made of the anchors, drivable, and clear of the place's colliders and fence", "[station_play][ways]") {
    const std::string col = col_text();
    REQUIRE(!col.empty());
    const std::vector<ps::Anchor> A = ps::parse_anchors(col, glm::vec3(0.0f));
    const st::Plan P = st::plan(A);
    REQUIRE(P.ok);
    REQUIRE(int(P.bays.size()) == ps::kBays + ps::kGarageBays);
    const std::vector<Box> bx = boxes(col);
    REQUIRE(bx.size() > 100);
    for (int b = 0; b < int(P.bays.size()); ++b) {
        const std::vector<glm::vec3> in = st::way_into(P, b), back = st::way_back(P, b);
        INFO("bay " << b << (P.bays[size_t(b)].garage ? " (garage)" : ""));
        REQUIRE(in.size() > 8);
        REQUIRE(back.size() > 4);
        // it begins at the road's end and ends in the bay, the way the bay looks
        REQUIRE(glm::distance(in.front(), ps::find(A, "entry_in")->p) < 0.01f);
        REQUIRE(glm::distance(in.back(), P.bays[size_t(b)].p) < 0.01f);
        const glm::vec3 last = in.back() - in[in.size() - 2];
        REQUIRE(glm::dot(glm::normalize(glm::vec2(last.x, last.z)), st::fwd_of(P.bays[size_t(b)].yaw)) > 0.99f);
        // a car can turn it (its tightest circle is 3.95 m)
        REQUIRE(min_radius(in) > 4.4f);
        REQUIRE(min_radius(back) > 4.4f);
        std::string what;
        const bool in_ok = way_clear(bx, in, false, what);
        INFO("the way in: " << what);
        REQUIRE(in_ok);
        const bool back_ok = way_clear(bx, back, true, what);
        INFO("backing out: " << what);
        REQUIRE(back_ok);
        // where the backing leaves it: the car's middle before its rear axle, its nose against the axle's travel
        const glm::vec3 e = back.back(), e1 = back[back.size() - 2];
        const float yaw = std::atan2(-(e.x - e1.x), e.z - e1.z);
        const glm::vec2 fw = st::fwd_of(yaw);
        const glm::vec3 pos = e + glm::vec3(fw.x, 0.0f, fw.y) * st::kRearAxle;
        const std::vector<glm::vec3> out = st::way_out(P, pos, yaw);
        REQUIRE(out.size() > 8);
        REQUIRE(glm::distance(out.back(), ps::find(A, "entry_out")->p) < 0.01f);
        REQUIRE(min_radius(out) > 4.2f);
        const bool out_ok = way_clear(bx, out, false, what);
        INFO("the way out: " << what);
        REQUIRE(out_ok);
        // all of it inside the plot (the fence and the wall are colliders; this holds the line itself)
        for (const std::vector<glm::vec3>* w : { &in, &back, &out })
            for (const glm::vec3& q : *w) { REQUIRE(std::abs(q.x) < ps::kHalfX); REQUIRE(std::abs(q.z) < ps::kHalfZ); }
        // through the gateway: both ways pass the gate's anchors
        float din = 1e9f, dout = 1e9f;
        for (const glm::vec3& q : in) din = std::min(din, glm::distance(q, ps::find(A, "yard_gate_in")->p));
        for (const glm::vec3& q : out) dout = std::min(dout, glm::distance(q, ps::find(A, "yard_gate_out")->p));
        REQUIRE(din < 0.5f);
        REQUIRE(dout < 0.5f);
    }
}

TEST_CASE("station play: one car a bay", "[station_play][bays]") {
    const st::Plan P = st::plan(ps::parse_anchors(col_text(), glm::vec3(0.0f)));
    REQUIRE(P.ok);
    st::Bays B; B.resize(P.bays.size());
    std::vector<int> got;
    for (int car = 100; car < 100 + int(P.bays.size()); ++car) { const int b = B.take(car, P.bays); REQUIRE(b >= 0); got.push_back(b); }
    REQUIRE(B.sane());
    for (size_t i = 0; i < got.size(); ++i) for (size_t j = i + 1; j < got.size(); ++j) REQUIRE(got[i] != got[j]);
    REQUIRE(!P.bays[size_t(got[0])].garage);                        // (the open bays first)
    REQUIRE(B.take(999, P.bays) == -1);                             // (full: nobody shares)
    REQUIRE(B.take(103, P.bays) == got[3]);                         // (asked again: the bay it has)
    B.give(103);
    REQUIRE(B.take(999, P.bays) == got[3]);                         // (the one that came free, and no other)
    REQUIRE(B.sane());
    st::Bays G; G.resize(P.bays.size());
    REQUIRE(P.bays[size_t(G.take(1, P.bays, true))].garage);        // (a garage place when asked)
    // the shifts differ from car to car and are the same every time
    REQUIRE(st::patrol_s(430) == st::patrol_s(430));
    REQUIRE(st::patrol_s(430) != st::patrol_s(432));
    REQUIRE(st::rest_s(430) >= 200.0f);
}

TEST_CASE("station play: the people's site is made of the anchors - and the shipped file is that text", "[station_play][people]") {
    const std::vector<ps::Anchor> A = ps::parse_anchors(col_text(), glm::vec3(0.0f));
    const std::string text = st::site_text(A);
    int desk = 0, post = 0, walk = 0, yard = 0, cell = 0, watch = 0, nodes = 0, links = 0;
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        desk += line.rfind("spot cop_desk ", 0) == 0; post += line.rfind("spot cop_post ", 0) == 0; walk += line.rfind("spot cop_walk ", 0) == 0;
        yard += line.rfind("spot inmate ", 0) == 0; cell += line.rfind("spot inmate_cell ", 0) == 0; watch += line.rfind("spot watch ", 0) == 0;
        nodes += line.rfind("node ", 0) == 0; links += line.rfind("link ", 0) == 0;
    }
    REQUIRE(desk == 1); REQUIRE(post == 3); REQUIRE(walk >= 5); REQUIRE(yard == 6); REQUIRE(cell == ps::kPrisonCells - 2); REQUIRE(watch == 3);
    REQUIRE(nodes == 20); REQUIRE(links == 19);
    CHECK(text.find("link prison_gate prison_sally") == std::string::npos);
    CHECK(text.find("link prison_sally prison_gate\n") == std::string::npos);
    CHECK(text.find("link prison_gate_inner prison_yard_gate") != std::string::npos);
    // the site loads beside a first one, including two people at the exercise pads
    npc::World w;
    REQUIRE(w.load_site_text("node a 0 0 0\nnode b 4 0 0\nlink a b\n", glm::vec3(0.0f)));
    REQUIRE(w.add_site_text(text, glm::vec3(1857.0f, 55.0f, 2355.0f)));
    const int before = [] { npc::World o; o.load_site_text("node a 0 0 0\nnode b 4 0 0\nlink a b\n", glm::vec3(0.0f)); o.populate(5, 0); return o.agent_count(); }();
    w.populate(5, 0);
    REQUIRE(text.find("spot inmate_gym ")!=std::string::npos);
    REQUIRE(w.agent_count() - before == 16);
    // the shipped file (what the game and the headless server read): the same text. VIBE_WRITE_STATION_NAV=1 writes it again.
    const std::string path = root_of("assets/police/station_people.nav");
    if (std::getenv("VIBE_WRITE_STATION_NAV")) { std::ofstream f(path, std::ios::binary); f << text; }      // VIBE_WRITE_STATION_NAV=1: the unit test writes assets/police/station_people.nav again from the place's anchors
    const std::string shipped = slurp(path);
    INFO("assets/police/station_people.nav is not what the anchors make: run the tests once with VIBE_WRITE_STATION_NAV=1");
    REQUIRE(shipped == text);
}

TEST_CASE("station play: a car leaves its bay through the gate and joins its beat; a patrol car drives home into a free bay; no two cars in one bay", "[station_play][fleet]") {
    Rig R = make_rig();
    REQUIRE(R.plan.ok);
    npc::World w;
    w.set_road(ring_road());
    w.set_road_lines(R.lines);
    st::Setup S; S.plan = R.plan; S.cars = 3;
    w.set_police_station(S);
    w.populate(3, 0);
    std::vector<npc::World::StationCar> sc;
    w.station_cars(sc);
    REQUIRE(sc.size() == 3);
    const auto bays_sane = [&]() {
        w.station_cars(sc);
        for (size_t i = 0; i < sc.size(); ++i) for (size_t j = i + 1; j < sc.size(); ++j) if (sc[i].bay >= 0 && sc[i].bay == sc[j].bay) return false;
        return true;
    };
    for (const auto& c : sc) {
        REQUIRE(c.depot == 3);
        REQUIRE(c.bay >= 0);
        REQUIRE(glm::distance(c.pos, R.plan.bays[size_t(c.bay)].p) < 0.05f);
    }
    REQUIRE(bays_sane());
    int garage = 0; for (const auto& c : sc) garage += R.plan.bays[size_t(c.bay)].garage ? 1 : 0;
    REQUIRE(garage == 1);
    // ---- the first one's rest is over: it backs out, drives out by the gate and the side road, and cruises the ring
    const int car = sc[0].id;
    const glm::vec3 gate_out = R.plan.out[1];
    REQUIRE(w.station_shift(car));
    bool backed = false, through_gate = false, on_beat = false; float t = 0.0f;
    for (; t < 300.0f && !on_beat; t += 0.05f) {
        w.update(0.05f);
        w.station_cars(sc);
        const npc::View v = w.state()[size_t(car)];
        backed = backed || sc[0].depot == 4;
        through_gate = through_gate || glm::distance(glm::vec2(v.pos.x, v.pos.z), glm::vec2(gate_out.x, gate_out.z)) < 1.2f;
        on_beat = sc[0].depot == 0 && off_ring(v.pos) < 4.0f && std::abs(v.speed) > 5.0f;
        REQUIRE(bays_sane());
    }
    {
        const npc::View v = w.state()[size_t(car)];
        INFO("after " << t << " s: depot " << int(sc[0].depot) << " at (" << v.pos.x << ", " << v.pos.z << "), " << off_ring(v.pos) << " m off the ring, speed " << v.speed);
        REQUIRE(backed);
        REQUIRE(through_gate);
        REQUIRE(on_beat);
        REQUIRE(sc[0].bay == -1);                                   // (its bay is free again)
    }
    // ---- its patrol is over: it drives home - by the side road, through the gate - into a free bay, nose in
    REQUIRE(w.station_shift(car));
    bool home = false; t = 0.0f;
    for (; t < 400.0f && !home; t += 0.05f) {
        w.update(0.05f);
        w.station_cars(sc);
        home = sc[0].depot == 3;
        REQUIRE(bays_sane());
        REQUIRE((w.state()[size_t(car)].style & npc::kCarSiren) == 0);      // (no siren on its way home)
    }
    {
        const npc::View v = w.state()[size_t(car)];
        INFO("after " << t << " s: depot " << int(sc[0].depot) << " bay " << sc[0].bay << " at (" << v.pos.x << ", " << v.pos.z << ")");
        REQUIRE(home);
        REQUIRE(sc[0].bay >= 0);
        const st::Bay& b = R.plan.bays[size_t(sc[0].bay)];
        REQUIRE(glm::distance(glm::vec2(v.pos.x, v.pos.z), glm::vec2(b.p.x, b.p.z)) < 0.9f);
        REQUIRE(std::abs(std::remainder(v.yaw - b.yaw, 6.2831853f)) < 0.12f);
    }
    REQUIRE(w.sane());
}

TEST_CASE("station play: a car in its bay answers a call - out through the gate with its siren, to the place, and home afterwards", "[station_play][fleet]") {
    Rig R = make_rig();
    npc::World w;
    w.set_road(ring_road());
    w.set_road_lines(R.lines);
    st::Setup S; S.plan = R.plan; S.cars = 2;
    w.set_police_station(S);
    w.populate(3, 0);
    std::vector<npc::World::PoliceUnit> u;
    w.police_units(u);
    REQUIRE(u.size() == 2);
    REQUIRE(u[0].able);                                             // (a car in its bay can be sent)
    const int car = u[0].id;
    // a place on the ring, 200 m along it from where the side road leaves
    glm::vec3 place; glm::vec2 d;
    ring_road().at(600.0f, place, d);
    REQUIRE(w.police_send(car, place, 10.0f, 15.0f));
    bool siren = false, on_scene = false; float t = 0.0f;
    for (; t < 300.0f && !on_scene; t += 0.05f) {
        w.update(0.05f);
        w.police_units(u);
        siren = siren || (w.state()[size_t(car)].style & npc::kCarSiren) != 0;
        on_scene = u[0].state == 2;
    }
    const npc::View v = w.state()[size_t(car)];
    INFO("after " << t << " s at (" << v.pos.x << ", " << v.pos.z << "), " << glm::distance(v.pos, place) << " m from the place, state " << int(u[0].state));
    REQUIRE(siren);
    REQUIRE(on_scene);
    REQUIRE(glm::distance(v.pos, place) < 60.0f);
    // afterwards: back to the roads, and home (after a call its patrol is over at the next chance)
    std::vector<npc::World::StationCar> sc;
    bool home = false;
    for (t = 0.0f; t < 600.0f && !home; t += 0.05f) { w.update(0.05f); w.station_cars(sc); home = sc[0].depot == 3; }
    INFO("home after " << t << " s: depot " << int(sc[0].depot));
    REQUIRE(home);
    REQUIRE(w.sane());
}

TEST_CASE("A station car waits through a long scene then recovers its blocked officer and drives home", "[station_play][police][recall]") {
    const Rig rig = make_rig();
    npc::World w;
    w.set_road(ring_road());
    w.set_road_lines(rig.lines);
    st::Setup setup;
    setup.plan = rig.plan;
    setup.cars = 1;
    w.set_police_station(setup);
    w.populate(3, 0);
    std::vector<npc::World::PoliceUnit> units;
    w.police_units(units);
    REQUIRE(units.size() == 1);
    const int car = units[0].id;
    const auto advance = [&](int seconds) {
        for (int i = 0; i < int(seconds / npc::kStep); ++i) w.update(npc::kStep);
        w.police_units(units);
    };
    REQUIRE(w.police_send(car, rig.lines[1].pts[12], 310.f, 15.f));
    for (int i = 0; i < int(300.f / npc::kStep) && units[0].state != 2; ++i) {
        w.update(npc::kStep);
        w.police_units(units);
    }
    REQUIRE(units[0].state == 2);
    int cop = -1;
    for (int i = 0; i < int(w.state().size()); ++i)
        if (w.officer_car(i) == car) cop = i;
    REQUIRE(cop >= 0);
    advance(10);
    REQUIRE(w.hold(cop, true, w.state()[car].pos));
    advance(295);
    CHECK(units[0].state == 2);
    CHECK_FALSE(w.state()[cop].hidden);
    // Five seconds left at the scene, then just short of five minutes waiting for the officer.
    advance(5 + 299);
    REQUIRE(units[0].state == 3);
    REQUIRE_FALSE(w.state()[cop].hidden);
    advance(2);
    CHECK(units[0].state == 0);
    CHECK_FALSE(units[0].dead);
    CHECK(w.state()[cop].hidden);
    CHECK(w.officer_car(cop) == car);
    std::vector<npc::World::StationCar> fleet;
    w.station_cars(fleet);
    REQUIRE(fleet.size() == 1);
    for (int i = 0; i < int(600.f / npc::kStep) && fleet[0].depot != 3; ++i) {
        w.update(npc::kStep);
        w.station_cars(fleet);
    }
    CHECK(fleet[0].depot == 3);
    CHECK(w.sane());
}

#include "game/npc_injury.h"
#include "game/body_hit.h"

// A body moves between standing, sitting and crawling. A hit is a
// segment, including for a bullet that advances several metres per frame.
TEST_CASE("Fallen body damage accumulates at the impact and breaks the head only once", "[bodyhit][ragdoll]") {
    using namespace vibe::bodyhit;
    CHECK(rag_part(Zone::Head)==2);
    CHECK(rag_part(Zone::Chest)==1);
    CHECK(rag_part(Zone::LeftFoot)==9);
    CHECK(rag_part(Zone::RightHand)==6);
    CHECK(rag_part(Zone::None)==-1);
    HeadDamage light;
    CHECK_FALSE(light.strike({Zone::Chest,true}));
    CHECK_FALSE(light.strike({Zone::Head}));
    CHECK_FALSE(light.strike({Zone::Head}));
    CHECK_FALSE(light.gone());
    CHECK(light.strike({Zone::Head}));
    CHECK(light.gone());
    CHECK_FALSE(light.strike({Zone::Head,true}));
    HeadDamage heavy;
    for (int i=0;i<2;++i) CHECK_FALSE(heavy.strike({Zone::Head,true}));      // (one more bullet does not burst it)
    CHECK(heavy.strike({Zone::Head,true}));
    CHECK(heavy.gone());
    CHECK_FALSE(heavy.strike({Zone::Head}));
    const Site living{Zone::Head,true};
    CHECK(living.size(true)<4.f);
    CHECK(tear_size(false)>4.f);
    CHECK(tear_size(true)>tear_size(false));
    CHECK(tear_size(false,tear_size(false))>tear_size(false));
    float size=tear_size(true);
    for (int i=0;i<30;++i) {
        const auto next=tear_size(i%2==0,size);
        CHECK(next>=size);
        CHECK(next<=9.f);
        size=next;
    }
}

TEST_CASE("body shots use the closest surface, leaving gaps beside the head and between feet", "[bodyhit]") {
    using namespace vibe::bodyhit;
    Shape shape;
    shape.fallback({0,0,0},0,false,0);
    auto shot = [&](float x,float y) { return shape.trace({x,y,-3.f},{x,y,3.f}).zone; };
    CHECK(shot(0,1.66f) == Zone::Head);
    CHECK(shot(.21f,1.66f) == Zone::None);
    shape.parts[int(Zone::Head)].radius=0.f;
    CHECK(shot(0,1.66f) == Zone::None);
    CHECK(shot(.24f,1.25f) == Zone::RightArm);
    CHECK(shot(-.24f,1.25f) == Zone::LeftArm);
    CHECK(shot(0,1.28f) == Zone::Chest);
    CHECK(shot(0,1.f) == Zone::Abdomen);
    CHECK(shot(.12f,.33f) == Zone::RightShin);
    CHECK(shot(-.13f,.043f) == Zone::LeftFoot);
    CHECK(shot(0,.05f) == Zone::None);
    shape.fallback({0,0,0},0,true,0);
    CHECK(shot(0,.77f) == Zone::Head);
    CHECK(shot(.13f,-.41f) == Zone::RightFoot);
    shape.fallback({0,0,0},0,false,1);
    CHECK(shot(0,1.63f) == Zone::None);
    CHECK(shot(0,.43f) == Zone::Head);
    CHECK(shape.trace({-.13f,.8f,.91f},{-.13f,-.1f,.91f}).zone == Zone::LeftFoot);
}

TEST_CASE("capsule entry is stable on the axis, at the ends and far from the origin", "[bodyhit]") {
    using namespace vibe::bodyhit;
    const Capsule c{{1600,41,4300},{1600,42,4300},.1f};
    CHECK(std::abs(c.fraction({1600,40,4300},{1600,43,4300})-.3f)<1e-4f);
    CHECK(std::abs(c.fraction({1600,41.5f,4100},{1600,41.5f,4500})-.49975f)<1e-5f);
    CHECK(c.fraction({1600,41,4300},{1600,41,4300})==0.f);
    CHECK(c.fraction({1600,41,4301},{1600,41,4301})>1.f);
    CHECK(c.fraction({1600,41,4301},{1600,41,4300.12f})>1.f);
    const Capsule sphere{{0,0,0},{0,0,0},.1f};
    CHECK(std::abs(sphere.fraction({1,0,0},{-1,0,0})-.45f)<1e-5f);
}

TEST_CASE("An oblique forehead mark stays on the ray as the head tilts", "[bodyhit]") {
    using namespace vibe::bodyhit;
    for (float tilt : {-.72f,0.f,.54f}) {
        const glm::vec3 back(0,-std::sin(tilt),std::cos(tilt));
        const glm::vec3 up(0,back.z,-back.y);
        const glm::vec3 eyes(0,1.66f,-.11f), side(.032f,0,0);
        const auto centre = head_center(eyes-side,eyes+side,back);
        CHECK(glm::distance(centre,eyes+.074f*back) < 1e-5f);
        const auto dir = glm::normalize(back-.52f*up);
        const auto aim = centre + side;
        const Capsule head{centre-.034f*up,centre+.034f*up,.109f};
        const float fraction = head.fraction(aim-dir,aim);
        REQUIRE(fraction < 1.f);
        const auto hit = aim-dir*(1.f-fraction);
        const auto anchor = wound_center(hit,dir,centre,{Zone::Head,true});
        CHECK(glm::distance(anchor,aim) < 1e-5f);
        CHECK(glm::distance(anchor,hit) < .145f);
    }
}

TEST_CASE("headshots are decisive and limb-only trauma calls for a living casualty", "[bodyhit]") {
    using namespace vibe::bodyhit;
    for (bool uniformed : {false,true}) {
        vibe::game::NpcInjury injury;
        REQUIRE(injury.fatal(1,uniformed,.38f,0,{Zone::Head}));
        CHECK_FALSE(injury.needs_rescue());
        for (int i=0; i<6; ++i) {
            REQUIRE_FALSE(injury.fatal(2,uniformed,.06f,0,{Zone::LeftFoot}));
            CHECK(injury.needs_rescue() == (i==5));
            CHECK(injury.gait.side == -1.f);
        }
        CHECK(injury.fatal(2,uniformed,1.62f,0,{Zone::Head}));
        CHECK_FALSE(injury.needs_rescue());
        injury.tick(19.f);
        CHECK(injury.damage == 0);
        CHECK_FALSE(injury.fatal(2,uniformed,1.32f,0,{Zone::RightArm}));
        CHECK(injury.gait.side == 1.f);
        CHECK(injury.gait.style == 5);
        CHECK_FALSE(injury.fatal(3,uniformed,1.3f,0,{Zone::Chest}));
        CHECK(injury.fatal(3,uniformed,1.3f,0,{Zone::Chest}) == !uniformed);
    }
}

TEST_CASE("shooter and observer agree on the anatomical site and the impact strength", "[bodyhit]") {
    using namespace vibe::bodyhit;
    for (int zone=1; zone<=int(Zone::RightFoot); ++zone) for (bool heavy : {false,true}) {
        Site s{Zone(zone),heavy};
        REQUIRE(s.wire() > 0.f);
        REQUIRE(s.wire() < 1.f);
        const Site copy=Site::decode(s.wire());
        CHECK(copy.zone == s.zone);
        CHECK(copy.heavy == heavy);
    }
    for (float v : {0.f,1.f,-1.f,.5f,.39f}) CHECK(Site::decode(v).zone == Zone::None);
    CHECK(Site{Zone::Head}.player_damage() == 100);
    CHECK(Site{Zone::LeftFoot}.player_damage() < Site{Zone::Chest}.player_damage());
}

TEST_CASE("Injuries allow recovery and do not transfer to replacements", "[station_play][npc]") {
    vibe::game::NpcInjury injury;
    CHECK_FALSE(injury.fatal(1, false));
    CHECK_FALSE(injury.fatal(1, false));
    CHECK(injury.fatal(1, false));
    CHECK_FALSE(injury.fatal(2, true));
    CHECK_FALSE(injury.fatal(2, true));
    injury.tick(19.0f);
    for (int i = 0; i < 3; ++i) CHECK_FALSE(injury.fatal(2, true));
    CHECK(injury.fatal(2, true));
}
