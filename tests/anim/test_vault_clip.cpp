// The vault's clip against the vault's path (game/vault.h). [.dump] prints the clip's joints.
#include "anim/character_animator.h"
#include "game/vault.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

using namespace vibe;

TEST_CASE("dump a clip's joints", "[.dump]") {
    const char* file = std::getenv("DUMP_FILE"), *clip = std::getenv("DUMP_CLIP");
    REQUIRE(file);
    anim::AnimAsset a;
    REQUIRE(a.load(file));
    auto rt = anim::create_runtime(a);
    REQUIRE(rt);
    if (!clip) { for (int i = 0; i < rt->num_clips(); ++i) std::printf("%s %.2f\n", rt->clip(i).name.c_str(), double(rt->clip(i).duration)); return; }
    const anim::ClipId id = rt->find_clip(clip);
    REQUIRE(id >= 0);
    auto ctx = rt->create_context(1);
    std::vector<anim::Transform> p(size_t(rt->skeleton().size()));
    std::vector<glm::mat4> m(p.size());
    for (float t = 0.0f; t < rt->clip(id).duration; t += 1.0f / 30.0f) {
        rt->sample(*ctx, 0, id, t, p);
        p[0] = rt->root_motion(*ctx, id, 0.0f, t);
        rt->local_to_model(*ctx, p, m);
        std::printf("%.3f root %.2f %.2f %.2f yaw %.0f", double(t), double(p[0].t.x), double(p[0].t.y), double(-p[0].t.z), double(glm::degrees(std::atan2((p[0].r * glm::vec3(0, 0, -1)).x, -(p[0].r * glm::vec3(0, 0, -1)).z))));
        for (anim::Role r : { anim::Role::Hips, anim::Role::Head, anim::Role::LeftFoot, anim::Role::RightFoot, anim::Role::LeftHand, anim::Role::RightHand }) {
            const glm::vec3 q(m[size_t(rt->rig()[r])][3]);
            std::printf(" | %.2f %.2f %.2f", double(q.x), double(q.y), double(-q.z));
        }
        std::printf("\n");
    }
}

namespace {
const anim::AnimationSet* game_set() {
    static anim::AnimationSet set;
    static const std::string dir = std::string(VIBE_SOURCE_DIR) + "/assets/character/";
    static const bool ok = set.load((dir + "soldier.qanim").c_str(), nullptr, (dir + "player_motion.qanim").c_str());
    return ok ? &set : nullptr;
}
}  // namespace

TEST_CASE("the vault's clip is in the game's set, and its leap is where the path has it", "[vault][vaultclip]") {
    const anim::AnimationSet* set = game_set();
    REQUIRE(set);
    const anim::IAnimationRuntime& rt = *set->runtime;
    const anim::ClipId id = rt.find_clip("vault");
    REQUIRE(id >= 0);
    auto ctx = rt.create_context(1);
    std::vector<anim::Transform> p(size_t(rt.skeleton().size()));
    std::vector<glm::mat4> m(p.size());
    auto low_foot = [&](float t) {
        rt.sample(*ctx, 0, id, t, p);
        p[0] = anim::Transform{};
        rt.local_to_model(*ctx, p, m);
        return std::min(m[size_t(rt.rig()[anim::Role::LeftFoot])][3].y, m[size_t(rt.rig()[anim::Role::RightFoot])][3].y);
    };
    using V = game::VaultPlan;
    CHECK(low_foot(V::kClipCross) > 0.90f);                       // both feet over the top at the crossing
    CHECK(low_foot(V::kClipCross - V::kClipAir) < 0.30f);         // ... one on the ground where it takes off
    CHECK(low_foot(V::kClipCross + V::kClipAir) < 0.35f);         // ... and where it comes down
}

