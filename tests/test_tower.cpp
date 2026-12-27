// THE TOWER'S INSIDE (engine/tower.h; levels/city/places/tower): the anchors exist and stand clear on a floor; the doors are
// declared - six lift fronts, the two working lifts' leaves at both stops, Ritler's door; the two cars of a shaft stand
// in one plan 132 m apart; the rule of a ride; and a way to walk from the entrance to the apartment on the baked
// navmesh, the lift's hop apart.
#include "engine/place_package.h"
#include "engine/world_places.h"
#include "engine/lift_synth.h"
#include "engine/tower.h"
#include "engine/solstice.h"
#include "npc/armed.h"
#include "game/body_hit.h"
#include "nav/nav_file.h"
#include "nav/nav_world.h"

#include <catch2/catch_test_macros.hpp>

#include <glm/gtc/matrix_transform.hpp>
#include <cmath>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using namespace vibe;

TEST_CASE("Hotel guards and diners stay distinct combat targets through an evacuation", "[tower][armed]") {
    solstice::Room room;
    room.nearby=true;
    std::vector<npc::View> views;
    hotel_cast::pad(views,hotel_cast::lounge);
    auto& guard=views[hotel_cast::first];
    guard.hidden=false; guard.look=2; guard.style=npc::kStyleGuard; guard.pose=npc::Pose::Stand;
    CHECK(npc::armed::armed_now(guard));
    CHECK(hotel_cast::guard(guard.id));
    CHECK_FALSE(hotel_cast::target(hotel_cast::first-1));
    CHECK_FALSE(hotel_cast::target(hotel_cast::limit));
    CHECK(hotel_cast::limit<hotel_cast::driverBase);
    room.guests(views);
    constexpr int id=hotel_cast::lounge;
    const auto seated=views.at(id);
    REQUIRE(seated.pose==npc::Pose::Sit);
    CHECK(hotel_cast::target(seated.id));
    room.frighten(seated.pos);
    room.alarm=3.f;
    auto& exit=room.exits.front();
    exit.feet=seated.pos;
    exit.path={exit.feet+glm::vec3(3,0,0)};
    views.resize(id);
    room.guests(views,nullptr,.05f);
    REQUIRE(views[id].pose==npc::Pose::Run);
    CHECK(views[id].id==seated.id);
    CHECK(views[id].pos.x>seated.pos.x);
    bodyhit::Shape moving;
    moving.fallback(views[id].pos,views[id].yaw,false,0);
    auto chest=views[id].pos+glm::vec3(0,1.3f,0);
    CHECK(moving.trace(chest-glm::vec3(0,0,2),chest+glm::vec3(0,0,2)).fraction<=1.f);
    bodyhit::Shape crossing;
    crossing.parts[int(bodyhit::Zone::Chest)]={{.18f,1.f,0},{.18f,1.5f,0},.155f};
    const glm::vec3 from(0,1.3f,-2),to(0,1.3f,2);
    CHECK(crossing.trace(from,to).fraction>1.f);
    CHECK(crossing.traceMoving(from,to,{.20f,0,0}).zone==bodyhit::Zone::Chest);
    CHECK(crossing.traceMoving(from,to,{-.20f,0,0}).fraction>1.f);
    CHECK(crossing.traceMoving(from,to,{20,0,0}).fraction>1.f);
    room.cast.at(id).fall();
    room.evening=true;
    views.resize(id);
    room.guests(views,nullptr,.05f);
    room.cast.update(views,.05f,true);
    CHECK(views[id].hidden);
    CHECK_FALSE(views[id+1].hidden);
    CHECK(views.size()==size_t(hotel_cast::lobby));
}

