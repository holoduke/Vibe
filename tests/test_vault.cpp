// Over a low obstacle: the rule, the path, and the controller on them (game/vault.h, game/player.cpp).
#include "game/player.h"
#include "game/vault.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

using namespace vibe;
using game::Ahead;
using game::Over;

namespace {
// A garden wall, sprinted at: the case the rule says yes to. The tests change one thing at a time.
Ahead wall() {
    Ahead a;
    a.top = 0.9f; a.depth = 0.3f; a.side = 3.0f; a.angle = 5.0f; a.cross = 0.44f; a.speed = 6.5f; a.stick = 1.0f; a.sprint = true;
    return a;
}
template <class F> Over with(F f, const char** why = nullptr) { Ahead a = wall(); f(a); return game::over_choice(a, {}, why); }

using Boxes = std::vector<collision::AABB>;
constexpr float kDt = 1.0f / 120.0f;
// Flat floor (top y 0) and a thing across the way (-z), its near face at z = 0: `half` m to either side.
Boxes course(float h, float depth, float half = 3.0f) {
    return { { glm::vec3(-50.0f, -1.0f, -50.0f), glm::vec3(50.0f, 0.0f, 50.0f) }, { glm::vec3(-half, 0.0f, -depth), glm::vec3(half, h, 0.0f) } };
}
struct Run { int vaults = 0; float lift = 0, clear = 1e9f, end_z = 0, end_x = 0, began = 0, jerk = 0, speed = 0; bool inside = false; };
// From `at` along yaw for `secs`: `keys(in, player)` sets the keys of every tick.
template <class K> Run go(Boxes w, glm::vec3 at, float yaw, float secs, K keys, size_t fixed = size_t(-1), const game::VaultWorld* world = nullptr) {
    game::Player P;
    const float half = game::Player::kHalfExtents.y;
    P.position = at + glm::vec3(0.0f, half + 0.01f, 0.0f);
    P.yaw = yaw;
    for (int i = 0; i < 30; ++i) { game::PlayerInput in; in.around = world; game::update_player(P, in, w, kDt, fixed); }
    Run r;
    glm::vec3 last = P.position;
    for (int i = 0; i < int(secs / kDt); ++i) {
        game::PlayerInput in; in.around = world;
        keys(in, P);
        const bool was = P.vault.active;
        game::update_player(P, in, w, kDt, fixed);
        if (P.vault.active && !was) { ++r.vaults; r.began = P.position.z; }
        const float feet = P.position.y - half;
        r.lift = std::max(r.lift, feet);
        r.jerk = std::max(r.jerk, glm::length(P.position - last));
        last = P.position;
        const collision::AABB me{ P.position - game::Player::kHalfExtents + 0.03f, P.position + game::Player::kHalfExtents - 0.03f };
        for (size_t k = 1; k < w.size(); ++k) r.inside = r.inside || collision::aabb_overlap(me, w[k]);
    }
    r.end_z = P.position.z; r.end_x = P.position.x;
    r.speed = glm::length(glm::vec2(P.velocity.x, P.velocity.z));
    return r;
}
const auto sprint = [](game::PlayerInput& in, const game::Player&) { in.fwd = in.sprint = true; };
const auto run = [](game::PlayerInput& in, const game::Player&) { in.fwd = true; };
const auto walk = [](game::PlayerInput& in, const game::Player&) { in.ay = 0.45f; };
}  // namespace

TEST_CASE("the rule: a wall he sprints at is vaulted, one thing amiss and it is not", "[vault][over]") {
    CHECK(with([](Ahead&) {}) == Over::Vault);
    struct No { const char* why; void (*f)(Ahead&); };
    const No cases[] = {
        { "not meant", [](Ahead& a) { a.sprint = false; } },
        { "slow", [](Ahead& a) { a.speed = 4.0f; a.cross = 0.6f; } },
        { "stick", [](Ahead& a) { a.stick = 0.5f; } },
        { "indoors", [](Ahead& a) { a.roofed = true; } },
        { "moves", [](Ahead& a) { a.fixed = false; } },
        { "not level", [](Ahead& a) { a.level = false; } },
        { "height", [](Ahead& a) { a.top = 1.3f; } },
        { "height", [](Ahead& a) { a.top = 0.47f; } },
        { "depth", [](Ahead& a) { a.depth = 1.6f; } },
        { "narrow", [](Ahead& a) { a.side = 0.3f; } },
        { "slanted", [](Ahead& a) { a.angle = 40.0f; } },
        { "no room", [](Ahead& a) { a.room = false; } },
        { "landing", [](Ahead& a) { a.landing = -1.5f; } },
        { "landing", [](Ahead& a) { a.landing = 0.7f; } },
        { "a drop", [](Ahead& a) { a.runout = -3.0f; } },
        { "far", [](Ahead& a) { a.cross = 0.8f; } },
        { "too near", [](Ahead& a) { a.cross = 0.15f; } },
    };
    for (const No& n : cases) {
        const char* why = "";
        CAPTURE(n.why);
        CHECK(with(n.f, &why) == Over::Block);
        CHECK(std::string(why) == n.why);
    }
}

