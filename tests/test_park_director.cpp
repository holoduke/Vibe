// THE CAR PARKS' DIRECTOR (npc/park_director.h): who gets the ground of his turn, what the others are told, who listens, and that
// nobody waits for good.
#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "npc/park_director.h"
#include "npc/step_aside.h"
#include "npc/vehicle_space.h"

#include <cmath>
#include <initializer_list>
#include <vector>

using namespace vibe::npc;

namespace {
constexpr float kDt = 0.1f, kHl = 2.3f, kHw = 0.95f;
uint32_t car(uint32_t i) { return vs_key(VSys::Traffic, i); }
uint32_t person(uint32_t i) { return vs_key(VSys::People, i); }
VBox car_at(uint32_t i, float x, float z, float yaw, float v = 0.0f, uint32_t fl = 0) { return vs_box(car(i), glm::vec3(x, 0.0f, z), yaw, kHl, kHw, v, fl); }
VBox person_at(uint32_t i, float x, float z, float yaw = 0.0f, float v = 0.0f) { return vs_box(person(i), glm::vec3(x, 0.0f, z), yaw, 0.22f, 0.22f, v, kVsPerson); }
// A turn off an aisle that runs north (-z) along x = 0 into a bay on its right, its middle at (6, bay_z).
std::vector<ParkDirector::Step> turn(float bay_z) {
    std::vector<glm::vec3> w;
    for (int i = 0; i <= 10; ++i) { const float g = 1.5707963f * float(i) / 10.0f; w.push_back({ 5.0f * (1.0f - std::cos(g)), 0.0f, bay_z + 5.0f * (1.0f - std::sin(g)) }); }
    w.push_back({ 6.0f, 0.0f, bay_z });
    return ParkDirector::sweep(w, false, kHl, kHw);
}
void run(VehicleSpace& V, float seconds) { for (float t = 0.0f; t < seconds; t += kDt) V.director().tick(kDt, V); }
}  // namespace

TEST_CASE("an empty ground is given, and a second one that touches it waits until the first is done", "[parkdirector]") {
    VehicleSpace V; ParkDirector& D = V.director();
    V.put(car_at(1, 0.0f, 12.0f, 0.0f)); V.put(car_at(2, 0.0f, 20.0f, 0.0f));
    bool one = false, two = false;
    for (int i = 0; i < 5; ++i) { one = D.ask(car(1), 3.0f, [] { return turn(0.0f); }); two = D.ask(car(2), 9.0f, [] { return turn(1.0f); }); D.tick(kDt, V); }
    CHECK(one); CHECK_FALSE(two);
    // it drives over it: what is behind it is free, what is before it is not, and the other one has his once it stands in its bay
    for (float d = 0.0f; d < 9.0f; d += 0.2f) {
        D.moving(car(1), d, [] { return turn(0.0f); });
        two = D.ask(car(2), 9.0f, [] { return turn(1.0f); });
        D.tick(kDt, V);
    }
    D.release(car(1));
    V.put(car_at(1, 6.0f, 0.0f, 1.5707963f, 0.0f, kVsParked));
    for (int i = 0; i < 5; ++i) { two = D.ask(car(2), 9.0f, [] { return turn(3.0f); }); D.tick(kDt, V); }
    CHECK(two);
}

TEST_CASE("a ground is not given while a car is on it or about to be; one that follows its own car does not count", "[parkdirector]") {
    VehicleSpace V; ParkDirector& D = V.director();
    V.put(car_at(1, 0.0f, 9.0f, 0.0f));
    const auto asks = [&](float s) { bool ok = false; for (float t = 0.0f; t < s; t += kDt) { ok = D.ask(car(1), 3.0f, [] { return turn(0.0f); }); D.tick(kDt, V); } return ok; };
    V.put(car_at(9, 0.0f, -10.0f, 3.1415927f, 6.0f));      // (comes down the aisle, too fast to stop before it)
    CHECK_FALSE(asks(2.0f));
    V.drop(car(9));
    CHECK(asks(1.0f));
    D.release(car(1));
    V.put(car_at(9, 0.0f, 17.0f, 0.0f, 6.0f));             // (comes up behind it)
    CHECK(asks(1.0f));
}

