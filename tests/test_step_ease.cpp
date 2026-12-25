// The eye over steps (game/step_ease.h) and the walker on a flight of box stairs (game/player.cpp: step up,
// step down). docs/ARCHITECTURE.md "Stairs: the eye over steps" (2026-12-08).
#include "game/player.h"
#include "game/step_ease.h"
#include "game/tri_collision.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <vector>

using namespace vibe;

TEST_CASE("step ease: a step leaves the eye where it was and takes it over smoothly", "[stairs]") {
    game::step_ease::State s;
    game::step_ease::add(s, 0.19f);                 // the body went up 19 cm
    REQUIRE(s.off == 0.19f);
    float prev_eye = -0.19f, prev_v = 0.0f, max_dv = 0.0f;
    const float dt = 1.0f / 120.0f;
    for (int i = 0; i < 120; ++i) {
        game::step_ease::tick(s, dt);
        const float eye = -s.off, v = (eye - prev_eye) / dt;
        REQUIRE(eye >= prev_eye - 1e-6f);           // never back down (critically damped: no overshoot)
        REQUIRE(eye <= 1e-6f);
        max_dv = std::max(max_dv, std::abs(v - prev_v));
        prev_eye = eye; prev_v = v;
    }
    REQUIRE(std::abs(s.off) < 0.002f);              // there within a second
    REQUIRE(max_dv < 0.4f);                         // its speed has no jump (a first-order decay: 1.9 m/s at once)
}

TEST_CASE("step ease: stable for any tick length", "[stairs]") {
    for (float dt : { 1.0f / 240.0f, 1.0f / 30.0f, 0.5f, 3.0f }) {
        game::step_ease::State s; game::step_ease::add(s, -0.5f);
        for (int i = 0; i < std::max(50, int(2.0f / dt)); ++i) { game::step_ease::tick(s, dt); REQUIRE(std::abs(s.off) <= 0.5f + 1e-6f); }
        REQUIRE(std::abs(s.off) < 0.01f);
    }
}

namespace {
// A flight like the beach's: treads 0.30 m deep, 0.19 m risers, down toward +x, 1.7 m wide; a landing
// at either end. Each tread is a box from 0.6 m under its top (beach.col).
std::vector<collision::AABB> flight(int n, float top) {
    std::vector<collision::AABB> w;
    w.push_back({ glm::vec3(-6.0f, top - 1.0f, -0.85f), glm::vec3(0.0f, top, 0.85f) });
    for (int k = 0; k < n; ++k) {
        const float t = top - 0.19f * float(k + 1);
        w.push_back({ glm::vec3(0.3f * k, t - 0.6f, -0.85f), glm::vec3(0.3f * (k + 1), t, 0.85f) });
    }
    const float bot = top - 0.19f * float(n);
    w.push_back({ glm::vec3(0.3f * n, bot - 1.0f, -0.85f), glm::vec3(0.3f * n + 8.0f, bot, 0.85f) });
    return w;
}
struct WalkStats { int air = 0, ticks = 0; float max_dv = 0.0f, mean_v = 0.0f; float feet_end = 0.0f; };
// Walks along x (dir +1 down, -1 up) at the stick's `amount` (+ sprint), the eye as drawn = position + eye
// offset - the step ease; the stats over the flight's middle.
WalkStats walk(const std::vector<collision::AABB>& w, float x0, float y0, float dir, float amount, bool sprint, float xa, float xb) {
    game::Player P;
    const float half = game::Player::kHalfExtents.y, dt = 1.0f / 120.0f;
    P.position = glm::vec3(x0, y0 + half + 0.01f, 0.0f);
    P.yaw = dir > 0.0f ? 1.5707963f : -1.5707963f;
    for (int i = 0; i < 30; ++i) game::update_player(P, game::PlayerInput{}, w, dt);
    WalkStats st; float prev_eye = 0.0f, prev_v = 0.0f; int inside = 0; float sum_v = 0.0f;
    for (int i = 0; i < 120 * 20; ++i) {
        game::PlayerInput in; in.ay = amount; in.sprint = sprint;
        game::update_player(P, in, w, dt);
        const float eye = P.position.y + game::Player::kEyeOffsetStand - P.step_smooth_offset;
        const float x = P.position.x;
        if (x > xa && x < xb) {
            const float v = (eye - prev_eye) / dt;
            if (inside >= 2) { st.max_dv = std::max(st.max_dv, std::abs(v - prev_v)); sum_v += v; ++st.ticks; if (!P.on_ground) ++st.air; }
            ++inside; prev_v = v;
        }
        prev_eye = eye;
        if ((dir > 0.0f && x > xb + 2.0f) || (dir < 0.0f && x < xa - 2.0f)) break;
    }
    st.mean_v = st.ticks ? sum_v / float(st.ticks) : 0.0f;
    st.feet_end = P.position.y - half;
    return st;
}
}  // namespace

