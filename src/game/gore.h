#pragma once
// WHAT A SHOT TAKES OFF (2026-12-22; the owner: "holes in body, exploding heads, limbs flying off"): which hits burst a head or
// sever a limb, and which bones and which parts of the ragdoll belong to a severed piece. Pure rules, no engine: the drawing and
// the physics are in vk_engine/people/gore.cpp. Every machine of a network game sees the same hit (Event::NpcHit carries the
// point, the way and the site), so the draw of lots is made from the hit itself and falls the same everywhere.
#include "game/body_hit.h"

#include <array>
#include <bit>
#include <cstdint>

namespace vibe::gore {

// The ragdoll's parts (engine/ragdoll_joints.h): 0 pelvis, 1 torso, 2 head, 3/4 upper arm L/R, 5/6 forearm, 7/8 thigh, 9/10 shin.
constexpr int kParts = 11, kFirstLimb = 3, kLimbs = kParts - kFirstLimb;
constexpr std::array<int, kParts> kParent = { -1, 0, 1, 1, 1, 3, 4, 0, 0, 7, 8 };
constexpr bool limb(int part) { return part >= kFirstLimb && part < kParts; }

// 0 .. 1 out of a hit's own numbers.
inline float lot(float x, float y, float z) {
    uint32_t h = 2166136261u;
    for (float f : { x, y, z }) { h ^= std::bit_cast<uint32_t>(f); h *= 16777619u; h ^= h >> 13; }
    h *= 2654435761u; h ^= h >> 16;
    return float(h & 0xFFFFFFu) / 16777216.0f;
}

// What a body has lost. Bit k of `off`: ragdoll part k has come off at its joint (its own children go with it).
struct Loss {
    uint16_t off = 0;
    std::array<uint8_t, kParts> strain{};      // how much each limb has taken: a limb gives at kGives

    static constexpr int kGives = 4;
    bool any() const { return off != 0; }
    bool cut(int part) const { return limb(part) && (off >> part & 1u); }
    // Is this part still joined to the trunk?
    bool attached(int part) const { for (int p = part; p > 1; p = kParent[size_t(p)]) if (cut(p)) return false; return true; }
    // The piece a part belongs to: the cut part it hangs from, 0 the body itself.
    int piece(int part) const { for (int p = part; p > 1; p = kParent[size_t(p)]) if (cut(p)) return p; return 0; }

    // A hit on a limb: the part that comes off now, or -1. A rifle's bullet from close by takes a living person's limb two times in
    // five (a hand or a foot is not enough to take the forearm or the shin with it at once), else the second one does; a dead
    // one's always. A pistol needs several in the same limb.
    int strike(bodyhit::Site site, bool dead, float chance) {
        const int p = bodyhit::rag_part(site.zone);
        if (!limb(p) || !attached(p)) return -1;
        auto& s = strain[size_t(p)];
        s = uint8_t(s + (site.heavy ? (dead || (chance < 0.4f && !site.distal()) ? kGives : 2) : dead ? 2 : 1));
        if (s < kGives) return -1;
        off = uint16_t(off | 1u << p);
        return p;
    }
};

// How thick the end of each limb is where it comes off (m, on a body of ordinary size): a sleeve's or trouser leg's flesh.
constexpr std::array<float, kParts> kStump = { 0.0f, 0.0f, 0.0f, 0.056f, 0.056f, 0.044f, 0.044f, 0.082f, 0.082f, 0.056f, 0.056f };

// Half the way a bullet has through a body's part (m): the length of a torn hole's axis in people.glsl. The eye sees through a
// hole whose far end is that near; a living person's (1 m) shows its walls going into the dark.
inline float half_through(bodyhit::Zone z) {
    using Z = bodyhit::Zone;
    return z == Z::Head ? 0.085f : z == Z::Chest ? 0.115f : z == Z::Abdomen ? 0.105f : z <= Z::RightHand ? 0.045f : 0.065f;
}

// Does a shot that kills by the head burst it? A rifle's from close by does; a pistol's one time in three.
inline bool bursts_head(bodyhit::Site site, float chance) { return site.zone == bodyhit::Zone::Head && (site.heavy || chance < 0.33f); }

} // namespace vibe::gore