TEST_CASE("Solstice plays through midnight, with the tumbler stationary at both contacts", "[tower]") {
    CHECK_FALSE(solstice::live(18.999f));
    CHECK(solstice::live(19));
    CHECK(solstice::live(0));
    CHECK(solstice::live(.999f));
    CHECK_FALSE(solstice::live(1));
    for (int i=0;i<640;++i) {
        const auto p=solstice::drink(i*.01f);
        if (p.lift>0) CHECK(p.grasp==1.f);
        if (p.sip>0) CHECK(p.lift==1.f);
    }
    const glm::vec3 table(.19f,1.12f,-.5f), mouth(0.f,1.49f,-.14f);
    for (int i=0; i<=630; ++i) {
        const auto q = solstice::drink(i*.01f);
        const auto center = solstice::sip_center(table,mouth,q);
        if (q.lift == 0.f) CHECK(glm::distance(center,table)<1.e-6f);
        if (q.lift == 1.f) {
            const auto glass = glm::translate(glm::mat4(1),center) *
                               glm::rotate(glm::mat4(1),.72f*q.sip,glm::vec3(1,0,0));
            CHECK(glm::distance(glm::vec3(glass*glm::vec4(0,.061f,.038f,1)),mouth)<1.e-5f);
        }
    }
    solstice::Room room;
    room.nearby=true;
    std::vector<npc::View> views;
    room.guests(views);
    CHECK(views.size()==npc::kMaxViews+13);
    views.clear();
    room.evening=true;
    room.guests(views);
    CHECK(views.size()==npc::kMaxViews+16);
}

namespace {
struct Box { glm::vec3 lo, hi; };
struct Leaf { std::string design; char kind; int flags; glm::vec3 mid; float w, h; };
std::string slurp(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    std::stringstream ss; ss << f.rdbuf();
    return ss.str();
}
bool load_pkg(place_package::Package& p, std::string& err) {
    const char* roots[] = { "levels/city/places/tower", "../levels/city/places/tower", "../../levels/city/places/tower" };
    for (const char* r : roots) if (place_package::load(r, p, &err)) return true;
    return false;
}
std::string tower_sidecars(const place_package::Package& p) {
    std::string result;
    for (const auto& file : p.cols) result += slurp(p.root + "/" + file) + "\n";
    return result;
}
std::vector<Box> boxes(const std::string& text) {
    std::vector<Box> out;
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);) {
        glm::vec3 a, b;
        if (std::sscanf(line.c_str(), "box %f %f %f %f %f %f", &a.x, &a.y, &a.z, &b.x, &b.y, &b.z) == 6) out.push_back({ glm::min(a, b), glm::max(a, b) });
    }
    return out;
}
struct Pad { float x0, z0, x1, z1, h; };
std::vector<Pad> pads(const std::string& text) {
    std::vector<Pad> out;
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);) {
        Pad p; float h1;
        if (std::sscanf(line.c_str(), "pad %f %f %f %f %f %f", &p.x0, &p.z0, &p.x1, &p.z1, &p.h, &h1) == 6) out.push_back(p);
    }
    return out;
}
// the doors' file: each leaf's doorway middle in the place's frame (the model's z up: game x = X, y = Z, z = -Y)
std::vector<Leaf> leaves(const std::string& text) {
    std::vector<Leaf> out;
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);) {
        char design[32] = {}, kind = 0; int flags = 0; float x, y, z, yaw, w, h;
        if (std::sscanf(line.c_str(), "door %31s %c %d %f %f %f %f %f %f", design, &kind, &flags, &x, &y, &z, &yaw, &w, &h) != 9) continue;
        const float a = yaw * 0.017453293f;
        const float mx = x + 0.5f * w * std::cos(a), my = y + 0.5f * w * std::sin(a);
        out.push_back({ design, kind, flags, glm::vec3(mx, z, -my), w, h });
    }
    return out;
}
bool in_box(const std::vector<Box>& bx, glm::vec3 p) {
    for (const Box& b : bx)
        if (p.x > b.lo.x + 0.02f && p.x < b.hi.x - 0.02f && p.y > b.lo.y + 0.02f && p.y < b.hi.y - 0.02f && p.z > b.lo.z + 0.02f && p.z < b.hi.z - 0.02f) return true;
    return false;
}
// Is there a floor under these feet: a collider's top or a pad within 6 cm below them?
bool on_floor(const std::vector<Box>& bx, const std::vector<Pad>& pd, glm::vec3 p) {
    for (const Box& b : bx)
        if (p.x > b.lo.x && p.x < b.hi.x && p.z > b.lo.z && p.z < b.hi.z && p.y >= b.hi.y - 0.01f && p.y <= b.hi.y + 0.06f) return true;
    for (const Pad& q : pd)
        if (p.x > q.x0 && p.x < q.x1 && p.z > q.z0 && p.z < q.z1 && std::abs(p.y - q.h) <= 0.06f) return true;
    return false;
}
const char* kNames[] = { "lobby_door", "lobby_inside", "lobby_desk", "lobby_mail", "lobby_lift", "lobby_lift_b", "lift_car", "lift_car_b", "floor_car", "floor_car_b",
                         "floor_lift", "floor_lift_b", "corridor_1", "corridor_2", "corridor_3", "apartment_door", "apartment_inside", "apartment_spawn",
                         "apartment_window", "apartment_bed", "apartment_desk", "apartment_sofa",
                         "dining_entry", "dining_bar", "dining_stage", "dining_lounge" };
}  // namespace