TEST_CASE("stairs: walking down a box flight never leaves the ground and the eye goes down evenly", "[stairs]") {
    const auto w = flight(40, 10.0f);
    for (int pace = 0; pace < 3; ++pace) {
        const float amount = pace == 0 ? 0.45f : 1.0f; const bool sprint = pace == 2;
        const WalkStats s = walk(w, -3.0f, 10.0f, 1.0f, amount, sprint, 1.5f, 10.5f);
        INFO("pace " << pace << ": " << s.ticks << " ticks, " << s.air << " in the air, eye speed " << s.mean_v << " m/s, its largest change in a tick " << s.max_dv << " m/s");
        REQUIRE(s.ticks > 100);
        REQUIRE(s.air == 0);                         // (before: a fall off every tread - half the ticks in the air)
        REQUIRE(s.mean_v < -0.5f);
        REQUIRE(s.max_dv < 0.5f);                    // (before: a landing took 2 - 3 m/s off the eye's speed in one tick)
        REQUIRE(std::abs(s.feet_end - (10.0f - 0.19f * 40.0f)) < 0.01f);
    }
}

TEST_CASE("stairs: walking up a box flight the eye goes up evenly", "[stairs]") {
    const auto w = flight(40, 10.0f);
    for (int pace = 0; pace < 3; ++pace) {
        const float amount = pace == 0 ? 0.45f : 1.0f; const bool sprint = pace == 2;
        const WalkStats s = walk(w, 15.0f, 10.0f - 0.19f * 40.0f, -1.0f, amount, sprint, 1.5f, 10.5f);
        INFO("pace " << pace << ": " << s.ticks << " ticks, " << s.air << " in the air, eye speed " << s.mean_v << " m/s, its largest change in a tick " << s.max_dv << " m/s");
        REQUIRE(s.ticks > 100);
        REQUIRE(s.mean_v > 0.5f);
        REQUIRE(s.max_dv < 0.5f);                    // (the exponential decay: 1.9 m/s at each step)
        REQUIRE(std::abs(s.feet_end - 10.0f) < 0.01f);
    }
}

TEST_CASE("stairs: a jump is not eased, a ledge higher than a step is a fall", "[stairs]") {
    // a 1 m drop: walking off it he falls (no snap), and the ease stays out of it
    std::vector<collision::AABB> w = { { glm::vec3(-6, 0, -2), glm::vec3(0, 1, 2) }, { glm::vec3(0, -1, -2), glm::vec3(8, 0, 2) } };
    game::Player P; const float dt = 1.0f / 120.0f;
    P.position = glm::vec3(-2.0f, 1.0f + 0.91f, 0.0f); P.yaw = 1.5707963f;
    for (int i = 0; i < 30; ++i) game::update_player(P, game::PlayerInput{}, w, dt);
    bool fell = false;
    for (int i = 0; i < 240; ++i) {
        game::PlayerInput in; in.ay = 1.0f;
        game::update_player(P, in, w, dt);
        if (!P.on_ground) fell = true;
        REQUIRE(std::abs(P.step_smooth_offset) < 0.02f);
    }
    REQUIRE(fell);
    REQUIRE(std::abs(P.position.y - 0.9f) < 0.02f);
}

TEST_CASE("overlapping floors do not pump the camera spring", "[stairs]") {
    using namespace game::step_ease;
    for (float dt : {1.f/30, 1.f/60, 1.f/120}) {
        State spring;
        float previous = 0.f;
        for (int i = 0; i < 2 / dt; ++i) {
            // The rock stays 32 cm above the provisional terrain or box.
            const float floor = .32f;
            spring = resolved_step(spring, floor - previous, dt);
            previous = floor;
            CHECK(spring.off >= 0.f);
            CHECK(spring.off <= .32f);
        }
        REQUIRE(std::abs(spring.off) < 1e-4f);
        spring = resolved_step(spring, -.32f, dt);
        CHECK(spring.off < -.28f);
        for (int i = 0; i < 2 / dt; ++i) spring = resolved_step(spring, 0.f, dt);
        CHECK(std::abs(spring.off) < 1e-4f);
    }
}

