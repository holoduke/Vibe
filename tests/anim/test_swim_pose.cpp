// The swimming strokes (anim/swim_pose.h) as numbers, and on the game's skeleton (swim_layer.cpp). [.swimdump] prints a cycle.
#include "anim/character_animator.h"

#include <catch2/catch_test_macros.hpp>

#include <cstdio>
#include <string>
#include <vector>

using namespace vibe;
using anim::Role;
namespace sw = anim::swim;

namespace {
anim::AnimationSet* game_set() {
    static anim::AnimationSet set;
    static const std::string dir = std::string(VIBE_SOURCE_DIR) + "/assets/character/";
    static const bool ok = set.load((dir + "soldier.qanim").c_str(), nullptr, (dir + "player_motion.qanim").c_str());
    return ok ? &set : nullptr;
}
glm::vec3 at(const anim::CharacterAnimator& a, const anim::AnimationSet& s, Role r) { return glm::vec3(a.model()[size_t(s.runtime->rig()[r])][3]); }
glm::vec3 unit(glm::vec3 v) { return glm::normalize(v); }

struct Swimmer {
    anim::AnimationSet& set;
    anim::CharacterAnimator a;
    anim::CharacterAnimationInput in;
    explicit Swimmer(anim::AnimationSet& s) : set(s), a(s) {
        in.dt = 1.0f / 60.0f; in.held = anim::HeldItem::None; in.grounded = false; in.swimming = true; in.aiming = false; in.face_travel = true;
        in.eye_local = glm::vec3(0.0f, 1.66f, -0.11f); in.swim.surface = 1.54f; in.facing_yaw = 0.0f; in.lod = 0;
    }
    void step(float speed) { in.velocity = glm::vec3(0.0f, 0.0f, -speed); in.position += in.velocity * in.dt; a.update(in); }
};
}  // namespace

TEST_CASE("the strokes are closed and smooth, and no limb points along its own bend", "[swim]") {
    auto check = [](auto&& pose, float cycles, const char* what) {
        INFO(what);
        const int n = 480;
        sw::Pose last = pose(0.0f);
        float fastest = 0.0f;
        for (int i = 1; i <= n; ++i) {
            const float c = cycles * float(i) / float(n);
            INFO("at " << c);
            const sw::Pose p = pose(c);
            for (int s = 0; s < 2; ++s) {
                CHECK(glm::length(p.arm[s].end) < 1.03f);
                CHECK(glm::length(p.leg[s].end) < 1.02f);
                CHECK(glm::length(glm::cross(unit(p.arm[s].end), unit(p.arm[s].pole))) > 0.35f);
                CHECK(glm::length(glm::cross(unit(p.leg[s].end), unit(p.leg[s].pole))) > 0.35f);
                CHECK(glm::length(glm::cross(unit(p.arm[s].dir), unit(p.arm[s].flat))) > 0.35f);
                CHECK(glm::length(glm::cross(unit(p.leg[s].dir), unit(p.leg[s].flat))) > 0.35f);
                fastest = std::max({ fastest, glm::length(p.arm[s].end - last.arm[s].end) * float(n) / cycles, glm::length(p.leg[s].end - last.leg[s].end) * float(n) / cycles });
            }
            last = p;
        }
        CHECK(fastest < 9.0f);      // (lengths of the limb a cycle: nothing is thrown)
    };
    check([](float c) { return sw::crawl(c); }, 2.0f, "crawl");
    check([](float c) { return sw::breast(c, 0.0f); }, 1.0f, "breast");
    check([](float c) { return sw::breast(c, 1.0f); }, 1.0f, "under water");
    // the same after a cycle (the crawl's breath: after two)
    CHECK(glm::length(sw::crawl(0.0f).arm[1].end - sw::crawl(2.0f).arm[1].end) < 1e-3f);
    CHECK(std::abs(sw::crawl(0.0f).head_turn - sw::crawl(1.9999f).head_turn) < 0.01f);
    // one arm half a cycle behind the other
    CHECK(glm::length(sw::crawl(0.3f).arm[1].end - sw::crawl(0.8f).arm[0].end) < 1e-3f);
}

TEST_CASE("a hand goes in once a stroke", "[swim]") {
    int hands[3] = {};
    for (int i = 0; i < 1000; ++i) if (const sw::Beat b = sw::beat(0.01f * float(i) + 0.005f, 0.01f * float(i + 1) + 0.005f, 1.0f); b.hand >= 0) ++hands[b.hand];
    CHECK(hands[0] == 10); CHECK(hands[1] == 10); CHECK(hands[2] == 0);
}