TEST_CASE("the rule: low things are steps whatever he does; indoors and at a walk nothing else ever happens", "[vault][over]") {
    for (float top = 0.05f; top <= 1.6f; top += 0.05f)
        for (float speed : { 0.5f, 1.8f, 4.0f, 6.8f })
            for (int keys = 0; keys < 4; ++keys)
                for (float cross = 0.1f; cross < 1.0f; cross += 0.1f) {
                    Ahead a = wall();
                    a.top = top; a.speed = speed; a.cross = cross; a.sprint = keys & 1; a.jump = keys & 2;
                    if (top <= 0.45f) { CHECK(game::over_choice(a) == Over::Step); continue; }
                    a.roofed = true;
                    CHECK(game::over_choice(a) == Over::Block);
                    a.roofed = false;
                    if (speed < 2.0f || keys == 0) CHECK(game::over_choice(a) == Over::Block);
                }
}

TEST_CASE("the rule: with the jump key a run is enough", "[vault][over]") {
    CHECK(with([](Ahead& a) { a.sprint = false; a.jump = true; a.speed = 4.0f; a.cross = 0.6f; }) == Over::Vault);
    CHECK(with([](Ahead& a) { a.sprint = false; a.jump = true; a.speed = 1.8f; a.cross = 0.6f; }) == Over::Block);
}

TEST_CASE("vault: sprinting at a wall takes him over it, decided one leap away, and only once", "[vault]") {
    for (const auto& [h, d] : { std::pair{ 0.95f, 0.4f }, { 0.55f, 1.2f }, { 0.60f, 0.7f }, { 1.1f, 0.25f } }) {
        CAPTURE(h, d);
        const Run r = go(course(h, d), glm::vec3(0.0f, 0.0f, 9.0f), 0.0f, 2.4f, sprint);
        CHECK(r.vaults == 1);
        CHECK(r.end_z < -d - 1.0f);
        CHECK_FALSE(r.inside);
        CHECK(r.lift < h + 0.15f);
        CHECK(r.began < 3.5f);          // (it was taken up to 6 m ahead)
        CHECK(r.jerk < 0.10f);          // (the most he moves in a tick: 0.057 along at a sprint, and the rise)
        CHECK(r.speed > 5.0f);
    }
}

TEST_CASE("vault: running or walking at it he stops; the jump key on the run takes him over", "[vault]") {
    const Boxes w = course(0.9f, 0.4f);
    for (const Run& r : { go(w, glm::vec3(0.0f, 0.0f, 6.0f), 0.0f, 3.0f, run), go(w, glm::vec3(0.0f, 0.0f, 3.0f), 0.0f, 3.0f, walk) }) {
        CHECK(r.vaults == 0);
        CHECK(r.end_z > 0.29f);
        CHECK(r.lift < 0.05f);
    }
    const Run j = go(w, glm::vec3(0.0f, 0.0f, 6.0f), 0.0f, 2.5f, [](game::PlayerInput& in, const game::Player& p) { in.fwd = true; in.jump = p.position.z < 2.4f && p.position.z > 2.0f; });
    CHECK(j.vaults == 1);
    CHECK(j.end_z < -1.0f);
    CHECK_FALSE(j.inside);
}

