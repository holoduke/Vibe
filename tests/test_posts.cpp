// Where police and soldiers are stationed (src/npc/posts.h, npc_posts.cpp), who the security centre sends by the roads and what it says on
// the radio (src/npc/security.h, radio.h) - without an engine.
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <string>
#include <vector>

#include "npc/npc.h"
#include "npc/posts.h"
#include "npc/radio.h"
#include "npc/security.h"

using namespace vibe;
using npc::Response;
using npc::SecOrder;
using npc::SecUnit;
using npc::SecurityCentre;
using Unit = npc::World::PoliceUnit;

namespace {
constexpr float kLong = 2000.0f, kR = kLong / 6.2831853f;
// A road 2 km round (test_security.cpp's): its west-most point at (40, 0), toward +z there.
npc::Road ring() {
    npc::Road r;
    r.length = kLong;
    r.at = [](float s, glm::vec3& p, glm::vec2& d) {
        const float a = s / kR;
        p = glm::vec3(40.0f + kR - kR * std::cos(a), 0.0f, kR * std::sin(a)); d = glm::vec2(std::sin(a), std::cos(a));
        return true;
    };
    return r;
}
glm::vec3 at(float s) { glm::vec3 p; glm::vec2 d; ring().at(s, p, d); return p; }
float flat(glm::vec3 a, glm::vec3 b) { return glm::distance(glm::vec2(a.x, a.z), glm::vec2(b.x, b.z)); }
npc::Post post(const char* id, Response type, glm::vec3 p) { npc::Post q; q.id = id; q.name = std::string("the ") + id; q.type = type; q.at = p; return q; }
// Its crew: the people of that car who can be seen.
std::vector<npc::View> crew(const npc::World& w, int car) {
    std::vector<npc::View> out;
    for (size_t i = 0; i < w.state().size(); ++i) if (w.officer_car(int(i)) == car && !w.state()[i].hidden) out.push_back(w.state()[i]);
    return out;
}
Unit unit(const npc::World& w, int id) { std::vector<Unit> u; w.police_units(u, true); for (const Unit& x : u) if (x.id == id) return x; return {}; }
int first_post(const npc::World& w) { std::vector<Unit> u; w.police_units(u, true); for (const Unit& x : u) if (x.post >= 0) return x.id; return -1; }
template <class F> float until(npc::World& w, float most, F&& f) { float t = 0.0f; for (; t < most; t += 0.05f) { w.update(0.05f); if (f()) return t; } return 1e9f; }
void run(npc::World& w, float s) { until(w, s, [] { return false; }); }
SecUnit sec(int id, float x, Response type = Response::Patrol) { SecUnit u; u.id = id; u.pos = glm::vec3(x, 0.0f, 0.0f); u.type = type; return u; }
bool heard(const npc::radio::Log& L, npc::radio::Say say, npc::radio::Net net) { for (const auto& m : L.kept()) if (m.say == say && m.net == net) return true; return false; }
}  // namespace

TEST_CASE("the list of posts is read, and a line that is none is named", "[posts]") {
    std::vector<npc::Post> p; std::string err;
    REQUIRE(npc::parse_posts("# where they stand\npost mall patrol 1400 1810 the shopping centre\r\npost gate mp 1500 820.5 the launch site\n\npost base armour 1200 -440\n", p, err));
    REQUIRE(p.size() == 3);
    REQUIRE(p[0].name == "the shopping centre");
    REQUIRE(!p[0].military());
    REQUIRE(p[1].type == Response::MilitaryPolice);
    REQUIRE(p[1].at.z == 820.5f);
    REQUIRE(p[2].military());
    REQUIRE(p[2].name == "base");
    p.clear();
    REQUIRE(!npc::parse_posts("post a patrol 1 2 a\npost a patrol 3 4 b\n", p, err));
    REQUIRE(err.find("line 2") != std::string::npos);
    p.clear();
    REQUIRE(!npc::parse_posts("post a tank 1 2 a\n", p, err));
}