TEST_CASE("somebody on foot on the way holds the car; who walks on does not, and who stands and has seen it wait steps aside", "[parkdirector]") {
    VehicleSpace V; ParkDirector& D = V.director();
    V.put(car_at(1, 0.0f, 9.0f, 0.0f));
    V.put(person_at(1, 0.5f, 4.0f));
    const auto asks = [&](float s) { bool ok = false; for (float t = 0.0f; t < s; t += kDt) { ok = D.ask(car(1), 3.0f, [] { return turn(0.0f); }); D.tick(kDt, V); } return ok; };
    CHECK_FALSE(asks(3.0f));
    CHECK(asks(ParkDirector::kClaimFoot + 1.0f));          // (nobody waits for good for somebody who only stands there)
    D.release(car(1));
    V.put(person_at(1, 6.0f, 0.0f));                       // (at the far end of the turn: he sees the car come)
    CHECK(asks(1.0f));
}

TEST_CASE("everybody stops for a car in its turn; a ground only asked for is a courtesy that ends with one's patience", "[parkdirector]") {
    VehicleSpace V; ParkDirector& D = V.director();
    V.put(car_at(1, 0.0f, 9.0f, 0.0f)); V.put(car_at(9, 0.0f, 3.0f, 3.1415927f));
    const VBox now = car_at(5, 0.0f, -10.0f, 3.1415927f), on_it = car_at(5, 0.0f, 3.0f, 3.1415927f);
    D.ask(car(1), 3.0f, [] { return turn(0.0f); });
    CHECK(D.advice(car(5), now, on_it) == ParkDirector::Say::Go);
    for (float t = 0.0f; t < ParkDirector::kClaim + 0.5f; t += kDt) { D.ask(car(1), 3.0f, [] { return turn(0.0f); }); D.tick(kDt, V); }
    CHECK(D.advice(car(5), now, on_it) == ParkDirector::Say::LetPass);
    CHECK(D.advice(car(5), on_it, on_it) == ParkDirector::Say::Go);      // (who is on it already goes on, off it)
    D.moving(car(1), 0.0f, [] { return turn(0.0f); });
    CHECK(D.advice(car(5), now, on_it) == ParkDirector::Say::Stop);
    CHECK(D.driven_on(on_it));
    // who is told decides: nobody drives into a car that comes; for a courtesy one in ten does not wait at all, and the rest not for ever
    int hurried = 0;
    for (uint32_t who = 0; who < 1000; ++who) {
        ParkDirector::Mind mind;
        CHECK(mind.heeds(ParkDirector::Say::Stop, car(who)));
        CHECK_FALSE(mind.heeds(ParkDirector::Say::Go, car(who)));
        hurried += !mind.heeds(ParkDirector::Say::LetPass, car(who));
        mind.waited = 60.0f;
        CHECK_FALSE(mind.heeds(ParkDirector::Say::LetPass, car(who)));
    }
    CHECK(hurried > 20); CHECK(hurried < 400);
}

TEST_CASE("a driver stops before a ground somebody drives on, and one off it is not held", "[parkdirector]") {
    VehicleSpace V; ParkDirector& D = V.director();
    V.put(car_at(1, 0.0f, 9.0f, 0.0f));
    D.moving(car(1), 0.0f, [] { return turn(0.0f); });
    ParkDirector::Mind mind;
    const VBox now = car_at(5, 0.0f, -16.0f, 3.1415927f);
    const float room = D.drive(mind, now, 20.0f, 1e9f, kDt, V, [&](float d) { return car_at(5, 0.0f, -16.0f + d, 3.1415927f); });
    CHECK(room > 5.0f); CHECK(room < 16.0f);
    const float beside = D.drive(mind, now, 20.0f, 1e9f, kDt, V, [&](float d) { return car_at(5, -12.0f, -16.0f + d, 3.1415927f); });
    CHECK(beside > 1e8f);
}