TEST_CASE("vault: furniture, bins, moving things, people, a slanted way: he stops or slides", "[vault]") {
    const glm::vec3 from(0.0f, 0.0f, 9.0f);
    game::VaultWorld roof; roof.roofed = [](void*) { return true; };
    CHECK(go(course(0.77f, 0.8f), from, 0.0f, 2.4f, sprint, size_t(-1), &roof).vaults == 0);        // a table, a counter in a shop
    CHECK(go(course(0.9f, 0.6f, 0.35f), from, 0.0f, 2.4f, sprint).vaults == 0);                      // a bin
    CHECK(go(course(0.9f, 0.6f), from, 0.0f, 2.4f, sprint, 1).vaults == 0);                          // a crate, a car's bonnet
    const Run s = go(course(0.9f, 0.4f, 20.0f), from, 0.8f, 2.4f, sprint);                          // 46 degrees: along the wall
    CHECK(s.vaults == 0);
    CHECK(s.end_x > 7.0f);
    CHECK(s.lift < 0.05f);
    const collision::AABB man[] = { { glm::vec3(-0.3f, 0.0f, -2.3f), glm::vec3(0.3f, 1.75f, -1.7f) } };
    game::VaultWorld there; there.people = man;
    CHECK(go(course(0.9f, 0.4f), from, 0.0f, 2.4f, sprint, size_t(-1), &there).vaults == 0);         // somebody stands where he would land
    Boxes behind = course(0.9f, 0.4f);
    behind.push_back({ glm::vec3(-3.0f, 0.0f, -2.5f), glm::vec3(3.0f, 2.0f, -1.6f) });
    CHECK(go(behind, from, 0.0f, 2.4f, sprint).vaults == 0);                                         // no room to come down
    Boxes low = course(0.9f, 0.4f);
    low.push_back({ glm::vec3(-3.0f, 2.2f, -2.0f), glm::vec3(3.0f, 2.4f, 1.0f) });
    CHECK(go(low, from, 0.0f, 2.4f, sprint).vaults == 0);                                            // no head room over it
    Boxes cliff = { { glm::vec3(-50.0f, -9.0f, -0.4f), glm::vec3(50.0f, 0.0f, 50.0f) }, { glm::vec3(-3.0f, 0.0f, -0.4f), glm::vec3(3.0f, 0.9f, 0.0f) } };
    CHECK(go(cliff, from, 0.0f, 1.2f, sprint).vaults == 0);                                          // a parapet
}

TEST_CASE("vault: letting go before the leap calls it off, and what comes into the way stops it", "[vault]") {
    game::Player P;
    Boxes w = course(0.9f, 0.4f);
    P.position = glm::vec3(0.0f, 0.91f, 9.0f);
    auto tick = [&](bool on) { game::PlayerInput in; in.fwd = in.sprint = on; game::update_player(P, in, w, kDt); };
    for (int i = 0; i < 400 && !P.vault.active; ++i) tick(true);
    REQUIRE(P.vault.active);
    if (!P.vault.in_air()) { tick(false); CHECK_FALSE(P.vault.active); }
    P = game::Player{}; P.position = glm::vec3(0.0f, 0.91f, 9.0f);
    for (int i = 0; i < 400 && !(P.vault.active && P.vault.in_air()); ++i) tick(true);
    REQUIRE(P.vault.active);
    w.push_back({ glm::vec3(-3.0f, 0.0f, -4.0f), glm::vec3(3.0f, 3.0f, -0.5f) });                     // a door shuts, a car stops there
    for (int i = 0; i < 120; ++i) tick(true);
    CHECK_FALSE(P.vault.active);
    CHECK(P.position.z > -0.3f);
}

TEST_CASE("furniture indoors is no step; a kerb, a tread, a wide ledge is", "[vault][stairs]") {
    auto up = [&](float h, float depth, float half, float furniture) {
        return go(course(h, depth, half), glm::vec3(0.0f, 0.0f, 2.0f), 0.0f, 1.0f, [&](game::PlayerInput& in, const game::Player&) { in.fwd = true; in.furniture_step = furniture; }).lift;
    };
    CHECK(up(0.40f, 0.5f, 0.3f, collision::kFurnitureStep) < 0.05f);      // a crate, a low shelf
    CHECK(up(0.40f, 0.5f, 0.3f, collision::kStepHeight) > 0.35f);         // ... outdoors a stone
    CHECK(up(0.40f, 4.0f, 3.0f, collision::kFurnitureStep) > 0.35f);      // a stage
    CHECK(up(0.30f, 0.3f, 1.0f, collision::kFurnitureStep) > 0.25f);      // a tread
}

// ---- over it without a run-up (2027-01-01) ----
namespace {
// A rail along a road at `deg` to the x axis, its middle at the origin, no boxes: as the game has it.
struct Rail {
    std::vector<game::Bar> bars;
    game::VaultWorld world;
    explicit Rail(float deg, float high = 0.71f) {
        const float a = glm::radians(deg);
        for (int i = -3; i <= 3; ++i) { const glm::vec2 t(std::cos(a), std::sin(a)); bars.push_back({ glm::vec3(t.x * 4.0f * float(i), 0.0f, t.y * 4.0f * float(i)), t, 2.0f, 0.07f, high }); }
        world.bars = bars;
        world.ground = [](void*, float, float) { return 0.0f; };
    }
};
const Boxes kFloor = { { glm::vec3(-50.0f, -1.0f, -50.0f), glm::vec3(50.0f, 0.0f, 50.0f) } };
struct Tap { int n = 0; void operator()(game::PlayerInput& in, const game::Player&) { in.jump = n++ < 8; } };      // (the jump key for a fifteenth of a second, and nothing else)
}  // namespace

