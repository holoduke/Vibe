// The vault's clip against the vault's path (game/vault.h). [.dump] prints the clip's joints.
#include "anim/character_animator.h"
#include "game/vault.h"

#include <catch2/catch_test_macros.hpp>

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
    CHECK(low_foot(V::kClipCross) > 0.95f);                       // both feet over the top at the crossing
    CHECK(low_foot(V::kClipCross - V::kClipAir) < 0.30f);         // ... one on the ground where it takes off
    CHECK(low_foot(V::kClipCross + V::kClipAir) < 0.35f);         // ... and where it comes down
}