TEST_CASE("The hospital lawn meets both kerbs and steps back at the tower plaza", "[tower][package]") {
    place_package::Package towerPkg;
    std::string err;
    REQUIRE(load_pkg(towerPkg, err));
    struct Strip { std::string tag; float x0, z0, x1, z1; };
    std::vector<Strip> strips;
    for (const std::string id : {"hospital", "tower"}) {
        const auto origin = places::home().origin(id);
        std::istringstream file(slurp(towerPkg.root + "/../" + id + "/" + id + ".col"));
        for (std::string line; std::getline(file, line); ) {
            std::istringstream row(line);
            Strip s;
            if (row >> s.tag >> s.x0 >> s.z0 >> s.x1 >> s.z1 && (s.tag == "lawn" || s.tag == "nograss"))
                strips.push_back({s.tag, s.x0 + origin.x, s.z0 + origin.z, s.x1 + origin.x, s.z1 + origin.z});
        }
    }
    // Test the one-metre cells used by the near ground bake, including the shared plot edge.
    const auto towerAt = places::home().origin("tower");
    for (int dx : {-43, -1, 3, 5, 49, 98}) {
        for (int dz = -79; dz <= -69; ++dz) {
            const float x = towerAt.x + dx, z = towerAt.z + dz;
            bool planted = false, cut = false;
            for (const auto& s : strips) {
                if (x < s.x0 || x > s.x1 || z < s.z0 || z > s.z1) continue;
                planted |= s.tag == "lawn";
                cut |= s.tag == "nograss";
            }
            CAPTURE(x, z);
            const bool soil = dz >= -77 && dz <= (dx < 4 ? -73 : -71);
            CHECK((planted && !cut) == soil);
            CHECK(cut == !soil);
        }
    }
}

TEST_CASE("tower: the anchors exist, each on a floor and clear of every collider", "[tower][package]") {
    place_package::Package p;
    std::string err;
    const bool ok = load_pkg(p, err);
    INFO(err);
    REQUIRE(ok);
    REQUIRE(p.id == tower::kId);
    const std::string col = tower_sidecars(p);
    const std::vector<tower::Anchor> A = tower::parse_anchors(col, glm::vec3(0.0f));
    const std::vector<Box> bx = boxes(col);
    const std::vector<Pad> pd = pads(col);
    for (const char* n : kNames) { INFO(n); CHECK(tower::find(A, n) != nullptr); }
    CHECK(A.size() == sizeof(kNames) / sizeof(kNames[0]));      // (a new anchor of the script's is named in engine/tower.h and here)
    std::set<std::string> seen;
    for (const tower::Anchor& a : A) {
        INFO(a.name << " at " << a.p.x << ", " << a.p.y << ", " << a.p.z);
        CHECK(seen.insert(a.name).second);
        CHECK(on_floor(bx, pd, a.p));
        for (float h : { 0.5f, 1.0f, 1.7f })
            for (glm::vec2 o : { glm::vec2(0.0f), glm::vec2(0.3f, 0.0f), glm::vec2(-0.3f, 0.0f), glm::vec2(0.0f, 0.3f), glm::vec2(0.0f, -0.3f) })
                CHECK_FALSE(in_box(bx, a.p + glm::vec3(o.x, h, o.y)));
        // the lobby's are at the lobby's level, the floor's and the apartment's on floor 33
        const bool up = a.name.rfind("floor_", 0) == 0 || a.name.rfind("corridor_", 0) == 0 || a.name.rfind("apartment_", 0) == 0;
        if (up) CHECK(std::abs(a.p.y - (tower::kRise + tower::kFloorOver)) < 0.01f); else CHECK(a.p.y < 0.3f);
    }
    // the window: he who stands there looks out north over the island (the facade is turned 18 degrees), the glass within 1.5 m
    const tower::Anchor* w = tower::find(A, "apartment_window");
    REQUIRE(w);
    CHECK(w->fwd().y < -0.9f);                                   // (north is -z)
    bool glass = false;
    for (float d = 0.4f; d < 1.5f && !glass; d += 0.05f) glass = in_box(bx, w->p + glm::vec3(w->fwd().x * d, 1.5f, w->fwd().y * d));
    CHECK(glass);
    // the two insides are sets of their own with a distance; the apartment has a bed one can sleep in
    CHECK(col.find("\nzone hall ") != std::string::npos);
    CHECK(col.find("\nzone apt ") != std::string::npos);
    CHECK(col.find("\nbed ") != std::string::npos);
}