TEST_CASE("walk across a rock over a box floor without repeated visual steps", "[stairs]") {
    tricol::Mesh rock;
    rock.add({0,.32f,-1}, {0,.32f,1}, {8,.32f,1});
    rock.add({0,.32f,-1}, {8,.32f,1}, {8,.32f,-1});
    rock.build();
    const std::vector<const tricol::Mesh*> meshes{&rock};
    const std::vector<collision::AABB> boxes{{{-10,-1,-2}, {15,0,2}}};
    game::Player p;
    constexpr float half = game::Player::kHalfExtents.y, dt = 1.f/120;
    p.position = {-1, half, 0};
    p.yaw = 1.5707963f;
    p.on_ground = true;
    game::PlayerInput input;
    input.ay = 1;
    float eye = half;
    int overlap_ticks = 0;
    for (int i = 0; i < 1200 && p.position.x < 11; ++i) {
        const auto before = p;
        game::update_player(p, input, boxes, dt);
        const float feet = p.position.y - half;
        float top;
        if (tricol::step_floor(meshes, {}, p.position.x, p.position.z, feet+.45f, feet-.45f, .55f, top)) {
            if (feet < .05f) ++overlap_ticks;
            p.position.y = top + half;
            p.velocity.y = 0;
            p.on_ground = true;
            const auto ease = game::step_ease::resolved_step(
                {before.step_smooth_offset, before.step_smooth_vel}, p.position.y - before.position.y, dt);
            p.step_smooth_offset = ease.off;
            p.step_smooth_vel = ease.vel;
        }
        REQUIRE(p.on_ground);
        const float drawn = p.position.y - p.step_smooth_offset;
        REQUIRE(std::abs(drawn - eye) < .02f);
        if (p.position.x > 3 && p.position.x < 7) REQUIRE(std::abs(drawn - half - .32f) < .01f);
        eye = drawn;
    }
    REQUIRE(overlap_ticks > 30);
    REQUIRE(p.position.x >= 11);
    REQUIRE(std::abs(eye - half) < .01f);
}

TEST_CASE("Traversal separates hard impacts, single steps and sustained climbs", "[traversal]") {
    using game::Traverse;
    game::Traversal t;
    constexpr float dt = 1.f/120;
    t.finish(true, .32f, .03f, 0, dt);
    CHECK(t.pose().move == Traverse::Step);
    CHECK(t.climb == 0.f);
    for (int i=0; i<60; ++i) t.finish(true,.025f,.02f,0,dt);
    CHECK(t.pose().move == Traverse::Climb);
    for (int i=0; i<60; ++i) {
        t.begin(false,true,4,false,dt);
        t.finish(true,-.02f,.02f,0,dt);
    }
    CHECK(t.pose().move == Traverse::None);
    for (int i=0; i<10; ++i) t.finish(false,-.1f,.02f,-12,dt);
    t.finish(true,0,0,-12,dt);
    CHECK_FALSE(t.bracing());
    for (int i=0; i<33; ++i) t.finish(false,-.1f,.02f,-13,dt);
    t.finish(true,0,0,-13,dt);
    CHECK_FALSE(t.bracing());      // (3.3 m: taken in the knees)
    for (int i=0; i<48; ++i) t.finish(false,-.1f,.02f,-13,dt);
    CHECK(t.pose().move == Traverse::Fall);
    t.finish(true,0,0,-13,dt);
    CHECK(t.bracing());
    CHECK(t.pose().move == Traverse::Recover);
    for (int i=0; i<200; ++i) t.begin(false,true,0,false,dt);
    CHECK(t.pose().move == Traverse::None);
}