TEST_CASE("the takes over a rail and a fence are in the game's set, and go over the ground as the path says", "[vault][vaultclip][climb]") {
    const anim::AnimationSet* set = game_set();
    REQUIRE(set);
    const anim::IAnimationRuntime& rt = *set->runtime;
    auto ctx = rt.create_context(1);
    std::vector<anim::Transform> p(size_t(rt.skeleton().size()));
    std::vector<glm::mat4> m(p.size());
    for (int k = 0; k < game::kClimbKinds; ++k) {
        const game::ClimbTake& c = game::climb_take(game::ClimbKind(k));
        INFO(c.clip);
        const anim::ClipId id = rt.find_clip(c.clip);
        REQUIRE(id >= 0);
        CHECK(c.length <= rt.clip(id).duration + 1e-3f);
        auto joint = [&](anim::Role r, float t) {
            rt.sample(*ctx, 0, id, t, p);
            p[0] = rt.root_motion(*ctx, id, 0.0f, t);
            rt.local_to_model(*ctx, p, m);
            return glm::vec3(m[size_t(rt.rig()[r])][3]);
        };
        const float from = rt.root_motion(*ctx, id, 0.0f, 0.0f).t.z;
        for (float t = 0.0f; t <= c.length; t += 0.1f) {
            INFO("at " << t << " s");
            CHECK(std::abs((from - rt.root_motion(*ctx, id, 0.0f, t).t.z) - c.way(t)) < 0.03f);
            CHECK(joint(anim::Role::Hips, t).y > 0.70f);      // (never a squat on the way)
        }
        // each foot over the barrier when the path has it there: high enough, and on the other side of it after
        const struct { anim::Role foot; float at, down; } F[2] = { { anim::Role::RightFoot, c.over1, c.down1 }, { anim::Role::LeftFoot, c.over2, c.down2 } };
        for (const auto& f : F) {
            const glm::vec3 over = joint(f.foot, f.at), down = joint(f.foot, f.down + 0.05f);
            CHECK(std::abs(from - over.z - c.rail) < 0.16f);
            CHECK(over.y > c.high + 0.18f);
            CHECK(from - down.z > c.rail + 0.12f);
            CHECK(down.y < 0.25f);
        }
        // both hands by the top of it when he pushes off, the left one still when his legs are past it
        for (anim::Role h : { anim::Role::LeftHand, anim::Role::RightHand }) {
            const glm::vec3 hand = joint(h, c.off);
            CHECK(std::abs(from - hand.z - c.rail) < 0.25f);
            CHECK(std::abs(hand.y - c.high) < 0.25f);
        }
        CHECK(c.right > c.off); CHECK(c.right < c.over1); CHECK(c.leave > c.over2);
        // and no part of his legs in it, legs as thick as legs are: a barrier of 10 cm
        const anim::Role L[2][4] = { { anim::Role::LeftUpLeg, anim::Role::LeftLeg, anim::Role::LeftFoot, anim::Role::LeftToe }, { anim::Role::RightUpLeg, anim::Role::RightLeg, anim::Role::RightFoot, anim::Role::RightToe } };
        const float thick[4] = { 0.085f, 0.06f, 0.045f, 0.03f };
        float gap = 9.0f;
        for (float t = 0.0f; t <= c.length; t += 1.0f / 60.0f) for (const auto& leg : L) for (int i = 0; i < 3; ++i) {
            const glm::vec3 a = joint(leg[i], t), b = joint(leg[i + 1], t);
            for (int q = 0; q <= 8; ++q) {
                const float u = float(q) / 8.0f, dx = std::abs(from - glm::mix(a.z, b.z, u) - c.rail) - 0.05f, y = glm::mix(a.y, b.y, u) - c.high;
                gap = std::min(gap, (dx > 0.0f && y > 0.0f ? std::sqrt(dx * dx + y * y) : std::max(dx, y)) - glm::mix(thick[i], thick[i + 1], u));
            }
        }
        CHECK(gap > 0.015f);      // (the plan has him land further out than the take: VaultPlan::kBeyond)
    }
}