TEST_CASE("tower: the doors are declared - six lift fronts, the working lifts' leaves at both stops, Ritler's door", "[tower][package]") {
    place_package::Package p;
    std::string err;
    REQUIRE(load_pkg(p, err));
    REQUIRE(p.files_of("doors").size() == 1);                    // (the manifest's `doors` line)
    const std::vector<Leaf> L = leaves(slurp(p.root + "/" + p.files_of("doors")[0]));
    const std::string col = slurp(p.root + "/tower.col");
    const std::vector<tower::Car> cars = tower::parse_cars(col, glm::vec3(0.0f));
    const std::vector<tower::Anchor> A = tower::parse_anchors(col, glm::vec3(0.0f));
    REQUIRE(cars.size() == 4);                                   // (two working shafts, two stops each)
    int lift_leaves = 0, lift_locked = 0, entrance = 0;
    for (const Leaf& l : L) {
        if (l.design == "lift") { ++lift_leaves; CHECK(l.kind == 'l'); if (l.flags & 1) ++lift_locked; }
        if (l.design == "slide_tall") { ++entrance; CHECK((l.flags & 2) != 0); }      // (automatic)
    }
    CHECK(entrance == 2);
    CHECK(lift_locked == 8);                                     // (four fronts out of service: a locked pair each, a recess behind)
    CHECK(lift_leaves == 8 + 16);                                // (and a landing pair + a car pair at each of the four cars)
    // THE LANDINGS LINE UP: a shaft's two cars stand in one plan, kRise apart; each has four unlocked leaves at its front,
    // the same at both stops; the car anchors are the cars' middles
    for (const tower::Car& c : cars) {
        INFO("shaft " << c.shaft << " stop " << c.stop);
        const int o = tower::other_car(cars, int(&c - cars.data()));
        REQUIRE(o >= 0);
        const glm::vec3 d = cars[size_t(o)].mid - c.mid;
        CHECK(d.x == 0.0f); CHECK(d.z == 0.0f);
        CHECK(std::abs(std::abs(d.y) - tower::kRise) < 1e-3f);
        int mine = 0;
        for (const Leaf& l : L) {
            const glm::vec3 e = l.mid - c.front();
            if (l.design == "lift" && !(l.flags & 1) && std::abs(e.y) < 1.5f && glm::length(glm::vec2(e.x, e.z)) < tower::kDoorReach) {
                ++mine;
                CHECK(std::abs(l.mid.y - c.mid.y) < 0.01f);              // (the leaves stand on the car's floor)
                CHECK(std::abs(std::abs(l.mid.z - c.mid.z) - 0.55f) < 0.02f);      // (a pair that meets in the doorway's middle)
            }
        }
        CHECK(mine == 4);
        CHECK(tower::car_of(cars, c.mid) == int(&c - cars.data()));
        CHECK(tower::car_of(cars, c.front() + glm::vec3(0.6f, 0.0f, 0.0f)) < 0);      // (the landing is not the car)
    }
    for (const char* n : { "lift_car", "floor_car" }) {
        const tower::Anchor* a = tower::find(A, n);
        REQUIRE(a);
        const int c = tower::car_of(cars, a->p);
        REQUIRE(c >= 0);
        CHECK(cars[size_t(c)].shaft == tower::kStoryShaft);
        CHECK(cars[size_t(c)].stop == (std::string(n) == "lift_car" ? 0 : 1));
    }
    // Ritler's door: a pair of swing leaves on floor 33 that is not locked, between apartment_door and apartment_inside.
    // Inside the flat ONE more leaf opens: the bathroom's (2026-12-21: it was a locked door on a closed box).
    const tower::Anchor* out = tower::find(A, "apartment_door"); const tower::Anchor* in = tower::find(A, "apartment_inside");
    REQUIRE(out); REQUIRE(in);
    glm::vec3 flo(0.0f), fhi(0.0f);                                  // (the flat's box: tower.col's `zone apt`)
    { const size_t zp = col.find("\nzone apt "); REQUIRE(zp != std::string::npos);
      REQUIRE(std::sscanf(col.c_str() + zp, "\nzone apt %f %f %f %f %f %f", &flo.x, &flo.y, &flo.z, &fhi.x, &fhi.y, &fhi.z) == 6); }
    int open_up = 0, open_in = 0, locked_up = 0;
    for (const Leaf& l : L) {
        if (l.kind != 's' || l.mid.y < 100.0f) continue;
        if (l.flags & 1) { ++locked_up; continue; }
        if (std::abs(l.mid.x - out->p.x) < 1.0f) {
            ++open_up;
            CHECK(std::abs(l.mid.x - out->p.x) < 0.5f);                   // (a pair of leaves, 0.8 m each, about the doorway's middle)
            CHECK(l.mid.z < out->p.z); CHECK(l.mid.z > in->p.z);          // (north of the corridor's anchor, south of the flat's)
        } else {
            ++open_in;                                                    // (the bathroom's: well inside the flat's box)
            CHECK(l.mid.x > flo.x + 0.5f); CHECK(l.mid.x < fhi.x - 0.5f);
            CHECK(l.mid.z > flo.z + 0.5f); CHECK(l.mid.z < fhi.z - 0.5f);
        }
    }
    CHECK(open_up == 2);
    CHECK(open_in == 1);
    CHECK(locked_up >= 6);                                       // (the neighbours', the stairs: locked, nothing behind is promised)
}