TEST_CASE("Running jumps over a rock only brace for a drop below takeoff", "[traversal]") {
    float gravity = 34.1f, lower = .55f;
    bool twice = true, hard = false;
    std::vector<tricol::Round> rocks;
    SECTION("sprint double jump to a lower trail") {}
    SECTION("double jump back to level ground at controller gravity") { gravity = 25.f; lower = 0.f; }
    SECTION("one foot clips the rounded shoulder on landing") {
        gravity = 25.f;
        rocks.push_back({{.55f,-1,-8.95f}, {.55f,-.12f,-8.95f}, .62f});
    }
    SECTION("single jump down a bank") { twice = false; lower = 1.65f; }
    SECTION("double jump off a cliff") { lower = 5.2f; hard = true; }
    const std::vector<collision::AABB> world{
        {{-2,-1,-.65f},{2,0,3}},
        {{-2,-1,-2.05f},{2,.48f,-1.55f}},
        {{-2,-6,-20},{2,-lower,-.65f}}
    };
    for (float dt : {1.f/60, 1.f/120, 1.f/240}) {
        CAPTURE(dt, gravity, lower);
        game::Player p;
        p.position = {0,game::Player::kHalfExtents.y,0};
        p.velocity.z = -game::kPlayerMove.max_walk_speed * game::kSprintMult;
        p.on_ground = true;
        game::PlayerInput in{};
        in.gravity = gravity;
        in.sprint = true;
        in.ay = 1;
        bool boosted = false, fell = false, planned = false;
        float surface = -lower;
        for (int i=0; i*dt<2.f; ++i) {
            const auto before = p.position;
            const float vy = p.velocity.y;
            const bool boost = twice && !boosted && i > 1 && vy <= 0;
            // A third press during the fall has no impulse and cannot cancel it.
            in.jump = i == 0 || boost || (boosted && before.y < game::Player::kHalfExtents.y - 2.5f);
            game::update_player(p, in, world, dt);
            if (boost) { REQUIRE(p.velocity.y > 0); boosted = true; }
            const float feet = p.position.y - game::Player::kHalfExtents.y;
            if (!rocks.empty() && p.velocity.y <= .5f &&
                tricol::step_floor({}, rocks, p.position.x, p.position.z, feet+.45f, feet-.06f, .55f, surface)) {
                p.position.y = surface + game::Player::kHalfExtents.y;
                p.velocity.y = 0;
                p.on_ground = true;
            }
            const auto d = p.position - before;
            p.traversal.finish(p.on_ground, d.y, glm::length(glm::vec2(d.x,d.z)), vy, dt);
            fell |= p.traversal.pose().move == game::Traverse::Fall;
            if (p.on_ground) break;
            planned |= p.traversal.allow_landing_plan();
        }
        REQUIRE(p.on_ground);
        REQUIRE(p.position.z < -2.35f);
        if (!rocks.empty()) REQUIRE(surface > 0);
        REQUIRE(std::abs(p.position.y - game::Player::kHalfExtents.y - surface) < .01f);
        REQUIRE(boosted == twice);
        CHECK(fell == hard);
        CHECK(planned == hard);
        CHECK(p.traversal.allow_landing_plan());
        CHECK(p.traversal.bracing() == hard);
        CHECK((p.traversal.pose().move == game::Traverse::Recover) == hard);
    }
}

TEST_CASE("Running slide carries momentum, respects walls and requires a fresh press", "[traversal]") {
    std::vector<collision::AABB> world{{{-10,-1,-50},{10,0,10}}};
    game::Player p;
    p.position = {0,game::Player::kHalfExtents.y,0};
    p.yaw = 0;
    game::PlayerInput in{};
    in.ay = 1;
    auto tick = [&]{ game::update_player(p,in,world,1.f/120); };
    for (int i=0; i<100; ++i) tick();
    REQUIRE(p.on_ground);
    REQUIRE(p.velocity.z < -3.45f);
    in.crawl = true;
    tick();
    REQUIRE(p.traversal.slide > 0);
    const float speed = -p.velocity.z;
    SECTION("holding crouch") {
        for (int i=0; i<30; ++i) tick();
        CHECK(-p.velocity.z < speed);
        CHECK(-p.velocity.z > 1.f);
        for (int i=0; i<120; ++i) tick();
        CHECK(p.traversal.slide == 0);
        game::Traversal t = p.traversal;
        t.begin(true,true,6,false,.01f);
        CHECK(t.slide == 0);
    }
    SECTION("jump") {
        in.jump = true;
        tick();
        CHECK(p.traversal.slide == 0);
        CHECK(p.velocity.y > 0);
    }
    SECTION("wall") {
        const float wall = p.position.z - 1.f;
        world.push_back({{-10,0,wall-1},{10,4,wall}});
        in.crawl = false;
        for (int i=0; i<50; ++i) tick();
        CHECK(p.position.z > wall);
        CHECK(p.traversal.slide == 0);
    }
}

