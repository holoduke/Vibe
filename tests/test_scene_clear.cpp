// A STORY SCENE CLEARS ITS PICTURE (engine/scene_clear.h; game/story_seq.h `clear`; npc::World::set_scene_clear): the
// statement parses, a cleared package's or box's bays have no parked car while the scene plays and have them again
// after, and the NPC world's people and cars in a box are hidden - not removed - and are back with an empty list.
#include "engine/package_levels.h"
#include "engine/place_package.h"
#include "engine/scene_clear.h"
#include "engine/world_places.h"
#include "game/story_seq.h"
#include "npc/npc.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace vibe;
namespace st = vibe::game::story;

namespace {
std::string slurp(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}
const char* kScene = "scene t\nlength 5\nanchor 0 0 0\nshot 0\nkey 0 pos 0 2 -5 look 0 1 0\n";
}  // namespace

TEST_CASE("scene clear: the statement parses - a package, a box, cars or people only", "[story][sceneclear]") {
    const st::Seq S = st::parse(std::string(kScene) +
        "clear package castle_car_park\n"
        "clear package tower people\n"
        "clear box 1768 67 4096 60 20 45 cars\n"
        "clear box 10 2 -30 4 3 5 cars people\n");
    REQUIRE(S.errors.empty());
    REQUIRE(S.clears.size() == 4);
    REQUIRE(S.clears[0].package == "castle_car_park"); REQUIRE(S.clears[0].cars); REQUIRE(S.clears[0].people);      // (neither word: both)
    REQUIRE(S.clears[1].package == "tower"); REQUIRE_FALSE(S.clears[1].cars); REQUIRE(S.clears[1].people);
    REQUIRE(S.clears[2].package.empty()); REQUIRE(S.clears[2].c == glm::vec3(1768.0f, 67.0f, 4096.0f)); REQUIRE(S.clears[2].h == glm::vec3(60.0f, 20.0f, 45.0f));
    REQUIRE(S.clears[2].cars); REQUIRE_FALSE(S.clears[2].people);
    REQUIRE(S.clears[3].cars); REQUIRE(S.clears[3].people);
    // a scene without the statement clears nothing; what is not understood is an error with its line, and clears nothing
    REQUIRE(st::parse(kScene).clears.empty());
    for (const char* bad : { "clear\n", "clear package\n", "clear box 1 2 3 4 5\n", "clear box 1 2 3 0 5 6\n", "clear package x trees\n", "clear circle 1 2 3\n" }) {
        INFO(bad);
        const st::Seq B = st::parse(std::string(kScene) + bad);
        REQUIRE(B.errors.size() == 1); REQUIRE(B.clears.empty());
    }
}

// THE CASTLE'S CAR PARK AS SHIPPED: the bays the loader fills (its sidecar's `bay` lines, the manifest's `parked take`,
// pkg_levels::bay_taken - what package_stream.cpp asks) and which of those cars a scene's clear leaves in the picture.
TEST_CASE("scene clear: a cleared package's or box's bays have no parked car while the scene plays, and have them again after", "[story][sceneclear]") {
    const std::string dir = VIBE_SOURCE_DIR "/levels/city/places/castle_car_park";
    place_package::Package p;
    std::string err;
    REQUIRE(place_package::parse(slurp(dir + "/place.pkg"), p, &err));
    REQUIRE(p.parked.on);
    const places::Place* pl = places::home().find("castle_car_park");
    REQUIRE(pl); REQUIRE(pl->has_at);
    std::vector<glm::vec3> cars;      // (where the loader puts a parked car)
    {
        std::ifstream in(dir + "/castle_car_park.col");
        std::string line; int i = 0;
        while (std::getline(in, line)) {
            glm::vec3 b; float yaw = 0.0f, toward = 0.0f;
            if (std::sscanf(line.c_str(), "bay %f %f %f %f %f", &b.x, &b.y, &b.z, &yaw, &toward) != 5) continue;
            if (pkg_levels::bay_taken(i++, toward, p.parked.take_far, p.parked.take_near)) cars.push_back(pl->at + b);
        }
    }
    REQUIRE(cars.size() >= 4);
    auto shown = [&](const std::vector<scene_clear::Box>& clear, const char* package) {
        int n = 0;
        for (const glm::vec3& c : cars) n += scene_clear::parked_car_cleared(clear, package, c) ? 0 : 1;
        return n;
    };
    std::vector<scene_clear::Box> clear;
    REQUIRE(shown(clear, "castle_car_park") == int(cars.size()));          // no scene: every car
    // `clear package castle_car_park`: none of them - and another package's cars are not touched
    clear.push_back({ "castle_car_park", glm::vec3(0.0f), glm::vec3(0.0f), true, true });
    REQUIRE(shown(clear, "castle_car_park") == 0);
    REQUIRE(shown(clear, "hospital") == int(cars.size()));
    // `.. people`: the parked cars stay
    clear[0].cars = false;
    REQUIRE(shown(clear, "castle_car_park") == int(cars.size()));
    // `clear box` over the north row (z < the slab's middle): only the south row's cars are left; whose package it is does not matter
    clear.clear();
    scene_clear::Box north; north.lo = pl->at + glm::vec3(-14.0f, -2.0f, -12.0f); north.hi = pl->at + glm::vec3(14.0f, 4.0f, 0.0f);
    clear.push_back(north);
    int south = 0;
    for (const glm::vec3& c : cars) south += c.z > pl->at.z ? 1 : 0;
    REQUIRE(south > 0); REQUIRE(south < int(cars.size()));
    REQUIRE(shown(clear, "castle_car_park") == south);
    REQUIRE(shown(clear, "some_other_place") == south);
    // the scene ends: the list is empty, every car is back
    clear.clear();
    REQUIRE(shown(clear, "castle_car_park") == int(cars.size()));
    // a package's plot for the NPC world: its outline, from under its `at` to far over it
    scene_clear::Box plot;
    scene_clear::plot_box(plot, pl->a, pl->at.y);
    for (const glm::vec3& c : cars) REQUIRE(scene_clear::inside(plot, c));
    REQUIRE(scene_clear::npc_cleared({ plot }, false, pl->at + glm::vec3(0.0f, 1.0f, 0.0f)));
    REQUIRE_FALSE(scene_clear::npc_cleared({ plot }, false, pl->at + glm::vec3(60.0f, 1.0f, 0.0f)));
    plot.people = false;
    REQUIRE_FALSE(scene_clear::npc_cleared({ plot }, false, pl->at + glm::vec3(0.0f, 1.0f, 0.0f)));
    REQUIRE(scene_clear::npc_cleared({ plot }, true, pl->at + glm::vec3(0.0f, 1.0f, 0.0f)));
}