TEST_CASE("tower: a ride - the doors open, shut, six seconds, the other car, the doors open", "[tower]") {
    const std::vector<tower::Car> cars = { { 3, 0, glm::vec3(10.0f, 0.22f, 5.0f) }, { 3, 1, glm::vec3(10.0f, 132.22f, 5.0f) } };
    const float dt = 0.1f;
    tower::Ride r;
    // he walks into the open car: nothing; the doors shut: after kShutWait the car leaves; kRideSeconds later he hops
    CHECK(tower::step(r, 0, 1.0f, dt) == tower::Act::None);
    CHECK(r.phase == tower::Ride::In); CHECK(r.armed);
    for (int i = 0; i < 5; ++i) CHECK(tower::step(r, 0, 0.5f - 0.1f * float(i), dt) == tower::Act::None);      // (closing)
    int n = 0;
    while (r.phase == tower::Ride::In && n < 100) { CHECK(tower::step(r, 0, 0.0f, dt) == tower::Act::None); ++n; }
    CHECK(r.phase == tower::Ride::Riding);
    CHECK(std::abs(float(n) * dt - tower::kShutWait) < 0.15f);
    n = 0;
    tower::Act a = tower::Act::None;
    while (a == tower::Act::None && n < 200) { a = tower::step(r, 0, 0.0f, dt); ++n; }
    CHECK(a == tower::Act::Hop);
    CHECK(std::abs(float(n) * dt - tower::kRideSeconds) < 0.15f);
    const glm::vec3 feet(10.4f, 0.22f, 4.6f);
    const glm::vec3 up = tower::hop(cars[0], cars[1], feet);
    CHECK(up == feet + glm::vec3(0.0f, tower::kRise, 0.0f));
    CHECK(tower::car_of(cars, up) == 1);
    // arrived behind shut doors: the key, again and again until they open; then he is a passenger who may ride back
    n = 0; int presses = 0;
    for (int i = 0; i < 30; ++i) { if (tower::step(r, 1, 0.0f, dt) == tower::Act::Press) ++presses; }
    CHECK(presses >= 2); CHECK(presses <= 4);
    CHECK(tower::step(r, 1, 0.8f, dt) == tower::Act::None);
    CHECK(r.phase == tower::Ride::In); CHECK(r.armed);
    // he walks out: the ride is over
    CHECK(tower::step(r, -1, 0.0f, dt) == tower::Act::None);
    CHECK(r.phase == tower::Ride::Out);
    // somebody put into a SHUT car (a spawn, a test) is not carried until its doors have opened once
    tower::Ride s;
    for (int i = 0; i < 100; ++i) CHECK(tower::step(s, 0, 0.0f, dt) == tower::Act::None);
    CHECK(s.phase == tower::Ride::In);
    // who leaves a car while it "rides" (he cannot: its doors are shut - but a fall, a force) is not hopped
    tower::Ride q;
    tower::step(q, 0, 1.0f, dt);
    for (int i = 0; i < 10; ++i) tower::step(q, 0, 0.0f, dt);
    REQUIRE(q.phase == tower::Ride::Riding);
    tower::Act last = tower::Act::None;
    for (int i = 0; i < 80; ++i) last = tower::step(q, -1, 0.0f, dt);
    CHECK(last == tower::Act::None);
    CHECK(q.phase == tower::Ride::Out);
}