TEST_CASE("a crew stands at its post, gets in when it is sent, and comes back to it", "[posts][police]") {
    npc::World w;
    w.set_road(ring());
    w.set_posts({ post("bridge", Response::Patrol, at(500.0f)) });
    w.populate(3, 0);
    const int car = first_post(w);
    REQUIRE(car >= 0);
    REQUIRE(until(w, 12.0f, [&] { return crew(w, car).size() == 2; }) < 12.0f);
    const glm::vec3 home = w.state()[size_t(car)].pos;
    REQUIRE(flat(home, at(500.0f)) < 20.0f);
    REQUIRE(unit(w, car).posted);
    REQUIRE(unit(w, car).state == 0);
    REQUIRE((w.state()[size_t(car)].style & (npc::kCarSiren | npc::kCarLights)) == 0);
    for (const npc::View& v : crew(w, car)) REQUIRE(flat(v.pos, home) < 5.0f);
    REQUIRE(flat(crew(w, car)[0].pos, crew(w, car)[1].pos) > 1.5f);
    run(w, 30.0f);
    REQUIRE(flat(w.state()[size_t(car)].pos, home) < 0.2f);
    // ---- sent
    REQUIRE(w.police_send(car, at(1100.0f), 15.0f, 30.0f));
    REQUIRE(unit(w, car).state == 1);
    bool left_somebody = false;
    const float gone = until(w, 40.0f, [&] { const bool away = flat(w.state()[size_t(car)].pos, home) > 4.0f; if (away) left_somebody = !crew(w, car).empty(); return away; });
    INFO("it left after " << gone << " s");
    REQUIRE(gone < 20.0f);
    REQUIRE(!left_somebody);
    REQUIRE((w.state()[size_t(car)].style & npc::kCarSiren) != 0);
    REQUIRE(until(w, 90.0f, [&] { return unit(w, car).state == 2; }) < 90.0f);
    REQUIRE(flat(w.state()[size_t(car)].pos, at(1100.0f)) < 45.0f);
    REQUIRE(until(w, 12.0f, [&] { return crew(w, car).size() == 2; }) < 12.0f);
    // ---- and back
    const float back = until(w, 400.0f, [&] { return unit(w, car).posted; });
    INFO("back after " << back << " s at " << flat(w.state()[size_t(car)].pos, home) << " m from where it stood");
    REQUIRE(back < 400.0f);
    REQUIRE((w.state()[size_t(car)].style & npc::kCarSiren) == 0);
    REQUIRE(flat(w.state()[size_t(car)].pos, home) < 12.0f);
    REQUIRE(until(w, 15.0f, [&] { return crew(w, car).size() == 2; }) < 15.0f);
    REQUIRE(w.sane());
}

TEST_CASE("to a place close by the crew goes on foot, and back to its places by the car", "[posts][police]") {
    npc::World w;
    w.set_road(ring());
    w.set_posts({ post("bridge", Response::MilitaryPolice, at(500.0f)) });
    w.populate(3, 0);
    const int car = first_post(w);
    REQUIRE(until(w, 12.0f, [&] { return crew(w, car).size() == 2; }) < 12.0f);
    const glm::vec3 home = w.state()[size_t(car)].pos;
    glm::vec3 p; glm::vec2 d; ring().at(500.0f, p, d);
    const glm::vec3 place = home + glm::vec3(d.x, 0.0f, d.y) * 30.0f;
    REQUIRE(w.police_send(car, place, 20.0f, 10.0f));
    REQUIRE(unit(w, car).state == 2);
    REQUIRE(until(w, 40.0f, [&] { const auto c = crew(w, car); return c.size() == 2 && flat(c[0].pos, place) < 6.0f && flat(c[1].pos, place) < 6.0f; }) < 40.0f);
    REQUIRE(flat(w.state()[size_t(car)].pos, home) < 0.2f);
    REQUIRE(until(w, 90.0f, [&] { const auto c = crew(w, car); return unit(w, car).posted && c.size() == 2 && flat(c[0].pos, home) < 5.0f && flat(c[1].pos, home) < 5.0f; }) < 90.0f);
    REQUIRE((w.state()[size_t(car)].style & npc::kCarLights) == 0);
}

