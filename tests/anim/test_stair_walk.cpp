// The player on a stair nobody measured (anim/stair_walk.h): it is found under his way, every tread gets a foot at a walk, two are taken
// at a run, and the drawn feet stand on them (footholds_layer.cpp). Not on a hill, a kerb or rubble.
#include "anim/character_animator.h"
#include "anim/stair_walk.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <cstdio>
#include <functional>
#include <set>
#include <string>
#include <vector>

using namespace vibe;

namespace {
const anim::AnimationSet* game_set() {
    static anim::AnimationSet set;
    static const std::string dir = std::string(VIBE_SOURCE_DIR) + "/assets/character/";
    static const bool ok = set.load((dir + "soldier.qanim").c_str(), nullptr, (dir + "player_motion.qanim").c_str());
    return ok ? &set : nullptr;
}
using Height = std::function<float(float, float)>;
float ground_fn(void* u, float x, float z) { return (*static_cast<Height*>(u))(x, z); }

// A flight along -z from z = -4: `n` treads.
struct Stair {
    float run = .30f, rise = .17f; int n = 40; float turn = 0.f;      // (turn: it lies across his way by this much, rad)
    float along(float x, float z) const { return -(z + 4.f) * std::cos(turn) + x * std::sin(turn); }
    int   tread(float x, float z) const { return std::clamp(int(std::floor(along(x, z) / run)) + 1, 0, n); }
    float at(float x, float z) const { return rise * float(tread(x, z)); }
    // (as the game's lookup: from where one stands nothing over 45 cm higher is seen, but the ground under it)
    float seen(float x, float z, float y) const { const float h = at(x, z); return h > y + .45f ? 0.f : h; }
    float slope(float x, float z) const { return rise * std::clamp(along(x, z) / run + .5f, 0.f, float(n)); }
};
struct Seen { int stands = 0, on_edge = 0, touched = 0; float off = 0, slide = 0, knee = 0, knee_at = 0, fast = 0, sunk = 0, wait = 0; bool ever = false; int most = 0; int with = 0, against = 0; };

// Over it at `speed`: up (-z) or down (+z), from standing still; `aids` false: the ordinary walk.
Seen walk(const Stair& st, float speed, bool down, bool aids, float stop_at = 1e9f) {
    constexpr float dt = 1.f / 60.f;
    const auto& set = *game_set();
    anim::CharacterAnimator a(set);
    const auto& rig = set.runtime->rig();
    using R = anim::Role;
    const int knee[2] = {rig[R::LeftLeg], rig[R::RightLeg]}, toe[2] = {rig[R::LeftToe], rig[R::RightToe]};
    Height ground = [&](float x, float z) { return st.at(x, z); };
    anim::StairWalk sw;
    const float sign = down ? 1.f : -1.f, end = down ? -.5f : -4.f - st.run * float(st.n) - 2.5f;
    glm::vec3 pos(0.f, 0.f, down ? -4.f - st.run * float(st.n) - 2.5f : 0.f);
    pos.y = st.slope(pos.x, pos.z);
    float v = 0.f;
    Seen o;
    glm::vec3 was[2]{}; glm::quat kq[2]{}; bool locked[2] = {false, false}; glm::vec3 lock[2]{};
    std::set<int> touched;
    static const bool print = std::getenv("HOLDS_PRINT") != nullptr;
    for (int i = 0; i < 60 * 40; ++i) {
        const float gone = -4.f - pos.z;
        const float wish = i < 30 || (stop_at < 1e8f && gone > stop_at) ? 0.f : speed * (aids ? sw.pace(speed) : 1.f);
        v += std::clamp(wish - v, -12.f * dt, 9.f * dt);
        pos.z += sign * v * dt; pos.y = st.slope(pos.x, pos.z);
        anim::CharacterAnimationInput in;
        in.dt = dt; in.position = pos; in.facing_yaw = down ? 3.14159265f : 0.f;
        in.velocity = {0.f, 0.f, sign * v}; in.desired_velocity = {0.f, 0.f, sign * wish};
        in.held = anim::HeldItem::None; in.aiming = false; in.lod = 0;
        in.ground_height = ground_fn; in.ground_user = &ground;
        if (aids) in.footholds = sw.update({ dt, pos, {0.f, sign * v}, {0.f, sign}, wish > 0.f ? speed : 0.f }, [&](float x, float z, float y) { return st.seen(x, z, y); });
        if (print && aids && in.footholds.n && !o.ever) { std::printf("BEGIN at z %.2f v %.2f u %.2f:", double(pos.z), double(v), double(in.footholds.u)); for (int k = 0; k < in.footholds.n; ++k) std::printf(" (%.2f %.2f)", double(in.footholds.at[k].z), double(in.footholds.at[k].y)); std::printf("\n"); }
        a.update(in);
        o.ever |= in.footholds.n > 0; o.most = std::max(o.most, sw.treads_a_step());
        const float cy = std::cos(in.facing_yaw), sy = std::sin(in.facing_yaw);
        const auto to_world = [&](glm::vec3 m) { return pos + glm::vec3(cy * m.x - sy * m.z, m.y, sy * m.x + cy * m.z); };
        const auto m = a.model(); const auto pose = a.local();
        // (the right hand ahead with the left foot, and the other way round)
        if (in.footholds.n && in.footholds.u > 1.f) {
            const float feet = m[size_t(toe[0])][3].z - m[size_t(toe[1])][3].z, hands = m[size_t(rig[R::RightHand])][3].z - m[size_t(rig[R::LeftHand])][3].z;
            if (std::abs(feet) > .12f) ++(feet * hands > 0.f ? o.with : o.against);
        }
        for (int h = 0; h < 2; ++h) {
            const glm::vec3 b = to_world(glm::vec3(m[size_t(toe[h])][3]));
            const glm::quat q = pose[size_t(knee[h])].r;
            if (i > 32) {
                const float r = 2.f * std::acos(std::min(1.f, std::abs(glm::dot(kq[h], q)))) / dt;
                if (r > o.knee) { o.knee = r; o.knee_at = pos.z; }
                o.fast = std::max(o.fast, glm::length(b - was[h]) / dt);
            }
            const float l = st.along(b.x, b.z), in_tread = l - st.run * std::floor(l / st.run);
            const bool on_stair = l > 0.f && l < st.run * float(st.n) - .05f;
            const bool stands = a.debug().locked[h];
            if (stands && on_stair && v > .4f) {
                ++o.stands;
                touched.insert(st.tread(b.x, b.z));
                if (in_tread < .05f || in_tread > st.run - .02f) ++o.on_edge;
                if (print && aids && std::abs(b.y - .03f - st.at(b.x, b.z)) > .1f) std::printf("OFF foot %d at z %.3f y %.3f tread %.3f, body %.2f u %.2f n %d\n", h, double(b.z), double(b.y), double(st.at(b.x, b.z)), double(pos.z), double(in.footholds.u), in.footholds.n);
                o.off = std::max(o.off, std::abs(b.y - .03f - st.at(b.x, b.z)));
                o.sunk = std::max(o.sunk, st.at(b.x, b.z) - b.y + .02f);
                if (locked[h]) o.slide = std::max(o.slide, glm::length(glm::vec2(b.x - lock[h].x, b.z - lock[h].z))); else lock[h] = b;
            }
            locked[h] = stands && on_stair;
            was[h] = b; kq[h] = q;
        }
        if (print && aids) std::printf("z %.2f v %.2f u %.2f n %d m %d | L %.2f %.2f %d | R %.2f %.2f %d\n", double(pos.z), double(v), double(in.footholds.u), in.footholds.n, sw.treads_a_step(),
                                       double(to_world(glm::vec3(m[size_t(toe[0])][3])).z), double(to_world(glm::vec3(m[size_t(toe[0])][3])).y), int(a.debug().locked[0]),
                                       double(to_world(glm::vec3(m[size_t(toe[1])][3])).z), double(to_world(glm::vec3(m[size_t(toe[1])][3])).y), int(a.debug().locked[1]));
        if (sign * (pos.z - end) > 0.f) break;
        if (stop_at < 1e8f && gone > stop_at && v < .01f) { o.wait += dt; if (o.wait > 1.f) break; }
    }
    o.touched = int(touched.size());
    return o;
}
void tell(const char* what, const Seen& s) {
    std::printf("[stair] %-26s treads touched %d, %d a step; off %.3f sunk %.3f slides %.3f, on an edge %d of %d; knees %.1f rad/s at %.2f, foot %.1f m/s; arms with %d against %d\n", what, s.touched, s.most, double(s.off), double(s.sunk),
                double(s.slide), s.on_edge, s.stands, double(s.knee), double(s.knee_at), double(s.fast), s.with, s.against);
}
}  // namespace