TEST_CASE("on a site's ways the first to claim the place where two ways run together has it, and the other waits clear of him", "[parkdirector]") {
    VehicleSpace V; ParkDirector& D = V.director();
    ParkDirector::Mind ma, mb;
    const VBox a = car_at(1, 0.0f, 10.0f, 0.0f), b = car_at(2, -10.0f, 0.0f, 1.5707963f);
    V.put(a); V.put(b);
    uint32_t by = 0;
    const float ra = D.claim(ma, a, 12.0f, false, false, kDt, V, [](float d) { return car_at(1, 0.0f, 10.0f - d, 0.0f); }, &by);
    const float rb = D.claim(mb, b, 12.0f, false, false, kDt, V, [](float d) { return car_at(2, -10.0f + d, 0.0f, 1.5707963f); }, &by);
    CHECK(ra > 1e8f);
    CHECK(rb < 9.0f);
    CHECK(vs_gap(car_at(2, -10.0f + rb, 0.0f, 1.5707963f), car_at(1, 0.0f, 0.0f, 0.0f)) > 0.0f);
    D.unclaim(car(1));
    CHECK(D.claim(mb, b, 12.0f, false, false, kDt, V, [](float d) { return car_at(2, -10.0f + d, 0.0f, 1.5707963f); }, &by) > 1e8f);
}

TEST_CASE("nobody who says no more has a ground: it is free again", "[parkdirector]") {
    VehicleSpace V; ParkDirector& D = V.director();
    V.put(car_at(1, 0.0f, 9.0f, 0.0f));
    D.ask(car(1), 3.0f, [] { return turn(0.0f); });
    run(V, ParkDirector::kForget + 0.5f);
    CHECK(D.find(car(1)) == nullptr);
    // given and not used: the next one gets his turn
    int given = 0;
    for (float t = 0.0f; t < ParkDirector::kUse + 2.0f; t += kDt) { given += D.ask(car(1), 3.0f, [] { return turn(0.0f); }); D.tick(kDt, V); }
    CHECK(given > 0); CHECK(D.n_back() == 1);
}

// Two ways meet: one comes from the left (east, +x) onto a lane that runs north (-z) along x = 0, at z = 0.
namespace {
std::vector<ParkDirector::Step> join() {
    std::vector<ParkDirector::Step> s;
    for (int i = 0; i <= 10; ++i) { const float g = 1.5707963f * float(i) / 10.0f; s.push_back({ vs_box(0, glm::vec3(-5.0f * std::cos(g), 0.0f, 5.0f - 5.0f * std::sin(g)), 1.5707963f - g, kHl + 0.25f, kHw + 0.25f), 0.785f * float(i) }); }
    return s;
}
uint32_t patient(float least) { uint32_t i = 1; while (jam_patience(car(i)) < least) ++i; return i; }
}  // namespace

TEST_CASE("who has to give way where two ways meet is let in after a while, and who let him in goes before the next one", "[parkdirector]") {
    VehicleSpace V; ParkDirector& D = V.director();
    const uint32_t main = patient(1.2f), one = 501, two = 502;
    V.put(car_at(one, -9.0f, 5.0f, 1.5707963f)); V.put(car_at(main, 0.0f, 16.0f, 0.0f, 0.0f));
    ParkDirector::Mind mind;
    const auto drives = [&](float z) { return D.drive(mind, *V.get(car(main)), 20.0f, 1e9f, kDt, V, [&](float d) { return car_at(main, 0.0f, z - d, 0.0f); }); };
    V.put(car_at(77, 0.0f, 10.0f, 0.0f, 6.0f));      // (somebody always comes along the lane)
    bool ok = false;
    for (float t = 0.0f; t < 5.0f; t += kDt) { ok = D.ask(car(one), 0.5f, join, true) || ok; D.tick(kDt, V); }
    CHECK_FALSE(ok);
    CHECK(drives(16.0f) > 1e8f);                     // (not told anything yet: he has the way)
    V.drop(car(77));
    for (float t = 0.0f; t < 2.0f; t += kDt) { D.ask(car(one), 0.5f, join, true); D.tick(kDt, V); }
    const float room = drives(16.0f);
    CHECK(room > 3.0f); CHECK(room < 12.0f);         // (now he waits before it, and is the one who lets him in)
    ok = false;
    for (float t = 0.0f; t < 1.0f; t += kDt) { ok = D.ask(car(one), 0.5f, join, true); drives(16.0f); D.tick(kDt, V); }
    REQUIRE(ok);
    for (float s = 0.0f; s < 8.0f; s += 0.2f) { D.moving(car(one), s, join); D.tick(kDt, V); }
    D.release(car(one)); V.put(car_at(one, 0.0f, -25.0f, 0.0f, 8.0f));
    V.put(car_at(two, -9.0f, 5.0f, 1.5707963f));
    ok = false;
    for (float t = 0.0f; t < 4.0f; t += kDt) { ok = D.ask(car(two), 0.5f, join, true) || ok; D.tick(kDt, V); }
    CHECK_FALSE(ok);                                 // (not the next one: it is his turn who waited)
    CHECK(drives(16.0f) > 1e8f);
}