TEST_CASE("tower: the lifts' floor indicators and buttons - where they are, which is looked at, what they show", "[tower][package]") {
    place_package::Package p;
    std::string err;
    REQUIRE(load_pkg(p, err));
    const std::string col = slurp(p.root + "/tower.col");
    const std::vector<tower::Car> cars = tower::parse_cars(col, glm::vec3(0.0f));
    const std::vector<tower::Sign> S = tower::parse_signs(col, glm::vec3(0.0f));
    const std::vector<tower::Button> B = tower::parse_buttons(col, glm::vec3(0.0f));
    // each car: an indicator over its doors inside and one on its panel, each landing one over the doors; each car four
    // buttons (the lobby, floor 33, two not served), each landing a call
    CHECK(S.size() == cars.size() * 3);
    CHECK(B.size() == cars.size() * 5);
    for (const tower::Car& c : cars) {
        int signs = 0, panel = 0, calls = 0, served = 0;
        for (const tower::Sign& s : S) if (s.shaft == c.shaft && s.stop == c.stop) { ++signs; CHECK(std::abs(s.c.y - c.mid.y - 2.3f) < 0.8f); CHECK(glm::length(s.n) > 0.99f); }
        for (const tower::Button& b : B) {
            if (b.shaft != c.shaft || b.stop != c.stop) continue;
            if (b.kind == 0) { ++calls; CHECK(b.floor == b.stop); CHECK(b.c.x > c.front().x); }      // (on the landing, before the car)
            else { ++panel; served += b.floor >= 0 ? 1 : 0; CHECK(std::abs(b.c.z - c.mid.z) < 1.15f); CHECK(std::abs(b.c.x - c.mid.x) < 1.3f); }      // (on the car's side wall)
        }
        CHECK(signs == 3); CHECK(panel == 4); CHECK(calls == 1); CHECK(served == 2);
    }
    // the eye before a call button, looking at it: that one; looking away, or from behind the wall: none
    for (size_t i = 0; i < B.size(); ++i) {
        if (B[i].kind != 0) continue;
        const glm::vec3 n3(B[i].n.x, 0.0f, B[i].n.y);
        const glm::vec3 eye = B[i].c + n3 * 0.7f + glm::vec3(0.0f, 0.6f, 0.0f);
        CHECK(tower::pick_button(B, eye, glm::normalize(B[i].c - eye)) == int(i));
        CHECK(tower::pick_button(B, eye, glm::normalize(-n3)) == -1);
        const glm::vec3 behind = B[i].c - n3 * 0.6f;
        CHECK(tower::pick_button(B, behind, glm::normalize(B[i].c - behind)) != int(i));
    }
    // the count of a ride: still for its first and last second, every floor between in order
    CHECK(tower::ride_floor(0, 33, 0.0f) == 0); CHECK(tower::ride_floor(0, 33, 0.9f) == 0);
    CHECK(tower::ride_floor(0, 33, tower::kRideSeconds) == 33); CHECK(tower::ride_floor(33, 0, tower::kRideSeconds - 0.5f) == 0);
    int last = 0, steps = 0;
    for (float t = 0.0f; t <= tower::kRideSeconds; t += 1.0f / 60.0f) { const int f = tower::ride_floor(0, 33, t); CHECK(f >= last); CHECK(f - last <= 1); steps += f != last; last = f; }
    CHECK(steps == 33);
    char tx[3];
    tower::floor_text(0, tx); CHECK(std::string(tx) == " L");
    tower::floor_text(7, tx); CHECK(std::string(tx) == " 7");
    tower::floor_text(33, tx); CHECK(std::string(tx) == "33");
    CHECK(tower::seven_segments('8') == 0x7F); CHECK(tower::seven_segments('1') == 0x06); CHECK(tower::seven_segments('L') == 0x38); CHECK(tower::seven_segments(' ') == 0);
}