TEST_CASE("a stair is found under his way; a hill, a kerb, a wall and rubble are none", "[anim][stair_walk]") {
    using SW = anim::StairWalk;
    const glm::vec2 way(0.f, -1.f);
    for (const float run : {.24f, .30f, .35f, .45f}) for (const float rise : {.12f, .17f, .20f, -.17f, -.20f}) {
        const auto g = [&](float, float z, float) { return rise * std::clamp(std::floor((-z - .6f) / run) + 1.f, 0.f, 9.f); };
        const auto f = SW::find({0, 0, 0}, way, g);
        INFO("run " << run << " rise " << rise << ": " << f.any << " at " << f.d << " rise " << f.rise << " run " << f.run);
        CHECK(f.any); CHECK(std::abs(f.d - .6f) < .06f); CHECK(std::abs(f.run - run) < .06f); CHECK(std::abs(f.rise - rise) < .02f);
    }
    CHECK(!SW::find({0, 0, 0}, way, [](float, float z, float) { return -z * .7f; }).any);                                      // (35 degrees)
    CHECK(!SW::find({0, 0, 0}, way, [](float, float z, float) { return -z > .5f ? .15f : 0.f; }).any);                         // (a kerb)
    CHECK(!SW::find({0, 0, 0}, way, [](float, float z, float) { return -z > .5f && -z < .9f ? .15f : 0.f; }).any);             // (up it and down again)
    CHECK(!SW::find({0, 0, 0}, way, [](float, float z, float) { return -z > .5f ? 2.f : 0.f; }).any);
    CHECK(!SW::find({0, 0, 0}, way, [](float, float z, float) { return -z > 1.f ? .31f : -z > .5f ? .12f : 0.f; }).any);       // (rubble)
}