TEST_CASE("nobody is let in before a car on a fast road that cannot stop any more", "[parkdirector]") {
    VehicleSpace V; ParkDirector& D = V.director();
    const uint32_t one = 501, main = 77;
    V.put(car_at(one, -9.0f, 5.0f, 1.5707963f));
    const auto asks = [&](float s) { bool ok = false; for (float t = 0.0f; t < s; t += kDt) { ok = D.ask(car(one), 0.5f, join, true) || ok; D.tick(kDt, V); } return ok; };
    V.put(car_at(main, 0.0f, 50.0f, 0.0f, 26.0f));      // (45 m off at 26 m/s: there in less than two seconds)
    CHECK_FALSE(asks(5.0f));                             // (no gap, however long he has waited)
    CHECK_FALSE(asks(20.0f));
    V.put(car_at(main, 0.0f, 50.0f, 0.0f, 8.0f));       // (it has slowed for him)
    CHECK(asks(1.0f));
    D.release(car(one));
    V.put(car_at(main, 0.0f, 250.0f, 0.0f, 26.0f));     // (and one that is far enough off is no hindrance)
    CHECK(asks(1.0f));
}

TEST_CASE("nobody drives on to ground somebody waits for when there is no room beyond it", "[parkdirector]") {
    VehicleSpace V; ParkDirector& D = V.director();
    V.put(car_at(1, -9.0f, 5.0f, 1.5707963f)); V.put(car_at(5, 0.0f, 16.0f, 0.0f));
    ParkDirector::Mind mind;
    const auto drives = [&] { return D.drive(mind, *V.get(car(5)), 24.0f, 1e9f, kDt, V, [&](float d) { return car_at(5, 0.0f, 16.0f - d, 0.0f); }); };
    D.ask(car(1), 0.5f, join, true); D.tick(kDt, V);
    CHECK(drives() > 1e8f);
    V.put(car_at(6, 0.0f, -4.8f, 0.0f, 0.0f));       // (the queue ends right behind it)
    CHECK(drives() < 12.0f);
    V.put(car_at(6, 0.0f, -4.8f, 0.0f, 6.0f));       // (... and moves off)
    CHECK(drives() > 1e8f);
}

// (2026-12-29, the shopping centre: one stood 8 m before his bay with his turn given, for one who wanted to back out on to the same place and waited for him)
TEST_CASE("who turns off before the end of the queue needs no room beyond the ground somebody waits for", "[parkdirector]") {
    VehicleSpace V; ParkDirector& D = V.director();
    V.put(car_at(1, -9.0f, 5.0f, 1.5707963f)); V.put(car_at(5, 0.0f, 16.0f, 0.0f));
    V.put(car_at(6, 0.0f, -4.8f, 0.0f, 0.0f));       // (the queue ends right behind it)
    ParkDirector::Mind mind;
    const auto drives = [&](float stands) { return D.drive(mind, *V.get(car(5)), 11.0f, stands, kDt, V, [&](float d) { return car_at(5, 0.0f, 16.0f - d, 0.0f); }); };
    D.ask(car(5), 8.0f, [] { return turn(0.0f); }); D.tick(kDt, V);
    REQUIRE(D.find(car(5))->given);
    D.ask(car(1), 0.5f, join, true); D.tick(kDt, V);
    REQUIRE_FALSE(D.find(car(1))->given);             // (it waits for him)
    CHECK(drives(11.0f) > 1e8f);
    CHECK(drives(1e9f) < 11.0f);                      // (who goes straight on keeps it clear)
}

