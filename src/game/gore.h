#pragma once
// WHAT A SHOT TAKES OFF (2026-12-22; the owner: "holes in body, exploding heads, limbs flying off"): which hits burst a head or
// sever a limb, and which bones and which parts of the ragdoll belong to a severed piece. Pure rules, no engine: the drawing and
// the physics are in vk_engine/people/gore.cpp. Every machine of a network game sees the same hit (Event::NpcHit carries the
// point, the way and the site), so the draw of lots is made from the hit itself and falls the same everywhere.
#include "game/body_hit.h"

#include <algorithm>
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

    // A hit on a limb: the part that comes off now, or -1. BULLETS DO NOT TAKE LIMBS (2026-12-22, the owner: "too quickly, not
    // realistic; maybe a shotgun from close up, not a machine gun"): a rifle's or a pistol's opens the flesh to the bone, however
    // many. A shotgun's blast from a few steps does, when most of it lands in one limb: kGives pellets.
    int strike(bodyhit::Site site) {
        const int p = bodyhit::rag_part(site.zone);
        if (!site.close || !limb(p) || !attached(p)) return -1;
        auto& s = strain[size_t(p)];
        if (++s < kGives) return -1;
        off = uint16_t(off | 1u << p);
        return p;
    }
};

// From how far a shotgun's pellets still arrive as one blast (m).
constexpr float kBlastReach = 4.5f;

// How thick the end of each limb is where it comes off (m, on a body of ordinary size): a sleeve's or trouser leg's flesh.
constexpr std::array<float, kParts> kStump = { 0.0f, 0.0f, 0.0f, 0.056f, 0.056f, 0.044f, 0.044f, 0.082f, 0.082f, 0.056f, 0.056f };

// Half the way a bullet has through a body's part (m): the length of a torn hole's axis in people.glsl. The eye sees through a
// hole whose far end is that near; a living person's (1 m) shows its walls going into the dark.
inline float half_through(bodyhit::Zone z) {
    using Z = bodyhit::Zone;
    return z == Z::Head ? 0.085f : z == Z::Chest ? 0.115f : z == Z::Abdomen ? 0.105f : z <= Z::RightHand ? 0.045f : 0.065f;
}

// What a shot that kills by the head does to it: the skull burst whole, or blown OPEN - a part of it gone on the bullet's way out,
// the face and the rest left (people.glsl people_skull). A rifle's opens it half the time and hardly ever bursts it; a pistol's opens it
// now and then; a shotgun's from a few steps does one or the other.
enum class Head { Whole, Open, Burst };
inline Head head_of(bodyhit::Site site, float chance) {
    if (site.zone != bodyhit::Zone::Head) return Head::Whole;
    if (site.close) return chance < 0.5f ? Head::Open : Head::Burst;
    if (site.heavy) return chance < 0.5f ? Head::Whole : chance < 0.96f ? Head::Open : Head::Burst;
    return chance < 0.12f ? Head::Open : Head::Whole;
}
// A wound of this size and more is an open skull: kOpen + ten times the radius of what is gone (m).
constexpr float kOpen = 20.0f, kOpenRadius = 0.078f;

// A BLAST tears limbs off whom it throws hard: `speed` (m/s) is what it gives the body (npc/hit_physics.h blast_velocity: 11 at a
// burning car's middle, 5 two metres from it, 26 at a missile's). At most three, the outer ones first to go; none under 3.5 m/s.
inline uint16_t blast_takes(float speed, float seed) {
    Loss l;
    const float p = std::clamp((speed - 3.5f) / 6.0f, 0.0f, 1.0f);
    constexpr int order[] = { 5, 9, 6, 10, 3, 7, 4, 8 };
    int n = 0;
    for (int k : order) {
        const float x = lot(seed, speed, float(k));
        if (n < 3 && x < p * (k == 5 || k == 6 || k >= 9 ? 0.42f : 0.26f)) { l.off = uint16_t(l.off | 1u << k); ++n; }
    }
    return l.off;
}

// Does a shot that kills by the head burst it?
inline bool bursts_head(bodyhit::Site site, float chance) { return site.zone == bodyhit::Zone::Head && head_of(site, chance) == Head::Burst; }

} // namespace vibe::gore