TEST_CASE("the player's feet on a stair: a tread each at a walk, two at a run, and they stay where they stand", "[anim][stair_walk][treads]") {
    REQUIRE(game_set());
    struct Go { const char* name; float speed; int treads; };
    for (const Go g : { Go{"walk", 1.8f, 1}, Go{"run", 4.f, 2}, Go{"sprint", 6.8f, 2} }) for (const bool down : {false, true}) {
        const Stair st;
        const std::string n = std::string(g.name) + (down ? " down" : " up");
        tell((n + ", before").c_str(), walk(st, g.speed, down, false));
        const Seen s = walk(st, g.speed, down, true);
        tell(n.c_str(), s);
        CHECK(s.ever); CHECK(s.most == g.treads);
        CHECK(s.stands > 60 / g.treads);
        if (g.treads == 1) CHECK(s.touched >= st.n - 1);
        CHECK(s.with > 8 * s.against);
        CHECK(s.off < .045f); CHECK(s.slide < .04f); CHECK(s.on_edge == 0);
        CHECK(s.knee < (g.treads == 1 ? 24.f : 36.f));
    }
}

TEST_CASE("stopping on a stair lets go of it; a stair that lies askew is walked too", "[anim][stair_walk][treads]") {
    REQUIRE(game_set());
    const Seen stop = walk(Stair{}, 1.8f, false, true, 1.6f);
    tell("stops half way", stop);
    CHECK(stop.ever); CHECK(stop.knee < 24.f); CHECK(stop.wait > .9f);
    Stair askew; askew.turn = .5f; askew.run = .35f;
    const Seen s = walk(askew, 1.8f, false, true);
    tell("askew by 29 degrees", s);
    CHECK(s.ever); CHECK(s.off < .05f); CHECK(s.knee < 26.f);
}