TEST_CASE("a turn that has come to a stand holds the cars, not the people on foot", "[parkdirector]") {
    VehicleSpace V; ParkDirector& D = V.director();
    V.put(car_at(1, 0.0f, 9.0f, 0.0f)); V.put(person_at(3, 3.0f, 4.0f));
    const VBox me = *V.get(person(3)), on = person_at(3, 3.0f, 1.0f);
    float d = 0.0f;
    for (int i = 0; i < 10; ++i) { D.moving(car(1), d += 0.1f, [] { return turn(0.0f); }); D.tick(kDt, V); }
    CHECK(D.advice(person(3), me, on) == ParkDirector::Say::Stop); CHECK(D.driven_on(on));
    for (int i = 0; i < 30; ++i) { D.moving(car(1), d, [] { return turn(0.0f); }); D.tick(kDt, V); }
    CHECK(D.advice(person(3), me, on) == ParkDirector::Say::Go); CHECK_FALSE(D.driven_on(on));
    CHECK(D.advice(car(8), car_at(8, 0.0f, 14.0f, 0.0f), car_at(8, 0.0f, 4.0f, 0.0f)) == ParkDirector::Say::Stop);
}

TEST_CASE("when the way out is busy most stay in a while, the hurried do not, and nobody stays for good", "[parkdirector]") {
    int stay = 0;
    for (uint32_t i = 0; i < 1000; ++i) {
        CHECK_FALSE(ParkDirector::stays_in(ParkDirector::kLeaving - 1, 0.0f, car(i)));
        CHECK_FALSE(ParkDirector::stays_in(100, 1.7f * ParkDirector::kIndoors, car(i)));
        stay += ParkDirector::stays_in(ParkDirector::kLeaving, 0.0f, car(i));
    }
    CHECK(stay > 850); CHECK(stay < 960);
}

TEST_CASE("who pulls out behind somebody that waits at the road does not hold him there", "[parkdirector]") {
    // Two buses at a station's way out: the ground of the second ends right behind the first one, whose own ground begins where he stands. The two
    // grounds touch, and each waited for the other for good.
    VehicleSpace V; ParkDirector& D = V.director();
    V.put(car_at(1, 0.0f, 16.0f, 0.0f)); V.put(car_at(2, -3.0f, 40.0f, 0.0f));
    const auto along = [](std::initializer_list<glm::vec3> p) {      // (a point every metre: an outline stands at each)
        std::vector<glm::vec3> w;
        for (const glm::vec3* a = p.begin(); a + 1 != p.end(); ++a) { const int n = int(std::ceil(glm::distance(a[0], a[1]))); for (int i = 0; i < n; ++i) w.push_back(glm::mix(a[0], a[1], float(i) / float(n))); }
        w.push_back(*(p.end() - 1));
        return ParkDirector::sweep(w, false, kHl, kHw);
    };
    const auto pull_out = [&] { return along({ { -3.0f, 0.0f, 40.0f }, { -2.0f, 0.0f, 34.0f }, { 0.0f, 0.0f, 28.0f }, { 0.0f, 0.0f, 21.0f } }); };
    const auto cross = [&] { return along({ { 0.0f, 0.0f, 16.0f }, { 0.0f, 0.0f, 0.0f } }); };
    bool two = false, one = false;
    for (float t = 0.0f; t < 1.0f; t += kDt) { two = D.ask(car(2), 0.0f, pull_out); D.tick(kDt, V); }
    REQUIRE(two);
    for (float t = 0.0f; t < 1.0f; t += kDt) { D.moving(car(2), 1.0f, pull_out); one = D.ask(car(1), 0.0f, cross, true) || one; D.tick(kDt, V); }
    CHECK(one);
    // (but not somebody who would drive THROUGH where he stands: that ground is given to one of them only)
    D.release(car(1)); D.release(car(2));
    const auto through = [&] { return along({ { -8.0f, 0.0f, 12.0f }, { 8.0f, 0.0f, 12.0f } }); };
    V.put(car_at(2, -12.0f, 12.0f, 1.5707963f));
    two = false; one = false;
    for (float t = 0.0f; t < 1.0f; t += kDt) { two = D.ask(car(2), 0.0f, through); D.tick(kDt, V); }
    REQUIRE(two);
    for (float t = 0.0f; t < 1.0f; t += kDt) { D.moving(car(2), 1.0f, through); one = D.ask(car(1), 0.0f, cross, true) || one; D.tick(kDt, V); }
    CHECK_FALSE(one);
}
TEST_CASE("nobody turns off across a lane while somebody stands in the middle of his way", "[parkdirector]") {
    VehicleSpace V; ParkDirector& D = V.director();
    V.put(car_at(1, 0.0f, 0.0f, 0.0f));
    const auto over = [&] { std::vector<glm::vec3> w; for (int i = 0; i <= 14; ++i) w.push_back({ -float(i), 0.0f, -4.0f }); return ParkDirector::sweep(w, false, kHl, kHw); };
    V.put(car_at(2, -3.5f, -5.0f, 3.14159265f));                    // (in the queue of the lane he crosses, over the mouth)
    CHECK_FALSE(D.go(car(1), 0.0f, over, V));
    CHECK(D.find(car(1)) == nullptr);                               // (and nobody is kept off it for him)
    { VBox b = car_at(2, -3.5f, -8.1f, 3.14159265f); b.vel = glm::vec2(0.0f, 1.0f); V.put(b); }      // (before the mouth, just setting off again)
    CHECK_FALSE(D.go(car(1), 0.0f, over, V));
    V.put(car_at(2, -3.5f, 9.0f, 3.14159265f));                     // (it has driven on)
    CHECK(D.go(car(1), 0.0f, over, V));
    CHECK(D.find(car(1))->moving);
}