TEST_CASE("tower: the lift's hum - a low hum standing, more and the air in the shaft at speed", "[tower]") {
    LiftHum h;
    std::vector<float> buf(4410);
    h.speed.store(0.0f);
    for (int i = 0; i < 10; ++i) h.read(buf.data(), buf.size());
    const float idle = h.rms.load();
    h.speed.store(1.0f);
    for (int i = 0; i < 20; ++i) h.read(buf.data(), buf.size());
    const float fast = h.rms.load();
    CHECK(idle > 0.01f); CHECK(idle < 0.2f);
    CHECK(fast > 1.8f * idle); CHECK(fast < 0.5f);
    for (float s : buf) { CHECK(std::isfinite(s)); if (!std::isfinite(s)) break; }
}

TEST_CASE("Solstice guests rise and follow the baked aisles into the lobby", "[tower][solstice]") {
    place_package::Package p;
    std::string err;
    REQUIRE(load_pkg(p, err));
    nav::NavWorld w;
    w.start();
    w.add_package("tower", p.root + "/tower.navtiles", glm::dmat4(1.0));
    REQUIRE(w.wait_idle());
    solstice::Room room;
    room.origin = {-54, .22f, -5.8f};
    room.nearby = room.evening = true;
    room.frighten(room.at(10, 5, 65));
    CHECK(room.alarm < 0);
    room.frighten(room.at(10, 5, 1));
    std::vector<npc::View> views;
    for (int step = 0; step < 200; ++step) {
        views.clear();
        room.guests(views, &w, .1f);
        if (step == 0) CHECK(views[npc::kMaxViews].act == npc::Act::StandUp);
        if (step <= 22) REQUIRE(w.wait_idle());
    }
    for (size_t i = 0; i < room.exits.size(); ++i) {
        INFO("guest " << i);
        const auto& guest = views[npc::kMaxViews + i];
        CHECK(guest.pos.z > -2.f);
        CHECK(guest.pose == npc::Pose::Stand);
    }
}