TEST_CASE("A running stride filters ripples before committing to a scramble", "[traversal]") {
    for (int hz : {60,120,240}) {
        const float dt = 1.f/hz;
        const float dx = 4.f*dt;
        for (int degrees : {40,46}) {
            game::Traversal t;
            int entries=0;
            bool climbing=false;
            for (int i=0;i<5*hz;++i) {
                const float slope = std::tan(degrees*.017453293f) + .18f*std::sin(i*dx*1.6f);
                t.begin(false,true,4,false,dt);
                t.finish(true,dx*slope,dx,0.f,dt);
                const bool now = t.pose().move==game::Traverse::Climb;
                if (now && !climbing) ++entries;
                climbing=now;
            }
            CAPTURE(hz,degrees);
            CHECK(entries==(degrees==46 ? 1 : 0));
            CHECK(climbing==(degrees==46));
            for (int i=0;i<hz/3;++i) t.finish(true,0.f,dx,0.f,dt);
            CHECK(t.pose().move==game::Traverse::None);
        }
    }
}

TEST_CASE("A hill costs pace gradually, whatever the frame rate", "[traversal]") {
    auto pace = [](float slope, int hz) {
        game::Traversal t;
        for (int i=0; i<3*hz; ++i) t.finish(true, 3.f/hz*slope, 3.f/hz, 0.f, 1.f/hz);
        return t.uphill_speed();
    };
    CHECK(pace(0.f,120) == 1.f);
    CHECK(pace(.15f,120) > .99f);                      // a gentle rise is run as the flat
    float last = 1.f;
    for (float s=.2f; s<1.5f; s+=.1f) { const float p = pace(s,120); CHECK(p <= last+1e-4f); last = p; }
    CHECK(pace(.70f,120) > .66f); CHECK(pace(.70f,120) < .85f);
    CHECK(last > .30f); CHECK(last < .36f);            // hands and feet: as slow as before
    CHECK(pace(-.9f,120) > .8f);
    CHECK(std::abs(pace(.6f,60) - pace(.6f,240)) < .01f);
    game::Traversal t;                                   // back on the flat it is over within a second
    for (int i=0; i<360; ++i) t.finish(true,.02f,.03f,0.f,1.f/120);
    for (int i=0; i<120; ++i) t.finish(true,0.f,.03f,0.f,1.f/120);
    CHECK(t.uphill_speed() > .99f);
}

TEST_CASE("Getting up: longer from higher, kept over a stone's edge, drawn between two ticks", "[traversal]") {
    constexpr float dt = 1.f/120;
    const auto land = [&](float height) {
        game::Traversal t;
        for (float h = 0; h < height; h += .1f) t.finish(false, -.1f, .02f, -13, dt);
        t.finish(true, 0, 0, -13, dt);
        return t;
    };
    auto low = land(4.6f), high = land(12.f);
    REQUIRE(low.bracing()); REQUIRE(high.bracing());
    CHECK(high.recovery > low.recovery + .3f);
    // a tenth of a second off the ground does not end it; a real fall does
    for (int i = 0; i < 10; ++i) low.finish(false, -.005f, .01f, -.5f, dt);
    CHECK(low.pose().move == game::Traverse::Recover);
    for (int i = 0; i < 10; ++i) low.finish(false, -.005f, .01f, -.5f, dt);
    CHECK(low.pose().move != game::Traverse::Recover);
    // between two ticks the pose lies between their poses
    for (int i = 0; i < 20; ++i) { high.begin(false, true, 0, false, dt); high.finish(true, 0, 0, 0, dt); }
    const auto a = high.pose(0.f), m = high.pose(.5f), b = high.pose(1.f);
    CHECK(a.phase < m.phase); CHECK(m.phase < b.phase);
    CHECK(std::abs(m.phase - .5f*(a.phase + b.phase)) < 1e-5f);
    CHECK(b.phase == high.pose().phase);
}

TEST_CASE("Crouching starts and ends softly", "[traversal]") {
    const std::vector<collision::AABB> world{{{-10,-1,-10},{10,0,10}}};
    game::Player p;
    p.position = {0,game::Player::kHalfExtents.y,0};
    game::PlayerInput in{};
    for (int i = 0; i < 10; ++i) game::update_player(p, in, world, 1.f/120);
    in.crawl = true;
    float was = p.crouch_factor, rate = 0, jump = 0;
    for (int i = 0; i < 120; ++i) {
        game::update_player(p, in, world, 1.f/120);
        const float v = (p.crouch_factor - was)*120;
        jump = std::max(jump, std::abs(v - rate));
        rate = v; was = p.crouch_factor;
    }
    CHECK(p.crouch_factor > .99f);
    CHECK(jump < 2.f);        // (1/s a tick; the first-order ease set off with 8)
}