TEST_CASE("who has come to a stand halfway looks again before he goes on, and somebody walks past him meanwhile", "[parkdirector]") {
    VehicleSpace V; ParkDirector& D = V.director();
    V.put(car_at(1, 0.0f, 5.0f, 0.0f));
    D.moving(car(1), 0.5f, [] { return turn(0.0f); });
    CHECK(D.goes_on(car(1), V));
    run(V, ParkDirector::kStood + 0.2f);
    CHECK(D.goes_on(car(1), V));                                    // (nobody there)
    V.put(person_at(1, 1.2f, 1.4f, -1.5707963f, 1.3f));             // (walks across before its nose)
    D.moving(car(1), 0.5f, [] { return turn(0.0f); });
    CHECK_FALSE(D.goes_on(car(1), V));
    CHECK(D.advice(person(1), person_at(1, 8.0f, 0.0f), person_at(1, 7.0f, 0.0f)) == ParkDirector::Say::Go);      // (he stands: they walk on)
    V.put(person_at(1, -6.0f, 3.0f, -1.5707963f, 1.3f));            // (is past)
    CHECK(D.goes_on(car(1), V));
}

TEST_CASE("somebody between a parked car and the nose of one that turns in beside it finds the way out", "[parkdirector]") {
    // (the airbase's staff car park, world 3 of a week of traffic: neither moved for the rest of the day)
    VehicleSpace V; ParkDirector& D = V.director();
    V.put(vs_box(car(9), glm::vec3(1371.8f, 0.0f, -467.2f), 0.0f, 2.4f, 0.95f, 0.0f, kVsParked));
    V.put(vs_box(car(8), glm::vec3(1377.0f, 0.0f, -467.2f), 0.0f, 2.4f, 0.95f, 0.0f, kVsParked));
    const VBox in = vs_box(car(1), glm::vec3(1374.55f, 0.0f, -465.5f), -0.25f, 2.35f, 0.95f); V.put(in);
    const auto rest = [] { return ParkDirector::sweep({ { 1376.0f, 0.0f, -461.5f }, { 1374.8f, 0.0f, -464.5f }, { 1374.4f, 0.0f, -466.0f }, { 1374.4f, 0.0f, -467.2f } }, false, 2.35f, 0.95f); };
    D.moving(car(1), 3.0f, rest);
    const glm::vec3 at(1373.0f, 0.0f, -467.75f);
    glm::vec3 to(0.0f);
    REQUIRE(StepAside(V, person(1), at, *V.get(car(1))).find(-1.83f, to));
    CHECK_FALSE(ParkDirector::on(*D.find(car(1)), vs_person(person(1), to, 0.0f)));
    CHECK(glm::distance(at, to) < 4.6f);
}

