// The wild animals (src/npc/wildlife.h) and their bodies (people/wild_rig.h).
#include <catch2/catch_test_macros.hpp>
#include "engine/vk_engine/people/wild_rig.h"
#include <vector>
using namespace vibe;
using namespace vibe::npc::wild;
namespace {
Land open_land(float x, float z) { return { 20.0f + 0.03f * x + 1.5f * std::sin(z * 0.02f), 0.1f, true }; }
float tall(float x, float z) { return open_land(x, z).y; }
bool see(glm::vec3, glm::vec3) { return true; }
glm::vec3 beside(Kind k, float hour, float d) {      // a place d metres from a group of that kind
    for (int z = -40; z < 40; ++z) for (int x = -40; x < 40; ++x) { const Group g = group_of(x, z, hour); if (g.count && g.kind == k) return { g.at.x + d, open_land(g.at.x + d, g.at.y).y + 1.7f, g.at.y }; }
    return {};
}
}
TEST_CASE("wildlife: the same square has the same group whenever it is asked; crows sleep at night; about half the land is empty", "[wild]") {
    int n[kKinds + 1] = {};
    for (int z = 0; z < 60; ++z) for (int x = 0; x < 60; ++x) {
        const Group a = group_of(x, z, 12.0f), b = group_of(x, z, 12.0f);
        CHECK((a.count == b.count && a.kind == b.kind && a.at == b.at));
        CHECK(int(std::floor(a.at.x / kCell)) == x);
        ++n[a.count ? int(a.kind) : int(kKinds)];
        const Group night = group_of(x, z, 1.0f); CHECK_FALSE((night.count && night.kind == Crow));
    }
    for (int k = 0; k < kKinds; ++k) CHECK(n[k] > 300);
    CHECK(n[kKinds] > 900);
}
TEST_CASE("wildlife: come back and they are there; far away nothing is kept", "[wild]") {
    World w; const glm::vec3 eye = beside(Deer, 12, 70.0f); std::vector<Threat> none;
    w.tick(0.016f, eye, 12, none, open_land, see, tall); int deer = 0; for (auto& b : w.a) deer += b.active && b.kind == Deer;
    REQUIRE(deer >= 2);
    for (int i = 0; i < 30; ++i) w.tick(0.016f, eye + glm::vec3(90000, 0, 0), 12, none, [](float, float) { return Land{ 0, 0, false }; }, see, tall);
    CHECK(w.alive() == 0);
    w.tick(0.016f, eye, 12, none, open_land, see, tall); int again = 0; for (auto& b : w.a) again += b.active && b.kind == Deer;
    CHECK(again == deer);
    for (int i = 0; i < 4000; ++i) { w.tick(0.05f, eye + glm::vec3(i * 0.4f, 0, 0), 12, none, open_land, see, tall); REQUIRE(w.alive() <= kAnimals); }
}
TEST_CASE("wildlife: deer stare at somebody at 40 m, the herd runs from somebody at 15 m, and stops", "[wild]") {
    World w; const glm::vec3 eye = beside(Deer, 12, 70.0f); std::vector<Threat> t;
    for (int i = 0; i < 200; ++i) w.tick(0.03f, eye, 12, t, open_land, see, tall);
    const Animal* d = nullptr; for (auto& b : w.a) if (b.active && b.kind == Deer) { d = &b; break; } REQUIRE(d);
    const glm::vec3 at = d->at; t = { { at + glm::vec3(38, 0, 0), 1.0f } };
    for (int i = 0; i < 20; ++i) w.tick(0.03f, eye, 12, t, open_land, see, tall);
    CHECK(d->mode == Alert);
    t[0].at = d->at + glm::vec3(15, 0, 0); const glm::vec3 him = t[0].at; const float before = glm::distance(d->at, him);
    for (int i = 0; i < 90; ++i) w.tick(0.03f, eye, 12, t, open_land, see, tall);
    int run = 0, all = 0; for (auto& b : w.a) if (b.active && b.kind == Deer && b.cx == d->cx && b.cz == d->cz) { ++all; run += b.mode == Flee; }
    CHECK(run == all); CHECK(glm::distance(d->at, him) > before + 12.0f);
}
TEST_CASE("wildlife: crows go up from a shot as a flock and come down again", "[wild]") {
    World w; const glm::vec3 eye = beside(Crow, 12, 60.0f); std::vector<Threat> none;
    for (int i = 0; i < 60; ++i) w.tick(0.03f, eye, 12, none, open_land, see, tall);
    int crows = 0; for (auto& b : w.a) crows += b.active && b.kind == Crow; REQUIRE(crows >= 3);
    w.scare(eye, 160.0f); float top = 0; int up = 0;
    for (int i = 0; i < 150; ++i) { w.tick(0.03f, eye, 12, none, open_land, see, tall); for (auto& b : w.a) if (b.active && b.kind == Crow) top = std::max(top, b.at.y - open_land(b.at.x, b.at.z).y); }
    for (auto& b : w.a) up += b.active && b.kind == Crow && b.air > 0;
    CHECK(up >= crows - 1); CHECK(top > 7.0f); CHECK(top < 45.0f);
    for (int i = 0; i < 1600; ++i) w.tick(0.03f, eye, 12, none, open_land, see, tall);
    int down = 0, left = 0; for (auto& b : w.a) if (b.active && b.kind == Crow) { ++left; down += b.air <= 0; }
    CHECK(down == left);
}
TEST_CASE("wildlife: a walking deer's planted hooves stand still, its legs hold together, its muzzle reaches the grass", "[wild]") {
    using namespace vibe::wild_rig;
    for (Kind k : { Deer, Hare }) for (float run : { 0.0f, 1.0f }) {
        Animal b; b.kind = k; b.down = 0; b.run = run; b.speed = run > 0 ? kReact[k].flee : kReact[k].walk; const Quad Q = quad(k); const float s = kScale[k];
        glm::vec3 was[4]{}; bool had[4]{}; float slid = 0, gap = 0, low = 1; int planted = 0; const float stride = run > 0 ? kReact[k].run_stride : kReact[k].stride;
        for (int i = 0; i < 400; ++i) {
            const float dt = 1.0f / 240.0f; b.clock += dt; b.step += dt * b.speed / stride; b.at.z -= b.speed * dt; const Skeleton m = pose(b); const Mat root = root_of(b);
            for (int j = 0; j < 4; ++j) {
                const Vec x((j & 1 ? 1.f : -1.f) * (j > 1 ? Q.hx : Q.fx), 0, 0); const Vec* L = j > 1 ? Q.hind : Q.front; const int n = 7 + 4 * j;
                for (int q = 0; q < 3; ++q) gap = std::max(gap, glm::distance(point(m[n + q], L[q + 1] + x), point(m[n + q + 1], L[q + 1] + x)) * s);
                const Vec p = point(root * m[n + 3], L[3] + x); low = std::min(low, p.y);
                const float duty = run > 0 ? .24f : k == Deer ? .64f : .55f; (void)duty;
                const bool ground = p.y < L[3].y * s + 0.0006f; if (ground && had[j]) { slid = std::max(slid, glm::distance(p, was[j]) / dt); ++planted; } had[j] = ground; was[j] = p;
            }
        }
        INFO("kind " << int(k) << " run " << run << " planted " << planted);
        CHECK(gap < 0.004f); CHECK(low > -0.002f);
        if (run == 0) { CHECK(planted > 300); CHECK(slid < (k == Deer ? 0.25f : 0.6f)); }
    }
    Animal g; g.kind = Deer; g.down = 1; const Skeleton m = pose(g); const Vec nose = point(root_of(g) * m[4], Vec(0, 1.13f, -.95f) * .48f); CHECK(nose.y < 0.32f); CHECK(nose.y > 0.0f);
}
TEST_CASE("wildlife: two players see the same herd in the same place, one who comes later too, and again after a fright", "[wild]") {
    World a, b; const glm::vec3 eye = beside(Deer, 12, 70.0f), other = eye + glm::vec3(12, 0, 9); std::vector<Threat> t;
    a.now = 5000.0;
    const auto apart = [&] { float worst = 0; int n = 0; for (auto& x : a.a) if (x.active && x.kind == Deer) for (auto& y : b.a) if (y.active && y.group == x.group && y.rank == x.rank) { worst = std::max(worst, glm::distance(x.at, y.at)); ++n; } CHECK(n >= 2); return worst; };
    for (int i = 0; i < 1500; ++i) a.tick(0.04f, eye, 12, t, open_land, see, tall);
    b.now = a.now;                                            // (the second comes a minute later)
    float worst = 0;
    for (int i = 0; i < 3000; ++i) { a.tick(0.04f, eye, 12, t, open_land, see, tall); if (i % 2) b.tick(0.08f, other, 12, t, open_land, see, tall); if (i > 600 && i % 50 == 1) worst = std::max(worst, apart()); }
    CHECK(worst < 7.0f);                                      // (not a pace: one is on its way a moment before the other)
    for (World* w : { &a, &b }) w->scare(eye, 160.0f);
    for (int i = 0; i < 6000; ++i) { a.tick(0.04f, eye, 12, t, open_land, see, tall); b.tick(0.04f, other, 12, t, open_land, see, tall); }
    int calm = 0; for (auto& x : a.a) calm += x.active && x.kind == Deer && x.mode != Flee; CHECK(calm >= 2); CHECK(apart() < 7.0f);
}