TEST_CASE("the swimmer on the game's skeleton: in the water, moving smoothly from one stroke to the next", "[swim]") {
    anim::AnimationSet* set = game_set();
    REQUIRE(set);
    Swimmer w(*set);
    const anim::Rig& rig = set->runtime->rig();
    std::vector<glm::vec3> was;
    float fastest = 0.0f, bend = 0.0f;
    // (treading, the breast stroke, the crawl, back again)
    for (int i = 0; i < 60 * 24; ++i) {
        const float t = float(i) / 60.0f, speed = t < 4.0f ? 0.0f : t < 11.0f ? 1.6f : t < 18.0f ? 2.9f : 0.0f;
        w.in.velocity.z += 0.0f;
        const float now = -w.in.velocity.z;
        w.step(now + std::clamp(speed - now, -2.0f / 60.0f, 2.0f / 60.0f));
        INFO("at " << t << " s, " << w.a.debug().mode);
        REQUIRE(w.a.debug().invalid_poses == 0);
        std::vector<glm::vec3> p;
        for (Role r : { Role::Hips, Role::Head, Role::LeftForeArm, Role::RightForeArm, Role::LeftHand, Role::RightHand, Role::LeftFoot, Role::RightFoot, Role::LeftLeg, Role::RightLeg }) p.push_back(at(w.a, *set, r));
        if (i > 5) for (size_t k = 0; k < p.size(); ++k) { const float v = glm::length(p[k] - was[k]) * 60.0f; fastest = std::max(fastest, v); CHECK(v < 6.5f); }
        was = p;
        for (int s = 0; s < 2; ++s) {
            const int c = rig[s ? Role::RightHand : Role::LeftHand], b = rig[s ? Role::RightForeArm : Role::LeftForeArm];
            const glm::vec3 fore = unit(glm::vec3(w.a.model()[size_t(c)][3] - w.a.model()[size_t(b)][3])), hand = unit(glm::mat3(w.a.model()[size_t(c)]) * set->hand[s].a0);
            bend = std::max(bend, glm::degrees(std::acos(std::clamp(glm::dot(fore, hand), -1.0f, 1.0f))));
        }
        const glm::vec3 head = p[1], hips = p[0];
        if (t > 2.0f && t < 4.0f) { CHECK(head.y > w.in.swim.surface - 0.12f); CHECK(hips.y < w.in.swim.surface - 0.45f); }
        if (t > 6.0f && t < 18.0f) { CHECK(head.y < w.in.swim.surface + 0.30f); CHECK(head.y > w.in.swim.surface - 0.25f); CHECK(hips.y > w.in.swim.surface - 0.40f); CHECK(hips.y < w.in.swim.surface); }
        if (t > 13.5f && t < 18.0f) for (size_t k : { size_t(6), size_t(7) }) CHECK(p[k].y < w.in.swim.surface + 0.10f);
    }
    std::printf("[swim] fastest joint %.2f m/s, the wrist at most %.0f degrees out of line\n", double(fastest), double(bend));
    CHECK(bend < 85.0f);
}

TEST_CASE("print the strokes", "[.swimdump]") {
    anim::AnimationSet* set = game_set();
    REQUIRE(set);
    for (float speed : { 0.0f, 1.6f, 2.9f }) {
        Swimmer w(*set);
        for (int i = 0; i < 240; ++i) w.step(speed);
        for (int i = 0; i < 120; ++i) {
            w.step(speed);
            if (i % 4) continue;
            std::printf("%.1f %5.2f", double(speed), double(w.a.swimming().cycle - std::floor(w.a.swimming().cycle)));
            for (Role r : { Role::Head, Role::Hips, Role::LeftHand, Role::RightHand, Role::RightForeArm, Role::LeftFoot, Role::RightFoot, Role::RightLeg }) {
                const glm::vec3 q = at(w.a, *set, r) - glm::vec3(0.0f, w.in.swim.surface, 0.0f);
                std::printf(" | %5.2f %5.2f %5.2f", double(q.x), double(q.y), double(-q.z));
            }
            std::printf("\n");
        }
    }
}

TEST_CASE("up over an edge: the hands on it, then the feet, and standing", "[swim]") {
    anim::AnimationSet* set = game_set();
    REQUIRE(set);
    Swimmer w(*set);
    for (int i = 0; i < 120; ++i) w.step(0.0f);
    // (as the controller carries him: 0.6 m over the water, 1.56 s - game/swim.h Out)
    const float rise = 0.6f + 1.54f;
    glm::vec3 last[4]{};
    for (int i = 0; i <= 94; ++i) {
        const float u = float(i) / 94.0f, up = sw::ease((u - 0.06f) / 0.72f), in = sw::ease((u - 0.40f) / 0.55f);
        const glm::vec3 edge(0.0f, rise * (1.0f - up), -0.45f + 0.85f * in);      // (model space goes with him)
        w.in.swim.climb = u; w.in.swim.surface = 1.54f - rise * up;
        for (int s = 0; s < 2; ++s) {
            w.in.swim.edge[s] = edge + glm::vec3(s ? 0.24f : -0.24f, 0.0f, -0.07f);
            w.in.swim.stand[s] = edge + glm::vec3(s ? 0.10f : -0.10f, 0.10f, s ? -0.27f : -0.34f);
        }
        w.step(0.0f);
        INFO("at " << u);
        const glm::vec3 now[4] = { at(w.a, *set, Role::LeftHand), at(w.a, *set, Role::RightHand), at(w.a, *set, Role::LeftFoot), at(w.a, *set, Role::RightFoot) };
        if (i > 1) for (int k = 0; k < 4; ++k) CHECK(glm::length(now[k] - last[k]) * 60.0f < 8.0f);
        if (u > 0.33f && u < 0.50f) for (int k = 0; k < 2; ++k) CHECK(glm::length(now[k] - w.in.swim.edge[k]) < 0.24f);      // (the wrist, a palm from the edge)
        for (int k = 0; k < 4; ++k) last[k] = now[k];
    }
    for (int s = 0; s < 2; ++s) CHECK(glm::length(last[2 + s] - w.in.swim.stand[s]) < 0.06f);
}