// THE NPC WORLD: the people of a site inside a clear box are hidden in what it shows, nobody is taken out of the
// world (the same number of views, the same ids, the world's own state untouched), and they are back with an empty list.
TEST_CASE("scene clear: the NPC world hides who is in a box - nobody is removed - and shows them again", "[story][sceneclear][npc]") {
    npc::World w;
    REQUIRE(w.load_site(VIBE_SOURCE_DIR "/levels/city/places/service_station/gasstation.nav", glm::vec3(0.0f)));
    npc::Road r;
    r.length = 2000.0f;
    r.at = [](float s, glm::vec3& pos, glm::vec2& dir) {
        const float R = 2000.0f / 6.2831853f, a = s / R;
        pos = glm::vec3(40.0f + R - R * std::cos(a), 0.0f, R * std::sin(a)); dir = glm::vec2(std::sin(a), std::cos(a));
        return true;
    };
    w.set_road(r);
    w.populate(20261213u);
    w.set_eyes({ glm::vec3(0.0f) });
    for (int i = 0; i < 600; ++i) w.update(1.0f / 30.0f);
    std::vector<npc::View> before, during, after;
    w.views(before);
    auto count = [](const std::vector<npc::View>& v, bool cars, glm::vec3 lo, glm::vec3 hi) {
        int n = 0;
        for (const npc::View& x : v) if (!x.hidden && (x.kind == npc::Kind::Car) == cars && x.pos.x >= lo.x && x.pos.x <= hi.x && x.pos.y >= lo.y && x.pos.y <= hi.y && x.pos.z >= lo.z && x.pos.z <= hi.z) ++n;
        return n;
    };
    const glm::vec3 all_lo(-1e6f), all_hi(1e6f);
    // (a box over the southern half of whoever is shown: south of the people's middle z)
    std::vector<float> zs;
    for (const npc::View& x : before) if (!x.hidden && x.kind == npc::Kind::Person) zs.push_back(x.pos.z);
    REQUIRE(zs.size() >= 6);
    std::sort(zs.begin(), zs.end());
    const glm::vec3 lo(-1e5f, -1e5f, 0.5f * (zs[zs.size() / 2 - 1] + zs[zs.size() / 2])), hi(1e5f);
    const int people_in = count(before, false, lo, hi), people_all = count(before, false, all_lo, all_hi), cars_all = count(before, true, all_lo, all_hi);
    REQUIRE(people_in >= 2);
    REQUIRE(people_all > people_in);
    const std::vector<npc::View> state_before = w.state();
    // people only: nobody is shown in the box, everybody outside it is, the cars are as they were
    w.set_scene_clear({ { lo, hi, false, true } });
    w.views(during);
    REQUIRE(during.size() == before.size());
    for (size_t i = 0; i < during.size(); ++i) REQUIRE(during[i].id == before[i].id);
    REQUIRE(count(during, false, lo, hi) == 0);
    REQUIRE(count(during, false, all_lo, all_hi) == people_all - people_in);
    REQUIRE(count(during, true, all_lo, all_hi) == cars_all);
    // (the world itself knows nothing of it: its own state is what it was)
    REQUIRE(w.state().size() == state_before.size());
    for (size_t i = 0; i < state_before.size(); ++i) { REQUIRE(w.state()[i].hidden == state_before[i].hidden); REQUIRE(w.state()[i].pos == state_before[i].pos); }
    // cars only, everywhere: no car is shown, the people are
    w.set_scene_clear({ { all_lo, all_hi, true, false } });
    w.views(during);
    REQUIRE(count(during, true, all_lo, all_hi) == 0);
    REQUIRE(count(during, false, all_lo, all_hi) == people_all);
    // the scene ends: everybody is shown again
    w.clear_scene_clear();
    w.views(after);
    REQUIRE(count(after, false, lo, hi) == people_in);
    REQUIRE(count(after, false, all_lo, all_hi) == people_all);
    REQUIRE(count(after, true, all_lo, all_hi) == cars_all);
}