TEST_CASE("climb: the jump key before a low wall or a fence takes him over it from a stand, with his feet under him", "[vault][climb]") {
    for (const float h : { 0.55f, 0.71f, 0.85f, 1.0f, 1.2f }) {
        const Run r = go(course(h, 0.12f), { 0.0f, 0.0f, 0.5f }, 0.0f, 3.5f, Tap{});
        INFO("a wall of " << h << " m: ended at z " << r.end_z << ", lifted " << r.lift);
        CHECK(r.vaults == 1);
        CHECK(r.end_z < -0.5f);
        CHECK(r.lift < 0.05f);          // (the body's box: the legs go over in the take)
        CHECK(r.jerk < 0.03f);          // (3 m/s at the most: nobody is thrown over)
    }
    // (too high for it, too deep for it: the plain jump as ever)
    CHECK(go(course(1.5f, 0.12f), { 0.0f, 0.0f, 0.5f }, 0.0f, 2.0f, Tap{}).vaults == 0);
    CHECK(go(course(0.8f, 0.9f), { 0.0f, 0.0f, 0.5f }, 0.0f, 2.0f, Tap{}).vaults == 0);
    CHECK(go(course(0.8f, 0.12f), { 0.0f, 0.0f, 2.5f }, 0.0f, 2.0f, Tap{}).vaults == 0);
}

TEST_CASE("climb: never indoors, over a stand of goods or somebody behind it", "[vault][climb]") {
    game::VaultWorld w;
    w.roofed = [](void*) { return true; };
    CHECK(go(course(0.8f, 0.12f), { 0.0f, 0.0f, 0.5f }, 0.0f, 2.0f, Tap{}, size_t(-1), &w).vaults == 0);
    CHECK(go(course(0.8f, 0.12f, 0.4f), { 0.0f, 0.0f, 0.5f }, 0.0f, 2.0f, Tap{}).vaults == 0);
    game::VaultWorld p;
    const Boxes who = { { glm::vec3(-0.3f, 0.0f, -1.3f), glm::vec3(0.3f, 1.75f, -0.7f) } };
    p.people = who;
    CHECK(go(course(0.8f, 0.12f), { 0.0f, 0.0f, 0.5f }, 0.0f, 2.0f, Tap{}, size_t(-1), &p).vaults == 0);
}

TEST_CASE("climb: a road's rail stops him, he slides along it, and a moment's push takes him over", "[vault][climb][rail]") {
    for (const float deg : { 0.0f, 20.0f, 45.0f, 80.0f }) {
        const Rail R(deg);
        const glm::vec2 n = R.bars[3].normal();
        const float side = n.y > 0.0f ? 1.0f : -1.0f;
        const glm::vec3 at(n.x * side * 1.5f, 0.0f, n.y * side * 1.5f);
        const float yaw = std::atan2(-n.x * side, n.y * side);      // (straight at it)
        const auto off = [&](const Run& r) { return (r.end_x * n.x + r.end_z * n.y) * side; };
        INFO("a rail at " << deg << " degrees");
        // for half a second he is only stopped by it ...
        const Run stop = go(kFloor, at, yaw, 0.55f, run, size_t(-1), &R.world);
        CHECK(stop.vaults == 0);
        CHECK(off(stop) > 0.25f);
        // ... then he climbs over
        const Run over = go(kFloor, at, yaw, 3.2f, run, size_t(-1), &R.world);
        CHECK(over.vaults == 1);
        CHECK(off(over) < -0.4f);
        CHECK(over.jerk < 0.04f);
        // aslant he goes along it at most of his pace, and never through it
        const Run along = go(kFloor, at, yaw + 1.1f, 1.6f, run, size_t(-1), &R.world);
        CHECK(along.vaults == 0);
        CHECK(off(along) > 0.25f);
        CHECK(along.speed > 2.5f);
        // the jump key from a stand, sprinting at it a leap
        CHECK(off(go(kFloor, at * 0.33f, yaw, 3.2f, Tap{}, size_t(-1), &R.world)) < -0.4f);
        const Run leap = go(kFloor, at * 5.0f, yaw, 2.2f, sprint, size_t(-1), &R.world);
        CHECK(leap.vaults == 1);
        CHECK(leap.lift > 0.6f);
        CHECK(off(leap) < -1.0f);
    }
}

TEST_CASE("climb: out of a car's door into a rail he is eased off it, not thrown", "[vault][climb][rail]") {
    const Rail R(30.0f);
    const Run r = go(kFloor, { 0.02f, 0.0f, 0.05f }, 0.0f, 1.0f, [](game::PlayerInput&, const game::Player&) {}, size_t(-1), &R.world);
    CHECK(r.jerk < 0.03f);
    CHECK(std::hypot(r.end_x, r.end_z) < 0.6f);
}
