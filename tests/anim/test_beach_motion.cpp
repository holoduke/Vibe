// THE BEACH'S GAMES AND THEIR CLIPS (npc/beach_life.h, assets/character/beach_motion.qanim): beach_paths.inl - where a
// player's root goes and where his hands meet the ball - is written from the cooked clips here (VIBE_WRITE_BEACH_PATHS=1,
// after every new cook) and held against them ever after.
#include "anim/character_animator.h"
#include "npc/beach_life.h"

#include <catch2/catch_test_macros.hpp>

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

using namespace vibe;
namespace bl = vibe::npc::beachlife;

namespace {
const anim::AnimationSet* packed() {
    static anim::AnimationSet set;
    static const std::string dir = std::string(VIBE_SOURCE_DIR) + "/assets/character/";
    static const bool ok = set.load((dir + "soldier.qanim").c_str(), nullptr, (dir + "player_motion.qanim").c_str());
    return ok ? &set : nullptr;
}
struct Pose { glm::vec3 path, wrist[2], elbow[2], hips; float low; };
// The player at time t of a clip in his base's frame: (right, up, forward).
Pose at(const anim::AnimationSet& set, const char* name, float t) {
    const anim::IAnimationRuntime& rt = *set.runtime;
    static auto ctx = rt.create_context(1);
    const anim::ClipId id = rt.find_clip(name);
    std::vector<anim::Transform> p(size_t(rt.skeleton().size()));
    std::vector<glm::mat4> m(p.size());
    rt.sample(*ctx, 0, id, t, p);
    p[0] = rt.root_motion(*ctx, id, 0.0f, t);
    rt.local_to_model(*ctx, p, m);
    auto j = [&](anim::Role r) { const glm::vec3 q(m[size_t(rt.rig()[r])][3]); return glm::vec3(q.x, q.y, -q.z); };
    Pose o;
    const glm::vec3 f = p[0].r * glm::vec3(0.0f, 0.0f, -1.0f);
    o.path = glm::vec3(p[0].t.x, -p[0].t.z, std::atan2(f.x, -f.z));
    o.wrist[0] = j(anim::Role::LeftHand); o.wrist[1] = j(anim::Role::RightHand);
    o.elbow[0] = j(anim::Role::LeftForeArm); o.elbow[1] = j(anim::Role::RightForeArm);
    o.hips = j(anim::Role::Hips);
    o.low = std::min(j(anim::Role::LeftToe).y, j(anim::Role::RightToe).y);
    return o;
}
const char* const kClip[3] = { "kimodo_beach_hit", "kimodo_beach_set", "kimodo_beach_disc" };
// The ball's middle while it is played: on the forearms' ends, over both hands, before the open right hand.
glm::vec3 ball_at(const Pose& p, int k) {
    const glm::vec3 mid = 0.5f * (p.wrist[0] + p.wrist[1]);
    if (k == 0) return mid + glm::vec3(0.0f, 0.13f, 0.03f);
    if (k == 1) return mid + glm::vec3(0.0f, 0.20f, 0.05f);
    return p.wrist[1] + glm::normalize(p.wrist[1] - p.elbow[1]) * 0.12f + glm::vec3(0.0f, 0.0f, 0.10f);
}
}  // namespace

