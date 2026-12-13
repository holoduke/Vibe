// THE TOWER'S INSIDE (engine/tower.h; assets/places/tower): the anchors exist and stand clear on a floor; the doors are
// declared - six lift fronts, the two working lifts' leaves at both stops, Ritler's door; the two cars of a shaft stand
// in one plan 132 m apart; the rule of a ride; and a way to walk from the entrance to the apartment on the baked
// navmesh, the lift's hop apart.
#include "engine/place_package.h"
#include "engine/tower.h"
#include "nav/nav_file.h"
#include "nav/nav_world.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using namespace vibe;

namespace {
struct Box { glm::vec3 lo, hi; };
struct Leaf { std::string design; char kind; int flags; glm::vec3 mid; float w, h; };
std::string slurp(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    std::stringstream ss; ss << f.rdbuf();
    return ss.str();
}
bool load_pkg(place_package::Package& p, std::string& err) {
    const char* roots[] = { "assets/places/tower", "../assets/places/tower", "../../assets/places/tower" };
    for (const char* r : roots) if (place_package::load(r, p, &err)) return true;
    return false;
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
                         "apartment_window", "apartment_bed", "apartment_desk", "apartment_sofa" };
}  // namespace

TEST_CASE("tower: the anchors exist, each on a floor and clear of every collider", "[tower][package]") {
    place_package::Package p;
    std::string err;
    const bool ok = load_pkg(p, err);
    INFO(err);
    REQUIRE(ok);
    REQUIRE(p.id == tower::kId);
    const std::string col = slurp(p.root + "/tower.col");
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
    // Ritler's door: one swing door on floor 33 that is not locked, between apartment_door and apartment_inside
    const tower::Anchor* out = tower::find(A, "apartment_door"); const tower::Anchor* in = tower::find(A, "apartment_inside");
    REQUIRE(out); REQUIRE(in);
    int open_up = 0, locked_up = 0;
    for (const Leaf& l : L) {
        if (l.kind != 's' || l.mid.y < 100.0f) continue;
        if (l.flags & 1) { ++locked_up; continue; }
        ++open_up;
        CHECK(std::abs(l.mid.x - out->p.x) < 0.5f);                       // (a pair of leaves, 0.8 m each, about the doorway's middle)
        CHECK(l.mid.z < out->p.z); CHECK(l.mid.z > in->p.z);              // (north of the corridor's anchor, south of the flat's)
    }
    CHECK(open_up == 2);
    CHECK(locked_up >= 6);                                       // (the neighbours', the stairs, the bathroom: locked, nothing behind is promised)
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
    walk("lobby_inside", "lobby_lift", 45.0f);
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