TEST_CASE("the second of a crew takes the wheel when the driver is shot; with both gone it answers nobody", "[posts][police]") {
    npc::World w;
    w.set_road(ring());
    w.set_posts({ post("bridge", Response::Patrol, at(500.0f)) });
    w.populate(3, 0);
    const int car = first_post(w);
    REQUIRE(until(w, 12.0f, [&] { return crew(w, car).size() == 2; }) < 12.0f);
    const auto of = [&] { std::vector<int> ids; for (size_t i = 0; i < w.state().size(); ++i) if (w.officer_car(int(i)) == car && !w.state()[i].hidden) ids.push_back(int(i)); return ids; };
    REQUIRE(w.kill(of()[0]));
    REQUIRE(!unit(w, car).dead);
    REQUIRE(w.police_send(car, at(900.0f), 15.0f, 30.0f));
    REQUIRE(until(w, 90.0f, [&] { return unit(w, car).state == 2; }) < 90.0f);
    REQUIRE(until(w, 12.0f, [&] { return of().size() == 1; }) < 12.0f);
    REQUIRE(w.kill(of()[0]));
    REQUIRE(unit(w, car).dead);
    REQUIRE(!w.police_send(car, at(100.0f), 15.0f, 30.0f));
}

TEST_CASE("how far each unit has to drive is known by the roads, a little at a time", "[posts][police][route]") {
    npc::World w;
    w.set_road(ring());
    std::vector<npc::RoadGraph::LineIn> lines(1);
    for (float s = 0.0f; s < kLong; s += 10.0f) lines[0].pts.push_back(at(s));
    lines[0].closed = true; lines[0].lane = 1.9f; lines[0].half_w = 5.5f;
    w.set_road_lines(lines);
    w.set_posts({ post("east", Response::Patrol, at(300.0f)), post("west", Response::Armour, at(1200.0f)) });
    w.populate(3, 0);
    run(w, 3.0f);
    std::vector<Unit> u; w.police_units(u, true);
    REQUIRE(u.size() == 2);
    std::vector<float> m;
    int asked = 0;
    while (!w.police_metres(at(700.0f), u, m)) REQUIRE(++asked < 50);
    REQUIRE(std::abs(m[0] - 400.0f) < 40.0f);
    REQUIRE(std::abs(m[1] - 500.0f) < 40.0f);
    REQUIRE(w.police_metres(at(700.0f), u, m));      // (known from now on)
}

TEST_CASE("the radio: who listens reads on from his own mark", "[radio]") {
    namespace R = npc::radio;
    R::Log log;
    const auto said = [&](const char* t) { R::Message m; m.text = t; log.say(std::move(m)); };
    said("before");
    uint64_t mine = log.end(); int n = 0;
    said("one"); said("two");
    std::string all;
    log.read(mine, [&](const R::Message& m) { all += m.text; ++n; });
    REQUIRE(n == 2);
    REQUIRE(all == "onetwo");
    log.read(mine, [&](const R::Message&) { ++n; });
    REQUIRE(n == 2);
    for (size_t i = 0; i < R::Log::kKept + 20; ++i) said("x");
    log.read(mine, [&](const R::Message&) { ++n; });
    REQUIRE(n == 2 + int(R::Log::kKept));
    REQUIRE(R::callsign(Response::Patrol, 4) == "Car 4");
    REQUIRE(R::net_of(Response::Armour) == R::Net::Military);
    REQUIRE(std::string(R::heading(glm::vec3(0.0f, 0.0f, 10.0f))) == "north");
    REQUIRE(std::string(R::heading(glm::vec3(-10.0f, 0.0f, 0.0f))) == "east");
    REQUIRE(std::string(R::heading(glm::vec3(5.0f, 0.0f, -5.0f))) == "south-west");
}