TEST_CASE("the beach games' paths and touches are the cooked clips' own", "[beach][beachlife]") {
    const anim::AnimationSet* set = packed();
    REQUIRE(set);
    for (const char* n : kClip) { REQUIRE(set->runtime->find_clip(n) >= 0); CHECK(std::abs(set->runtime->clip(set->runtime->find_clip(n)).duration - bl::kLoop) < 0.05f); }
    auto best = [&](const char* n, float a, float b, auto score) {
        float t = a, s = -1e9f;
        for (float x = a; x <= b; x += 1.0f / 60.0f) if (const float v = score(at(*set, n, x), x); v > s) { s = v; t = x; }
        return t;
    };
    const float hit = best(kClip[0], 3.0f, 3.8f, [](const Pose& p, float) { return p.wrist[1].y; });
    const float setT = best(kClip[1], 1.6f, 2.3f, [](const Pose& p, float) { return std::min(p.wrist[0].y, p.wrist[1].y); });
    const float thr = best(kClip[2], 0.6f, 1.6f, [](const Pose& p, float) { return p.wrist[1].z - p.path.y; });
    const float cat = best(kClip[2], 6.0f, 7.4f, [](const Pose& p, float) { return p.wrist[1].z - p.path.y; });
    if (std::getenv("VIBE_WRITE_BEACH_PATHS")) {       // write src/npc/beach_paths.inl from the cooked clips
        FILE* f = std::fopen(VIBE_SOURCE_DIR "/src/npc/beach_paths.inl", "wb");
        REQUIRE(f);
        std::fprintf(f, "// Written from the cooked clips (tests/anim/test_beach_motion.cpp, VIBE_WRITE_BEACH_PATHS=1): not by hand.\nconstexpr int kPathN = %d;\nconstexpr float kPath[3][kPathN][3] = {\n", bl::kPathN);
        for (const char* n : kClip) {
            std::fprintf(f, "  {");
            for (int i = 0; i < bl::kPathN; ++i) {
                const glm::vec3 p = at(*set, n, bl::kLoop * float(i) / float(bl::kPathN)).path;
                std::fprintf(f, "%s{%.3ff,%.3ff,%.3ff},", i % 6 == 0 ? "\n   " : "", double(p.x), double(p.y), double(p.z));
            }
            std::fprintf(f, "},\n");
        }
        const float T[3] = { 0.5f, setT, hit };
        std::fprintf(f, "};\n// The ball's touches: when in the clip, and where (right, up, forward of the player's base).\nconstexpr float kTouchT[3] = { %.3ff, %.3ff, %.3ff };\nconstexpr glm::vec3 kTouch[3] = {", double(T[0]), double(T[1]), double(T[2]));
        for (int k = 0; k < 3; ++k) {
            const glm::vec3 b = ball_at(at(*set, kClip[k == 1 ? 1 : 0], T[k]), k);
            std::fprintf(f, " glm::vec3(%.3ff, %.3ff, %.3ff),", double(b.x), double(b.y), double(b.z));
        }
        std::fprintf(f, " };\n// The disc leaves the hand, and is taken.\nconstexpr float kThrowT = %.3ff, kCatchT = %.3ff;\n", double(thr), double(cat));
        const Pose o = at(*set, kClip[2], thr), c = at(*set, kClip[2], cat);
        for (int i = 0; i < 2; ++i) {
            const Pose& p = i ? c : o;
            const glm::vec3 d = p.wrist[1] + glm::normalize(p.wrist[1] - p.elbow[1]) * 0.22f;
            std::fprintf(f, "constexpr glm::vec3 %s{ %.3ff, %.3ff, %.3ff };\n", i ? "kDiscIn" : "kDiscOut", double(d.x), double(d.y), double(d.z));
        }
        std::fclose(f);
        SUCCEED("written: build again");
        return;
    }
    for (int s = 0; s < 3; ++s)
        for (float t = 0.0f; t < bl::kLoop; t += 0.037f) {
            const glm::vec3 a = at(*set, kClip[s], t).path, b = bl::path(bl::kHit + s, t);
            INFO(kClip[s] << " at " << t);
            CHECK(glm::length(glm::vec2(a - b)) < 0.03f);
            CHECK(std::abs(std::remainder(a.z - b.z, 6.2831853f)) < 0.05f);
        }
    for (int k = 0; k < 3; ++k) {
        INFO("touch " << k);
        CHECK(glm::distance(ball_at(at(*set, kClip[k == 1 ? 1 : 0], bl::kTouchT[k]), k), bl::kTouch[k]) < 0.02f);
    }
    // the forearms together for a pass, both hands up for a set, over the net's height for the attack
    const Pose pass = at(*set, kClip[0], bl::kTouchT[0]), set_up = at(*set, kClip[1], bl::kTouchT[1]);
    CHECK(glm::distance(pass.wrist[0], pass.wrist[1]) < 0.30f);
    CHECK(glm::distance(set_up.wrist[0], set_up.wrist[1]) < 0.50f);
    CHECK(bl::kTouch[2].y > 2.2f);
    // the two moments the disc changes hands are the clip's reaches
    CHECK(std::abs(thr - bl::kThrowT) < 0.05f); CHECK(std::abs(cat - bl::kCatchT) < 0.05f);
}

TEST_CASE("the beach volleyball: from hand to hand without a jump, over the net, in the court, never on the ground", "[beach][beachlife]") {
    const float dt = 0.01f;
    int over = 0;
    glm::vec3 last = bl::ball(0.0f);
    for (float t = dt; t <= bl::kLoop + 1e-3f; t += dt) {
        const glm::vec3 p = bl::ball(npc::sports::phase(double(t * bl::kClockRate)));
        INFO("t " << t << " at " << p.x << " " << p.y << " " << p.z);
        CHECK(glm::distance(p, last) < 13.0f * dt);
        CHECK(p.y > 0.5f);
        CHECK(std::abs(p.x) < 4.0f); CHECK(std::abs(p.z) < 8.0f);
        if (p.z * last.z < 0.0f) { ++over; CHECK(p.y > bl::kNet + bl::kBall); }
        last = p;
    }
    CHECK(over == 2);
    // and the disc: caught before it is thrown again, in the air for a second or two
    CHECK(bl::kDiscFlight > 0.7f); CHECK(bl::kDiscFlight < 2.5f);
}

TEST_CASE("down on the sand and up again: the ways meet the stays", "[beach][beachlife]") {
    const anim::AnimationSet* set = packed();
    REQUIRE(set);
    auto dur = [&](const char* n) { REQUIRE(set->runtime->find_clip(n) >= 0); return set->runtime->clip(set->runtime->find_clip(n)).duration; };
    for (const char* n : { "kimodo_beach_ring_b", "kimodo_beach_ring_c", "kimodo_beach_ring_d", "kimodo_beach_castle_b", "kimodo_beach_splash_a",
                           "kimodo_beach_splash_b", "kimodo_beach_splash_c", "kimodo_beach_cream" }) CHECK(dur(n) > 7.5f);
    struct Way { const char *down, *stay, *up; float hips; };
    for (const Way& w : { Way{ "kimodo_beach_ring_down", "kimodo_beach_ring_a", "kimodo_beach_ring_up", 0.30f }, Way{ "kimodo_beach_castle_down", "kimodo_beach_castle_a", "kimodo_beach_castle_up", 0.62f } }) {
        INFO(w.down);
        CHECK(std::abs(dur(w.down) - bl::kDown) < 0.1f); CHECK(std::abs(dur(w.up) - bl::kUp) < 0.1f);
        const Pose a = at(*set, w.down, dur(w.down)), b = at(*set, w.stay, 0.0f), c = at(*set, w.up, 0.0f), d = at(*set, w.up, dur(w.up));
        CHECK(b.hips.y < w.hips);
        CHECK(std::abs(a.hips.y - b.hips.y) < 0.08f); CHECK(std::abs(c.hips.y - b.hips.y) < 0.08f);
        CHECK(d.hips.y > 0.80f);
    }
}