TEST_CASE("nobody backs out before a car that comes round the bend of the aisle", "[parkdirector]") {
    // (the airfield's staff car park, world 6: 2 m before his ground at 3.7 m/s, half-way round the corner. Straight on it would have gone past)
    const auto out = [] { return ParkDirector::sweep({ { 1399.2f, 0.0f, -462.0f }, { 1397.0f, 0.0f, -461.4f }, { 1395.7f, 0.0f, -460.0f }, { 1395.1f, 0.0f, -458.2f }, { 1395.2f, 0.0f, -456.8f } }, true, 2.35f, 0.95f); };
    for (const bool bends : { true, false }) {
        VehicleSpace V; ParkDirector& D = V.director();
        V.put(vs_box(car(1), glm::vec3(1395.2f, 0.0f, -456.8f), 3.14159265f, 2.35f, 0.95f));
        V.put(vs_box(car(2), glm::vec3(1405.8f, 0.0f, -462.04f), bends ? -0.86f : -0.90f, 2.35f, 0.95f, 3.7f));
        V.put(vs_box(car(2), glm::vec3(1405.6f, 0.0f, -462.2f), -0.90f, 2.35f, 0.95f, 3.7f));
        D.ask(car(1), 0.0f, out);
        D.tick(0.1f, V);
        CHECK(D.ask(car(1), 0.0f, out) == !bends);
    }
}

TEST_CASE("who has pulled over beside a lorry is not in its way", "[parkdirector]") {
    // (the coast road at the airfield, world 21: 17 cm between them, and the lorry asked for its way round the corner for a minute and more)
    for (const float beside : { 2.07f, 0.9f }) {        // (m from middle to middle, across: beside it, and with half its width before it)
        VehicleSpace V; ParkDirector& D = V.director();
        V.put(vs_box(car(1), glm::vec3(0.0f, 0.0f, 0.0f), 0.0f, 4.3f, 0.95f));
        V.put(vs_box(car(2), glm::vec3(beside, 0.0f, beside > 1.9f ? 4.4f : -8.0f), 0.0f, 2.35f, 0.95f));
        const auto way = [] { return ParkDirector::sweep({ { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, -6.0f }, { 0.3f, 0.0f, -12.0f }, { 1.4f, 0.0f, -18.0f } }, false, 4.3f, 0.95f); };
        D.ask(car(1), 0.0f, way);
        D.tick(0.1f, V);
        CHECK(D.ask(car(1), 0.0f, way) == (beside > 1.9f));
    }
}

TEST_CASE("somebody at the flank of a car that turns in finds the gap between the two bays", "[parkdirector]") {
    // (the shops' car park, world 32: 70 cm between the parked car and the one that will stand beside it)
    VehicleSpace V; ParkDirector& D = V.director();
    V.put(vs_box(car(9), glm::vec3(1321.0f, 0.0f, 1754.2f), 0.0f, 2.6f, 0.95f, 0.0f, kVsParked));
    const VBox in = vs_box(car(1), glm::vec3(1322.1f, 0.0f, 1758.1f), 0.91f, 2.6f, 0.95f); V.put(in);
    const auto rest = [] { return ParkDirector::sweep({ { 1321.5f, 0.0f, 1758.6f }, { 1322.1f, 0.0f, 1758.1f }, { 1322.9f, 0.0f, 1757.2f }, { 1323.4f, 0.0f, 1756.0f }, { 1323.6f, 0.0f, 1755.0f }, { 1323.6f, 0.0f, 1754.2f } }, false, 2.6f, 0.95f); };
    D.moving(car(1), 0.8f, rest);
    const glm::vec3 at(1322.21f, 0.0f, 1756.5f);
    glm::vec3 to(0.0f);
    REQUIRE(StepAside(V, person(1), at, *V.get(car(1))).find(-2.2f, to));
    CHECK_FALSE(ParkDirector::on(*D.find(car(1)), vs_person(person(1), to, 0.0f), ParkDirector::kRoom));      // (not where the car itself goes)
    CHECK(vs_gap(vs_person(person(1), to, 0.0f), *V.get(car(9))) > -0.05f);
}