TEST_CASE("the nearest by the roads goes, the second nearest too when it is bad, and never a soldier", "[security][radio]") {
    SecurityCentre C;
    C.set_places({ { "the harbour", glm::vec3(0.0f) } });
    std::vector<SecUnit> u = { sec(1, 300.0f), sec(2, -500.0f), sec(3, 2000.0f), sec(4, 20.0f, Response::Armour) };
    // (the one 300 m off has a river between: 3 km by the road)
    const SecurityCentre::Roads roads = [](glm::vec3, const std::vector<SecUnit>& who, std::vector<float>& m) { m.clear(); for (const SecUnit& x : who) m.push_back(x.id == 1 ? 3000.0f : std::abs(x.pos.x)); return true; };
    C.report(npc::IncidentKind::ShotsFired, glm::vec3(0.0f), 0.4f);
    std::vector<SecOrder> o;
    C.tick(0.2f, u, o, roads);
    REQUIRE(o.size() == 1);
    REQUIRE(o[0].unit == 2);
    u[1].state = 1; o.clear();
    C.report(npc::IncidentKind::RoadCrater, glm::vec3(900.0f, 0.0f, 0.0f), 0.95f, 8.0f);
    C.tick(0.2f, u, o, roads);
    // (two to the crater, one of them turned to it on its way to the shots - which the last car free goes to, far as it is)
    REQUIRE(o.size() == 3);
    REQUIRE(o[0].unit != o[1].unit);
    REQUIRE(o[0].incident == o[1].incident);
    REQUIRE(o[2].unit == 1);
    REQUIRE(o[2].incident != o[0].incident);
    for (const SecOrder& x : o) REQUIRE(x.unit != 4);
    REQUIRE(heard(C.radio(), npc::radio::Say::Report, npc::radio::Net::Police));
    REQUIRE(heard(C.radio(), npc::radio::Say::Copy, npc::radio::Net::Police));
    REQUIRE(C.radio().kept()[0].text == "All cars: shots fired, near the harbour.");
    // not known yet how far: asked again, and given up waiting for after five seconds
    SecurityCentre D; D.report(npc::IncidentKind::PersonHit, glm::vec3(0.0f), 0.5f); o.clear();
    const SecurityCentre::Roads never = [](glm::vec3, const std::vector<SecUnit>&, std::vector<float>&) { return false; };
    std::vector<SecUnit> one = { sec(7, 100.0f) };
    D.tick(0.2f, one, o, never);
    REQUIRE(o.empty());
    for (int k = 0; k < 30 && o.empty(); ++k) D.tick(0.2f, one, o, never);
    REQUIRE(o.size() == 1);
}

TEST_CASE("a hunt is told on both nets: sent, there, lost, seen again, hit, over", "[security][radio]") {
    using npc::radio::Net; using npc::radio::Say;
    SecurityCentre C;
    C.set_places({ { "the harbour", glm::vec3(0.0f) } });
    std::vector<SecUnit> u = { sec(1, 300.0f), sec(9, 800.0f, Response::MilitaryPolice) };
    std::vector<SecOrder> o;
    const auto tick = [&](int level, bool seen, glm::vec3 p, std::vector<int> on) { C.tick(0.2f, u, o); C.hunt(1, level, seen, p, u, on); };
    tick(0, false, glm::vec3(0.0f), {});
    REQUIRE(C.radio().end() == 0);
    tick(2, true, glm::vec3(0.0f), { 1 });
    REQUIRE(heard(C.radio(), Say::Send, Net::Police));
    REQUIRE(!heard(C.radio(), Say::Report, Net::Military));
    tick(5, true, glm::vec3(0.0f), { 1, 9 });
    REQUIRE(heard(C.radio(), Say::Report, Net::Military));
    REQUIRE(heard(C.radio(), Say::Copy, Net::Military));
    const uint64_t quiet = C.radio().end();
    for (int k = 0; k < 20; ++k) tick(5, true, glm::vec3(0.0f), { 1, 9 });
    REQUIRE(C.radio().end() == quiet);                    // (nothing new: nothing said)
    u[0].state = 2;
    tick(5, true, glm::vec3(0.0f), { 1, 9 });
    REQUIRE(heard(C.radio(), Say::Arrived, Net::Police));
    for (int k = 0; k < 30; ++k) tick(5, false, glm::vec3(0.0f), { 1, 9 });
    REQUIRE(heard(C.radio(), Say::Lost, Net::Police));
    tick(5, true, glm::vec3(0.0f, 0.0f, 400.0f), { 1, 9 });
    REQUIRE(heard(C.radio(), Say::Sighted, Net::Police));
    REQUIRE(C.radio().kept().back().text == "Car 1: I see him, 400 metres north of the harbour, he went north.");
    u[1].dead = true;
    tick(5, true, glm::vec3(0.0f, 0.0f, 400.0f), { 1, 9 });
    REQUIRE(heard(C.radio(), Say::Down, Net::Military));
    tick(0, false, glm::vec3(0.0f), {});
    REQUIRE(heard(C.radio(), Say::Over, Net::Police));
    REQUIRE(heard(C.radio(), Say::Over, Net::Military));
    REQUIRE(C.radio().end() < 20);
}