TEST_CASE("Tower lobby keeps the two lift approaches, lounge and Winter Garden open", "[tower][lobby]") {
    place_package::Package p;
    std::string err;
    REQUIRE(load_pkg(p, err));
    const auto bx = boxes(tower_sidecars(p));
    CHECK(in_box(bx, {-39.f,.48f,13.5f}));       // lounge table
    CHECK(in_box(bx, {-46.f,1.f,9.62f}));        // parked bell cart
    nav::NavWorld w;
    w.start();
    w.add_package("tower", p.root + "/tower.navtiles", glm::dmat4(1.0));
    REQUIRE(w.wait_idle());
    const glm::vec3 entry(-32.f, tower::kFloorOver, 0.f);
    auto from = entry;
    for (auto next : tower::kResidentWalk) {
        INFO("Resident headed to lift B at " << next.x << ", " << next.z);
        CHECK(w.raycast_walkable(from, next));
        from = next;
    }
    for (glm::vec3 to : {glm::vec3(-48.f,.22f,31.f), glm::vec3(-39.f,.22f,11.82f)}) {
        INFO("South lobby at " << to.x << ", " << to.z);
        auto id = w.request_path(entry, to, .35f);
        REQUIRE(w.wait_idle());
        std::vector<glm::vec3> path;
        REQUIRE(w.path_ready(id, path));
        REQUIRE(path.size() >= 2);
        CHECK(glm::distance(path.back(), to) < .35f);
        float distance = 0;
        for (size_t i = 1; i < path.size(); ++i) distance += glm::distance(path[i-1], path[i]);
        CHECK(distance < glm::distance(entry, to) * 1.35f);
    }
    w.stop();
}

TEST_CASE("tower: on the baked navmesh one walks from the entrance into the lift, and from the lift into the apartment", "[tower][nav]") {
    place_package::Package p;
    std::string err;
    REQUIRE(load_pkg(p, err));
    const std::string col = slurp(p.root + "/tower.col");
    const std::vector<tower::Anchor> A = tower::parse_anchors(col, glm::vec3(0.0f));
    nav::NavWorld w;
    w.start();
    w.add_package("tower", p.root + "/tower.navtiles", glm::dmat4(1.0));
    REQUIRE(w.wait_idle());
    auto at = [&](const char* n) { const tower::Anchor* a = tower::find(A, n); REQUIRE(a); return a->p; };
    auto walk = [&](const char* from, const char* to, float most) {
        INFO(from << " -> " << to);
        const glm::vec3 a = at(from), b = at(to);
        REQUIRE(w.has_mesh_at(a));
        REQUIRE(w.has_mesh_at(b));
        const uint32_t id = w.request_path(a, b, 0.35f);
        REQUIRE(w.wait_idle());
        std::vector<glm::vec3> path;
        REQUIRE(w.path_ready(id, path));
        REQUIRE(path.size() >= 2);
        CHECK(glm::distance(path.back(), b) < 0.4f);
        float len = 0.0f;
        for (size_t i = 1; i < path.size(); ++i) { len += glm::distance(path[i - 1], path[i]); CHECK(std::abs(path[i].y - a.y) < 0.6f); }      // (on one floor all the way)
        CHECK(len < most);
    };
    walk("lobby_door", "lobby_inside", 8.0f);
    walk("lobby_inside", "lobby_desk", 30.0f);
    walk("lobby_inside", "dining_entry", 12.0f);
    walk("dining_entry", "dining_lounge", 16.0f);
    walk("dining_entry", "dining_bar", 27.0f);
    walk("dining_entry", "dining_stage", 23.0f);
    walk("lobby_inside", "lobby_lift", 45.0f);
    walk("lobby_desk", "lobby_lift", 17.0f);
    walk("lobby_desk", "lobby_lift_b", 15.0f);
    walk("lobby_lift_b", "lift_car_b", 5.0f);
    walk("lobby_lift", "lift_car", 5.0f);                        // (through the lift's doorway)
    // ... the hop: floor_car is lift_car kRise higher ...
    CHECK(at("floor_car") == at("lift_car") + glm::vec3(0.0f, tower::kRise, 0.0f));
    walk("floor_car", "floor_lift", 5.0f);
    walk("floor_lift", "corridor_1", 4.0f);
    walk("corridor_1", "corridor_3", 8.0f);
    walk("corridor_3", "apartment_door", 3.0f);
    walk("apartment_door", "apartment_inside", 5.0f);            // (through Ritler's doorway)
    walk("apartment_inside", "apartment_spawn", 6.0f);
    walk("apartment_spawn", "apartment_window", 12.0f);
    walk("apartment_spawn", "apartment_bed", 12.0f);
    walk("apartment_spawn", "apartment_desk", 8.0f);
    walk("floor_car_b", "apartment_spawn", 45.0f);               // (the other lift's landing reaches the flat too)
    w.stop();
}
